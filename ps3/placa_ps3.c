/* A placa de video de verdade: PS3 pela RSX (PSL1GHT), mais controle, mouse e teclado.
   O Blender antigo conta com duas telas que guardam o desenho ("back" e "front"): cada uma e uma
   area na memoria de video. Para mostrar, a "front" e copiada para a tela e a seta e desenhada por cima. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <unistd.h>
#include <sys/time.h>
#include <ppu-types.h>
#include <rsx/rsx.h>
#include <sysutil/video.h>
#include <sysutil/sysutil.h>
#include <io/pad.h>
#include <io/kb.h>
#include <io/mouse.h>
#include "placa.h"
#include "basico_vpo.h"
#include "basico_fpo.h"
#include "fonte.h"

#define MB (1024 * 1024)
enum { HOST = 64 * MB, COMANDOS = 1 * MB, ARENA = 8 * MB, PASSO = 32, ROTULO = 65, BYTES = TELA_L * TELA_A * 4 };

static gcmContextData *ctx;
static u8 *host, *arena[2], *volta;            /* memoria principal que a RSX enxerga */
static u32 usado, cerca_da[2], cerca;
static int arena_atual;
static u32 *rt[2], rt_desl[2], z_desl, z_passo;         /* 0 = back, 1 = front */
static u32 *visor[2], visor_desl[2];
static int larg, alt, borda_x, borda_y, atual, pediu_flip;
static int alvo, superficie = -1, sujo;
static long long ultima_ms;
static int cursor_x = TELA_L / 2, cursor_y = TELA_A / 2;
static volatile int sair;
static rsxVertexProgram *vp;
static rsxFragmentProgram *fp;
static void *vp_codigo;
static u32 fp_desl;

void placa_log(const char *texto)
{
    static const char *const onde[] = { "/dev_usb000/blender_ps3_log.txt", "/dev_usb001/blender_ps3_log.txt",
        "/dev_usb006/blender_ps3_log.txt", "/dev_hdd0/tmp/blender_ps3_log.txt" };
    static int comecou;
    int i;
    printf("blender ps3: %s\n", texto);
    for (i = 0; i < 4; i++) {
        FILE *f = fopen(onde[i], comecou ? "a" : "w");
        if (f) { fprintf(f, "%s\n", texto); fclose(f); }
    }
    comecou = 1;
}

static long long agora_ms(void)
{
    struct timeval t;
    gettimeofday(&t, 0);
    return t.tv_sec * 1000LL + t.tv_usec / 1000;
}

/* A rsxSetTransferData da biblioteca desta versao nunca sai do laco (enche a fila para sempre),
   entao a copia vai direto na fila da RSX, com os mesmos comandos. */
extern s32 rsxContextCallback(gcmContextData *context, u32 count);
static void copia(gcmContextData *c, u8 modo, u32 destino, s32 passo_destino, u32 origem, s32 passo_origem,
                  u32 bytes_linha, u32 linhas)
{
    u32 *p;
    while (linhas) {
        const u32 n = linhas > 2047 ? 2047 : linhas;
        if (c->current + 12 > c->end && rsxContextCallback(c, 12) != 0) return;
        p = c->current;
        p[0] = 0x00082184;                                   /* de onde e para onde (memoria) */
        p[1] = (modo & 1) ? 0xfeed0001 : 0xfeed0000;
        p[2] = (modo & 2) ? 0xfeed0001 : 0xfeed0000;
        p[3] = 0x0020230c;                                   /* a copia em si, 8 valores */
        p[4] = origem; p[5] = destino;
        p[6] = passo_origem; p[7] = passo_destino;
        p[8] = bytes_linha; p[9] = n;
        p[10] = 0x00000101; p[11] = 0;
        c->current = p + 12;
        origem += n * passo_origem; destino += n * passo_destino;
        linhas -= n;
    }
}

/* marca um ponto na fila da RSX e, depois, espera ela passar dele */
static u32 poe_cerca(void)
{
    rsxSetWriteBackendLabel(ctx, ROTULO, ++cerca);
    rsxFlushBuffer(ctx);
    return cerca;
}
static void espera_cerca(u32 v)
{
    volatile u32 *r = (volatile u32 *)gcmGetLabelAddress(ROTULO);
    long long ate = agora_ms() + 3000;
    while ((s32)(*r - v) < 0) {
        usleep(50);
        if (agora_ms() > ate) { placa_log("a RSX nao respondeu em 3 segundos"); break; }
    }
}

