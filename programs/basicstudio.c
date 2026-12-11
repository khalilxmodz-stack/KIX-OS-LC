#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#endif
#include "kix_program.h"
#include "kix_ui.h"

#define WIDTH 320u
#define HEIGHT 240u
#define SOURCE_CAPACITY 32768u
#define VISIBLE_LINES 18u

static unsigned char* frame;
static char source[SOURCE_CAPACITY];
static char filename[13] = "DEMO.BAS";
static unsigned int source_length;
static unsigned int cursor;
static unsigned int first_visible_line;
static unsigned int dirty;

static int upper_ascii(int value) {
    return value >= 'a' && value <= 'z' ? value - ('a' - 'A') : value;
}

static unsigned int line_start(unsigned int position) {
    while (position && source[position - 1u] != '\n') --position;
    return position;
}

static unsigned int line_end(unsigned int position) {
    while (position < source_length && source[position] != '\n') ++position;
    return position;
}

static unsigned int current_line(void) {
    unsigned int line = 0;
    for (unsigned int i = 0; i < cursor; ++i)
        if (source[i] == '\n') ++line;
    return line;
}

static void move_vertical(int direction) {
    unsigned int start = line_start(cursor);
    unsigned int column = cursor - start;
    if (direction < 0) {
        if (!start) return;
        unsigned int previous_end = start - 1u;
        unsigned int previous_start = line_start(previous_end);
        unsigned int available = previous_end - previous_start;
        cursor = previous_start + (column < available ? column : available);
    } else {
        unsigned int end = line_end(cursor);
        if (end >= source_length) return;
        unsigned int next_start = end + 1u;
        unsigned int next_end = line_end(next_start);
        unsigned int available = next_end - next_start;
        cursor = next_start + (column < available ? column : available);
    }
}

static void insert_character(char value) {
    if (source_length + 1u >= SOURCE_CAPACITY) return;
    for (unsigned int i = source_length + 1u; i > cursor; --i)
        source[i] = source[i - 1u];
    source[cursor++] = value;
    ++source_length;
    source[source_length] = 0;
    dirty = 1u;
}

static void delete_before(void) {
    if (!cursor) return;
    for (unsigned int i = cursor; i < source_length; ++i)
        source[i - 1u] = source[i];
    --cursor;
    --source_length;
    source[source_length] = 0;
    dirty = 1u;
}

static void delete_at(void) {
    if (cursor >= source_length) return;
    for (unsigned int i = cursor; i + 1u < source_length; ++i)
        source[i] = source[i + 1u];
    --source_length;
    source[source_length] = 0;
    dirty = 1u;
}

static int valid_basic_filename(const char* name) {
    unsigned int length = 0;
    unsigned int dot = 13u;
    while (name[length]) {
        char c = name[length];
        if (length >= 12u) return 0;
        if (c == '.') {
            if (dot != 13u) return 0;
            dot = length;
        } else if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                     (c >= '0' && c <= '9') || c == '_' || c == '-')) {
            return 0;
        }
        ++length;
    }
    return length && dot != 13u && dot > 0u && dot <= 8u &&
        length - dot - 1u == 3u &&
        upper_ascii(name[dot + 1u]) == 'B' &&
        upper_ascii(name[dot + 2u]) == 'A' &&
        upper_ascii(name[dot + 3u]) == 'S';
}

static int load_source(const KixProgramAPI* api) {
    unsigned char path[16];
    unsigned int path_length = 0;
    if (api->file_read("BASPATH.TXT", path, 15u, &path_length) == 0 &&
        path_length > 0u && path_length < sizeof(filename)) {
        for (unsigned int i = 0; i < path_length; ++i) filename[i] = (char)path[i];
        filename[path_length] = 0;
    }
    if (!valid_basic_filename(filename)) return 0;

    unsigned int bytes = 0;
    if (api->file_read(filename, (unsigned char*)source,
                       SOURCE_CAPACITY - 1u, &bytes) != 0) {
        static const char starter[] =
            "10 CLS\n"
            "20 PRINT \"HELLO FROM KIX BASIC\"\n"
            "30 PRINT \"Ctrl+S saves - Ctrl+R runs\"\n"
            "40 END\n";
        bytes = sizeof(starter) - 1u;
        for (unsigned int i = 0; i < bytes; ++i) source[i] = starter[i];
    }
    if (bytes >= SOURCE_CAPACITY) return 0;
    source_length = bytes;
    source[source_length] = 0;
    cursor = 0;
    first_visible_line = 0;
    dirty = 0;
    return 1;
}

