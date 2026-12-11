#include "filesystem.hpp"
#include "block.hpp"
#include "driver.hpp"
#include "console.hpp"

namespace {
    const u32 SECTOR_SIZE = 512u;
    const u32 FAT_EOC = 0x0FFFFFFFu;
    const u32 FAT_MASK = 0x0FFFFFFFu;
    const u32 FAT_IO_ERROR = 0xFFFFFFFFu;
    const u32 MAX_PATH = 128u;
    bool fat_mirroring = true;
    u32 active_fat_index = 0;

    bool mounted = false;
    bool fat_io_failed = false;
    u32 fat_start = 0;
    u32 fat_sectors = 0;
    u32 data_start = 0;
    u32 root_cluster = 0;
    u32 cluster_count = 0;
    u32 sectors_per_cluster = 0;
    u32 fat_count = 0;
    u32 current_cluster = 0;
    char current_path[MAX_PATH] = "/";

    bool is_fat32_partition(u8 type) {
        return type == 0x0Bu || type == 0x0Cu ||
               type == 0x1Bu || type == 0x1Cu;
    }

    u16 read16(const u8* data, u32 offset) {
        return (u16)data[offset] | ((u16)data[offset + 1u] << 8);
    }

    u32 read32(const u8* data, u32 offset) {
        return (u32)data[offset] |
               ((u32)data[offset + 1u] << 8) |
               ((u32)data[offset + 2u] << 16) |
               ((u32)data[offset + 3u] << 24);
    }

    void write16(u8* data, u32 offset, u16 value) {
        data[offset] = (u8)value;
        data[offset + 1u] = (u8)(value >> 8);
    }

    void write32(u8* data, u32 offset, u32 value) {
        data[offset] = (u8)value;
        data[offset + 1u] = (u8)(value >> 8);
        data[offset + 2u] = (u8)(value >> 16);
        data[offset + 3u] = (u8)(value >> 24);
    }

    bool mount_boot_sector(u32 start, u32 partition_size, const u8* boot) {
        if (boot[510] != 0x55u || boot[511] != 0xAAu) {
            return false;
        }

        const u16 bytes_per_sector = read16(boot, 11u);
        const u8 spc = boot[13u];
        const u16 reserved = read16(boot, 14u);
        const u8 fats = boot[16u];
        const u32 total = read16(boot, 19u) != 0
            ? (u32)read16(boot, 19u) : read32(boot, 32u);
        const u32 fat_size = read32(boot, 36u);
        const u32 root = read32(boot, 44u) & FAT_MASK;
        const u16 extended_flags = read16(boot, 40u);

        if (bytes_per_sector != SECTOR_SIZE || spc == 0 ||
            (spc & (spc - 1u)) != 0 || spc > 128u ||
            reserved == 0 || fats == 0 || fats > 2u ||
            fat_size == 0 || total == 0 || root < 2u) {
            return false;
        }

        const u64 first_data_wide = (u64)reserved + (u64)fats * fat_size;
        if (first_data_wide >= total || first_data_wide > 0xFFFFFFFFull) {
            return false;
        }
        const u32 first_data_offset = (u32)first_data_wide;
        const u32 clusters = (total - first_data_offset) / spc;
        const u64 fat_entries = ((u64)fat_size * SECTOR_SIZE) / 4u;
        if (clusters < 32u || clusters > 0x0FFFFFF5u || root >= clusters + 2u ||
            fat_entries < (u64)clusters + 2u ||
            (partition_size != 0 && total > partition_size)) {
            return false;
        }
        if (start >= block_sector_count() ||
            total > block_sector_count() - start) {
            return false;
        }

        fat_mirroring = (extended_flags & 0x0080u) == 0;
        active_fat_index = extended_flags & 0x000Fu;
        if (!fat_mirroring && active_fat_index >= fats) {
            return false;
        }
        fat_start = start + reserved;
        fat_sectors = fat_size;
        data_start = start + first_data_offset;
        root_cluster = root;
        cluster_count = clusters;
        sectors_per_cluster = spc;
        fat_count = fats;
        current_cluster = root_cluster;
        current_path[0] = '/';
        current_path[1] = '\0';
        mounted = true;
        return true;
    }

    u32 cluster_lba(u32 cluster) {
        if (cluster < 2u || cluster >= cluster_count + 2u) {
            return 0xFFFFFFFFu;
        }
        return data_start + (cluster - 2u) * sectors_per_cluster;
    }

    u32 fat_next(u32 cluster) {
        if (cluster < 2u || cluster >= cluster_count + 2u) {
            fat_io_failed = true;
            return FAT_IO_ERROR;
        }
        const u32 byte_offset = cluster * 4u;
        const u32 selected_fat = fat_start +
            (fat_mirroring ? 0u : active_fat_index * fat_sectors);
        const u32 sector_offset = byte_offset / SECTOR_SIZE;
        const u32 lba = selected_fat + sector_offset;
        u8 sector[SECTOR_SIZE];
        if (sector_offset >= fat_sectors) {
            fat_io_failed = true;
            return FAT_IO_ERROR;
        }
        if (!block_read(lba, sector)) {
            if (fat_mirroring && fat_count > 1u &&
                block_read(selected_fat + fat_sectors + sector_offset, sector)) {
                return read32(sector, byte_offset % SECTOR_SIZE) & FAT_MASK;
            }
            fat_io_failed = true;
            return FAT_IO_ERROR;
        }
        return read32(sector, byte_offset % SECTOR_SIZE) & FAT_MASK;
    }