static void programas(void)
{
    rsxLoadVertexProgram(ctx, vp, vp_codigo);
    rsxLoadFragmentProgramLocation(ctx, fp, fp_desl, GCM_LOCATION_RSX);
}

static void superficie_em(u32 cor_desl, u32 cor_passo, int l, int a, u32 prof_desl, u32 prof_passo)
{
    gcmSurface s;
    int i;
    memset(&s, 0, sizeof s);
    s.colorFormat = GCM_SURFACE_X8R8G8B8;
    s.colorTarget = GCM_SURFACE_TARGET_0;
    s.colorLocation[0] = GCM_LOCATION_RSX;
    s.colorOffset[0] = cor_desl;
    s.colorPitch[0] = cor_passo;
    for (i = 1; i < 4; i++) { s.colorLocation[i] = GCM_LOCATION_RSX; s.colorPitch[i] = 64; }
    s.depthFormat = GCM_SURFACE_ZETA_Z24S8;
    s.depthLocation = GCM_LOCATION_RSX;
    s.depthOffset = prof_desl;
    s.depthPitch = prof_passo;
    s.type = GCM_SURFACE_TYPE_LINEAR;
    s.antiAlias = GCM_SURFACE_CENTER_1;
    s.width = l;
    s.height = a;
    rsxSetSurface(ctx, &s);
}

/* viewport e recorte com a origem embaixo, como no OpenGL; devolve 0 se nao sobra nada para desenhar */
static int aplica(const PEstado *e, int tela_l, int tela_a, int dx, int dy)
{
    f32 escala[4], meio[4];
    int x0 = e->sx, y0 = e->sy, x1 = e->sx + e->sw, y1 = e->sy + e->sh, i;
    if (x0 < e->vx) x0 = e->vx;
    if (y0 < e->vy) y0 = e->vy;
    if (x1 > e->vx + e->vw) x1 = e->vx + e->vw;
    if (y1 > e->vy + e->vh) y1 = e->vy + e->vh;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > TELA_L) x1 = TELA_L;
    if (y1 > TELA_A) y1 = TELA_A;
    if (x1 <= x0 || y1 <= y0) return 0;

    escala[0] = e->vw * 0.5f; escala[1] = e->vh * -0.5f; escala[2] = 0.5f; escala[3] = 0;
    meio[0] = dx + e->vx + e->vw * 0.5f;
    meio[1] = dy + TELA_A - e->vy - e->vh * 0.5f;
    meio[2] = 0.5f; meio[3] = 0;
    rsxSetViewport(ctx, 0, 0, tela_l, tela_a, 0.0f, 1.0f, escala, meio);
    rsxSetScissor(ctx, dx + x0, dy + TELA_A - y1, x1 - x0, y1 - y0);
    for (i = 0; i < 8; i++) rsxSetViewportClip(ctx, i, tela_l, tela_a);
    rsxSetZMinMaxControl(ctx, GCM_FALSE, GCM_TRUE, GCM_FALSE);

    rsxSetDepthTestEnable(ctx, e->testa_z || e->grava_z);
    rsxSetDepthFunc(ctx, e->testa_z ? GCM_LEQUAL : GCM_ALWAYS);
    rsxSetDepthWriteEnable(ctx, e->grava_z != 0);
    rsxSetBlendEnable(ctx, e->mistura == M_ALFA);
    rsxSetBlendFunc(ctx, GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA, GCM_ONE, GCM_ZERO);
    rsxSetBlendEquation(ctx, GCM_FUNC_ADD, GCM_FUNC_ADD);
    rsxSetColorMask(ctx, e->mistura == M_SEM_COR ? 0
        : GCM_COLOR_MASK_R | GCM_COLOR_MASK_G | GCM_COLOR_MASK_B | GCM_COLOR_MASK_A);
    rsxSetColorMaskMrt(ctx, 0);
    rsxSetCullFaceEnable(ctx, GCM_FALSE);
    rsxSetShadeModel(ctx, GCM_SHADE_MODEL_SMOOTH);
    rsxSetDitherEnable(ctx, GCM_FALSE);
    rsxSetPointSize(ctx, 1.0f);
    return 1;
}

