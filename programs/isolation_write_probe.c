#include "kix_program.h"

typedef unsigned int u32;

void _start(const KixProgramAPI* api) {
    volatile u32* foreign = (volatile u32*)0x60000000u;
    *foreign = 0xA55AA55Au;
    api->puts("\nISOLATION_FAILURE_PROCESS_A_WROTE_PROCESS_B\n");
}