    bool fat_set(u32 cluster, u32 value) {
        if (cluster < 2u || cluster >= cluster_count + 2u) return false;
        const u32 byte_offset = cluster * 4u;
        const u32 sector_offset = byte_offset / SECTOR_SIZE;
        if (sector_offset >= fat_sectors) return false;
        const u32 copies = fat_mirroring ? fat_count : 1u;
        for (u32 copy = 0; copy < copies; ++copy) {
            const u32 fat_index = fat_mirroring
                ? (copy + 1u < fat_count ? copy + 1u : 0u)
                : active_fat_index;
            const u32 lba = fat_start + fat_index * fat_sectors + sector_offset;
            u8 sector[SECTOR_SIZE];
            if (!block_read(lba, sector)) {
                fat_io_failed = true;
                return false;
            }
            const u32 offset = byte_offset % SECTOR_SIZE;
            const u32 old_value = read32(sector, offset);
            write32(sector, offset, (old_value & 0xF0000000u) | (value & FAT_MASK));
            if (!block_write(lba, sector)) {
                fat_io_failed = true;
                return false;
            }
            u8 verify[SECTOR_SIZE];
            if (!block_read(lba, verify) ||
                (read32(verify, offset) & FAT_MASK) != (value & FAT_MASK)) {
                fat_io_failed = true;
                return false;
            }
        }
        return true;
    }

    bool read_cluster_sector(u32 cluster, u32 index, u8* output) {
        const u32 base = cluster_lba(cluster);
        if (base == 0xFFFFFFFFu || index >= sectors_per_cluster) return false;
        if (!block_read(base + index, output)) {
            fat_io_failed = true;
            return false;
        }
        return true;
    }

    bool read_cluster_sectors(u32 cluster, u32 index, u32 count, u8* output) {
        const u32 base = cluster_lba(cluster);
        if (base == 0xFFFFFFFFu || !output || !count || count > 8u ||
            index >= sectors_per_cluster || count > sectors_per_cluster - index) {
            return false;
        }
        if (!block_read_sectors(base + index, count, output)) {
            fat_io_failed = true;
            return false;
        }
        return true;
    }

    bool write_cluster_sector(u32 cluster, u32 index, const u8* input) {
        const u32 base = cluster_lba(cluster);
        if (base == 0xFFFFFFFFu || index >= sectors_per_cluster) return false;
        if (!block_write(base + index, input)) {
            fat_io_failed = true;
            console_write_line("FAT32 write cluster: block device rejected data LBA.");
            return false;
        }
        return true;
    }

    bool zero_cluster(u32 cluster) {
        u8 sector[SECTOR_SIZE];
        for (u32 i = 0; i < SECTOR_SIZE; ++i) {
            sector[i] = 0;
        }

        for (u32 i = 0; i < sectors_per_cluster; ++i) {
            if (!write_cluster_sector(cluster, i, sector)) {
                return false;
            }
        }
        return true;
    }

    u32 allocate_cluster(bool clear_data = true) {
        const u32 selected_fat = fat_start +
            (fat_mirroring ? 0u : active_fat_index * fat_sectors);

        // Read each FAT sector once instead of issuing one block read per cluster.
        // A single sector contains 128 FAT32 entries, so this greatly reduces
        // synchronous storage I/O when creating directories on USB-backed volumes.
        for (u32 sector_index = 0; sector_index < fat_sectors; ++sector_index) {
            u8 sector[SECTOR_SIZE];
            if (!block_read(selected_fat + sector_index, sector)) {
                fat_io_failed = true;
                return 0;
            }

            for (u32 entry = 0; entry < SECTOR_SIZE / 4u; ++entry) {
                const u32 cluster = sector_index * (SECTOR_SIZE / 4u) + entry;
                if (cluster < 2u || cluster >= cluster_count + 2u) {
                    continue;
                }

                if ((read32(sector, entry * 4u) & FAT_MASK) != 0u) {
                    continue;
                }

                // File writes overwrite every sector with initialized data/zero padding,
                // so skip the redundant zero pass there. Directories still request clearing.
                if (!fat_set(cluster, FAT_EOC) ||
                    (clear_data && !zero_cluster(cluster))) {
                    (void)fat_set(cluster, 0u);
                    return 0;
                }
                return cluster;
            }
        }
        return 0;
    }

    bool free_chain(u32 first) {
        u32 cluster = first;
        for (u32 count = 0; count < (cluster_count + 1u); ++count) {
            if (cluster < 2u || cluster >= cluster_count + 2u) return false;
            const u32 next = fat_next(cluster);
            if (next == FAT_IO_ERROR) return false;
            const bool end_of_chain = next >= 0x0FFFFFF8u;
            if (!end_of_chain && (next < 2u || next >= cluster_count + 2u)) return false;
            if (!fat_set(cluster, 0u)) return false;
            if (end_of_chain) return true;
            cluster = next;
        }
        return false;
    }

