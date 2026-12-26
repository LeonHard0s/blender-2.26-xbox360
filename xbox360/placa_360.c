/* A placa de video de verdade: Xbox 360 pelo xsdk.
   O 360 tem uma area de desenho so (eDRAM) e o Blender antigo conta com duas telas ("back" e "front").
   Cada tela e guardada numa textura; ao trocar, a que esta na eDRAM e salva e a outra e desenhada por cima. */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#include "blender360_shaders.h"
#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/present.h"
#include "xsdk/shader.h"
#include "xsdk/texture.h"
#include "placa.h"

enum { FLOATS = 8, PASSO = FLOATS * 4, ARENA = 6 * 1024 * 1024, ARENAS = 2 };

static XsdkShader vs, ps_cor, ps_tex;
static volatile uint32_t *arena[ARENAS];
static uint32_t usado, fence_da[ARENAS];
static int arena_atual;
static XsdkTexture tela[2];                 /* 0 = back, 1 = front */
static XsdkSamplerState amostra;
static int alvo, dono = -1, alvo_pronto, mexido, sujo;
static int64_t ultima_ms;                   /* quando a tela foi mostrada pela ultima vez */
static int cursor_x = TELA_L / 2, cursor_y = TELA_A / 2;

static void troca_arena(void)
{
	fence_da[arena_atual] = xsdk_gpu_fence();
	arena_atual = !arena_atual;
	if (fence_da[arena_atual])           /* a GPU ja terminou de ler esta memoria? */
		xsdk_gpu_wait(fence_da[arena_atual], 2000);
	usado = 0;
}

/* copia os vertices para a memoria da GPU e desenha; o estado e os shaders ja estao postos */
static void envia(uint32_t prim, const PVert *v, int n)
{
	const uint32_t bytes = (uint32_t)n * PASSO;
	if (n <= 0 || bytes > ARENA)
		return;
	if (usado + bytes > ARENA)
		troca_arena();
	volatile uint32_t *const destino = arena[arena_atual] + usado / 4;
	for (int i = 0; i < n; i++) {
		uint32_t palavras[FLOATS];
		float f[FLOATS];
		memcpy(f, v[i].p, 16);
		f[2] = 0.5f * (f[2] + f[3]);       /* z de -w..w (OpenGL) para 0..w */
		memcpy(f + 4, v[i].c, 16);
		memcpy(palavras, f, sizeof f);
		for (int k = 0; k < FLOATS; k++)
			destino[i * FLOATS + k] = palavras[k];
	}
	const uint32_t endereco = xsdk_gpu_address(destino);
	xsdk_gpu_invalidate(endereco, bytes);
	usado = (usado + bytes + 255u) & ~255u;
	xsdk_gpu_set_vertices(0, endereco, bytes);
	xsdk_gpu_draw(prim, (uint32_t)n);
}

static void aplica(const PEstado *e)
{
	/* no 360 o y cresce para baixo, e o centro do pixel cai no numero inteiro (dai o meio pixel) */
	xsdk_gpu_set_viewport(e->vx - 0.5f, (float)(TELA_A - e->vy - e->vh) - 0.5f, (float)e->vw, (float)e->vh, 0.0f, 1.0f);
	xsdk_gpu_set_scissor((uint32_t)e->sx, (uint32_t)(TELA_A - e->sy - e->sh), (uint32_t)e->sw, (uint32_t)e->sh);

	const XsdkDepthStencil z = {
		.depth_test = e->testa_z || e->grava_z,
		.depth_write = e->grava_z != 0,
		.depth_compare = e->testa_z ? XSDK_COMPARE_LESS_EQUAL : XSDK_COMPARE_ALWAYS,
	};
	XsdkDepthStencilState zs;
	xsdk_gpu_depth_stencil_state(&zs, &z);
	xsdk_gpu_set_depth_stencil(&zs);

	const bool alfa = e->mistura == M_ALFA;
	const XsdkBlend m = {
		.color_source = alfa ? XSDK_BLEND_SRC_ALPHA : XSDK_BLEND_ONE,
		.color_dest = alfa ? XSDK_BLEND_ONE_MINUS_SRC_ALPHA : XSDK_BLEND_ZERO,
		.color_op = XSDK_BLEND_OP_ADD,
		.alpha_source = XSDK_BLEND_ONE,
		.alpha_dest = XSDK_BLEND_ZERO,
		.alpha_op = XSDK_BLEND_OP_ADD,
		.write_mask = e->mistura == M_SEM_COR ? 0 : XSDK_WRITE_ALL,
	};
	XsdkBlendState bs;
	xsdk_gpu_blend_state(&bs, &m);
	xsdk_gpu_set_blend(&bs);
}

static const PEstado tela_toda = { 0, 0, TELA_L, TELA_A, 0, 0, TELA_L, TELA_A, 0, 0, M_OPACO };

