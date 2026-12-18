#ifndef KIX_RESOURCE_HPP
#define KIX_RESOURCE_HPP
#include "types.hpp"

typedef u32 ResourceHandle;
typedef bool (*ResourceDestructor)(u32 owner, void* payload, u32 size);

enum ResourceType {
    RESOURCE_TYPE_NONE=0,
    RESOURCE_TYPE_USER_HEAP=1,
    RESOURCE_TYPE_PAGE_SET=2,
    RESOURCE_TYPE_ADDRESS_SPACE=3,
    RESOURCE_TYPE_KERNEL_STACK=4,
    RESOURCE_TYPE_DRIVER=5,
    RESOURCE_TYPE_KERNEL_MODULE=6,
    RESOURCE_TYPE_DRIVER_DMA=7,
    RESOURCE_TYPE_DRIVER_MMIO=8,
    RESOURCE_TYPE_CUSTOM=0x100
};

struct ResourceInfo {
    ResourceHandle handle;
    u32 owner;
    u32 type;
    u32 references;
    u32 size;
    void* payload;
};

void resource_manager_init();
ResourceHandle resource_create(u32 owner,u32 type,void* payload,u32 size,ResourceDestructor destructor);
bool resource_retain(ResourceHandle handle,u32 owner);
bool resource_release(ResourceHandle handle,u32 owner);
bool resource_release_owner(u32 owner);
bool resource_query(ResourceHandle handle,u32 owner,ResourceInfo* info);
bool resource_is_valid(ResourceHandle handle,u32 owner);
u32 resource_active_count();
u32 resource_reference_count();
enum ResourceFaultOperation {
 RESOURCE_FAULT_CREATE=1u, RESOURCE_FAULT_RETAIN=2u,
 RESOURCE_FAULT_RELEASE=4u, RESOURCE_FAULT_OWNER_RELEASE=8u
};
void resource_test_inject_failure(u32 operation,u32 successful_calls_before_failure);
void resource_test_clear_failures();
bool resource_self_test();

#endif