    bool make_short_name(const char* input, u8 output[11]) {
        for (u32 i = 0; i < 11u; ++i) {
            output[i] = ' ';
        }

        if (input == 0 || *input == '\0') {
            return false;
        }

        char html_alias[MAX_PATH];
        u32 input_length = 0;
        while (input[input_length] != '\0' && input_length + 1u < MAX_PATH) ++input_length;
        if (input_length >= 5u && input[input_length - 5u] == '.' &&
            (input[input_length - 4u] == 'h' || input[input_length - 4u] == 'H') &&
            (input[input_length - 3u] == 't' || input[input_length - 3u] == 'T') &&
            (input[input_length - 2u] == 'm' || input[input_length - 2u] == 'M') &&
            (input[input_length - 1u] == 'l' || input[input_length - 1u] == 'L')) {
            for (u32 i = 0; i < input_length; ++i) html_alias[i] = input[i];
            html_alias[input_length - 1u] = '\0';
            input = html_alias;
        }

        if (input[0] == '.' && input[1] == '\0') {
            output[0] = '.';
            return true;
        }
        if (input[0] == '.' && input[1] == '.' && input[2] == '\0') {
            output[0] = '.';
            output[1] = '.';
            return true;
        }

        u32 name_index = 0;
        u32 ext_index = 0;
        bool extension = false;

        for (u32 i = 0; input[i] != '\0'; ++i) {
            char value = input[i];
            if (value == '.') {
                if (extension) {
                    return false;
                }
                extension = true;
                continue;
            }

            if (value == '/' || value == '\\' || value == ' ' ||
                value < 33 || value > 126) {
                return false;
            }

            if (value >= 'a' && value <= 'z') {
                value = (char)(value - 'a' + 'A');
            }

            if (!extension) {
                if (name_index >= 8u) {
                    return false;
                }
                output[name_index++] = (u8)value;
            } else {
                if (ext_index >= 3u) {
                    return false;
                }
                output[8u + ext_index++] = (u8)value;
            }
        }

        return name_index != 0;
    }

    void display_short_name(const u8* raw, char output[13]) {
        u32 pos = 0;
        for (u32 i = 0; i < 8u && raw[i] != ' '; ++i) {
            output[pos++] = (char)raw[i];
        }

        if (raw[8] != ' ') {
            output[pos++] = '.';
            for (u32 i = 8u; i < 11u && raw[i] != ' '; ++i) {
                output[pos++] = (char)raw[i];
            }
        }
        output[pos] = '\0';
    }

    struct FoundEntry {
        u8 bytes[32];
        u32 sector_lba;
        u32 offset;
    };

    bool find_entry(u32 directory, const u8 name[11], FoundEntry* found) {
        u32 cluster = directory;

        for (u32 chain = 0; chain < (cluster_count + 1u); ++chain) {
            if (cluster < 2u || cluster >= cluster_count + 2u) {
                return false;
            }

            for (u32 s = 0; s < sectors_per_cluster; ++s) {
                u8 sector[SECTOR_SIZE];
                if (!read_cluster_sector(cluster, s, sector)) {
                    return false;
                }

                for (u32 offset = 0; offset < SECTOR_SIZE; offset += 32u) {
                    const u8 first = sector[offset];
                    if (first == 0x00u) {
                        return false;
                    }
                    if (first == 0xE5u || sector[offset + 11u] == 0x0Fu ||
                        (sector[offset + 11u] & 0x08u) != 0) {
                        continue;
                    }

                    bool equal = true;
                    for (u32 i = 0; i < 11u; ++i) {
                        if (sector[offset + i] != name[i]) {
                            equal = false;
                            break;
                        }
                    }

                    if (equal) {
                        for (u32 i = 0; i < 32u; ++i) {
                            found->bytes[i] = sector[offset + i];
                        }
                        found->sector_lba = cluster_lba(cluster) + s;
                        found->offset = offset;
                        return true;
                    }
                }
            }

            const u32 next = fat_next(cluster);
            if (next == FAT_IO_ERROR || next >= 0x0FFFFFF8u ||
                next < 2u || next >= cluster_count + 2u) return false;
            cluster = next;
        }

        return false;
    }

