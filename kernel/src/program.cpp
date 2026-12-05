#include "program.hpp"
#include "filesystem.hpp"
#include "memory.hpp"
#include "console.hpp"
#include "kix_program.h"

namespace {
const u32 HEADER_SIZE = 24u;
const u32 MAX_PROGRAM_FILE = 0x00400000u + HEADER_SIZE;
struct ProgramHeader {
    char magic[4];
    u32 version;
    u32 file_size;
    u32 memory_size;
    u32 entry_offset;
    u32 api_version;
} __attribute__((packed));

void api_putc(char value) { console_put_char(value); }
void api_puts(const char* text) { console_write(text); }
void* api_alloc(u32 size) { return kmalloc(size); }
void api_free(void* pointer) { kfree(pointer); }
const KixProgramAPI program_api = {api_putc, api_puts, api_alloc, api_free};

u32 read_u32(const u8* data) {
    return (u32)data[0] | ((u32)data[1] << 8) |
           ((u32)data[2] << 16) | ((u32)data[3] << 24);
}
void copy_bytes(u8* destination, const u8* source, u32 length) {
    for (u32 i = 0; i < length; ++i) destination[i] = source[i];
}
void zero_bytes(u8* destination, u32 length) {
    for (u32 i = 0; i < length; ++i) destination[i] = 0;
}
}

bool program_run(const char* path) {
    if (!filesystem_ready() || path == 0 || *path == '\0') {
        console_write_line("run: mount FAT32 and provide a filename.");
        return false;
    }

    u32 file_size = 0;
    if (!filesystem_file_size(path, &file_size) ||
        file_size < HEADER_SIZE || file_size > MAX_PROGRAM_FILE) {
        console_write_line("run: invalid file or unsupported program size.");
        return false;
    }

    u8* file = (u8*)kmalloc(file_size + 1u);
    if (file == 0) {
        console_write_line("run: not enough heap memory.");
        return false;
    }

    u32 bytes_read = 0;
    if (!filesystem_read_file(path, (char*)file, file_size + 1u, &bytes_read) ||
        bytes_read != file_size) {
        kfree(file);
        console_write_line("run: cannot read program file.");
        return false;
    }

    ProgramHeader header;
    header.magic[0] = (char)file[0];
    header.magic[1] = (char)file[1];
    header.magic[2] = (char)file[2];
    header.magic[3] = (char)file[3];
    header.version = read_u32(file + 4u);
    header.file_size = read_u32(file + 8u);
    header.memory_size = read_u32(file + 12u);
    header.entry_offset = read_u32(file + 16u);
    header.api_version = read_u32(file + 20u);

    if (header.magic[0] != 'K' || header.magic[1] != 'X' ||
        header.magic[2] != '3' || header.magic[3] != '2' ||
        header.version != 1u || header.api_version != 1u ||
        header.file_size != file_size - HEADER_SIZE ||
        header.memory_size < header.file_size ||
        header.memory_size == 0 ||
        header.memory_size > memory_program_capacity() ||
        header.entry_offset >= header.file_size) {
        kfree(file);
        console_write_line("run: invalid KX32 header or ABI.");
        return false;
    }

    u8* destination = (u8*)memory_program_acquire(header.memory_size);
    if (destination == 0) {
        kfree(file);
        console_write_line("run: program memory unavailable or busy.");
        return false;
    }

    copy_bytes(destination, file + HEADER_SIZE, header.file_size);
    if (header.memory_size > header.file_size) {
        zero_bytes(destination + header.file_size,
                   header.memory_size - header.file_size);
    }
    kfree(file);

    console_write_line("KIX program starting (ring 0; no memory isolation).");
    typedef void (*ProgramEntry)(const KixProgramAPI*);
    ProgramEntry entry = (ProgramEntry)(destination + header.entry_offset);
    entry(&program_api);
    memory_program_release();
    console_write_line("");
    console_write_line("KIX program returned.");
    return true;
}
