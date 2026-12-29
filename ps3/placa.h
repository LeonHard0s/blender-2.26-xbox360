/* O pouco que o resto precisa da maquina. Ha duas versoes: placa_360.c (Xbox 360, via xsdk)
   e placa_pc.c (desenha por software numa janela, para testar no PC). */
#ifndef PLACA_H
#define PLACA_H
#ifdef __cplusplus
extern "C" {
#endif
#define TELA_L 1280
#define TELA_A 720

typedef struct { float p[4], c[4]; } PVert;          /* posicao ja em "clip space" do OpenGL e cor */
enum { P_PONTOS, P_LINHAS, P_TRIANGULOS };
enum { M_OPACO, M_ALFA, M_SEM_COR };
typedef struct {
    int vx, vy, vw, vh;                               /* viewport, origem embaixo como no OpenGL */
    int sx, sy, sw, sh;                               /* recorte */
    int testa_z, grava_z, mistura;                    /* testa_z: 0 = sempre passa */
} PEstado;

enum { B_CIMA = 1, B_BAIXO = 2, B_ESQ = 4, B_DIR = 8, B_START = 16, B_BACK = 32, B_L3 = 64, B_R3 = 128,
       B_LB = 256, B_RB = 512, B_A = 4096, B_B = 8192, B_X = 16384, B_Y = 32768 };
typedef struct { unsigned botoes; float lx, ly, rx, ry, lt, rt; } PControle;

int  placa_abre(void);
void placa_desenha(const PEstado *e, int tipo, const PVert *v, int n);
void placa_buffer(int frente);        /* 0 = desenhar no "back", 1 = no "front" */
/* le um retangulo (origem embaixo, como no OpenGL) em bytes R,G,B,A; o que cair fora vem zerado */
void placa_le(int frente, int x, int y, int l, int a, unsigned char *rgba);
void placa_troca(void);               /* back vira front e aparece na tela */
void placa_apresenta(void);           /* mostra o front, se mudou */
void placa_cursor(int x, int y);      /* seta do "mouse", origem no canto de cima */

/* desenho da seta: 1 = contorno preto, 2 = miolo branco */
#define SETA_L 12
#define SETA_A 19
static const char *const SETA[SETA_A] = {
    "1", "11", "121", "1221", "12221", "122221", "1222221", "12222221", "122222221", "1222222221",
    "12222211111", "1221221", "121 1221", "11  1221", "1    1221", "     1221", "      1221", "      1221", "       11" };
void placa_controle(PControle *c);
void placa_dorme(int ms);
void placa_log(const char *texto);
#ifdef PLACA_PS3
typedef struct { int dx, dy, roda; unsigned botoes; } PRato;          /* botoes: 1 esquerdo, 2 direito, 4 meio */
typedef struct { unsigned mods; int n; unsigned short codigo[32]; } PTeclas;  /* mods: 1 shift, 2 ctrl, 4 alt */
void placa_rato(PRato *r);
void placa_teclado(PTeclas *t);
#endif
#ifdef __cplusplus
}
#endif
#endif