    bool find_free_slot(u32 directory, u32* sector_lba, u32* offset) {
        u32 cluster = directory;
        u32 last_cluster = directory;

        for (u32 chain = 0; chain < (cluster_count + 1u); ++chain) {
            if (cluster < 2u || cluster >= cluster_count + 2u) {
                return false;
            }

            for (u32 s = 0; s < sectors_per_cluster; ++s) {
                u8 sector[SECTOR_SIZE];
                if (!read_cluster_sector(cluster, s, sector)) {
                    return false;
                }

                for (u32 pos = 0; pos < SECTOR_SIZE; pos += 32u) {
                    if (sector[pos] == 0x00u || sector[pos] == 0xE5u) {
                        *sector_lba = cluster_lba(cluster) + s;
                        *offset = pos;
                        return true;
                    }
                }
            }

            last_cluster = cluster;
            const u32 next = fat_next(cluster);
            if (next == FAT_IO_ERROR) return false;
            if (next >= 0x0FFFFFF8u) break;
            if (next < 2u || next >= cluster_count + 2u) return false;
            cluster = next;
        }

        const u32 new_cluster = allocate_cluster();
        if (new_cluster == 0 || !fat_set(last_cluster, new_cluster)) {
            if (new_cluster != 0) {
                free_chain(new_cluster);
            }
            return false;
        }

        *sector_lba = cluster_lba(new_cluster);
        *offset = 0;
        return true;
    }

    bool add_entry(u32 directory, const u8 name[11], u8 attributes,
                   u32 first_cluster, u32 file_size) {
        u32 lba = 0;
        u32 offset = 0;
        if (!find_free_slot(directory, &lba, &offset)) {
            console_write_line("FAT32 add_entry: no free directory slot or cluster allocation failed.");
            return false;
        }

        u8 sector[SECTOR_SIZE];
        if (!block_read(lba, sector)) {
            fat_io_failed = true;
            console_write_line("FAT32 add_entry: directory sector read failed.");
            return false;
        }

        for (u32 i = 0; i < 32u; ++i) {
            sector[offset + i] = 0;
        }

        for (u32 i = 0; i < 11u; ++i) {
            sector[offset + i] = name[i];
        }

        sector[offset + 11u] = attributes;
        write16(sector, offset + 20u, (u16)(first_cluster >> 16));
        write16(sector, offset + 26u, (u16)first_cluster);
        write32(sector, offset + 28u, file_size);

        if (!block_write(lba, sector)) {
            fat_io_failed = true;
            console_write_line("FAT32 add_entry: directory sector write failed.");
            return false;
        }
        return true;
    }

    u32 entry_cluster(const u8* entry) {
        return ((u32)read16(entry, 20u) << 16) | read16(entry, 26u);
    }

    bool resolve_directory(const char* path, u32* output_cluster) {
        if (!mounted || path == 0 || output_cluster == 0) {
            return false;
        }

        u32 directory = (path[0] == '/') ? root_cluster : current_cluster;
        u32 index = 0;

        while (path[index] == '/') {
            ++index;
        }

        while (path[index] != '\0') {
            char token[13];
            u32 length = 0;

            while (path[index] != '\0' && path[index] != '/') {
                if (length >= 12u) {
                    return false;
                }
                token[length++] = path[index++];
            }
            token[length] = '\0';

            while (path[index] == '/') {
                ++index;
            }

            if (length == 0 || (length == 1u && token[0] == '.')) {
                continue;
            }

            u8 short_name[11];
            if (!make_short_name(token, short_name)) {
                return false;
            }

            FoundEntry entry;
            if (!find_entry(directory, short_name, &entry) ||
                (entry.bytes[11] & 0x10u) == 0) {
                return false;
            }

            directory = entry_cluster(entry.bytes);
            if (directory == 0) {
                directory = root_cluster;
            }
        }

        *output_cluster = directory;
        return true;
    }

    bool resolve_parent(const char* path, u32* parent, u8 name[11]) {
        if (!mounted || path == 0 || *path == '\0') {
            return false;
        }

        char copy[MAX_PATH];
        u32 length = 0;
        while (path[length] != '\0' && length + 1u < MAX_PATH) {
            copy[length] = path[length];
            ++length;
        }
        if (path[length] != '\0' || length == 0) {
            return false;
        }
        copy[length] = '\0';

        while (length > 1u && copy[length - 1u] == '/') {
            copy[--length] = '\0';
        }

        i32 slash = -1;
        for (u32 i = 0; i < length; ++i) {
            if (copy[i] == '/') {
                slash = (i32)i;
            }
        }

        const char* base = copy;
        if (slash >= 0) {
            base = copy + slash + 1;
            if (slash == 0) {
                if (!resolve_directory("/", parent)) {
                    return false;
                }
            } else {
                copy[slash] = '\0';
                if (!resolve_directory(copy, parent)) {
                    return false;
                }
            }
        } else {
            *parent = current_cluster;
        }

        return make_short_name(base, name) &&
               !(name[0] == '.' && (name[1] == ' ' || name[1] == '.'));
    }

    bool directory_empty(u32 directory) {
        u32 cluster = directory;
        for (u32 chain = 0; chain < (cluster_count + 1u); ++chain) {
            for (u32 s = 0; s < sectors_per_cluster; ++s) {
                u8 sector[SECTOR_SIZE];
                if (!read_cluster_sector(cluster, s, sector)) {
                    return false;
                }

                for (u32 pos = 0; pos < SECTOR_SIZE; pos += 32u) {
                    if (sector[pos] == 0x00u) {
                        return true;
                    }
                    if (sector[pos] == 0xE5u || sector[pos + 11u] == 0x0Fu) {
                        continue;
                    }
                    if (sector[pos] == '.' &&
                        (sector[pos + 1u] == ' ' || sector[pos + 1u] == '.')) {
                        continue;
                    }
                    return false;
                }
            }

            const u32 next = fat_next(cluster);
            if (next == FAT_IO_ERROR) return false;
            if (next >= 0x0FFFFFF8u) return true;
            if (next < 2u || next >= cluster_count + 2u) return false;
            cluster = next;
        }
        return false;
    }

