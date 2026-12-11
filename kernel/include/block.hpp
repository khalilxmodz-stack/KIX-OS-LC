#ifndef KIX_BLOCK_HPP
#define KIX_BLOCK_HPP

#include "types.hpp"

bool block_init();
bool block_shutdown();
bool block_read(u32 lba, u8* buffer);
// Read up to eight consecutive sectors in one storage command when supported.
bool block_read_sectors(u32 lba, u32 count, u8* buffer);
bool block_write(u32 lba, const u8* buffer);
u32 block_sector_count();
const char* block_device_name();

#endif
