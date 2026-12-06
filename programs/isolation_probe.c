#include "kix_program.h"
void _start(const KixProgramAPI* api) {
    /* This address is allocated by the victim only. It must be unmapped here. */
    volatile unsigned int* foreign =
        (volatile unsigned int*)0x60000000u;
    const unsigned int value = *foreign;
    if (value == 0x4B495858u) {
        api->puts("\nISOLATION_FAILURE_PROCESS_A_READ_PROCESS_B\n");
    } else {
        api->puts("\nISOLATION_FAILURE_UNEXPECTED_DATA\n");
    }
}