    void update_current_path(const char* path) {
        if (path[0] == '/') {
            u32 i = 0;
            while (path[i] != '\0' && i + 1u < MAX_PATH) {
                current_path[i] = path[i];
                ++i;
            }
            current_path[i] = '\0';
            if (i == 0) {
                current_path[0] = '/';
                current_path[1] = '\0';
            }
            return;
        }

        if (path[0] == '.' && path[1] == '.' && path[2] == '\0') {
            u32 length = 0;
            while (current_path[length] != '\0') {
                ++length;
            }
            while (length > 1u && current_path[length - 1u] != '/') {
                --length;
            }
            if (length > 1u) {
                current_path[length - 1u] = '\0';
            } else {
                current_path[1] = '\0';
            }
            return;
        }

        if (path[0] == '.' && path[1] == '\0') {
            return;
        }

        u32 length = 0;
        while (current_path[length] != '\0') {
            ++length;
        }
        if (length > 1u && length + 1u < MAX_PATH) {
            current_path[length++] = '/';
        }
        for (u32 i = 0; path[i] != '\0' && length + 1u < MAX_PATH; ++i) {
            current_path[length++] = path[i];
        }
        current_path[length] = '\0';
    }
}

bool filesystem_init() {
    mounted = false;
    fat_io_failed = false;
    // Storage must be started by its registered driver callback so every DMA/MMIO
    // allocation is charged to the correct driver owner.
    if (!driver_start("ATA/USB block storage") || !block_sector_count()) {
        return false;
    }

    u8 sector[SECTOR_SIZE];
    if (!block_read(0, sector)) {
        fat_io_failed = true;
        return false;
    }

    if (sector[510] == 0x55u && sector[511] == 0xAAu) {
        u8 mbr[SECTOR_SIZE];
        for (u32 b = 0; b < SECTOR_SIZE; ++b) mbr[b] = sector[b];
        for (u32 i = 0; i < 4u; ++i) {
            const u32 offset = 446u + i * 16u;
            const u8 type = mbr[offset + 4u];
            const u32 start = read32(mbr, offset + 8u);
            const u32 partition_size = read32(mbr, offset + 12u);
            if (!is_fat32_partition(type) || start == 0 ||
                partition_size == 0 || start >= block_sector_count() ||
                partition_size > block_sector_count() - start) {
                continue;
            }
            if (!block_read(start, sector)) {
                fat_io_failed = true;
                continue;
            }
            if (mount_boot_sector(start, partition_size, sector)) {
                return true;
            }
        }
        for (u32 b = 0; b < SECTOR_SIZE; ++b) sector[b] = mbr[b];
    }

    if (mount_boot_sector(0, block_sector_count(), sector)) {
        return true;
    }

    return false;
}

bool filesystem_ready() {
    return mounted;
}

void filesystem_unmount() {
    mounted = false;
    fat_io_failed = false;
    fat_mirroring = true;
    active_fat_index = 0;
    fat_start = fat_sectors = data_start = root_cluster = 0;
    cluster_count = sectors_per_cluster = fat_count = current_cluster = 0;
    current_path[0] = '/';
    current_path[1] = '\0';
}

void filesystem_list(const char* path) {
    fat_io_failed = false;
    if (!mounted) {
        console_write_line("FAT32: no mounted volume.");
        return;
    }

    u32 directory = current_cluster;
    if (path != 0 && *path != '\0' && !resolve_directory(path, &directory)) {
        console_write_line("ls: directory not found.");
        return;
    }

    u32 cluster = directory;
    for (u32 chain = 0; chain < (cluster_count + 1u); ++chain) {
        for (u32 s = 0; s < sectors_per_cluster; ++s) {
            u8 sector[SECTOR_SIZE];
            if (!read_cluster_sector(cluster, s, sector)) {
                console_write_line("ls: disk read error.");
                return;
            }

            for (u32 pos = 0; pos < SECTOR_SIZE; pos += 32u) {
                if (sector[pos] == 0x00u) {
                    return;
                }
                if (sector[pos] == 0xE5u || sector[pos + 11u] == 0x0Fu ||
                    (sector[pos + 11u] & 0x08u) != 0) {
                    continue;
                }

                char name[13];
                display_short_name(&sector[pos], name);
                console_write(name);
                if ((sector[pos + 11u] & 0x10u) != 0) {
                    console_write("/");
                } else {
                    console_write("  ");
                }
                console_write("  ");
            }
        }

        const u32 next = fat_next(cluster);
        if (next == FAT_IO_ERROR) {
            console_write_line("ls: FAT32 I/O error; check USB connection.");
            return;
        }
        if (next >= 0x0FFFFFF8u) break;
        if (next < 2u || next >= cluster_count + 2u) {
            console_write_line("ls: invalid FAT chain.");
            return;
        }
        cluster = next;
    }
    console_put_char('\n');
}

