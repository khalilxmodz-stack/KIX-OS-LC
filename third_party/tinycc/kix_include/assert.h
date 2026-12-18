#ifndef _KIX_ASSERT_H
#define _KIX_ASSERT_H
#ifdef NDEBUG
#define assert(x) ((void)0)
#else
void __kix_assert_fail(const char *,const char *,unsigned int);
#define assert(x) ((x)?(void)0:__kix_assert_fail(#x,__FILE__,__LINE__))
#endif
#endif
