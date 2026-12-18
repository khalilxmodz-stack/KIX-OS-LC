#ifndef _KIX_SETJMP_H
#define _KIX_SETJMP_H
typedef unsigned int jmp_buf[6];
int kix_setjmp(jmp_buf);
void kix_longjmp(jmp_buf,int);
int setjmp(jmp_buf);
void longjmp(jmp_buf,int);
#define setjmp(env) kix_setjmp(env)
#endif
