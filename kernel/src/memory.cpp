#include "memory.hpp"
#include "console.hpp"

namespace {
    const u32 PAGE_SIZE = 4096u;
    const u32 MAX_FRAMES = 524288u;
    const u32 BITMAP_WORDS = MAX_FRAMES / 32u;
    const u32 FIRST_FRAME = 256u;

    u32 frame_bitmap[BITMAP_WORDS];
    u32 free_frames = 0;
    u32 total_frames = 0;

    struct __attribute__((packed)) MultibootInfo {
        u32 flags;
        u32 mem_lower;
        u32 mem_upper;
        u32 boot_device;
        u32 command_line;
        u32 modules_count;
        u32 modules_address;
        u32 symbols[4];
        u32 mmap_length;
        u32 mmap_address;
    };

    struct __attribute__((packed)) MemoryMapEntry {
        u32 size;
        u64 address;
        u64 length;
        u32 type;
    };

    extern "C" u8 __kernel_end;

    struct HeapBlock {
        u32 size;
        u32 free;
        HeapBlock* previous;
        HeapBlock* next;
    };

    HeapBlock* heap_head = 0;

    bool frame_is_free(u32 frame) {
        return (frame_bitmap[frame / 32u] & (1u << (frame % 32u))) == 0;
    }

    void frame_mark_used(u32 frame) {
        frame_bitmap[frame / 32u] |= (1u << (frame % 32u));
    }

    void frame_mark_free(u32 frame) {
        frame_bitmap[frame / 32u] &= ~(1u << (frame % 32u));
    }

    void reserve_range(u64 start, u64 length) {
        if (length == 0) {
            return;
        }

        u64 end = start + length;
        if (end < start || end > 0x80000000ull) {
            end = 0x80000000ull;
        }

        start &= ~((u64)PAGE_SIZE - 1u);
        end = (end + PAGE_SIZE - 1u) & ~((u64)PAGE_SIZE - 1u);

        for (u64 address = start; address < end; address += PAGE_SIZE) {
            const u32 frame = (u32)(address >> 12);
            if (frame >= FIRST_FRAME && frame < MAX_FRAMES && frame_is_free(frame)) {
                frame_mark_used(frame);
                if (free_frames != 0) {
                    --free_frames;
                }
            }
        }
    }

    void add_usable_range(u64 start, u64 length) {
        u64 end = start + length;
        if (end < start) {
            end = 0x80000000ull;
        }

        if (start < (u64)(u32)&__kernel_end) {
            start = (u64)(u32)&__kernel_end;
        }
        if (start < 0x00100000ull) {
            start = 0x00100000ull;
        }
        if (end > 0x80000000ull) {
            end = 0x80000000ull;
        }

        start = (start + PAGE_SIZE - 1u) & ~((u64)PAGE_SIZE - 1u);
        end &= ~((u64)PAGE_SIZE - 1u);

        for (u64 address = start; address + PAGE_SIZE <= end; address += PAGE_SIZE) {
            const u32 frame = (u32)(address >> 12);
            if (frame >= FIRST_FRAME && frame < MAX_FRAMES && !frame_is_free(frame)) {
                frame_mark_free(frame);
                ++free_frames;
                ++total_frames;
            }
        }
    }

    void pmm_initialize(u32 info_address) {
        for (u32 i = 0; i < BITMAP_WORDS; ++i) {
            frame_bitmap[i] = 0xFFFFFFFFu;
        }

        free_frames = 0;
        total_frames = 0;

        if (info_address != 0) {
            const MultibootInfo* info = (const MultibootInfo*)info_address;
            if ((info->flags & (1u << 6)) != 0 && info->mmap_address != 0) {
                u32 offset = 0;
                while (offset + sizeof(MemoryMapEntry) <= info->mmap_length) {
                    const MemoryMapEntry* entry =
                        (const MemoryMapEntry*)(info->mmap_address + offset);

                    if (entry->size < 20u || offset + entry->size + 4u > info->mmap_length) {
                        break;
                    }

                    if (entry->type == 1u) {
                        add_usable_range(entry->address, entry->length);
                    }

                    offset += entry->size + 4u;
                }

                // Keep Multiboot metadata out of the free-page pool.
                reserve_range(info_address, sizeof(MultibootInfo));
                reserve_range(info->mmap_address, info->mmap_length);

                if ((info->flags & (1u << 3)) != 0 &&
                    info->modules_count != 0 && info->modules_address != 0) {
                    struct __attribute__((packed)) ModuleEntry {
                        u32 start;
                        u32 end;
                        u32 string;
                        u32 reserved;
                    };

                    reserve_range(info->modules_address,
                                  (u64)info->modules_count * sizeof(ModuleEntry));

                    const ModuleEntry* modules =
                        (const ModuleEntry*)info->modules_address;
                    for (u32 i = 0; i < info->modules_count; ++i) {
                        if (modules[i].end >= modules[i].start) {
                            reserve_range(modules[i].start,
                                          modules[i].end - modules[i].start);
                        }
                        if (modules[i].string != 0) {
                            const char* text = (const char*)modules[i].string;
                            u32 length = 0;
                            while (length < 4096u && text[length] != '\\0') {
                                ++length;
                            }
                            reserve_range(modules[i].string, length + 1u);
                        }
                    }
                }

                if ((info->flags & (1u << 2)) != 0 && info->command_line != 0) {
                    const char* text = (const char*)info->command_line;
                    u32 length = 0;
                    while (length < 4096u && text[length] != '\\0') {
                        ++length;
                    }
                    reserve_range(info->command_line, length + 1u);
                }
            } else if ((info->flags & 1u) != 0) {
                add_usable_range(0x00100000ull, (u64)info->mem_upper * 1024ull);
                reserve_range(info_address, sizeof(MultibootInfo));
            }
        }

        if (free_frames == 0) {
            add_usable_range(0x00100000ull, 63ull * 1024ull * 1024ull);
        }
    }

