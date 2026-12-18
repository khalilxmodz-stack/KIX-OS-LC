#ifndef _KIX_SYS_TIME_H
#define _KIX_SYS_TIME_H
#include <sys/types.h>
struct timeval { time_t tv_sec; long tv_usec; };
int gettimeofday(struct timeval *,void *);
#endif
