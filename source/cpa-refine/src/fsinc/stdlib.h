/* CPA Refine 1.3.2_Test: the few libc declarations stb_image needs, for the freestanding build (QNX libc.so.3 has them at run time) */
#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
void *malloc(size_t);
void *realloc(void *, size_t);
void free(void *);
int abs(int);
#ifdef __cplusplus
}
#endif