static int save_source(const KixProgramAPI* api) {
    if (!api->file_write ||
        api->file_write(filename, (const unsigned char*)source, source_length) != 0)
        return 0;
    dirty = 0;
    api->puts("KIXBASIC_SAVE_PASS\n");
    return 1;
}

static int is_word_character(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '$';
}

static int is_keyword(const char* text, unsigned int length) {
    static const char* const words[] = {
        "PRINT", "INPUT", "LET", "IF", "THEN", "ELSE", "FOR", "TO",
        "STEP", "NEXT", "GOTO", "GOSUB", "RETURN", "END", "STOP",
        "CLS", "REM", "DIM", "WHILE", "WEND", "DATA", "READ", "RESTORE",
        "RANDOMIZE", "ON", "DEF", "SAVE", "LOAD", "AND", "OR", "NOT",
        "LEN", "ASC", "VAL", "ABS", "SGN", "MIN", "MAX", "SQR", "RND", "INSTR",
        "CHR$", "STR$", "LEFT$", "RIGHT$", "MID$", "UCASE$", "LCASE$", "SPACE$", "STRING$"
    };
    for (unsigned int i = 0; i < sizeof(words) / sizeof(words[0]); ++i) {
        unsigned int j = 0;
        while (j < length && words[i][j] &&
               upper_ascii((unsigned char)text[j]) == words[i][j]) ++j;
        if (j == length && !words[i][j]) return 1;
    }
    return 0;
}

static void draw_source_line(unsigned int visible_row, unsigned int line_index,
                             unsigned int start, unsigned int end,
                             unsigned int caret_line) {
    int x = 32;
    int quoted = 0;
    kixui_number(frame, WIDTH, HEIGHT, 5, 26 + (int)visible_row * 10,
                 line_index + 1u, 85, 135, 165);
    unsigned int i = start;
    while (i < end && x < 315) {
        char one[2] = { source[i], 0 };
        int red = 220, green = 232, blue = 242;
        if (source[i] == '"') {
            quoted = !quoted;
            red = 158; green = 219; blue = 155;
        } else if (quoted) {
            red = 158; green = 219; blue = 155;
        } else if (source[i] >= '0' && source[i] <= '9') {
            red = 230; green = 184; blue = 108;
        } else if (is_word_character(source[i])) {
            unsigned int word_end = i;
            while (word_end < end && is_word_character(source[word_end])) ++word_end;
            if (is_keyword(source + i, word_end - i)) {
                red = 119; green = 213; blue = 255;
            }
        }
        kixui_text(frame, WIDTH, HEIGHT, x, 26 + (int)visible_row * 10,
                   one, (unsigned char)red, (unsigned char)green, (unsigned char)blue);
        x += 5;
        ++i;
    }
    if (line_index == caret_line) {
        unsigned int column = cursor - start;
        if (column > 55u) column = 55u;
        kixui_rect(frame, WIDTH, HEIGHT, 32 + (int)column * 5,
                   24 + (int)visible_row * 10, 1, 9, 100, 220, 255);
    }
}