static void troca_arena(void)
{
    cerca_da[arena_atual] = poe_cerca();
    arena_atual = !arena_atual;
    if (cerca_da[arena_atual]) espera_cerca(cerca_da[arena_atual]);
    usado = 0;
}

static void envia(int tipo, const PVert *v, int n)
{
    u32 bytes = (u32)n * PASSO, desl;
    u8 *destino;
    if (n <= 0 || bytes > ARENA) return;
    if (usado + bytes > ARENA) troca_arena();
    destino = arena[arena_atual] + usado;
    memcpy(destino, v, bytes);                 /* PVert = posicao (4 floats) e cor (4 floats) */
    __asm__ volatile("sync");
    rsxAddressToOffset(destino, &desl);
    usado = (usado + bytes + 127u) & ~127u;
    rsxInvalidateVertexCache(ctx);
    rsxBindVertexArrayAttrib(ctx, GCM_VERTEX_ATTRIB_POS, 0, desl, PASSO, 4, GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_CELL);
    rsxBindVertexArrayAttrib(ctx, GCM_VERTEX_ATTRIB_COLOR0, 0, desl + 16, PASSO, 4, GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_CELL);
    rsxDrawVertexArray(ctx, tipo == P_PONTOS ? GCM_TYPE_POINTS : tipo == P_LINHAS ? GCM_TYPE_LINES : GCM_TYPE_TRIANGLES, 0, n);
}

void placa_desenha(const PEstado *e, int tipo, const PVert *v, int n)
{
    static int quantos;
    if (quantos == 1) placa_log("o Blender comecou a desenhar");
    if (quantos < 2) quantos++;
    if (superficie != alvo) {
        rsxSetWaitForIdle(ctx);
        superficie_em(rt_desl[alvo], TELA_L * 4, TELA_L, TELA_A, z_desl, z_passo);
        superficie = alvo;
    }
    if (!aplica(e, TELA_L, TELA_A, 0, 0)) return;
    envia(tipo, v, n);
    sujo = 1;
}

void placa_buffer(int frente) { alvo = frente; }

void placa_le(int frente, int x, int y, int l, int a, unsigned char *rgba)
{
    const int y0 = y < 0 ? 0 : y, y1 = y + a > TELA_A ? TELA_A : y + a;
    const int x0 = x < 0 ? 0 : x, x1 = x + l > TELA_L ? TELA_L : x + l;
    u32 desl;
    int px, py;
    memset(rgba, 0, (size_t)l * a * 4);
    if (y1 <= y0 || x1 <= x0) return;
    /* a memoria de video e lenta de ler direto: a RSX copia primeiro para a memoria principal */
    rsxAddressToOffset(volta, &desl);
    rsxSetWaitForIdle(ctx);
    copia(ctx, GCM_TRANSFER_LOCAL_TO_MAIN, desl, TELA_L * 4,
                       rt_desl[frente] + (TELA_A - y1) * TELA_L * 4, TELA_L * 4, TELA_L * 4, y1 - y0);
    espera_cerca(poe_cerca());
    for (py = y0; py < y1; py++)
        for (px = x0; px < x1; px++) {
            const u32 v = ((const u32 *)volta)[(y1 - 1 - py) * TELA_L + px];
            unsigned char *d = rgba + ((size_t)(py - y) * l + (px - x)) * 4;
            d[0] = v >> 16; d[1] = v >> 8; d[2] = v; d[3] = 255;
        }
}

static void desenha_seta(void)
{
    static PVert v[SETA_L * SETA_A * 6];
    static const PEstado e = { 0, 0, TELA_L, TELA_A, 0, 0, TELA_L, TELA_A, 0, 0, M_OPACO };
    int x, y, i, n = 0;
    for (y = 0; y < SETA_A; y++)
        for (x = 0; SETA[y][x]; x++) {
            float tom, x0, x1, y0, y1, qx[6], qy[6];
            if (SETA[y][x] == ' ') continue;
            tom = SETA[y][x] == '1' ? 0.0f : 1.0f;
            x0 = (cursor_x + x) * 2.0f / TELA_L - 1; x1 = (cursor_x + x + 1) * 2.0f / TELA_L - 1;
            y0 = 1 - (cursor_y + y) * 2.0f / TELA_A; y1 = 1 - (cursor_y + y + 1) * 2.0f / TELA_A;
            qx[0] = x0; qx[1] = x1; qx[2] = x1; qx[3] = x0; qx[4] = x1; qx[5] = x0;
            qy[0] = y0; qy[1] = y0; qy[2] = y1; qy[3] = y0; qy[4] = y1; qy[5] = y1;
            for (i = 0; i < 6; i++, n++) {
                v[n].p[0] = qx[i]; v[n].p[1] = qy[i]; v[n].p[2] = 0; v[n].p[3] = 1;
                v[n].c[0] = v[n].c[1] = v[n].c[2] = tom; v[n].c[3] = 1;
            }
        }
    if (aplica(&e, larg, alt, borda_x, borda_y)) envia(P_TRIANGULOS, v, n);
}

