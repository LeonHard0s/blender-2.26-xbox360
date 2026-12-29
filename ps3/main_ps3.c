/* Entrada do programa no PS3: abre o video e roda o main() do Blender numa linha de execucao com pilha grande. */
#include <stdlib.h>
#include <sys/process.h>
#include <sys/thread.h>
#include "placa.h"

SYS_PROCESS_PARAM(1001, 0x100000)

int blender_main(int argc, char **argv);          /* o main() do creator.c, renomeado */

static void roda(void *nada)
{
    static char nome[] = "/dev_hdd0/game/BLEND0226/USRDIR/EBOOT.BIN";
    static char *argv[] = { nome, 0 };
    (void)nada;
    placa_log("iniciando o Blender");
    blender_main(1, argv);
    exit(0);
}

int main(void)
{
    sys_ppu_thread_t linha;
    u64 volta;
    static char nome[] = "blender";
    setenv("HOME", "/dev_usb000", 1);             /* os arquivos .blend ficam no pendrive */
    if (!placa_abre()) return 1;
    if (sysThreadCreate(&linha, roda, 0, 1001, 4 * 1024 * 1024, THREAD_JOINABLE, nome)) {
        placa_log("nao consegui criar a linha de execucao");
        return 1;
    }
    sysThreadJoin(linha, &volta);
    return 0;
}