u32 filesystem_list_entries(FilesystemEntry* output, u32 capacity) {
    fat_io_failed = false;
    if (!mounted || output == 0 || capacity == 0) {
        return 0;
    }

    u32 count = 0;
    u32 cluster = current_cluster;
    for (u32 chain = 0; chain < (cluster_count + 1u) && count < capacity; ++chain) {
        for (u32 s = 0; s < sectors_per_cluster && count < capacity; ++s) {
            u8 sector[SECTOR_SIZE];
            if (!read_cluster_sector(cluster, s, sector)) {
                return count;
            }

            for (u32 pos = 0; pos < SECTOR_SIZE && count < capacity; pos += 32u) {
                if (sector[pos] == 0x00u) {
                    return count;
                }
                if (sector[pos] == 0xE5u || sector[pos + 11u] == 0x0Fu ||
                    (sector[pos + 11u] & 0x08u) != 0) {
                    continue;
                }

                char name[13];
                display_short_name(&sector[pos], name);
                if (name[0] == '.' && (name[1] == '\0' ||
                    (name[1] == '.' && name[2] == '\0'))) {
                    continue;
                }

                u32 n = 0;
                while (name[n] && n < sizeof(output[count].name) - 1u) {
                    output[count].name[n] = name[n];
                    ++n;
                }
                output[count].name[n] = '\0';
                output[count].size = read32(sector, pos + 28u);
                output[count].is_directory = (sector[pos + 11u] & 0x10u) != 0;
                ++count;
            }
        }

        const u32 next = fat_next(cluster);
        if (next == FAT_IO_ERROR) return 0;
        if (next >= 0x0FFFFFF8u) break;
        if (next < 2u || next >= cluster_count + 2u) {
            fat_io_failed = true;
            return 0;
        }
        cluster = next;
    }
    return count;
}

bool filesystem_change_directory(const char* path) {
    fat_io_failed = false;
    if (!mounted) {
        return false;
    }
    if (path == 0 || *path == '\0') {
        current_cluster = root_cluster;
        current_path[0] = '/';
        current_path[1] = '\0';
        return true;
    }

    u32 next = 0;
    if (!resolve_directory(path, &next)) {
        return false;
    }
    current_cluster = next;
    update_current_path(path);
    return true;
}

bool filesystem_make_directory(const char* path) {
    fat_io_failed = false;
    u32 parent = 0;
    u8 name[11];
    if (!resolve_parent(path, &parent, name)) {
        console_write_line("FAT32 mkdir: path or parent directory is invalid.");
        return false;
    }

    FoundEntry existing;
    if (find_entry(parent, name, &existing)) {
        console_write_line("FAT32 mkdir: entry already exists.");
        return false;
    }
    if (fat_io_failed) {
        console_write_line("FAT32 mkdir: disk I/O failed; no changes made.");
        return false;
    }

    const u32 cluster = allocate_cluster();
    if (cluster == 0) {
        console_write_line("FAT32 mkdir: no free cluster or allocation failed.");
        return false;
    }

    u8 sector[SECTOR_SIZE];
    for (u32 i = 0; i < SECTOR_SIZE; ++i) {
        sector[i] = 0;
    }

    for (u32 i = 0; i < 11u; ++i) {
        sector[i] = ' ';
        sector[32u + i] = ' ';
    }
    sector[0] = '.';
    sector[11] = 0x10u;
    write16(sector, 20u, (u16)(cluster >> 16));
    write16(sector, 26u, (u16)cluster);

    sector[32] = '.';
    sector[33] = '.';
    sector[43] = 0x10u;
    write16(sector, 52u, (u16)(parent >> 16));
    write16(sector, 58u, (u16)parent);

    if (!write_cluster_sector(cluster, 0, sector)) {
        console_write_line("FAT32 mkdir: failed to initialize directory cluster.");
        free_chain(cluster);
        return false;
    }
    if (!add_entry(parent, name, 0x10u, cluster, 0)) {
        console_write_line("FAT32 mkdir: failed to add parent directory entry.");
        free_chain(cluster);
        return false;
    }
    return true;
}

bool filesystem_touch(const char* path) {
    fat_io_failed = false;
    u32 parent = 0;
    u8 name[11];
    if (!resolve_parent(path, &parent, name)) {
        console_write_line("FAT32 touch: path or parent directory is invalid.");
        return false;
    }

    FoundEntry existing;
    if (find_entry(parent, name, &existing)) {
        return (existing.bytes[11] & 0x10u) == 0;
    }
    if (fat_io_failed) {
        console_write_line("FAT32 touch: disk I/O failed; no entry created.");
        return false;
    }

    return add_entry(parent, name, 0x20u, 0, 0);
}