static void mostra(void)
{
    static int quantas;
    if (quantas < 4) { quantas++; placa_log("mostrando um quadro"); }
    if (pediu_flip) {
        long long ate = agora_ms() + 1000;
        while (gcmGetFlipStatus() != 0 && agora_ms() < ate) usleep(200);
    }
    rsxSetWaitForIdle(ctx);
    copia(ctx, GCM_TRANSFER_LOCAL_TO_LOCAL,
                       visor_desl[atual] + borda_y * larg * 4 + borda_x * 4, larg * 4,
                       rt_desl[1], TELA_L * 4, TELA_L * 4, TELA_A);
    rsxSetWaitForIdle(ctx);
    superficie_em(visor_desl[atual], larg * 4, larg, alt, z_desl, z_passo);
    superficie = -1;
    desenha_seta();
    gcmResetFlipStatus();
    gcmSetFlip(ctx, atual);
    rsxFlushBuffer(ctx);
    gcmSetWaitFlip(ctx);
    pediu_flip = 1;
    atual ^= 1;
    programas();
    troca_arena();
    sujo = 0;
    ultima_ms = agora_ms();
}

void placa_troca(void)
{
    rsxSetWaitForIdle(ctx);
    copia(ctx, GCM_TRANSFER_LOCAL_TO_LOCAL, rt_desl[1], TELA_L * 4, rt_desl[0], TELA_L * 4, TELA_L * 4, TELA_A);
    rsxSetWaitForIdle(ctx);
    mostra();
}

void placa_apresenta(void)
{
    if (sujo || agora_ms() - ultima_ms >= 33) mostra();     /* o menu do botao PS precisa de tela nova */
}

void placa_cursor(int x, int y) { cursor_x = x; cursor_y = y; sujo = 1; }

static void do_sistema(u64 estado, u64 p, void *u) { (void)p; (void)u; if (estado == SYSUTIL_EXIT_GAME) sair = 1; }

static void ao_sair(void)
{
    gcmSetWaitFlip(ctx);
    espera_cerca(poe_cerca());
}

static void teste_das_etapas(void);

