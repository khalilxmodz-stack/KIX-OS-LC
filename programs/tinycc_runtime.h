#ifndef KIX_TINYCC_RUNTIME_H
#define KIX_TINYCC_RUNTIME_H
#include <stddef.h>
#include <setjmp.h>
#include "libtcc.h"
#include "kix_program.h"
void kix_tcc_runtime_init(const KixProgramAPI *);
void *kix_tcc_realloc(void *,unsigned long);
void *kix_tcc_malloc(size_t);
void kix_tcc_free(void *);
void kix_tcc_output_clear(void);
void kix_tcc_user_start(void);
int kix_tcc_user_stop(void);
void kix_tcc_output_text(const char *);
void kix_tcc_output_line(const char *);
const char *kix_tcc_output(void);
extern jmp_buf g_user_exit_env;
extern int g_user_exit_active;
extern int g_user_exit_code;
#endif
