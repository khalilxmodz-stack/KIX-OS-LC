#ifndef KIX_RING3_PNG_DECODER_HPP
#define KIX_RING3_PNG_DECODER_HPP

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#endif

/*
 * KIX PNG decoder for Ring 3 only.
 * Input bytes are supplied by the bounded file_read API. No compressed-image
 * parser or decompressor runs in the kernel.
 */
namespace pngring3 {
typedef unsigned char u8;
typedef unsigned short u16;
typedef short i16;
typedef unsigned int u32;
typedef int i32;

const u32 PNG_FILE_CAPACITY = 512u * 1024u;
const u32 PNG_MAX_WIDTH = 512u;
const u32 PNG_MAX_HEIGHT = 512u;
const u32 PNG_RAW_CAPACITY = PNG_MAX_WIDTH * PNG_MAX_HEIGHT * 4u + PNG_MAX_HEIGHT;
const u32 PNG_RGB_CAPACITY = PNG_MAX_WIDTH * PNG_MAX_HEIGHT * 3u;

u8 file_data[PNG_FILE_CAPACITY];
u8 filtered_data[PNG_RAW_CAPACITY];
u8 rgb_data[PNG_RGB_CAPACITY];
u8 palette_data[768];
u8 palette_alpha[256];
bool palette_alpha_present[256];
u32 image_width=0,image_height=0,image_stride=0,image_size=0,image_rgb_size=0;
u32 palette_entries=0,channel_count=0,color_type=0;
char status[80];

void set_status(const char* message) {
    u32 i=0;
    while(message&&message[i]&&i+1u<sizeof(status)){status[i]=message[i];++i;}
    status[i]='\0';
}

struct BitReader { const u8* data; u32 length,position,bits,bit_count; };
struct Huffman { i16 left[640],right[640],symbol[640]; u32 nodes,max_length; };
Huffman code_tree,literal_tree,distance_tree;

u32 png_crc32(const u8* data,u32 length) {
    u32 crc=0xFFFFFFFFu;
    for(u32 i=0;i<length;++i){
        crc^=data[i];
        for(u32 bit=0;bit<8u;++bit)crc=(crc>>1)^((crc&1u)?0xEDB88320u:0u);
    }
    return crc^0xFFFFFFFFu;
}

u32 read_be32(const u8* data) {
    return ((u32)data[0] << 24) | ((u32)data[1] << 16) |
        ((u32)data[2] << 8) | (u32)data[3];
}

bool signature_is_png(const u8* data, u32 length) {
    static const u8 signature[8] = {137u, 80u, 78u, 71u, 13u, 10u, 26u, 10u};
    if (length < 8u) return false;
    for (u32 i = 0; i < 8u; ++i) {
        if (data[i] != signature[i]) return false;
    }
    return true;
}

bool get_bits(BitReader& reader, u32 count, u32* value) {
    if (!value || count > 24u) return false;
    while (reader.bit_count < count) {
        if (reader.position >= reader.length) return false;
        reader.bits |= (u32)reader.data[reader.position++] << reader.bit_count;
        reader.bit_count += 8u;
    }
    const u32 mask = count ? ((1u << count) - 1u) : 0u;
    *value = reader.bits & mask;
    reader.bits >>= count;
    reader.bit_count -= count;
    return true;
}

void align_to_byte(BitReader& reader) {
    reader.bits = 0;
    reader.bit_count = 0;
}

bool read_bit(BitReader& reader, u32* bit) {
    return get_bits(reader, 1u, bit);
}

void clear_huffman(Huffman& tree) {
    tree.nodes = 1u;
    tree.max_length = 0u;
    for (u32 i = 0; i < 640u; ++i) {
        tree.left[i] = -1;
        tree.right[i] = -1;
        tree.symbol[i] = -1;
    }
}

bool build_huffman(Huffman& tree, const u8* lengths, u32 count) {
    if (!lengths || !count || count > 320u) return false;
    u32 counts[16] = {};
    u32 next_code[16] = {};
    u32 maximum_length = 0;
    for (u32 i = 0; i < count; ++i) {
        if (lengths[i] > 15u) return false;
        if (lengths[i]) ++counts[lengths[i]];
        if (lengths[i] > maximum_length) maximum_length = lengths[i];
    }
    if (!maximum_length) return false;

    u32 code = 0;
    for (u32 bits = 1; bits <= 15u; ++bits) {
        code = (code + counts[bits - 1u]) << 1;
        if (code + counts[bits] > (1u << bits)) return false;
        next_code[bits] = code;
    }

    clear_huffman(tree);
    tree.max_length = maximum_length;
    for (u32 bits = 1; bits <= 15u; ++bits) {
        if (bits > tree.max_length) break;
        for (u32 symbol = 0; symbol < count; ++symbol) {
            if (lengths[symbol] != bits) continue;
            const u32 assigned = next_code[bits]++;
            i32 node = 0;
            for (i32 shift = (i32)bits - 1; shift >= 0; --shift) {
                const u32 branch = (assigned >> (u32)shift) & 1u;
                i16& child = branch ? tree.right[(u32)node] : tree.left[(u32)node];
                if (child < 0) {
                    if (tree.nodes >= 640u) return false;
                    child = (i16)tree.nodes++;
                }
                node = child;
            }
            if (tree.symbol[(u32)node] >= 0) return false;
            tree.symbol[(u32)node] = (i16)symbol;
        }
    }
    return true;
}

bool decode_symbol(BitReader& reader, const Huffman& tree, u32* symbol) {
    if (!symbol || !tree.max_length) return false;
    i32 node = 0;
    for (u32 depth = 0; depth < tree.max_length; ++depth) {
        u32 bit = 0;
        if (!read_bit(reader, &bit)) return false;
        node = bit ? tree.right[(u32)node] : tree.left[(u32)node];
        if (node < 0 || node >= 640) return false;
        if (tree.symbol[(u32)node] >= 0) {
            *symbol = (u32)tree.symbol[(u32)node];
            return true;
        }
    }
    return false;
}

bool build_fixed_trees() {
    u8 literal_lengths[288];
    u8 distance_lengths[32];
    for (u32 i = 0; i <= 143u; ++i) literal_lengths[i] = 8u;
    for (u32 i = 144u; i <= 255u; ++i) literal_lengths[i] = 9u;
    for (u32 i = 256u; i <= 279u; ++i) literal_lengths[i] = 7u;
    for (u32 i = 280u; i <= 287u; ++i) literal_lengths[i] = 8u;
    for (u32 i = 0; i < 32u; ++i) distance_lengths[i] = 5u;
    clear_huffman(literal_tree);
    clear_huffman(distance_tree);
    return build_huffman(literal_tree, literal_lengths, 288u) &&
        build_huffman(distance_tree, distance_lengths, 32u);
}

bool build_dynamic_trees(BitReader& reader) {
    static const u8 order[19] = {
        16u, 17u, 18u, 0u, 8u, 7u, 9u, 6u, 10u, 5u,
        11u, 4u, 12u, 3u, 13u, 2u, 14u, 1u, 15u
    };
    u32 hlit = 0, hdist = 0, hclen = 0;
    if (!get_bits(reader, 5u, &hlit) ||
        !get_bits(reader, 5u, &hdist) ||
        !get_bits(reader, 4u, &hclen)) return false;
    hlit += 257u;
    hdist += 1u;
    hclen += 4u;
    if (hlit > 286u || hdist > 32u || hclen > 19u) return false;

    u8 code_lengths[19] = {};
    for (u32 i = 0; i < hclen; ++i) {
        u32 value = 0;
        if (!get_bits(reader, 3u, &value)) return false;
        code_lengths[order[i]] = (u8)value;
    }
    clear_huffman(code_tree);
    if (!build_huffman(code_tree, code_lengths, 19u)) return false;

    u8 all_lengths[320] = {};
    const u32 total = hlit + hdist;
    u32 filled = 0;
    while (filled < total) {
        u32 symbol = 0;
        if (!decode_symbol(reader, code_tree, &symbol)) return false;
        if (symbol <= 15u) {
            all_lengths[filled++] = (u8)symbol;
        } else if (symbol == 16u) {
            if (!filled) return false;
            u32 extra = 0;
            if (!get_bits(reader, 2u, &extra)) return false;
            const u32 repeat = extra + 3u;
            if (repeat > total - filled) return false;
            const u8 previous = all_lengths[filled - 1u];
            for (u32 i = 0; i < repeat; ++i) all_lengths[filled++] = previous;
        } else if (symbol == 17u) {
            u32 extra = 0;
            if (!get_bits(reader, 3u, &extra)) return false;
            const u32 repeat = extra + 3u;
            if (repeat > total - filled) return false;
            for (u32 i = 0; i < repeat; ++i) all_lengths[filled++] = 0u;
        } else if (symbol == 18u) {
            u32 extra = 0;
            if (!get_bits(reader, 7u, &extra)) return false;
            const u32 repeat = extra + 11u;
            if (repeat > total - filled) return false;
            for (u32 i = 0; i < repeat; ++i) all_lengths[filled++] = 0u;
        } else {
            return false;
        }
    }

    clear_huffman(literal_tree);
    clear_huffman(distance_tree);
    if (!build_huffman(literal_tree, all_lengths, hlit)) return false;
    return build_huffman(distance_tree, all_lengths + hlit, hdist);
}

bool inflate_codes(BitReader& reader, const Huffman& literals,
                   const Huffman& distances, u8* output,
                   u32 capacity, u32* written) {
    static const u16 length_base[29] = {
        3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,
        31,35,43,51,59,67,83,99,115,131,163,195,227,258
    };
    static const u8 length_extra[29] = {
        0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,
        4,4,4,4,5,5,5,5,0
    };
    static const u16 distance_base[30] = {
        1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,
        193,257,385,513,769,1025,1537,2049,3073,
        4097,6145,8193,12289,16385,24577
    };
    static const u8 distance_extra[30] = {
        0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,
        6,7,7,8,8,9,9,10,10,11,11,12,12,13,13
    };

    u32 out = *written;
    for (;;) {
        u32 symbol = 0;
        if (!decode_symbol(reader, literals, &symbol)) return false;
        if (symbol < 256u) {
            if (out >= capacity) return false;
            output[out++] = (u8)symbol;
        } else if (symbol == 256u) {
            *written = out;
            return true;
        } else {
            if (symbol < 257u || symbol > 285u) return false;
            const u32 length_index = symbol - 257u;
            u32 extra_length = 0;
            if (!get_bits(reader, length_extra[length_index], &extra_length)) return false;
            const u32 length = (u32)length_base[length_index] + extra_length;

            u32 distance_symbol = 0;
            if (!decode_symbol(reader, distances, &distance_symbol) ||
                distance_symbol > 29u) return false;
            u32 extra_distance = 0;
            if (!get_bits(reader, distance_extra[distance_symbol], &extra_distance)) return false;
            const u32 distance = (u32)distance_base[distance_symbol] + extra_distance;
            if (!distance || distance > out || length > capacity - out) return false;

            for (u32 i = 0; i < length; ++i) {
                output[out] = output[out - distance];
                ++out;
            }
        }
    }
}

bool inflate_zlib(const u8* input, u32 input_length, u8* output,
                  u32 output_capacity, u32 expected_size) {
    if (!input || input_length < 6u || input[0] % 16u != 8u ||
        (input[0] >> 4) > 7u || (((u32)input[0] << 8) | input[1]) % 31u != 0u ||
        (input[1] & 0x20u)) return false;

    BitReader reader = {input + 2u, input_length - 6u, 0u, 0u, 0u};
    u32 written = 0;
    bool final_block = false;
    while (!final_block) {
        u32 final_flag = 0, block_type = 0;
        if (!get_bits(reader, 1u, &final_flag) ||
            !get_bits(reader, 2u, &block_type)) return false;
        final_block = final_flag != 0u;

        if (block_type == 0u) {
            align_to_byte(reader);
            u32 length = 0, inverse = 0;
            if (!get_bits(reader, 16u, &length) ||
                !get_bits(reader, 16u, &inverse) ||
                ((length ^ 0xFFFFu) & 0xFFFFu) != inverse ||
                length > output_capacity - written) return false;
            for (u32 i = 0; i < length; ++i) {
                u32 value = 0;
                if (!get_bits(reader, 8u, &value)) return false;
                output[written++] = (u8)value;
            }
        } else if (block_type == 1u || block_type == 2u) {
            const bool trees_ready = block_type == 1u ?
                build_fixed_trees() : build_dynamic_trees(reader);
            if (!trees_ready ||
                !inflate_codes(reader, literal_tree, distance_tree,
                    output, output_capacity, &written)) return false;
        } else {
            return false;
        }
    }

    if (written != expected_size) return false;
    u32 a = 1u, b = 0u;
    for (u32 i = 0; i < written; ++i) {
        a = (a + output[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    const u32 adler = (b << 16) | a;
    const u32 expected_adler = read_be32(input + input_length - 4u);
    return adler == expected_adler;
}

u8 paeth_predictor(u8 left, u8 above, u8 upper_left) {
    const i32 p = (i32)left + (i32)above - (i32)upper_left;
    const i32 pa = p - (i32)left < 0 ? (i32)left - p : p - (i32)left;
    const i32 pb = p - (i32)above < 0 ? (i32)above - p : p - (i32)above;
    const i32 pc = p - (i32)upper_left < 0 ? (i32)upper_left - p : p - (i32)upper_left;
    if (pa <= pb && pa <= pc) return left;
    return pb <= pc ? above : upper_left;
}

bool unfilter_rows(u32 row_bytes, u32 bytes_per_pixel) {
    const u32 row_stride = row_bytes + 1u;
    for (u32 row = 0; row < image_height; ++row) {
        const u32 row_offset = row * row_stride;
        const u8 filter = filtered_data[row_offset];
        if (filter > 4u) return false;
        u8* current = filtered_data + row_offset + 1u;
        const u8* previous = row ? filtered_data + row_offset - row_stride + 1u : 0;
        for (u32 i = 0; i < row_bytes; ++i) {
            const u8 left = i >= bytes_per_pixel ? current[i - bytes_per_pixel] : 0u;
            const u8 above = previous ? previous[i] : 0u;
            const u8 upper_left = previous && i >= bytes_per_pixel ?
                previous[i - bytes_per_pixel] : 0u;
            u8 predictor = 0;
            if (filter == 1u) predictor = left;
            else if (filter == 2u) predictor = above;
            else if (filter == 3u) predictor = (u8)(((u32)left + above) / 2u);
            else if (filter == 4u) predictor = paeth_predictor(left, above, upper_left);
            current[i] = (u8)(current[i] + predictor);
        }
    }
    return true;
}

u8 blend_white(u8 channel, u8 alpha) {
    return (u8)(((u32)channel * alpha + 255u * (255u - alpha)) / 255u);
}

bool convert_to_rgb24(u32 row_bytes, u32 channels) {
    u32 out = 0;
    const u32 row_stride = row_bytes + 1u;
    for (u32 y = 0; y < image_height; ++y) {
        const u8* row = filtered_data + y * row_stride + 1u;
        for (u32 x = 0; x < image_width; ++x) {
            const u32 index = x * channels;
            u8 red = 0, green = 0, blue = 0;
            if (color_type == 2u) {
                red = row[index]; green = row[index + 1u]; blue = row[index + 2u];
            } else if (color_type == 6u) {
                const u8 alpha = row[index + 3u];
                red = blend_white(row[index], alpha);
                green = blend_white(row[index + 1u], alpha);
                blue = blend_white(row[index + 2u], alpha);
            } else if (color_type == 3u) {
                const u32 palette_index = row[index];
                if (palette_index >= palette_entries) return false;
                const u8 alpha = palette_alpha_present[palette_index] ?
                    palette_alpha[palette_index] : 255u;
                red = blend_white(palette_data[palette_index * 3u], alpha);
                green = blend_white(palette_data[palette_index * 3u + 1u], alpha);
                blue = blend_white(palette_data[palette_index * 3u + 2u], alpha);
            } else if (color_type == 0u) {
                red = green = blue = row[index];
            } else if (color_type == 4u) {
                const u8 alpha = row[index + 1u];
                red = green = blue = blend_white(row[index], alpha);
            } else {
                return false;
            }
            rgb_data[out++] = red;
            rgb_data[out++] = green;
            rgb_data[out++] = blue;
        }
    }
    image_rgb_size = out;
    return true;
}

bool decode_png(const u8* data, u32 length) {
    if (!signature_is_png(data, length)) {
        set_status("Not a PNG image.");
        return false;
    }

    bool have_header = false;
    bool have_end = false;
    bool have_idat = false;
    bool idat_closed = false;
    u32 compressed_size = 0;
    palette_entries = 0;
    for (u32 i = 0; i < 256u; ++i) {
        palette_alpha[i] = 255u;
        palette_alpha_present[i] = false;
    }

    u32 cursor = 8u;
    while (cursor + 12u <= length) {
        const u32 chunk_length = read_be32(data + cursor);
        if (chunk_length > length - cursor - 12u) {
            set_status("PNG chunk exceeds file bounds.");
            return false;
        }
        const u8* type = data + cursor + 4u;
        const u8* payload = data + cursor + 8u;
        const bool is_ihdr = type[0]=='I'&&type[1]=='H'&&type[2]=='D'&&type[3]=='R';
        const bool is_idat = type[0]=='I'&&type[1]=='D'&&type[2]=='A'&&type[3]=='T';
        const bool is_iend = type[0]=='I'&&type[1]=='E'&&type[2]=='N'&&type[3]=='D';
        if ((!have_header && (!is_ihdr || cursor != 8u)) || (is_ihdr && have_header)) return false;
        if (have_idat && !is_idat && !is_iend) idat_closed = true;
        if (is_idat && idat_closed) return false;
        if (png_crc32(type, chunk_length + 4u) != read_be32(data + cursor + 8u + chunk_length)) {
            set_status("PNG chunk checksum is invalid.");
            return false;
        }

        if (is_ihdr) {
            if (chunk_length != 13u) return false;
            image_width = read_be32(payload);
            image_height = read_be32(payload + 4u);
            if (!image_width || !image_height || image_width > PNG_MAX_WIDTH ||
                image_height > PNG_MAX_HEIGHT || payload[8] != 8u ||
                payload[10] != 0u || payload[11] != 0u || payload[12] != 0u) {
                set_status("PNG format unsupported (use 8-bit, non-interlaced).");
                return false;
            }
            color_type = payload[9];
            if (color_type == 0u) channel_count = 1u;
            else if (color_type == 2u) channel_count = 3u;
            else if (color_type == 3u) channel_count = 1u;
            else if (color_type == 4u) channel_count = 2u;
            else if (color_type == 6u) channel_count = 4u;
            else {
                set_status("PNG color type is not supported.");
                return false;
            }
            have_header = true;
        } else if (type[0] == 'P' && type[1] == 'L' && type[2] == 'T' && type[3] == 'E') {
            if (!chunk_length || chunk_length > sizeof(palette_data) || chunk_length % 3u) {
                set_status("Invalid PNG palette.");
                return false;
            }
            palette_entries = chunk_length / 3u;
            for (u32 i = 0; i < chunk_length; ++i) palette_data[i] = payload[i];
        } else if (type[0] == 't' && type[1] == 'R' && type[2] == 'N' && type[3] == 'S') {
            if (chunk_length > 256u) return false;
            for (u32 i = 0; i < chunk_length; ++i) {
                palette_alpha[i] = payload[i];
                palette_alpha_present[i] = true;
            }
        } else if (is_idat) {
            if (color_type == 3u && !palette_entries) return false;
            have_idat = true;
            if (chunk_length > PNG_FILE_CAPACITY - compressed_size) return false;
            for (u32 i = 0; i < chunk_length; ++i) file_data[compressed_size + i] = payload[i];
            compressed_size += chunk_length;
        } else if (is_iend) {
            if (chunk_length != 0u || !have_idat) return false;
            have_end = true;
            cursor += 12u;
            if (cursor != length) return false;
            break;
        } else if (!(type[0] & 0x20u)) {
            /* Unknown critical chunks must not be silently ignored. */
            return false;
        }
        cursor += chunk_length + 12u;
    }

    if (!have_header || !have_end || !have_idat || !compressed_size ||
        (color_type == 3u && !palette_entries)) {
        set_status("PNG is missing required chunks.");
        return false;
    }

    const u32 row_bytes = image_width * channel_count;
    image_stride = row_bytes + 1u;
    image_size = image_stride * image_height;
    if (image_size > PNG_RAW_CAPACITY || image_width * image_height * 3u > PNG_RGB_CAPACITY) {
        set_status("PNG image dimensions exceed the viewer limit.");
        return false;
    }

    if (!inflate_zlib(file_data, compressed_size, filtered_data,
            PNG_RAW_CAPACITY, image_size)) {
        set_status("PNG decompression failed (invalid or unsupported stream).");
        return false;
    }
    if (!unfilter_rows(row_bytes, channel_count) ||
        !convert_to_rgb24(row_bytes, channel_count)) {
        set_status("PNG row filter or palette data is invalid.");
        return false;
    }
    return true;
}


} // namespace pngring3

#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#endif