int placa_abre(void)
{
    videoState estado; videoResolution res; videoConfiguration cfg;
    u32 vp_tam, fp_tam, *fp_video, *z;
    void *fp_codigo;
    int i, resolucao;

    placa_log("abrindo o video");
    host = (u8 *)memalign(MB, HOST);
    if (!host || rsxInit(&ctx, COMANDOS, HOST, host)) { placa_log("rsxInit falhou"); return 0; }
    arena[0] = host + 8 * MB; arena[1] = arena[0] + ARENA; volta = arena[1] + ARENA;
    *(volatile u32 *)gcmGetLabelAddress(ROTULO) = 0;

    videoGetState(0, 0, &estado);
    resolucao = estado.displayMode.resolution;
    videoGetResolution(resolucao, &res);
    if (res.width < TELA_L || res.height < TELA_A) { placa_log("a TV precisa aceitar 720p ou mais"); return 0; }
    memset(&cfg, 0, sizeof cfg);
    cfg.resolution = resolucao;
    cfg.format = VIDEO_BUFFER_FORMAT_XRGB;
    cfg.aspect = estado.displayMode.aspect;
    cfg.pitch = res.width * 4;
    videoConfigure(0, &cfg, NULL, 0);
    larg = res.width; alt = res.height;
    borda_x = (larg - TELA_L) / 2; borda_y = (alt - TELA_A) / 2;
    gcmSetFlipMode(GCM_FLIP_VSYNC);
    for (i = 0; i < 2; i++) {
        visor[i] = (u32 *)rsxMemalign(64, larg * alt * 4);
        rt[i] = (u32 *)rsxMemalign(64, BYTES);
        if (!visor[i] || !rt[i]) { placa_log("sem memoria de video"); return 0; }
        memset(visor[i], 0, larg * alt * 4);
        rsxAddressToOffset(visor[i], &visor_desl[i]);
        rsxAddressToOffset(rt[i], &rt_desl[i]);
        gcmSetDisplayBuffer(i, visor_desl[i], larg * 4, larg, alt);
    }
    z_passo = larg * 4;
    z = (u32 *)rsxMemalign(64, larg * alt * 4);
    if (!z) { placa_log("sem memoria de video"); return 0; }
    rsxAddressToOffset(z, &z_desl);
    /* azul ate o Blender desenhar: se a tela ficar azul, o video abriu e o problema e depois */
    for (i = 0; i < TELA_L * TELA_A; i++) { rt[0][i] = 0x00203050; rt[1][i] = 0x00203050; }
    for (i = 0; i < larg * alt; i++) z[i] = 0xffffff00;

    vp = (rsxVertexProgram *)basico_vpo;
    fp = (rsxFragmentProgram *)basico_fpo;
    rsxVertexProgramGetUCode(vp, &vp_codigo, &vp_tam);
    rsxFragmentProgramGetUCode(fp, &fp_codigo, &fp_tam);
    fp_video = (u32 *)rsxMemalign(64, fp_tam);
    memcpy(fp_video, fp_codigo, fp_tam);
    rsxAddressToOffset(fp_video, &fp_desl);
    programas();

    sysUtilRegisterCallback(0, do_sistema, NULL);
    ioPadInit(7);
    ioKbInit(1);
    ioMouseInit(1);
    atexit(ao_sair);
    gcmResetFlipStatus();
    teste_das_etapas();
    return 1;
}

/* escreve a etapa direto na tela, pela CPU: se travar, o ultimo texto diz onde foi */
static void etapa(const char *nome)
{
    static int linha;
    static char linhas[12][64];
    int k, x, y, i, j;
    placa_log(nome);
    if (linha < 12) snprintf(linhas[linha++], 64, "%s", nome);
    if (pediu_flip) {
        long long ate = agora_ms() + 1000;
        while (gcmGetFlipStatus() != 0 && agora_ms() < ate) usleep(200);
    }
    for (k = 0; k < larg * alt; k++) visor[atual][k] = 0x00203050;
    for (k = 0; k < linha; k++) {
        const char *c = linhas[k];
        for (x = 80, y = 60 + k * 50; *c; c++, x += 20)
            for (j = 0; j < 19; j++)
                for (i = 0; i < 10; i++)
                    if (fonte[(unsigned char)*c - 32][j] & (1 << i)) {
                        u32 *d = visor[atual] + (y + 2 * j) * larg + x + 2 * i;
                        d[0] = d[1] = d[larg] = d[larg + 1] = 0xffffff;
                    }
    }
    __asm__ volatile("sync");
    gcmResetFlipStatus();
    gcmSetFlip(ctx, atual);
    rsxFlushBuffer(ctx);
    gcmSetWaitFlip(ctx);
    pediu_flip = 1;
    atual ^= 1;
    sleep(1);
}

static void teste_das_etapas(void)
{
    static const PEstado tudo = { 0, 0, TELA_L, TELA_A, 0, 0, TELA_L, TELA_A, 0, 0, M_OPACO };
    static const PVert t[3] = { { { -0.5f, -0.5f, 0, 1 }, { 1, 0, 0, 1 } }, { { 0.5f, -0.5f, 0, 1 }, { 0, 1, 0, 1 } },
                                { { 0, 0.5f, 0, 1 }, { 0, 0, 1, 1 } } };
    unsigned char ponto[4];
    etapa("ETAPA 1: video ligado");
    etapa("ETAPA 2: marcador da GPU");
    espera_cerca(poe_cerca());
    etapa("ETAPA 3: desenho pela GPU");
    placa_desenha(&tudo, P_TRIANGULOS, t, 3);
    espera_cerca(poe_cerca());
    etapa("ETAPA 4: leitura de volta");
    placa_le(0, 640, 360, 1, 1, ponto);
    etapa("ETAPA 5: copia e mostra pela GPU (triangulo)");
    placa_troca();
    sleep(3);
    etapa("ETAPA 6: abrindo o Blender");
}

