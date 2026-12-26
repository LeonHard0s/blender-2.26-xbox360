/* Entrada do programa: abre a placa e roda o main() do Blender numa linha de execucao com pilha grande. */
#include <pthread.h>
#include <stdlib.h>
#include "placa.h"

int blender_main(int argc, char **argv);          /* o main() do creator.c, renomeado */

static void *roda(void *nada)
{
	static char nome[] = "game:\\blender360.xex";
	static char *argv[] = { nome, 0 };
	(void)nada;
	placa_log("iniciando o Blender");
	blender_main(1, argv);
	return 0;
}

int main(void)
{
	pthread_t t;
	pthread_attr_t a;
	if (!placa_abre()) return 1;
	pthread_attr_init(&a);
	pthread_attr_setstacksize(&a, 4 * 1024 * 1024);
	if (pthread_create(&t, &a, roda, 0)) { placa_log("nao consegui criar a linha de execucao"); return 1; }
	pthread_join(t, 0);
	return 0;
}
