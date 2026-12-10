#include "kix_cpp_runtime.hpp"

extern "C" void _start(const KixProgramAPI* api) {
    kix::initialize(api);
    kix::Vector<int> values;
    if (!values.push_back(42)) {
        kix::print("C++ runtime allocation failed.\n");
        return;
    }
    kix::print("KIX C++ runtime: PASS\nvalue = ");
    kix::print_int(values[0]);
    kix::print("\n");
}