static void shaders(const XsdkShader *pixel)
{
	xsdk_gpu_set_shaders(&vs, pixel);
	xsdk_built_shader_set_literals(&v_vert);
	if (pixel == &ps_tex)
		xsdk_built_shader_set_literals(&tex_frag);
	else
		xsdk_built_shader_set_literals(&cor_frag);
}

/* uma resolucao (copia para fora da eDRAM) desfaz o alvo; aqui ele volta */
static void arma_alvo(void)
{
	if (!alvo_pronto) {
		xsdk_gpu_set_target(TELA_L, TELA_A);
		alvo_pronto = 1;
	}
}

static void desenha_tela(int qual)
{
	static const float canto[6][2] = { {0,0}, {1,0}, {1,1}, {0,0}, {1,1}, {0,1} };
	PVert q[6];
	for (int i = 0; i < 6; i++) {
		q[i] = (PVert){ { canto[i][0] * 2 - 1, 1 - canto[i][1] * 2, 0, 1 }, { canto[i][0], canto[i][1], 0, 1 } };
	}
	arma_alvo();
	aplica(&tela_toda);
	shaders(&ps_tex);
	xsdk_gpu_set_texture(TEX_FRAG_SAMPLER_0_0, &tela[qual], &amostra);
	envia(XSDK_PRIMITIVE_TRIANGLE_LIST, q, 6);
}

static void salva(void)
{
	if (dono >= 0 && mexido) {
		xsdk_gpu_resolve_texture(&tela[dono], 0);
		alvo_pronto = 0;
		mexido = 0;
	}
}

static void poe_na_edram(int qual)
{
	if (dono != qual) {
		salva();
		desenha_tela(qual);
		dono = qual;
	}
	arma_alvo();
}

int placa_abre(void)
{
	static const XsdkVertexElement formato[] = {
		{ .usage = XSDK_USAGE_POSITION, .format = XSDK_VERTEX_FLOAT4, .offset_bytes = 0 },
		{ .usage = XSDK_USAGE_COLOR, .format = XSDK_VERTEX_FLOAT4, .offset_bytes = 16 },
	};
	const XsdkSampler s = { .mag_filter = XSDK_FILTER_POINT, .min_filter = XSDK_FILTER_POINT,
		.address_u = XSDK_ADDRESS_CLAMP, .address_v = XSDK_ADDRESS_CLAMP };
	NTSTATUS status = xsdk_gpu_open();
	if (!NT_SUCCESS(status)) {
		xsdk_log_write("xsdk_gpu_open falhou: 0x%08X", (unsigned)status);
		return 0;
	}
	status = xsdk_shader_load(&vs, v_vert.container, v_vert.container_bytes);
	if (NT_SUCCESS(status))
		status = xsdk_shader_load(&ps_cor, cor_frag.container, cor_frag.container_bytes);
	if (NT_SUCCESS(status))
		status = xsdk_shader_load(&ps_tex, tex_frag.container, tex_frag.container_bytes);
	if (NT_SUCCESS(status))
		status = xsdk_shader_set_vertex_layout(&vs, formato, 2, (const uint32_t[]){ PASSO });
	for (int i = 0; i < ARENAS; i++)
		arena[i] = xsdk_gpu_alloc(ARENA);
	for (int i = 0; i < 2 && NT_SUCCESS(status); i++) {
		status = xsdk_texture_create(&tela[i], XSDK_FORMAT_A8R8G8B8, TELA_L, TELA_A, 1, true);
		if (NT_SUCCESS(status)) {
			for (uint32_t k = 0; k < tela[i].size_bytes / 4; k++)
				tela[i].texels[k] = 0;
			xsdk_gpu_invalidate(tela[i].address, tela[i].size_bytes);
		}
	}
	if (!NT_SUCCESS(status) || !arena[0] || !arena[1]) {
		xsdk_log_write("shaders ou memoria falharam: 0x%08X", (unsigned)status);
		return 0;
	}
	xsdk_texture_sampler_state(&amostra, &s);
	uint32_t largura = 0, altura = 0;
	status = xsdk_present_open(XSDK_DISPLAY_720P, 2, 1, &largura, &altura);
	if (!NT_SUCCESS(status)) {
		xsdk_log_write("xsdk_present_open falhou: 0x%08X", (unsigned)status);
		return 0;
	}
	xsdk_gpu_set_resolve_clears(false, false);   /* a eDRAM guarda o desenho, como o Blender espera */
	return 1;
}

void placa_desenha(const PEstado *e, int tipo, const PVert *v, int n)
{
	poe_na_edram(alvo);
	aplica(e);
	shaders(&ps_cor);
	envia(tipo == P_PONTOS ? XSDK_PRIMITIVE_POINT_LIST
		: tipo == P_LINHAS ? XSDK_PRIMITIVE_LINE_LIST : XSDK_PRIMITIVE_TRIANGLE_LIST, v, n);
	mexido = 1;
	sujo = 1;
}

