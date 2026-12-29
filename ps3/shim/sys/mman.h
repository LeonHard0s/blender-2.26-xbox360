/* o PS3 (newlib) nao tem mmap; ver faltas_ps3.c */
#ifndef SHIM_MMAN_H
#define SHIM_MMAN_H
#include <sys/types.h>
#define PROT_READ 1
#define PROT_WRITE 2
#define MAP_SHARED 1
#define MAP_PRIVATE 2
#define MAP_FAILED ((void *)-1)
#ifdef __cplusplus
extern "C" {
#endif
void *mmap(void *onde, size_t n, int prot, int flags, int fd, off_t desde);
int munmap(void *p, size_t n);
#ifdef __cplusplus
}
#endif
#endif
