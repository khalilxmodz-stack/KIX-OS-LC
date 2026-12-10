#ifndef KIX_PROGRAM_ABI_H
#define KIX_PROGRAM_ABI_H
#ifdef __cplusplus
extern "C" {
#endif
typedef struct KixFileEntry { char name[13]; unsigned char reserved[3]; unsigned int size; unsigned char is_directory; unsigned char reserved2[3]; } KixFileEntry;
#define KIX_SYSTEM_MAX_PROCESSES 16u
typedef struct KixProcessInfo {
    unsigned int pid,handle,state,memory_pages;
    char name[24];
} KixProcessInfo;
typedef struct KixSystemInfo {
    unsigned int total_pages,free_pages,used_pages;
    unsigned int heap_reserved_bytes,heap_used_bytes,uptime_ticks,process_count;
    KixProcessInfo processes[KIX_SYSTEM_MAX_PROCESSES];
} KixSystemInfo;
typedef struct KixProgramAPI {
    void (*putc)(char value);
    void (*puts)(const char* text);
    void* (*alloc)(unsigned int size);
    void (*free)(void* pointer);
    void (*yield)(void);
    void (*sleep)(unsigned int ticks);
    unsigned int (*get_pid)(void);
    unsigned int (*get_handle)(void);
    int (*can_access)(unsigned int target_handle, unsigned int rights);
    int (*terminate)(unsigned int target_handle);
    /* Bounded Ring 3 graphics API; buffers are copied through the syscall boundary. */
    unsigned int (*gui_open)(const char* title);
    /* Copies an RGB24 frame up to 320x240; dimensions describe each frame. */
    int (*gui_blit)(unsigned int window, const unsigned char* rgb24, unsigned int width, unsigned int height);
    int (*gui_close)(unsigned int window);
    /* Returns one queued keyboard event, or -1 when the queue is empty. */
    int (*gui_poll_key)(unsigned int window);
    /* Reads a bounded FAT32 file through the kernel, without exposing kernel pointers. */
    int (*file_read)(const char* path, unsigned char* output, unsigned int capacity, unsigned int* bytes_read);
    /* Writes a safe FAT32 8.3 filename (maximum 64 KiB). */
    int (*file_write)(const char* path, const unsigned char* data, unsigned int length);
    /* Focused-window mouse coordinates in the app surface, with button bits. */
    int (*gui_poll_mouse)(unsigned int window, unsigned int* x, unsigned int* y, unsigned int* buttons);
    int (*file_list)(KixFileEntry* entries, unsigned int capacity, unsigned int* count);
    int (*dir_change)(const char* path);
    int (*file_mkdir)(const char* path);
    int (*file_touch)(const char* path);
    int (*file_remove)(const char* path);
    unsigned int (*get_ticks)(void);
    /* Root FAT32 8.3 copy/move; destination must not exist. */
    int (*file_copy)(const char* source,const char* destination,int move_source);
    /* PC speaker: 80-4000 Hz, 1-300 timer ticks; (0,0) stops. */
    int (*speaker_tone)(unsigned int frequency,unsigned int ticks);
    /* AC97 DMA: signed 16-bit little-endian stereo PCM, bounded to 32 KiB per call. */
    int (*audio_play_pcm)(const unsigned char* samples,unsigned int byte_count,unsigned int sample_rate,unsigned int channels);
    /* Read-only kernel diagnostics: bounded memory and process snapshot. */
    int (*system_info)(KixSystemInfo* output);
    /* Desktop services: selected wallpaper theme and decoded RGB24 image. */
    int (*wallpaper_set_theme)(unsigned int theme);
    int (*wallpaper_set_rgb24)(const unsigned char* rgb24,unsigned int width,unsigned int height);
    /* Starts a validated root-directory KX32 executable as a separate Ring 3 process. */
    unsigned int (*program_spawn)(const char* path);
    /* Runs a validated .BAS source through the bounded in-kernel BASIC runtime. */
    int (*basic_run)(const char* path);
} KixProgramAPI;
#define KIX_PROCESS_ACCESS_QUERY 1u
#define KIX_PROCESS_ACCESS_TERMINATE 2u
#define KIX_KEY_UP 256
#define KIX_KEY_DOWN 257
#define KIX_KEY_LEFT 258
#define KIX_KEY_RIGHT 259
#define KIX_KEY_HOME 260
#define KIX_KEY_END 261
#define KIX_KEY_DELETE 262
#define KIX_KEY_PAGE_UP 263
#define KIX_KEY_PAGE_DOWN 264
void _start(const KixProgramAPI* api);
#ifdef __cplusplus
}
#endif
#endif