void placa_buffer(int frente) { alvo = frente; }

void placa_le(int frente, int x, int y, int l, int a, unsigned char *rgba)
{
	static uint32_t copia[TELA_L * TELA_A];
	memset(rgba, 0, (size_t)l * a * 4);
	if (dono == frente)
		salva();                        /* leva o que esta na eDRAM para a textura */
	xsdk_gpu_wait(xsdk_gpu_fence(), 2000);
	const int y0 = y < 0 ? 0 : y, y1 = y + a > TELA_A ? TELA_A : y + a;
	const int x0 = x < 0 ? 0 : x, x1 = x + l > TELA_L ? TELA_L : x + l;
	if (y1 <= y0 || x1 <= x0)
		return;
	/* na textura a linha 0 e a de cima */
	xsdk_texture_download_rows(&tela[frente], 0, (uint32_t)(TELA_A - y1), (uint32_t)(y1 - y0), copia, TELA_L * 4);
	for (int py = y0; py < y1; py++)
		for (int px = x0; px < x1; px++) {
			const uint32_t v = copia[(y1 - 1 - py) * TELA_L + px];
			unsigned char *const d = rgba + ((size_t)(py - y) * l + (px - x)) * 4;
			d[0] = v >> 16;
			d[1] = v >> 8;
			d[2] = v;
			d[3] = 255;
		}
}

static void desenha_seta(void)
{
	static PVert v[SETA_L * SETA_A * 6];
	int n = 0;
	for (int y = 0; y < SETA_A; y++)
		for (int x = 0; SETA[y][x]; x++) {
			if (SETA[y][x] == ' ')
				continue;
			const float tom = SETA[y][x] == '1' ? 0.0f : 1.0f;
			const float x0 = (cursor_x + x) * 2.0f / TELA_L - 1, x1 = (cursor_x + x + 1) * 2.0f / TELA_L - 1;
			const float y0 = 1 - (cursor_y + y) * 2.0f / TELA_A, y1 = 1 - (cursor_y + y + 1) * 2.0f / TELA_A;
			const float px[6] = { x0, x1, x1, x0, x1, x0 }, py[6] = { y0, y0, y1, y0, y1, y1 };
			for (int i = 0; i < 6; i++)
				v[n++] = (PVert){ { px[i], py[i], 0, 1 }, { tom, tom, tom, 1 } };
		}
	aplica(&tela_toda);
	shaders(&ps_cor);
	envia(XSDK_PRIMITIVE_TRIANGLE_LIST, v, n);
}

static int64_t agora_ms(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

static void mostra(void)
{
	uint32_t endereco;
	salva();
	if (!NT_SUCCESS(xsdk_present_begin(&endereco, 5000))) {
		xsdk_log_write("xsdk_present_begin falhou");
		return;
	}
	arma_alvo();
	desenha_tela(1);
	desenha_seta();
	xsdk_gpu_resolve(endereco, TELA_L, TELA_A, 0);
	xsdk_present_end();
	alvo_pronto = 0;
	dono = -1;       /* a eDRAM agora tem a seta (e o Guide pode usa-la): recarregar antes de desenhar */
	troca_arena();
	sujo = 0;
	ultima_ms = agora_ms();
}

void placa_troca(void)
{
	poe_na_edram(0);
	xsdk_gpu_resolve_texture(&tela[0], 0);
	xsdk_gpu_resolve_texture(&tela[1], 0);
	alvo_pronto = 0;
	mexido = 0;
	mostra();
}

void placa_apresenta(void)
{
	/* mesmo parado, mostra umas 30 vezes por segundo: o menu Guide do console so aparece assim */
	if (sujo || agora_ms() - ultima_ms >= 33)
		mostra();
}

void placa_cursor(int x, int y) { cursor_x = x; cursor_y = y; sujo = 1; }

static float eixo(int16_t v) { return v / 32767.0f; }

void placa_controle(PControle *c)
{
	INPUT_STATE s = { 0 };
	memset(c, 0, sizeof *c);
	if (XamInputGetState(0, 0, &s) != ERROR_SUCCESS)
		return;
	c->botoes = s.gamepad.buttons;      /* os bits sao os mesmos B_... */
	c->lx = eixo(s.gamepad.thumb_lx);
	c->ly = eixo(s.gamepad.thumb_ly);
	c->rx = eixo(s.gamepad.thumb_rx);
	c->ry = eixo(s.gamepad.thumb_ry);
	c->lt = s.gamepad.left_trigger / 255.0f;
	c->rt = s.gamepad.right_trigger / 255.0f;
}

void placa_dorme(int ms)
{
	const struct timespec t = { ms / 1000, (ms % 1000) * 1000000L };
	nanosleep(&t, 0);
}

void placa_log(const char *texto) { xsdk_log_write("blender360: %s", texto); }
