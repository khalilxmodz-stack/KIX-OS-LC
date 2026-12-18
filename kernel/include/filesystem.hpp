#ifndef KIX_FILESYSTEM_HPP
#define KIX_FILESYSTEM_HPP

#include "types.hpp"

struct FilesystemEntry {
    char name[13];
    u32 size;
    bool is_directory;
};

bool filesystem_init();
bool filesystem_ready();
void filesystem_unmount();
void filesystem_list(const char* path);
u32 filesystem_list_entries(FilesystemEntry* output, u32 capacity);
bool filesystem_change_directory(const char* path);
bool filesystem_make_directory(const char* path);
bool filesystem_touch(const char* path);
bool filesystem_remove(const char* path);
bool filesystem_file_exists(const char* path);
bool filesystem_file_size(const char* path, u32* size);
bool filesystem_read_file(const char* path, char* output, u32 capacity, u32* bytes_read);
bool filesystem_write_file(const char* path, const char* data, u32 length);
bool filesystem_self_test();
const char* filesystem_current_path();
const char* filesystem_device_name();

#endif
