extern "C" void kix_console_write_line(const char* text);

extern "C" bool kix_module_init() {
    kix_console_write_line("HELLO MODULE: loaded inside KIX kernel Ring 0.");
    return true;
}

extern "C" void kix_module_exit() {
    kix_console_write_line("HELLO MODULE: clean shutdown.");
}
