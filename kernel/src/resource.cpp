#include "resource.hpp"

namespace {
const u32 MAX_RESOURCES=128u;
const u32 MAX_GENERATION=0x00FFFFFFu;
enum ResourceState { RESOURCE_FREE=0,RESOURCE_ACTIVE=1,RESOURCE_DESTROYING=2 };
struct ResourceSlot {
    u32 generation;
    u32 owner;
    u32 type;
    u32 references;
    u32 size;
    void* payload;
    ResourceDestructor destructor;
    ResourceState state;
};
ResourceSlot slots[MAX_RESOURCES];
u32 injected_failures=0;
u32 active_objects=0;
u32 total_references=0;

u32 irq_save(){
    u32 flags;
    asm volatile("pushfl; popl %0; cli":"=r"(flags)::"memory","cc");
    return flags;
}
void irq_restore(u32 flags){
    asm volatile("pushl %0; popfl"::"r"(flags):"memory","cc");
}
ResourceHandle make_handle(u32 index,u32 generation){
    return (generation<<8)|(index+1u);
}
bool decode_handle(ResourceHandle handle,u32* index,u32* generation){
    const u32 encoded=handle&0xFFu,gen=handle>>8;
    if(!encoded||encoded>MAX_RESOURCES||!gen)return false;
    if(index)*index=encoded-1u;
    if(generation)*generation=gen;
    return true;
}
ResourceSlot* lookup_locked(ResourceHandle handle,u32 owner,u32* index_out){
    u32 index=0,generation=0;
    if(!decode_handle(handle,&index,&generation))return 0;
    ResourceSlot& slot=slots[index];
    if(slot.state!=RESOURCE_ACTIVE||slot.generation!=generation||slot.owner!=owner)return 0;
    if(index_out)*index_out=index;
    return &slot;
}
bool consume_failure(u32 operation){
    if(!(injected_failures&operation))return false;
    injected_failures&=~operation;
    return true;
}
enum { FAIL_CREATE=1u,FAIL_RETAIN=2u,FAIL_RELEASE=4u };
bool complete_destroy(u32 index,u32 generation,u32 owner,u32 old_references){
    ResourceDestructor destructor=0;void* payload=0;u32 size=0;
    {
        const u32 flags=irq_save();
        ResourceSlot& slot=slots[index];
        if(slot.state!=RESOURCE_DESTROYING||slot.generation!=generation||slot.owner!=owner){
            irq_restore(flags);return false;
        }
        destructor=slot.destructor;payload=slot.payload;size=slot.size;
        irq_restore(flags);
    }
    const bool released=!destructor||destructor(owner,payload,size);
    const u32 flags=irq_save();
    ResourceSlot& slot=slots[index];
    if(slot.state==RESOURCE_DESTROYING&&slot.generation==generation&&slot.owner==owner){
        if(released){
            slot.owner=slot.type=slot.references=slot.size=0;
            slot.payload=0;slot.destructor=0;slot.state=RESOURCE_FREE;
            if(active_objects)--active_objects;
        }else{
            slot.references=old_references?old_references:1u;
            total_references+=slot.references;
            slot.state=RESOURCE_ACTIVE;
        }
    }
    irq_restore(flags);
    return released;
}
struct TestPayload {
    ResourceHandle handle;
    u32 destructor_calls;
    u32 fail_count;
    bool reentrant_retain_rejected;
};
bool test_destructor(u32 owner,void* raw,u32){
    TestPayload* payload=(TestPayload*)raw;
    if(!payload)return false;
    ++payload->destructor_calls;
    payload->reentrant_retain_rejected=!resource_retain(payload->handle,owner);
    if(payload->fail_count){--payload->fail_count;return false;}
    return true;
}
}

