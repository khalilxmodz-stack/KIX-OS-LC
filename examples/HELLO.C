#include "kix_program.h"

void _start(const KixProgramAPI* api)
{
    api->puts("KIX_NATIVE_ELF_RING3_PASS\n");
}
