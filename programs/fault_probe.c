#include "kix_program.h"
void _start(const KixProgramAPI* api) {
    (void)api;
    __asm__ volatile("ud2");
    api->puts("\nISOLATION_FAILURE_UD2_DID_NOT_FAULT\n");
}