bool filesystem_remove(const char* path) {
    fat_io_failed = false;
    u32 parent = 0;
    u8 name[11];
    if (!resolve_parent(path, &parent, name)) {
        console_write_line("FAT32 remove: invalid path or parent directory.");
        return false;
    }

    FoundEntry found;
    if (!find_entry(parent, name, &found)) {
        console_write_line(fat_io_failed ?
            "FAT32 remove: disk I/O error; volume may be disconnected." :
            "FAT32 remove: directory entry was not found.");
        return false;
    }

    const bool is_directory = (found.bytes[11] & 0x10u) != 0;
    const u32 first_cluster = entry_cluster(found.bytes);

    if (is_directory && !directory_empty(first_cluster)) {
        console_write_line(fat_io_failed ?
            "FAT32 remove: I/O error while checking the directory." :
            "FAT32 remove: directory is not empty.");
        return false;
    }

    u8 sector[SECTOR_SIZE];
    if (!block_read(found.sector_lba, sector)) {
        fat_io_failed = true;
        console_write_line("FAT32 remove: directory sector read failed.");
        return false;
    }
    sector[found.offset] = 0xE5u;
    if (!block_write(found.sector_lba, sector)) {
        fat_io_failed = true;
        console_write_line("FAT32 remove: directory sector write failed.");
        return false;
    }

    if (first_cluster >= 2u && !free_chain(first_cluster)) {
        console_write_line("FAT32 remove: entry deleted, but its cluster chain could not be fully released.");
        return false;
    }
    return true;
}

bool filesystem_file_exists(const char* path) {
    fat_io_failed = false;
    if (!mounted) {
        return false;
    }
    u32 parent = 0;
    u8 name[11];
    FoundEntry found;
    return resolve_parent(path, &parent, name) && find_entry(parent, name, &found);
}

bool filesystem_file_size(const char* path, u32* size) {
    fat_io_failed = false;
    if (!mounted || size == 0) return false;
    u32 parent = 0;
    u8 name[11];
    FoundEntry found;
    if (!resolve_parent(path, &parent, name) ||
        !find_entry(parent, name, &found) ||
        (found.bytes[11] & 0x10u) != 0) {
        return false;
    }
    *size = read32(found.bytes, 28u);
    return true;
}

bool filesystem_read_file(const char* path, char* output, u32 capacity, u32* bytes_read) {
    fat_io_failed = false;
    if (!mounted || output == 0 || capacity == 0) {
        return false;
    }

    u32 parent = 0;
    u8 name[11];
    FoundEntry found;
    if (!resolve_parent(path, &parent, name) ||
        !find_entry(parent, name, &found) ||
        (found.bytes[11] & 0x10u) != 0) {
        return false;
    }

    const u32 size = read32(found.bytes, 28u);
    if (size >= capacity) {
        return false;
    }

    u32 copied = 0;
    u32 traversed = 0;
    u32 cluster = entry_cluster(found.bytes);
    u8 batch[8u * SECTOR_SIZE];

    while (copied < size) {
        if (++traversed > cluster_count) return false;
        if (cluster < 2u || cluster >= cluster_count + 2u) {
            return false;
        }

        for (u32 s = 0; s < sectors_per_cluster && copied < size;) {
            u32 batch_sectors = sectors_per_cluster - s;
            if (batch_sectors > 8u) batch_sectors = 8u;
            const u32 remaining = size - copied;
            const u32 needed_sectors = (remaining + SECTOR_SIZE - 1u) / SECTOR_SIZE;
            if (batch_sectors > needed_sectors) batch_sectors = needed_sectors;
            if (!read_cluster_sectors(cluster, s, batch_sectors, batch)) {
                return false;
            }

            u32 bytes = batch_sectors * SECTOR_SIZE;
            if (bytes > remaining) bytes = remaining;
            for (u32 i = 0; i < bytes; ++i) {
                output[copied + i] = (char)batch[i];
            }
            copied += bytes;
            s += batch_sectors;
        }

        if (copied < size) {
            cluster = fat_next(cluster);
            if (cluster == FAT_IO_ERROR || cluster >= 0x0FFFFFF8u ||
                cluster < 2u || cluster >= cluster_count + 2u) return false;
        }
    }

    output[copied] = '\0';
    if (bytes_read != 0) {
        *bytes_read = copied;
    }
    return true;
}