static float eixo(unsigned v) { return ((int)v - 128) / 127.0f; }

void placa_controle(PControle *c)
{
    static padData ultimo;
    static int tem;
    padInfo info;
    padData d;
    unsigned b = 0;
    memset(c, 0, sizeof *c);
    sysUtilCheckCallback();
    if (sair) exit(0);
    ioPadGetInfo(&info);
    if (!info.status[0]) { tem = 0; return; }
    ioPadGetData(0, &d);
    if (d.len > 0) { ultimo = d; tem = 1; }
    if (!tem) return;
    if (ultimo.BTN_UP) b |= B_CIMA;
    if (ultimo.BTN_DOWN) b |= B_BAIXO;
    if (ultimo.BTN_LEFT) b |= B_ESQ;
    if (ultimo.BTN_RIGHT) b |= B_DIR;
    if (ultimo.BTN_START) b |= B_START;
    if (ultimo.BTN_SELECT) b |= B_BACK;
    if (ultimo.BTN_L3) b |= B_L3;
    if (ultimo.BTN_R3) b |= B_R3;
    if (ultimo.BTN_L1) b |= B_LB;
    if (ultimo.BTN_R1) b |= B_RB;
    if (ultimo.BTN_CROSS) b |= B_A;
    if (ultimo.BTN_CIRCLE) b |= B_B;
    if (ultimo.BTN_SQUARE) b |= B_X;
    if (ultimo.BTN_TRIANGLE) b |= B_Y;
    c->botoes = b;
    c->lx = eixo(ultimo.ANA_L_H); c->ly = -eixo(ultimo.ANA_L_V);
    c->rx = eixo(ultimo.ANA_R_H); c->ry = -eixo(ultimo.ANA_R_V);
    c->lt = ultimo.BTN_L2 ? 1.0f : 0.0f;
    c->rt = ultimo.BTN_R2 ? 1.0f : 0.0f;
}

void placa_rato(PRato *r)
{
    static unsigned botoes;
    mouseInfo info;
    mouseDataList lista;
    u32 i;
    memset(r, 0, sizeof *r);
    ioMouseGetInfo(&info);
    if (!info.status[0]) { botoes = 0; return; }
    memset(&lista, 0, sizeof lista);
    if (ioMouseGetDataList(0, &lista) == 0)
        for (i = 0; i < lista.count && i < MOUSE_MAX_DATA_LIST; i++) {
            r->dx += lista.list[i].x_axis;
            r->dy += lista.list[i].y_axis;
            r->roda += lista.list[i].wheel;
            botoes = lista.list[i].buttons;
        }
    r->botoes = botoes;
}

void placa_teclado(PTeclas *t)
{
    static int pronto;
    static unsigned mods;
    KbInfo info;
    KbData d;
    int i;
    memset(t, 0, sizeof *t);
    ioKbGetInfo(&info);
    if (!info.status[0]) { pronto = 0; mods = 0; return; }
    if (!pronto) { ioKbSetCodeType(0, KB_CODETYPE_ASCII); pronto = 1; }
    memset(&d, 0, sizeof d);
    if (ioKbRead(0, &d) == 0) {
        /* lido a cada vez: melhor o Shift soltar cedo do que ficar preso */
        mods = 0;
        if (d.mkey._KbMkeyU._KbMkeyS.l_shift || d.mkey._KbMkeyU._KbMkeyS.r_shift) mods |= 1;
        if (d.mkey._KbMkeyU._KbMkeyS.l_ctrl || d.mkey._KbMkeyU._KbMkeyS.r_ctrl) mods |= 2;
        if (d.mkey._KbMkeyU._KbMkeyS.l_alt || d.mkey._KbMkeyU._KbMkeyS.r_alt) mods |= 4;
        for (i = 0; i < d.nb_keycode && i < MAX_KEYCODES && t->n < 32; i++)
            if (d.keycode[i]) t->codigo[t->n++] = d.keycode[i];
    }
    t->mods = mods;
}

void placa_dorme(int ms) { usleep(ms * 1000); }
