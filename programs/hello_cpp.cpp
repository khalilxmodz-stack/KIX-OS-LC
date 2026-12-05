#include "kix_program.h"
class Message {
public:
    void show(const KixProgramAPI* api) const {
        api->puts("\nHello from KIX C++!");
        api->puts("\nA basic C++ class runs without a hosted runtime.\n");
    }
};
extern "C" void _start(const KixProgramAPI* api) {
    Message message;
    message.show(api);
}