bool filesystem_write_file(const char* path, const char* data, u32 length) {
    fat_io_failed = false;
    if (!mounted || data == 0) {
        return false;
    }

    u32 parent = 0;
    u8 name[11];
    if (!resolve_parent(path, &parent, name)) {
        console_write_line("FAT32 write: invalid path.");
        return false;
    }

    FoundEntry found;
    const bool exists = find_entry(parent, name, &found);
    if (!exists && fat_io_failed) {
        console_write_line("FAT32 write: disk I/O failed while searching for the file.");
        return false;
    }
    if (exists && (found.bytes[11] & 0x10u) != 0) {
        console_write_line("FAT32 write: target is a directory.");
        return false;
    }

    const u32 old_cluster = exists ? entry_cluster(found.bytes) : 0;

    const u32 bytes_per_cluster = sectors_per_cluster * SECTOR_SIZE;
    const u32 needed_clusters = length == 0 ? 0u :
        length / bytes_per_cluster + ((length % bytes_per_cluster) != 0u ? 1u : 0u);
    if (needed_clusters > cluster_count) {
        console_write_line("FAT32 write: file is too large.");
        return false;
    }

    u32 first_cluster = 0;
    u32 previous_cluster = 0;
    u32 remaining = length;
    u32 source_offset = 0;

    for (u32 index = 0; index < needed_clusters; ++index) {
        const u32 cluster = allocate_cluster(false);
        if (cluster == 0) {
            console_write_line("FAT32 write: could not allocate a free cluster.");
            if (first_cluster != 0) {
                free_chain(first_cluster);
            }
            return false;
        }

        if (first_cluster == 0) {
            first_cluster = cluster;
        }
        if (previous_cluster != 0 && !fat_set(previous_cluster, cluster)) {
            console_write_line("FAT32 write: could not link clusters.");
            free_chain(first_cluster);
            return false;
        }
        previous_cluster = cluster;

        for (u32 s = 0; s < sectors_per_cluster; ++s) {
            u8 sector[SECTOR_SIZE];
            for (u32 i = 0; i < SECTOR_SIZE; ++i) {
                sector[i] = 0;
            }

            for (u32 i = 0; i < SECTOR_SIZE && remaining != 0; ++i) {
                sector[i] = (u8)data[source_offset++];
                --remaining;
            }

            if (!write_cluster_sector(cluster, s, sector)) {
                console_write_line("FAT32 write: data-sector write failed.");
                free_chain(first_cluster);
                return false;
            }
        }
    }

    if (exists) {
        FoundEntry refreshed;
        if (!find_entry(parent, name, &refreshed)) {
            if (first_cluster != 0) {
                free_chain(first_cluster);
            }
            return false;
        }

        u8 sector[SECTOR_SIZE];
        if (!block_read(refreshed.sector_lba, sector)) {
            fat_io_failed = true;
            if (first_cluster != 0) {
                free_chain(first_cluster);
            }
            return false;
        }

        write16(sector, refreshed.offset + 20u, (u16)(first_cluster >> 16));
        write16(sector, refreshed.offset + 26u, (u16)first_cluster);
        write32(sector, refreshed.offset + 28u, length);
        if (!block_write(refreshed.sector_lba, sector)) {
            fat_io_failed = true;
            if (first_cluster >= 2u) free_chain(first_cluster);
            return false;
        }
        if (old_cluster >= 2u) free_chain(old_cluster);
        return true;
    }

    if (!add_entry(parent, name, 0x20u, first_cluster, length)) {
        console_write_line("FAT32 write: could not add the directory entry.");
        if (first_cluster != 0) free_chain(first_cluster);
        return false;
    }
    return true;
}

const char* filesystem_current_path() {
    return current_path;
}

const char* filesystem_device_name() {
    return block_device_name();
}

bool filesystem_self_test() {
    if (!mounted) return false;
    static char pattern[65574u];
    static char verify[65575u];
    const char* test_name = "KIXFTST.BIN";
    if (filesystem_file_exists(test_name)) return false;
    if (fat_io_failed) return false;

    const u32 bytes_per_cluster = sectors_per_cluster * SECTOR_SIZE;
    const u32 test_size = bytes_per_cluster + 37u;
    if (!test_size || test_size >= sizeof(pattern)) return false;
    for (u32 i = 0; i < test_size; ++i) {
        pattern[i] = (char)((i * 37u + (i >> 3u) + 11u) & 0xFFu);
    }
    if (!filesystem_write_file(test_name, pattern, test_size)) return false;

    u32 stored_size = 0, bytes_read = 0;
    if (!filesystem_file_size(test_name, &stored_size) || stored_size != test_size ||
        !filesystem_read_file(test_name, verify, sizeof(verify), &bytes_read) ||
        bytes_read != test_size) {
        (void)filesystem_remove(test_name);
        return false;
    }
    for (u32 i = 0; i < test_size; ++i) {
        if (verify[i] != pattern[i]) {
            (void)filesystem_remove(test_name);
            return false;
        }
    }

    const u32 short_size = 257u;
    for (u32 i = 0; i < short_size; ++i) {
        pattern[i] = (char)((i * 13u + 0x5Au) & 0xFFu);
    }
    if (!filesystem_write_file(test_name, pattern, short_size) ||
        !filesystem_file_size(test_name, &stored_size) || stored_size != short_size ||
        !filesystem_read_file(test_name, verify, sizeof(verify), &bytes_read) ||
        bytes_read != short_size) {
        (void)filesystem_remove(test_name);
        return false;
    }
    for (u32 i = 0; i < short_size; ++i) {
        if (verify[i] != pattern[i]) {
            (void)filesystem_remove(test_name);
            return false;
        }
    }
    if (!filesystem_remove(test_name) || filesystem_file_exists(test_name) || fat_io_failed) {
        return false;
    }
    console_write_line("FAT32 self-test: multi-cluster write/read, overwrite, shrink and delete PASS.");
    return true;
}
