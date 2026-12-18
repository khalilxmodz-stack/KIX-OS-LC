#ifndef _KIX_STDLIB_H
#define _KIX_STDLIB_H
#include <stddef.h>
#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
#define RAND_MAX 32767
void *malloc(size_t);
void *calloc(size_t,size_t);
void *realloc(void *,size_t);
void free(void *);
void exit(int);
void abort(void);
char *realpath(const char *,char *);
char *getenv(const char *);
int atoi(const char *);
long atol(const char *);
long strtol(const char *,char **,int);
unsigned long strtoul(const char *,char **,int);
long long strtoll(const char *,char **,int);
unsigned long long strtoull(const char *,char **,int);
double strtod(const char *,char **);
float strtof(const char *,char **);
long double strtold(const char *,char **);
void qsort(void *,size_t,size_t,int (*)(const void *,const void *));
int abs(int);
long labs(long);
int rand(void);
void srand(unsigned int);
#endif
