/* o que o Blender pede e o PS3 nao tem */
#include <errno.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/mman.h>
#include <sys/statvfs.h>

void *mmap(void *onde, size_t n, int prot, int flags, int fd, off_t desde)
{
    char *p = malloc(n ? n : 1);
    size_t lido = 0;
    (void)onde; (void)prot; (void)flags;
    if (!p || lseek(fd, desde, SEEK_SET) < 0) { free(p); return MAP_FAILED; }
    while (lido < n) {
        ssize_t r = read(fd, p + lido, n - lido);
        if (r <= 0) break;
        lido += r;
    }
    return p;
}
int munmap(void *p, size_t n) { (void)n; free(p); return 0; }
int statvfs(const char *c, struct statvfs *v) { (void)c; (void)v; errno = ENOSYS; return -1; }

#include <time.h>
#include <sys/systime.h>
int nanosleep(const struct timespec *t, struct timespec *resto)
{
    (void)resto;
    sysUsleep(t->tv_sec * 1000000u + t->tv_nsec / 1000);
    return 0;
}

/* o filtro do navegador de arquivos: so precisa de * e ? */
int fnmatch(const char *p, const char *s, int flags)
{
    (void)flags;
    if (!*p) return *s ? 1 : 0;
    if (*p == '*') return !fnmatch(p + 1, s, 0) || (*s && !fnmatch(p, s + 1, 0)) ? 0 : 1;
    return *s && (*p == '?' || *p == *s) ? fnmatch(p + 1, s + 1, 0) : 1;
}

#include <pwd.h>
pid_t fork(void) { return -1; }                 /* nao ha outros processos */
struct passwd *getpwent(void) { return 0; }     /* nem usuarios Unix */
void endpwent(void) {}
