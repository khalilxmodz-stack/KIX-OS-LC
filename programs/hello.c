#include "kix_program.h"
void _start(const KixProgramAPI* api) {
    api->puts("\nHello from a native KIX C program!");
    api->puts("\nThis program was compiled for the KX32 loader.");
    api->puts("\nMade by khalilxmodz.\n");
}