    u32 align16(u32 value) {
        return (value + 15u) & ~15u;
    }

    HeapBlock* heap_expand(u32 minimum_size) {
        u32 required = minimum_size + (u32)sizeof(HeapBlock);
        u32 pages = (required + PAGE_SIZE - 1u) / PAGE_SIZE;
        if (pages < 4u) {
            pages = 4u;
        }

        const u32 address = pmm_alloc_pages(pages);
        if (address == 0) {
            return 0;
        }

        HeapBlock* block = (HeapBlock*)address;
        block->size = pages * PAGE_SIZE - (u32)sizeof(HeapBlock);
        block->free = 1u;
        block->previous = 0;
        block->next = 0;

        if (heap_head == 0) {
            heap_head = block;
        } else {
            HeapBlock* tail = heap_head;
            while (tail->next != 0) {
                tail = tail->next;
            }
            tail->next = block;
            block->previous = tail;
        }

        return block;
    }

    void merge_next(HeapBlock* block) {
        if (block == 0 || block->next == 0 || block->next->free == 0) {
            return;
        }

        u8* expected = (u8*)block + sizeof(HeapBlock) + block->size;
        if (expected != (u8*)block->next) {
            return;
        }

        HeapBlock* next = block->next;
        block->size += (u32)sizeof(HeapBlock) + next->size;
        block->next = next->next;
        if (block->next != 0) {
            block->next->previous = block;
        }
    }
}

void memory_init(u32 multiboot_info_address) {
    pmm_initialize(multiboot_info_address);
    heap_head = 0;
}

u32 memory_free_pages() {
    return free_frames;
}

u32 memory_total_pages() {
    return total_frames;
}

u32 memory_used_pages() {
    return total_frames - free_frames;
}

u32 pmm_alloc_pages(u32 count) {
    if (count == 0 || count > MAX_FRAMES - FIRST_FRAME) {
        return 0;
    }

    u32 run_start = FIRST_FRAME;
    u32 run_length = 0;

    for (u32 frame = FIRST_FRAME; frame < MAX_FRAMES; ++frame) {
        if (frame_is_free(frame)) {
            if (run_length == 0) {
                run_start = frame;
            }
            ++run_length;

            if (run_length == count) {
                for (u32 i = 0; i < count; ++i) {
                    frame_mark_used(run_start + i);
                }
                free_frames -= count;
                return run_start * PAGE_SIZE;
            }
        } else {
            run_length = 0;
        }
    }

    return 0;
}

void pmm_free_pages(u32 address, u32 count) {
    if ((address & (PAGE_SIZE - 1u)) != 0 || count == 0) {
        return;
    }

    u32 first = address / PAGE_SIZE;
    if (first < FIRST_FRAME || first >= MAX_FRAMES || count > MAX_FRAMES - first) {
        return;
    }

    for (u32 i = 0; i < count; ++i) {
        const u32 frame = first + i;
        if (!frame_is_free(frame)) {
            frame_mark_free(frame);
            ++free_frames;
        }
    }
}

void* kmalloc(u32 size) {
    if (size == 0) {
        size = 1;
    }
    size = align16(size);

    for (;;) {
        HeapBlock* block = heap_head;
        while (block != 0) {
            if (block->free != 0 && block->size >= size) {
                if (block->size >= size + (u32)sizeof(HeapBlock) + 32u) {
                    HeapBlock* split = (HeapBlock*)((u8*)block + sizeof(HeapBlock) + size);
                    split->size = block->size - size - (u32)sizeof(HeapBlock);
                    split->free = 1u;
                    split->previous = block;
                    split->next = block->next;
                    if (split->next != 0) {
                        split->next->previous = split;
                    }
                    block->next = split;
                    block->size = size;
                }

                block->free = 0;
                return (u8*)block + sizeof(HeapBlock);
            }
            block = block->next;
        }

        if (heap_expand(size) == 0) {
            return 0;
        }
    }
}

void kfree(void* pointer) {
    if (pointer == 0) {
        return;
    }

    HeapBlock* block = (HeapBlock*)((u8*)pointer - sizeof(HeapBlock));
    if (block->free != 0) {
        return;
    }

    block->free = 1u;
    merge_next(block);

    if (block->previous != 0 && block->previous->free != 0) {
        merge_next(block->previous);
    }
}