static void draw_editor(void) {
    kixui_rect(frame, WIDTH, HEIGHT, 0, 0, WIDTH, HEIGHT, 7, 12, 22);
    kixui_rect(frame, WIDTH, HEIGHT, 0, 0, WIDTH, 22, 13, 49, 74);
    kixui_text(frame, WIDTH, HEIGHT, 7, 7, "KIX BASIC STUDIO", 157, 226, 255);
    kixui_text(frame, WIDTH, HEIGHT, 207, 7, filename, 184, 215, 232);

    unsigned int caret_line = current_line();
    if (caret_line < first_visible_line) first_visible_line = caret_line;
    else if (caret_line >= first_visible_line + VISIBLE_LINES)
        first_visible_line = caret_line - VISIBLE_LINES + 1u;

    unsigned int line_index = 0;
    unsigned int position = 0;
    while (position < source_length && line_index < first_visible_line) {
        if (source[position++] == '\n') ++line_index;
    }
    for (unsigned int row = 0; row < VISIBLE_LINES && position <= source_length; ++row) {
        unsigned int start = position;
        while (position < source_length && source[position] != '\n') ++position;
        if (line_index == caret_line)
            kixui_rect(frame, WIDTH, HEIGHT, 0, 24 + (int)row * 10,
                       WIDTH, 10, 13, 28, 43);
        draw_source_line(row, line_index, start, position, caret_line);
        if (position >= source_length) break;
        if (source[position] == '\n') ++position;
        ++line_index;
    }

    kixui_rect(frame, WIDTH, HEIGHT, 0, 216, WIDTH, 24, 9, 23, 37);
    kixui_text(frame, WIDTH, HEIGHT, 6, 220,
               "CTRL+S SAVE  CTRL+R RUN  CTRL+Q EXIT", 140, 211, 235);
    kixui_text(frame, WIDTH, HEIGHT, 6, 231,
               dirty ? "MODIFIED - SAVE BEFORE EXIT" : "ARROWS MOVE  HOME/END  TAB=4 SPACES",
               dirty ? 255 : 138, dirty ? 190 : 211, 235);
}

void _start(const KixProgramAPI* api) {
    if (!api || !api->alloc || !api->free || !api->gui_open ||
        !api->gui_blit || !api->gui_poll_key || !api->file_read ||
        !api->file_write || !api->basic_run || !api->sleep) return;

    frame = (unsigned char*)api->alloc(WIDTH * HEIGHT * 3u);
    if (!frame) return;
    if (!load_source(api)) {
        api->puts("KIXBASIC_EDITOR_LOAD_FAIL\n");
        api->free(frame);
        return;
    }

    unsigned int window = api->gui_open("KIX BASIC Studio - Ring 3");
    if (!window) {
        api->free(frame);
        return;
    }
    api->puts("KIXBASIC_EDITOR_READY\n");
    int done = 0;
    draw_editor();
    (void)api->gui_blit(window, frame, WIDTH, HEIGHT);

    while (!done) {
        int key = api->gui_poll_key(window);
        if (key == 27 || key == 17) done = 1;
        else if (key == 19) {
            if (!save_source(api)) api->puts("KIXBASIC_SAVE_FAIL\n");
        } else if (key == 18) {
            if (!save_source(api)) api->puts("KIXBASIC_RUN_SAVE_FAIL\n");
            else {
                api->puts("KIXBASIC_RUN_START\n");
                if (api->basic_run(filename) == 0) api->puts("KIXBASIC_RUN_DONE\n");
                else api->puts("KIXBASIC_RUN_FAIL\n");
            }
        } else if (key == KIX_KEY_LEFT) {
            if (cursor) --cursor;
        } else if (key == KIX_KEY_RIGHT) {
            if (cursor < source_length) ++cursor;
        } else if (key == KIX_KEY_UP) move_vertical(-1);
        else if (key == KIX_KEY_DOWN) move_vertical(1);
        else if (key == KIX_KEY_HOME) cursor = line_start(cursor);
        else if (key == KIX_KEY_END) cursor = line_end(cursor);
        else if (key == KIX_KEY_DELETE) delete_at();
        else if (key == 8 || key == 127) delete_before();
        else if (key == '\n' || key == '\r') insert_character('\n');
        else if (key == 9) {
            insert_character(' '); insert_character(' ');
            insert_character(' '); insert_character(' ');
        } else if (key >= 32 && key <= 126) insert_character((char)key);

        if (key >= 0) {
            draw_editor();
            (void)api->gui_blit(window, frame, WIDTH, HEIGHT);
        }
        api->sleep(1u);
    }

    (void)api->gui_close(window);
    api->free(frame);
    api->puts("KIXBASIC_EDITOR_DONE\n");
}
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