void resource_manager_init(){
    const u32 flags=irq_save();
    for(u32 i=0;i<MAX_RESOURCES;++i){
        slots[i].generation=0;
        slots[i].owner=slots[i].type=slots[i].references=slots[i].size=0;
        slots[i].payload=0;slots[i].destructor=0;slots[i].state=RESOURCE_FREE;
    }
    injected_failures=0;active_objects=0;total_references=0;
    irq_restore(flags);
}
ResourceHandle resource_create(u32 owner,u32 type,void* payload,u32 size,ResourceDestructor destructor){
    if(!owner||!type||type==RESOURCE_TYPE_NONE)return 0;
    const u32 flags=irq_save();
    if(consume_failure(FAIL_CREATE)){irq_restore(flags);return 0;}
    if(total_references==0xFFFFFFFFu){irq_restore(flags);return 0;}
    for(u32 i=0;i<MAX_RESOURCES;++i){
        ResourceSlot& slot=slots[i];
        if(slot.state!=RESOURCE_FREE||slot.generation>=MAX_GENERATION)continue;
        ++slot.generation;
        slot.owner=owner;slot.type=type;slot.references=1u;slot.size=size;
        slot.payload=payload;slot.destructor=destructor;slot.state=RESOURCE_ACTIVE;
        ++active_objects;++total_references;
        const ResourceHandle handle=make_handle(i,slot.generation);
        irq_restore(flags);return handle;
    }
    irq_restore(flags);return 0;
}
bool resource_retain(ResourceHandle handle,u32 owner){
    const u32 flags=irq_save();u32 index=0;
    ResourceSlot* slot=lookup_locked(handle,owner,&index);
    if(!slot||consume_failure(FAIL_RETAIN)||slot->references==0xFFFFFFFFu||
       total_references==0xFFFFFFFFu){irq_restore(flags);return false;}
    ++slot->references;++total_references;
    irq_restore(flags);return true;
}
bool resource_release(ResourceHandle handle,u32 owner){
    const u32 flags=irq_save();u32 index=0;
    ResourceSlot* slot=lookup_locked(handle,owner,&index);
    if(!slot||consume_failure(FAIL_RELEASE)||!slot->references){
        irq_restore(flags);return false;
    }
    if(slot->references>1u){
        --slot->references;if(total_references)--total_references;
        irq_restore(flags);return true;
    }
    const u32 generation=slot->generation;
    slot->references=0;slot->state=RESOURCE_DESTROYING;
    if(total_references)--total_references;
    irq_restore(flags);
    return complete_destroy(index,generation,owner,1u);
}
bool resource_release_owner(u32 owner){
    if(!owner)return false;
    // Unwind in reverse creation order: dependent resources (such as heaps)
    // must be released before their address space.
    for(u32 cursor=MAX_RESOURCES;cursor>0u;--cursor){
        const u32 i=cursor-1u;
        const u32 flags=irq_save();
        ResourceSlot& slot=slots[i];
        if(slot.state!=RESOURCE_ACTIVE||slot.owner!=owner){irq_restore(flags);continue;}
        const u32 generation=slot.generation,old_refs=slot.references;
        if(!old_refs){irq_restore(flags);return false;}
        slot.state=RESOURCE_DESTROYING;slot.references=0;
        if(total_references>=old_refs)total_references-=old_refs;else total_references=0;
        irq_restore(flags);
        if(!complete_destroy(i,generation,owner,old_refs))return false;
    }
    const u32 flags=irq_save();
    for(u32 i=0;i<MAX_RESOURCES;++i)
        if(slots[i].state!=RESOURCE_FREE&&slots[i].owner==owner){irq_restore(flags);return false;}
    irq_restore(flags);return true;
}
bool resource_query(ResourceHandle handle,u32 owner,ResourceInfo* info){
    if(!info)return false;
    const u32 flags=irq_save();ResourceSlot* slot=lookup_locked(handle,owner,0);
    if(!slot){irq_restore(flags);return false;}
    info->handle=handle;info->owner=slot->owner;info->type=slot->type;
    info->references=slot->references;info->size=slot->size;info->payload=slot->payload;
    irq_restore(flags);return true;
}
bool resource_is_valid(ResourceHandle handle,u32 owner){
    const u32 flags=irq_save();const bool valid=lookup_locked(handle,owner,0)!=0;
    irq_restore(flags);return valid;
}
u32 resource_active_count(){
    const u32 flags=irq_save();const u32 value=active_objects;irq_restore(flags);return value;
}
u32 resource_reference_count(){
    const u32 flags=irq_save();const u32 value=total_references;irq_restore(flags);return value;
}
bool resource_self_test(){
    const u32 baseline_objects=resource_active_count();
    const u32 baseline_refs=resource_reference_count();
    TestPayload denied={0,0,0,false};
    injected_failures|=FAIL_CREATE;
    if(resource_create(0x000001FEu,RESOURCE_TYPE_CUSTOM,&denied,sizeof(denied),test_destructor)||
       resource_active_count()!=baseline_objects||resource_reference_count()!=baseline_refs)return false;
    TestPayload first={0,0,0,false};
    ResourceHandle h=resource_create(0x000001FEu,RESOURCE_TYPE_CUSTOM,&first,sizeof(first),test_destructor);
    if(!h)return false;
    first.handle=h;
    ResourceInfo info={};
    if(resource_query(h,0x000002FEu,&info)||resource_release(h,0x000002FEu))return false;
    if(!resource_query(h,0x000001FEu,&info)||info.references!=1u||
       info.type!=RESOURCE_TYPE_CUSTOM||info.payload!=&first)return false;
    if(!resource_retain(h,0x000001FEu)||!resource_query(h,0x000001FEu,&info)||
       info.references!=2u)return false;
    if(!resource_release(h,0x000001FEu)||first.destructor_calls||
       !resource_is_valid(h,0x000001FEu))return false;
    injected_failures|=FAIL_RELEASE;
    if(resource_release(h,0x000001FEu)||!resource_query(h,0x000001FEu,&info)||
       info.references!=1u)return false;
    first.fail_count=1u;
    if(resource_release(h,0x000001FEu)||!resource_is_valid(h,0x000001FEu)||
       !first.reentrant_retain_rejected||first.destructor_calls!=1u)return false;
    if(!resource_release(h,0x000001FEu)||resource_is_valid(h,0x000001FEu)||
       first.destructor_calls!=2u)return false;
    if(resource_release(h,0x000001FEu))return false;

    TestPayload second={0,0,0,false};
    ResourceHandle old=resource_create(0x000001FEu,RESOURCE_TYPE_CUSTOM,&second,sizeof(second),test_destructor);
    if(!old)return false;second.handle=old;second.fail_count=1u;
    if(!resource_retain(old,0x000001FEu)||!resource_retain(old,0x000001FEu))return false;
    if(resource_release_owner(0x000001FEu)||!resource_query(old,0x000001FEu,&info)||
       info.references!=3u||second.destructor_calls!=1u)return false;
    if(!resource_release_owner(0x000001FEu)||resource_is_valid(old,0x000001FEu)||
       second.destructor_calls!=2u||resource_release(old,0x000001FEu))return false;
    TestPayload third={0,0,0,false};
    ResourceHandle fresh=resource_create(0x000001FEu,RESOURCE_TYPE_CUSTOM,&third,sizeof(third),test_destructor);
    if(!fresh||fresh==old||resource_is_valid(old,0x000001FEu))return false;
    third.handle=fresh;
    injected_failures|=FAIL_RETAIN;
    if(resource_retain(fresh,0x000001FEu)||!resource_is_valid(fresh,0x000001FEu))return false;
    if(!resource_release(fresh,0x000001FEu)||third.destructor_calls!=1u)return false;

    for(u32 i=0;i<512u;++i){
        TestPayload stress={0,0,0,false};
        ResourceHandle current=resource_create(0x000001FEu,RESOURCE_TYPE_CUSTOM,&stress,sizeof(stress),test_destructor);
        if(!current)return false;stress.handle=current;
        if(!resource_retain(current,0x000001FEu)||!resource_release(current,0x000001FEu)||
           !resource_release(current,0x000001FEu)||resource_is_valid(current,0x000001FEu)||
           stress.destructor_calls!=1u)return false;
        if((i&31u)==31u){
            u32 saved_flags;
            asm volatile("pushfl; popl %0":"=r"(saved_flags)::"memory");
            if(saved_flags&(1u<<9))asm volatile("sti; hlt; cli":::"memory");
            asm volatile("pushl %0; popfl"::"r"(saved_flags):"memory","cc");
        }
    }
    return resource_active_count()==baseline_objects&&resource_reference_count()==baseline_refs;
}
