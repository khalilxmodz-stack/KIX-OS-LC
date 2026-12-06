#include "kix_program.h"
void _start(const KixProgramAPI* api) {
    volatile unsigned int* owned =
        (volatile unsigned int*)api->alloc(sizeof(unsigned int));
    if (!owned) {
        api->puts("\nISOLATION_VICTIM_ALLOC_FAILED\n");
        return;
    }
    *owned = 0x4B495858u;
    api->puts("\nISOLATION_VICTIM_READY\n");
    api->sleep(25u);
    if (*owned == 0x4B495858u) {
        api->puts("\nISOLATION_VICTIM_SURVIVED\n");
    } else {
        api->puts("\nISOLATION_VICTIM_DATA_CORRUPTED\n");
    }
    api->free((void*)owned);
}
