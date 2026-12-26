/* funcoes de "outros processos", que o Xbox 360 nao tem: so dizem que nao deu */
#include <errno.h>
#include <time.h>
#include <sys/times.h>
#include <sys/types.h>
int execve(const char *nome, char *const argv[], char *const env[]) { (void)nome; (void)argv; (void)env; errno = ENOSYS; return -1; }
pid_t wait(int *estado) { (void)estado; errno = ECHILD; return -1; }
/* clock() da biblioteca usa times(): conta o tempo desde a primeira chamada */
clock_t times(struct tms *t) {
    static time_t inicio; static int ja;
    struct timespec a; clock_t agora;
    clock_gettime(CLOCK_MONOTONIC, &a);
    if (!ja) { inicio = a.tv_sec; ja = 1; }
    agora = (clock_t)((unsigned long long)(a.tv_sec - inicio) * CLOCKS_PER_SEC
                      + (unsigned long long)a.tv_nsec * CLOCKS_PER_SEC / 1000000000ULL);
    if (t) { t->tms_utime = agora; t->tms_stime = t->tms_cutime = t->tms_cstime = 0; }
    return agora;
}
