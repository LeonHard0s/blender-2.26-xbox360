/* OpenGL 1.x e GLU para o Blender 2.26, so com o que ele usa.
   A conta de matriz, luz e texto e feita no processador; a placa recebe apenas pontos, linhas e
   triangulos ja transformados, agrupados no menor numero possivel de desenhos. */
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <GL/gl.h>
#include <GL/glu.h>
#include "placa.h"

#ifndef GL_ABGR_EXT
#define GL_ABGR_EXT 0x8000
#endif

typedef struct { float m[16]; } Mat;
static const Mat ident = {{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1}};
static Mat pilha[3][64];
static int topo[3], modo, iniciado;

/* estado que glPushAttrib guarda */
typedef struct {
    int profundidade, mistura_on, recorte_on, luz_on, cull_on, cormaterial_on, stipple_poli, stipple_linha, luz[8];
    GLenum poli, face_cull, funde_o, funde_d, depth_func, sombra;
    int depth_mask, vp[4], sc[4];
    float cor[4], normal[3], linha, ponto, difusa[4], limpa[4], zoom_x, zoom_y;
    struct { float dir[3], difusa[3]; } luzes[8];
    GLenum buffer;
} Estado;
static Estado g;
static Estado salvos[16];
static GLbitfield mascaras[16];
static int n_salvos;

static void inicia(void) {
    int i;
    if (iniciado) return;
    iniciado = 1;
    for (i = 0; i < 3; i++) pilha[i][0] = ident;
    g.cor[0] = g.cor[1] = g.cor[2] = g.cor[3] = 1; g.normal[2] = 1;
    g.linha = g.ponto = 1; g.poli = GL_FILL; g.face_cull = GL_BACK; g.sombra = GL_SMOOTH;
    g.depth_mask = 1; g.depth_func = GL_LESS; g.funde_o = GL_ONE; g.funde_d = GL_ZERO; g.buffer = GL_BACK;
    g.difusa[0] = g.difusa[1] = g.difusa[2] = 0.8f; g.difusa[3] = 1;
    g.vp[2] = g.sc[2] = TELA_L; g.vp[3] = g.sc[3] = TELA_A; g.zoom_x = g.zoom_y = 1;
    for (i = 0; i < 8; i++) { g.luzes[i].dir[2] = 1; if (!i) g.luzes[i].difusa[0] = g.luzes[i].difusa[1] = g.luzes[i].difusa[2] = 1; }
}
static Mat *atual(void) { inicia(); return &pilha[modo][topo[modo]]; }

/* ---------- lote: junta desenhos com o mesmo estado ---------- */
enum { LOTE = 30000 };
static PVert lote[LOTE];
static int n_lote, tipo_lote;
static PEstado estado_lote;

static int mudo;                  /* janela coberta: o que ela desenhar e jogado fora */
static void solta(void) {
    if (n_lote && !mudo) placa_desenha(&estado_lote, tipo_lote, lote, n_lote);
    n_lote = 0;
}
static int cruza(int *a, const int *b) {             /* a = a inter b (x, y, l, a) */
    int x0 = a[0] > b[0] ? a[0] : b[0], y0 = a[1] > b[1] ? a[1] : b[1];
    int x1 = a[0]+a[2] < b[0]+b[2] ? a[0]+a[2] : b[0]+b[2], y1 = a[1]+a[3] < b[1]+b[3] ? a[1]+a[3] : b[1]+b[3];
    a[0] = x0; a[1] = y0; a[2] = x1 > x0 ? x1 - x0 : 0; a[3] = y1 > y0 ? y1 - y0 : 0;
    return a[2] && a[3];
}
static int estado_atual(PEstado *e) {
    int r[4] = { 0, 0, TELA_L, TELA_A };
    memset(e, 0, sizeof *e);
    e->vx = g.vp[0]; e->vy = g.vp[1]; e->vw = g.vp[2]; e->vh = g.vp[3];
    if (!cruza(r, g.vp) || (g.recorte_on && !cruza(r, g.sc))) return 0;
    e->sx = r[0]; e->sy = r[1]; e->sw = r[2]; e->sh = r[3];
    e->testa_z = g.profundidade && g.depth_func != GL_ALWAYS;
    e->grava_z = g.profundidade && g.depth_mask;
    e->mistura = g.mistura_on && g.funde_d != GL_ZERO ? M_ALFA : M_OPACO;
    return 1;
}
/* abre espaco para n vertices do tipo dado, no estado dado */
static PVert *reserva(const PEstado *e, int tipo, int n) {
    if (n_lote && (tipo != tipo_lote || n_lote + n > LOTE || memcmp(e, &estado_lote, sizeof *e))) solta();
    estado_lote = *e; tipo_lote = tipo;
    n_lote += n;
    return lote + n_lote - n;
}

/* ---------- selecao (GL_SELECT) ---------- */
static GLenum modo_render = GL_RENDER;
static GLuint *sel_buf, nomes[64];
static int sel_cap, sel_n, sel_hits, n_nomes, sel_estourou, acertou;
static float sel_min, sel_max;

static void grava_acerto(void) {
    int i;
    if (acertou) {
        if (sel_n + 3 + n_nomes > sel_cap) sel_estourou = 1;
        else {
            sel_buf[sel_n++] = n_nomes;
            sel_buf[sel_n++] = (GLuint)(sel_min * 4294967040.0);
            sel_buf[sel_n++] = (GLuint)(sel_max * 4294967040.0);
            for (i = 0; i < n_nomes; i++) sel_buf[sel_n++] = nomes[i];
            sel_hits++;
        }
    }
    acertou = 0; sel_min = 1; sel_max = 0;
}
/* o pedaco da figura (ponto, linha ou poligono) dentro do volume de visao */
static void testa_selecao(const PVert *v, int n) {
    PVert a[16], b[16];
    int plano, i, k;
    memcpy(a, v, n * sizeof *v);
    for (plano = 0; plano < 6 && n; plano++) {
        int eixo = plano / 2, m = 0; float s = plano & 1 ? -1 : 1;
        for (i = 0; i < n; i++) {
            const PVert *p = &a[i], *q = &a[(i+1) % n];
            float dp = p->p[3] + s * p->p[eixo], dq = q->p[3] + s * q->p[eixo];
            if (dp >= 0) b[m++] = *p;
            if ((dp >= 0) != (dq >= 0) && n > 1) {
                float t = dp / (dp - dq);
                for (k = 0; k < 4; k++) b[m].p[k] = p->p[k] + t * (q->p[k] - p->p[k]);
                m++;
            }
        }
        n = m; memcpy(a, b, n * sizeof *a);
    }
    for (i = 0; i < n; i++) if (a[i].p[3] > 0) {
        float z = (a[i].p[2] / a[i].p[3] + 1) / 2;
        acertou = 1; if (z < sel_min) sel_min = z; if (z > sel_max) sel_max = z;
    }
}

/* ---------- figuras ---------- */
static void ponto(const PVert *a) {
    PEstado e; PVert *d; float l = g.ponto, hx, hy;
    static const int canto[6][2] = { {-1,-1},{1,-1},{1,1},{-1,-1},{1,1},{-1,1} };
    int i;
    if (modo_render == GL_SELECT) { testa_selecao(a, 1); return; }
    if (!estado_atual(&e)) return;
    if (l <= 1) { *reserva(&e, P_PONTOS, 1) = *a; return; }
    if (a->p[3] <= 0) return;
    hx = l / g.vp[2] * a->p[3]; hy = l / g.vp[3] * a->p[3];
    d = reserva(&e, P_TRIANGULOS, 6);
    for (i = 0; i < 6; i++) { d[i] = *a; d[i].p[0] += canto[i][0] * hx; d[i].p[1] += canto[i][1] * hy; }
}
static void linha(const PVert *a, const PVert *b) {
    PEstado e; PVert *d;
    int i, vezes = g.linha > 1.5f ? 2 : 1;
    if (modo_render == GL_SELECT) { PVert s[2]; s[0] = *a; s[1] = *b; testa_selecao(s, 2); return; }
    if (!estado_atual(&e)) return;
    for (i = 0; i < vezes; i++) {                        /* linha grossa: repete 1 pixel ao lado */
        d = reserva(&e, P_LINHAS, 2); d[0] = *a; d[1] = *b;
        if (i) {
            int deitada = fabsf((b->p[0]/b->p[3] - a->p[0]/a->p[3]) * g.vp[2]) > fabsf((b->p[1]/b->p[3] - a->p[1]/a->p[3]) * g.vp[3]);
            int k = deitada ? 1 : 0; float t = 2.f / (deitada ? g.vp[3] : g.vp[2]);
            d[0].p[k] += t * d[0].p[3]; d[1].p[k] += t * d[1].p[3];
        }
    }
}
static int de_costas(const PVert *a, const PVert *b, const PVert *c) {
    float det = a->p[0] * (b->p[1]*c->p[3] - c->p[1]*b->p[3])
              - b->p[0] * (a->p[1]*c->p[3] - c->p[1]*a->p[3])
              + c->p[0] * (a->p[1]*b->p[3] - b->p[1]*a->p[3]);
    return g.face_cull == GL_BACK ? det <= 0 : det >= 0;
}
static void triangulo(const PVert *a, const PVert *b, const PVert *c) {
    PEstado e; PVert *d;
    if (g.cull_on && de_costas(a, b, c)) return;
    if (modo_render == GL_SELECT) { PVert s[3]; s[0] = *a; s[1] = *b; s[2] = *c; testa_selecao(s, 3); return; }
    if (!estado_atual(&e)) return;
    if (g.stipple_poli) e.mistura = M_ALFA;                /* pontilhado vira meia transparencia */
    d = reserva(&e, P_TRIANGULOS, 3); d[0] = *a; d[1] = *b; d[2] = *c;
    if (g.stipple_poli) { d[0].c[3] *= 0.5f; d[1].c[3] *= 0.5f; d[2].c[3] *= 0.5f; }
}

/* ---------- glBegin / glEnd ---------- */
static PVert *in;
static int n_in, cap_in, dentro;
static GLenum prim;
static Mat mvp;
static float nm[9];              /* matriz das normais */
static int mvp_suja = 1;

static void prepara_matrizes(void) {
    const float *m, *p; int i, j, k; float a, b, c, d, e, f, gg, h, ii, det;
    if (!mvp_suja) return;
    inicia();
    m = pilha[0][topo[0]].m; p = pilha[1][topo[1]].m;
    for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) {
        float s = 0; for (k = 0; k < 4; k++) s += p[k*4+j] * m[i*4+k]; mvp.m[i*4+j] = s;
    }
    a = m[0]; b = m[4]; c = m[8]; d = m[1]; e = m[5]; f = m[9]; gg = m[2]; h = m[6]; ii = m[10];
    det = a*(e*ii - f*h) - b*(d*ii - f*gg) + c*(d*h - e*gg);
    if (det == 0) det = 1;
    nm[0] = (e*ii - f*h)/det; nm[1] = (f*gg - d*ii)/det; nm[2] = (d*h - e*gg)/det;
    nm[3] = (c*h - b*ii)/det; nm[4] = (a*ii - c*gg)/det; nm[5] = (b*gg - a*h)/det;
    nm[6] = (b*f - c*e)/det;  nm[7] = (c*d - a*f)/det;   nm[8] = (a*e - b*d)/det;
    mvp_suja = 0;
}
static void cor_do_vertice(float *s) {
    float n[3], len; const float *dif; int i, k;
    if (!g.luz_on) { memcpy(s, g.cor, 16); return; }
    dif = g.cormaterial_on ? g.cor : g.difusa;
    n[0] = nm[0]*g.normal[0] + nm[1]*g.normal[1] + nm[2]*g.normal[2];
    n[1] = nm[3]*g.normal[0] + nm[4]*g.normal[1] + nm[5]*g.normal[2];
    n[2] = nm[6]*g.normal[0] + nm[7]*g.normal[1] + nm[8]*g.normal[2];
    len = sqrtf(n[0]*n[0] + n[1]*n[1] + n[2]*n[2]); if (len == 0) len = 1;
    for (k = 0; k < 3; k++) s[k] = 0.2f * dif[k];
    for (i = 0; i < 8; i++) if (g.luz[i]) {
        float q = (n[0]*g.luzes[i].dir[0] + n[1]*g.luzes[i].dir[1] + n[2]*g.luzes[i].dir[2]) / len;
        if (q > 0) for (k = 0; k < 3; k++) s[k] += q * dif[k] * g.luzes[i].difusa[k];
    }
    for (k = 0; k < 3; k++) if (s[k] > 1) s[k] = 1;
    s[3] = dif[3];
}
static void vertice(float x, float y, float z) {
    PVert *v; int k;
    if (!dentro) return;
    prepara_matrizes();
    if (n_in == cap_in) { cap_in = cap_in ? cap_in * 2 : 1024; in = realloc(in, cap_in * sizeof *in); if (!in) abort(); }
    v = &in[n_in++];
    for (k = 0; k < 4; k++) v->p[k] = mvp.m[k]*x + mvp.m[4+k]*y + mvp.m[8+k]*z + mvp.m[12+k];
    cor_do_vertice(v->c);
}
/* com glPolygonMode(GL_LINE) so o contorno; no sombreado "flat" a cor e a do vertice indicado */
static void face(const int *i, int n, int provoca) {
    PVert v[4]; int k;
    for (k = 0; k < n; k++) { v[k] = in[i[k]]; if (g.sombra == GL_FLAT) memcpy(v[k].c, in[provoca].c, 16); }
    if (g.poli == GL_LINE) { for (k = 0; k < n; k++) linha(&v[k], &v[(k+1) % n]); }
    else if (g.poli == GL_POINT) { for (k = 0; k < n; k++) ponto(&v[k]); }
    else for (k = 1; k + 1 < n; k++) triangulo(&v[0], &v[k], &v[k+1]);
}
static void monta(void) {
    int i, q[4];
    switch (prim) {
    case GL_POINTS:     for (i = 0; i < n_in; i++) ponto(&in[i]); break;
    case GL_LINES:      for (i = 0; i + 1 < n_in; i += 2) linha(&in[i], &in[i+1]); break;
    case GL_LINE_STRIP:
    case GL_LINE_LOOP:  for (i = 0; i + 1 < n_in; i++) linha(&in[i], &in[i+1]);
                        if (prim == GL_LINE_LOOP && n_in > 2) linha(&in[n_in-1], &in[0]);
                        break;
    case GL_TRIANGLES:  for (i = 0; i + 2 < n_in; i += 3) { q[0] = i; q[1] = i+1; q[2] = i+2; face(q, 3, i+2); } break;
    case GL_TRIANGLE_STRIP:
        for (i = 0; i + 2 < n_in; i++) { q[0] = i&1 ? i+1 : i; q[1] = i&1 ? i : i+1; q[2] = i+2; face(q, 3, i+2); } break;
    case GL_TRIANGLE_FAN: for (i = 1; i + 1 < n_in; i++) { q[0] = 0; q[1] = i; q[2] = i+1; face(q, 3, i+1); } break;
    case GL_QUADS:      for (i = 0; i + 3 < n_in; i += 4) { q[0] = i; q[1] = i+1; q[2] = i+2; q[3] = i+3; face(q, 4, i+3); } break;
    case GL_QUAD_STRIP: for (i = 0; i + 3 < n_in; i += 2) { q[0] = i; q[1] = i+1; q[2] = i+3; q[3] = i+2; face(q, 4, i+3); } break;
    case GL_POLYGON:
        if (n_in < 2) break;
        if (g.poli == GL_LINE) { for (i = 0; i < n_in; i++) linha(&in[i], &in[(i+1) % n_in]); }
        else for (i = 1; i + 1 < n_in; i++) { q[0] = 0; q[1] = i; q[2] = i+1; face(q, 3, 0); }
        break;
    }
}
void glBegin(GLenum m) { inicia(); prim = m; n_in = 0; dentro = 1; }
void glEnd(void) { dentro = 0; monta(); }
void glVertex2f(GLfloat x, GLfloat y) { vertice(x, y, 0); }
void glVertex2i(GLint x, GLint y) { vertice(x, y, 0); }
void glVertex2fv(const GLfloat *v) { vertice(v[0], v[1], 0); }
void glVertex2sv(const GLshort *v) { vertice(v[0], v[1], 0); }
void glVertex3f(GLfloat x, GLfloat y, GLfloat z) { vertice(x, y, z); }
void glVertex3fv(const GLfloat *v) { vertice(v[0], v[1], v[2]); }

static float limita(float f) { return f < 0 ? 0 : (f > 1 ? 1 : f); }
static void cor(float r, float gg, float b, float a) {
    inicia(); g.cor[0] = limita(r); g.cor[1] = limita(gg); g.cor[2] = limita(b); g.cor[3] = limita(a);
}
void glColor3f(GLfloat r, GLfloat gg, GLfloat b) { cor(r, gg, b, 1); }
void glColor3fv(const GLfloat *v) { cor(v[0], v[1], v[2], 1); }
void glColor4f(GLfloat r, GLfloat gg, GLfloat b, GLfloat a) { cor(r, gg, b, a); }
void glColor3ub(GLubyte r, GLubyte gg, GLubyte b) { cor(r/255.f, gg/255.f, b/255.f, 1); }
void glColor3ubv(const GLubyte *v) { glColor3ub(v[0], v[1], v[2]); }
void glColor4ub(GLubyte r, GLubyte gg, GLubyte b, GLubyte a) { cor(r/255.f, gg/255.f, b/255.f, a/255.f); }
void glColor4b(GLbyte r, GLbyte gg, GLbyte b, GLbyte a) { cor((2*r+1)/255.f, (2*gg+1)/255.f, (2*b+1)/255.f, (2*a+1)/255.f); }
static void normal(float x, float y, float z) { inicia(); g.normal[0] = x; g.normal[1] = y; g.normal[2] = z; }
void glNormal3f(GLfloat x, GLfloat y, GLfloat z) { normal(x, y, z); }
void glNormal3fv(const GLfloat *v) { normal(v[0], v[1], v[2]); }
void glNormal3sv(const GLshort *v) { normal((2*v[0]+1)/65535.f, (2*v[1]+1)/65535.f, (2*v[2]+1)/65535.f); }
static void retangulo(float x1, float y1, float x2, float y2) {
    glBegin(GL_POLYGON); vertice(x1, y1, 0); vertice(x2, y1, 0); vertice(x2, y2, 0); vertice(x1, y2, 0); glEnd();
}
void glRectf(GLfloat a, GLfloat b, GLfloat c, GLfloat d) { retangulo(a, b, c, d); }
void glRecti(GLint a, GLint b, GLint c, GLint d) { retangulo(a, b, c, d); }
void glRects(GLshort a, GLshort b, GLshort c, GLshort d) { retangulo(a, b, c, d); }
void glRectfv(const GLfloat *p, const GLfloat *q) { retangulo(p[0], p[1], q[0], q[1]); }

/* ---------- matrizes (por colunas, como no OpenGL) ---------- */
static void multiplica(const float *b) {
    Mat *a = atual(), r; int i, j, k;
    for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) {
        float s = 0; for (k = 0; k < 4; k++) s += a->m[k*4+j] * b[i*4+k]; r.m[i*4+j] = s;
    }
    *a = r; mvp_suja = 1;
}
void glMatrixMode(GLenum m) { modo = m == GL_PROJECTION ? 1 : (m == GL_TEXTURE ? 2 : 0); }
void glLoadIdentity(void) { *atual() = ident; mvp_suja = 1; }
void glLoadMatrixf(const GLfloat *m) { memcpy(atual()->m, m, sizeof(Mat)); mvp_suja = 1; }
void glMultMatrixf(const GLfloat *m) { multiplica(m); }
void glPushMatrix(void) { inicia(); if (topo[modo] < 63) { pilha[modo][topo[modo]+1] = pilha[modo][topo[modo]]; topo[modo]++; } }
void glPopMatrix(void) { inicia(); if (topo[modo] > 0) { topo[modo]--; mvp_suja = 1; } }
void glTranslatef(GLfloat x, GLfloat y, GLfloat z) { Mat t = ident; t.m[12] = x; t.m[13] = y; t.m[14] = z; multiplica(t.m); }
void glScalef(GLfloat x, GLfloat y, GLfloat z) { Mat s = ident; s.m[0] = x; s.m[5] = y; s.m[10] = z; multiplica(s.m); }
void glRotatef(GLfloat graus, GLfloat x, GLfloat y, GLfloat z) {
    float len = sqrtf(x*x + y*y + z*z), a = graus * 3.14159265358979f / 180, c = cosf(a), s = sinf(a), d = 1 - c;
    Mat r = ident; if (len == 0) return; x /= len; y /= len; z /= len;
    r.m[0] = x*x*d + c;   r.m[4] = x*y*d - z*s; r.m[8]  = x*z*d + y*s;
    r.m[1] = y*x*d + z*s; r.m[5] = y*y*d + c;   r.m[9]  = y*z*d - x*s;
    r.m[2] = x*z*d - y*s; r.m[6] = y*z*d + x*s; r.m[10] = z*z*d + c;
    multiplica(r.m);
}
void glOrtho(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f) {
    Mat o = ident;
    o.m[0] = 2/(r-l); o.m[5] = 2/(t-b); o.m[10] = -2/(f-n);
    o.m[12] = -(r+l)/(r-l); o.m[13] = -(t+b)/(t-b); o.m[14] = -(f+n)/(f-n);
    multiplica(o.m);
}
void glFrustum(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f) {
    Mat p = {{0}};
    p.m[0] = 2*n/(r-l); p.m[5] = 2*n/(t-b); p.m[8] = (r+l)/(r-l); p.m[9] = (t+b)/(t-b);
    p.m[10] = -(f+n)/(f-n); p.m[11] = -1; p.m[14] = -2*f*n/(f-n);
    multiplica(p.m);
}

/* ---------- estado ---------- */
static int *interruptor(GLenum c) {
    inicia();
    switch (c) {
    case GL_DEPTH_TEST: return &g.profundidade;   case GL_BLEND: return &g.mistura_on;
    case GL_SCISSOR_TEST: return &g.recorte_on;   case GL_LIGHTING: return &g.luz_on;
    case GL_CULL_FACE: return &g.cull_on;         case GL_COLOR_MATERIAL: return &g.cormaterial_on;
    case GL_POLYGON_STIPPLE: return &g.stipple_poli; case GL_LINE_STIPPLE: return &g.stipple_linha;
    }
    if (c >= GL_LIGHT0 && c < GL_LIGHT0 + 8) return &g.luz[c - GL_LIGHT0];
    return 0;
}
void glEnable(GLenum c) { int *p = interruptor(c); if (p) *p = 1; }
void glDisable(GLenum c) { int *p = interruptor(c); if (p) *p = 0; }
GLboolean glIsEnabled(GLenum c) { int *p = interruptor(c); return p && *p; }
void glPolygonMode(GLenum f, GLenum m) { inicia(); (void)f; g.poli = m; }
void glCullFace(GLenum f) { inicia(); g.face_cull = f; }
void glShadeModel(GLenum m) { inicia(); g.sombra = m; }
void glLineWidth(GLfloat l) { inicia(); g.linha = l; }
void glPointSize(GLfloat l) { inicia(); g.ponto = l; }
void glDepthFunc(GLenum f) { inicia(); g.depth_func = f; }
void glBlendFunc(GLenum o, GLenum d) { inicia(); g.funde_o = o; g.funde_d = d; }
void glViewport(GLint x, GLint y, GLsizei l, GLsizei a) { inicia(); g.vp[0] = x; g.vp[1] = y; g.vp[2] = l; g.vp[3] = a; }
void glScissor(GLint x, GLint y, GLsizei l, GLsizei a) { inicia(); g.sc[0] = x; g.sc[1] = y; g.sc[2] = l; g.sc[3] = a; }
void glClearColor(GLclampf r, GLclampf gg, GLclampf b, GLclampf a) { inicia(); g.limpa[0] = r; g.limpa[1] = gg; g.limpa[2] = b; g.limpa[3] = a; }
void glClearDepth(GLclampd d) { (void)d; }
/* limpar = um retangulo por cima de toda a area de recorte (a area do viewport nao conta) */
void glClear(GLbitfield m) {
    static const int canto[6][2] = { {-1,-1},{1,-1},{1,1},{-1,-1},{1,1},{-1,1} };
    PEstado e; PVert *d; int i, r[4] = { 0, 0, TELA_L, TELA_A };
    inicia();
    if (modo_render != GL_RENDER || (g.recorte_on && !cruza(r, g.sc))) return;
    memset(&e, 0, sizeof e);
    e.vx = e.sx = r[0]; e.vy = e.sy = r[1]; e.vw = e.sw = r[2]; e.vh = e.sh = r[3];
    e.grava_z = (m & GL_DEPTH_BUFFER_BIT) != 0;
    e.mistura = m & GL_COLOR_BUFFER_BIT ? M_OPACO : M_SEM_COR;
    d = reserva(&e, P_TRIANGULOS, 6);
    for (i = 0; i < 6; i++) {
        d[i].p[0] = canto[i][0]; d[i].p[1] = canto[i][1]; d[i].p[2] = 1; d[i].p[3] = 1;
        memcpy(d[i].c, g.limpa, 16);
    }
}
void glPushAttrib(GLbitfield m) { inicia(); if (n_salvos < 16) { salvos[n_salvos] = g; mascaras[n_salvos++] = m; } }
void glPopAttrib(void) {
    Estado a; GLbitfield m;
    if (!n_salvos) return;
    a = salvos[--n_salvos]; m = mascaras[n_salvos];
#define VOLTA(campo) memcpy(&g.campo, &a.campo, sizeof g.campo)
    if (m & GL_ENABLE_BIT) { VOLTA(profundidade); VOLTA(mistura_on); VOLTA(recorte_on); VOLTA(luz_on); VOLTA(cull_on);
                             VOLTA(cormaterial_on); VOLTA(stipple_poli); VOLTA(stipple_linha); VOLTA(luz); }
    if (m & GL_POLYGON_BIT) { VOLTA(poli); VOLTA(face_cull); VOLTA(cull_on); VOLTA(stipple_poli); }
    if (m & GL_VIEWPORT_BIT) VOLTA(vp);
    if (m & GL_SCISSOR_BIT) { VOLTA(sc); VOLTA(recorte_on); }
    if (m & GL_CURRENT_BIT) { VOLTA(cor); VOLTA(normal); }
    if (m & GL_LINE_BIT) { VOLTA(linha); VOLTA(stipple_linha); }
    if (m & GL_POINT_BIT) VOLTA(ponto);
    if (m & GL_LIGHTING_BIT) { VOLTA(luz_on); VOLTA(luz); VOLTA(luzes); VOLTA(difusa); VOLTA(sombra); }
    if (m & GL_DEPTH_BUFFER_BIT) { VOLTA(profundidade); VOLTA(depth_func); VOLTA(depth_mask); }
    if (m & GL_COLOR_BUFFER_BIT) { VOLTA(mistura_on); VOLTA(funde_o); VOLTA(funde_d); VOLTA(limpa); }
#undef VOLTA
}
void glMaterialfv(GLenum f, GLenum p, const GLfloat *v) {
    inicia(); (void)f;
    if (p == GL_DIFFUSE || p == GL_AMBIENT_AND_DIFFUSE) memcpy(g.difusa, v, 16);
}
void glColorMaterial(GLenum f, GLenum m) { (void)f; (void)m; }
void glLightfv(GLenum luz, GLenum p, const GLfloat *v) {
    int i = luz - GL_LIGHT0; float d[3], len; const float *m;
    if (i < 0 || i > 7) return;
    m = (inicia(), pilha[0][topo[0]].m);
    if (p == GL_DIFFUSE) memcpy(g.luzes[i].difusa, v, 12);
    else if (p == GL_POSITION) {                          /* so luz direcional, ja no espaco da camera */
        int k; for (k = 0; k < 3; k++) d[k] = m[k]*v[0] + m[4+k]*v[1] + m[8+k]*v[2] + m[12+k]*v[3];
        len = sqrtf(d[0]*d[0] + d[1]*d[1] + d[2]*d[2]); if (len == 0) len = 1;
        for (k = 0; k < 3; k++) g.luzes[i].dir[k] = d[k] / len;
    }
}
void glLightf(GLenum l, GLenum p, GLfloat v) { (void)l; (void)p; (void)v; }
void glLightModeliv(GLenum p, const GLint *v) { (void)p; (void)v; }

/* ---------- consultas ---------- */
static int pega(GLenum p, double *v) {
    int i;
    inicia();
    switch (p) {
    case GL_MODELVIEW_MATRIX:  for (i = 0; i < 16; i++) v[i] = pilha[0][topo[0]].m[i]; return 16;
    case GL_PROJECTION_MATRIX: for (i = 0; i < 16; i++) v[i] = pilha[1][topo[1]].m[i]; return 16;
    case GL_VIEWPORT:          for (i = 0; i < 4; i++) v[i] = g.vp[i]; return 4;
    case GL_SCISSOR_BOX:       for (i = 0; i < 4; i++) v[i] = g.sc[i]; return 4;
    case GL_CURRENT_COLOR:     for (i = 0; i < 4; i++) v[i] = g.cor[i]; return 4;
    case GL_MATRIX_MODE:       v[0] = modo == 1 ? GL_PROJECTION : (modo == 2 ? GL_TEXTURE : GL_MODELVIEW); return 1;
    case GL_DRAW_BUFFER:       v[0] = g.buffer; return 1;
    case GL_DEPTH_TEST: case GL_BLEND: case GL_LIGHTING: case GL_SCISSOR_TEST: v[0] = glIsEnabled(p); return 1;
    case GL_MAX_TEXTURE_SIZE:  v[0] = 1024; return 1;
    }
    v[0] = 0; return 1;
}
void glGetDoublev(GLenum p, GLdouble *v) { pega(p, v); }
void glGetFloatv(GLenum p, GLfloat *v) { double d[16]; int i, n = pega(p, d); for (i = 0; i < n; i++) v[i] = d[i]; }
void glGetIntegerv(GLenum p, GLint *v) { double d[16]; int i, n = pega(p, d); for (i = 0; i < n; i++) v[i] = (GLint)d[i]; }
GLenum glGetError(void) { return GL_NO_ERROR; }

/* ---------- front e back ---------- */
void glDrawBuffer(GLenum b) {
    inicia(); solta(); g.buffer = b;
    placa_buffer(b == GL_FRONT || b == GL_FRONT_LEFT);
}
static int le_frente;
void glReadBuffer(GLenum b) { le_frente = b == GL_FRONT || b == GL_FRONT_LEFT; }
void glFlush(void) { solta(); placa_apresenta(); }
void glFinish(void) { glFlush(); }
void gl360_troca(void) { solta(); placa_troca(); }        /* chamado pela janela (GHOST) */
void gl360_mostra(void) { solta(); placa_apresenta(); }
void gl360_mudo(int sim) { solta(); mudo = sim; }

/* ---------- texto e imagens: glRasterPos + glBitmap / glDrawPixels viram retangulos ---------- */
static float rx, ry, rz, rcor[4];
static int r_ok;
static int u_alinha = 4, u_linha, u_pula_l, u_pula_p, u_bit_baixo;

void glPixelStorei(GLenum p, GLint v) {
    if (p == GL_UNPACK_ALIGNMENT) { if (v == 1 || v == 2 || v == 4 || v == 8) u_alinha = v; }
    else if (p == GL_UNPACK_ROW_LENGTH) u_linha = v;
    else if (p == GL_UNPACK_SKIP_ROWS) u_pula_l = v;
    else if (p == GL_UNPACK_SKIP_PIXELS) u_pula_p = v;
    else if (p == GL_UNPACK_LSB_FIRST) u_bit_baixo = v;
}
/* onde o ponto cai na janela; fora da area visivel, o texto nao aparece (como no OpenGL) */
static void raster(float x, float y, float z) {
    float c[4]; int k;
    inicia(); prepara_matrizes();
    for (k = 0; k < 4; k++) c[k] = mvp.m[k]*x + mvp.m[4+k]*y + mvp.m[8+k]*z + mvp.m[12+k];
    r_ok = c[3] > 0 && fabsf(c[0]) <= c[3] && fabsf(c[1]) <= c[3] && fabsf(c[2]) <= c[3];
    if (!r_ok) return;
    rx = g.vp[0] + (c[0]/c[3] + 1) * g.vp[2] / 2;
    ry = g.vp[1] + (c[1]/c[3] + 1) * g.vp[3] / 2;
    rz = c[2]/c[3];
    cor_do_vertice(rcor);
}
void glRasterPos2f(GLfloat x, GLfloat y) { raster(x, y, 0); }
void glRasterPos2i(GLint x, GLint y) { raster(x, y, 0); }
void glRasterPos3f(GLfloat x, GLfloat y, GLfloat z) { raster(x, y, z); }
void glRasterPos3fv(const GLfloat *v) { raster(v[0], v[1], v[2]); }

/* retangulo em pixels da janela; nao e cortado pelo viewport, so pelo recorte */
static void bloco(float x0, float y0, float x1, float y1, const float *c, int mistura) {
    PEstado e; PVert *d; int i, r[4] = { 0, 0, TELA_L, TELA_A };
    float xs[6], ys[6];
    if (g.recorte_on ? !cruza(r, g.sc) : !cruza(r, g.vp)) return;
    memset(&e, 0, sizeof e);
    e.vw = TELA_L; e.vh = TELA_A; e.sx = r[0]; e.sy = r[1]; e.sw = r[2]; e.sh = r[3];
    e.testa_z = g.profundidade && g.depth_func != GL_ALWAYS; e.grava_z = g.profundidade && g.depth_mask;
    e.mistura = mistura;
    xs[0] = xs[3] = xs[5] = x0; xs[1] = xs[2] = xs[4] = x1;
    ys[0] = ys[1] = ys[3] = y0; ys[2] = ys[4] = ys[5] = y1;
    d = reserva(&e, P_TRIANGULOS, 6);
    for (i = 0; i < 6; i++) {
        d[i].p[0] = xs[i] * 2 / TELA_L - 1; d[i].p[1] = ys[i] * 2 / TELA_A - 1; d[i].p[2] = rz; d[i].p[3] = 1;
        memcpy(d[i].c, c, 16);
    }
}
void glBitmap(GLsizei l, GLsizei a, GLfloat xo, GLfloat yo, GLfloat xm, GLfloat ym, const GLubyte *bits) {
    if (!r_ok) return;
    if (bits && l > 0 && a > 0 && modo_render == GL_RENDER) {
        int linha_ = u_linha ? u_linha : l;
        int passo = ((linha_ + 7) / 8 + u_alinha - 1) / u_alinha * u_alinha;
        int x0 = (int)floorf(rx - xo + 0.001f), y0 = (int)floorf(ry - yo + 0.001f), x, y, ini;
        for (y = 0; y < a; y++) {
            const GLubyte *s = bits + (y + u_pula_l) * passo;
            for (x = 0, ini = -1; x <= l; x++) {
                int b = x + u_pula_p;
                int aceso = x < l && (s[b/8] & (u_bit_baixo ? 1 << (b%8) : 128 >> (b%8)));
                if (aceso && ini < 0) ini = x;
                if (!aceso && ini >= 0) { bloco(x0 + ini, y0 + y, x0 + x, y0 + y + 1, rcor, M_OPACO); ini = -1; }
            }
        }
    }
    rx += xm; ry += ym;
}
void glPixelZoom(GLfloat x, GLfloat y) { inicia(); g.zoom_x = x; g.zoom_y = y; }
void glPixelTransferi(GLenum p, GLint v) { (void)p; (void)v; }
void glDrawPixels(GLsizei l, GLsizei a, GLenum formato, GLenum tipo, const void *pixels) {
    int n = formato == GL_RGB ? 3 : 4, x, y, ini;
    int linha_ = u_linha ? u_linha : l;
    int passo = (linha_ * n + u_alinha - 1) / u_alinha * u_alinha;
    if (!r_ok || !pixels || tipo != GL_UNSIGNED_BYTE || modo_render != GL_RENDER) return;
    if (formato != GL_RGB && formato != GL_RGBA && formato != GL_ABGR_EXT) return;
    for (y = 0; y < a; y++) {
        const GLubyte *s = (const GLubyte *)pixels + (y + u_pula_l) * passo + u_pula_p * n;
        for (x = 1, ini = 0; x <= l; x++) {
            const GLubyte *p = s + ini * n; float c[4];
            if (x < l && !memcmp(p, s + x * n, n)) continue;      /* junta pixels iguais */
            if (formato == GL_ABGR_EXT) { c[0] = p[3]/255.f; c[1] = p[2]/255.f; c[2] = p[1]/255.f; c[3] = p[0]/255.f; }
            else { c[0] = p[0]/255.f; c[1] = p[1]/255.f; c[2] = p[2]/255.f; c[3] = n == 4 ? p[3]/255.f : 1; }
            if (!(g.mistura_on && c[3] == 0))
                bloco(rx + ini * g.zoom_x, ry + y * g.zoom_y, rx + x * g.zoom_x, ry + (y+1) * g.zoom_y, c,
                      g.mistura_on ? M_ALFA : M_OPACO);
            ini = x;
        }
    }
}
/* ler a tela: os menus guardam o que esta atras deles para por de volta ao fechar */
void glReadPixels(GLint x, GLint y, GLsizei l, GLsizei a, GLenum formato, GLenum tipo, GLvoid *p) {
    int n = formato == GL_RGBA || formato == GL_ABGR_EXT ? 4 : (formato == GL_RGB ? 3 : 1);
    int b = tipo == GL_FLOAT || tipo == GL_UNSIGNED_INT ? 4 : 1;
    if (l <= 0 || a <= 0) return;
    if (formato == GL_RGBA && tipo == GL_UNSIGNED_BYTE) { solta(); placa_le(le_frente, x, y, l, a, p); }
    else memset(p, 0, (size_t)l * a * n * b);              /* profundidade e afins: ainda nao */
}
/* ainda sem texturas */
static GLuint proxima_textura = 1;
void glGenTextures(GLsizei n, GLuint *t) { while (n-- > 0) *t++ = proxima_textura++; }
void glGenTexturesEXT(GLsizei n, GLuint *t) { glGenTextures(n, t); }
void glDeleteTexturesEXT(GLsizei n, const GLuint *t) { (void)n; (void)t; }
void glBindTexture(GLenum a, GLuint t) { (void)a; (void)t; }
void glBindTextureEXT(GLenum a, GLuint t) { (void)a; (void)t; }
void glTexImage2D(GLenum a, GLint b, GLint c, GLsizei d, GLsizei e, GLint f, GLenum gg, GLenum h, const GLvoid *i)
{ (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)gg; (void)h; (void)i; }
void glTexSubImage2D(GLenum a, GLint b, GLint c, GLint d, GLsizei e, GLsizei f, GLenum gg, GLenum h, const GLvoid *i)
{ (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)gg; (void)h; (void)i; }
void glTexParameteri(GLenum a, GLenum b, GLint c) { (void)a; (void)b; (void)c; }
void glTexEnvf(GLenum a, GLenum b, GLfloat c) { (void)a; (void)b; (void)c; }
void glTexEnvi(GLenum a, GLenum b, GLint c) { (void)a; (void)b; (void)c; }
void glTexGeni(GLenum a, GLenum b, GLint c) { (void)a; (void)b; (void)c; }
void glTexCoord2f(GLfloat s, GLfloat t) { (void)s; (void)t; }
void glTexCoord2fv(const GLfloat *v) { (void)v; }
void glLineStipple(GLint f, GLushort p) { (void)f; (void)p; }
void glPolygonStipple(const GLubyte *m) { (void)m; }
void glLogicOp(GLenum o) { (void)o; }
void glCallLists(GLsizei n, GLenum t, const GLvoid *l) { (void)n; (void)t; (void)l; }

/* ---------- selecao ---------- */
void glSelectBuffer(GLsizei n, GLuint *b) { sel_buf = b; sel_cap = n; }
GLint glRenderMode(GLenum m) {
    int r = 0;
    solta();
    if (modo_render == GL_SELECT) { grava_acerto(); r = sel_estourou ? -1 : sel_hits; }
    modo_render = m;
    if (m == GL_SELECT) { sel_n = sel_hits = n_nomes = sel_estourou = acertou = 0; sel_min = 1; sel_max = 0; }
    return r;
}
void glInitNames(void) { if (modo_render == GL_SELECT) { grava_acerto(); n_nomes = 0; } }
void glPushName(GLuint n) { if (modo_render == GL_SELECT && n_nomes < 64) { grava_acerto(); nomes[n_nomes++] = n; } }
void glPopName(void) { if (modo_render == GL_SELECT && n_nomes > 0) { grava_acerto(); n_nomes--; } }
void glLoadName(GLuint n) { if (modo_render == GL_SELECT && n_nomes > 0) { grava_acerto(); nomes[n_nomes-1] = n; } }

/* ---------- GLU ---------- */
static struct quadrica { GLenum estilo; } quadrica_unica;
GLUquadric *gluNewQuadric(void) { quadrica_unica.estilo = GLU_FILL; return (GLUquadric *)&quadrica_unica; }
void gluDeleteQuadric(GLUquadric *q) { (void)q; }
void gluQuadricDrawStyle(GLUquadric *q, GLenum e) { ((struct quadrica *)q)->estilo = e; }
#define GRAUS 0.017453292519943f
static void ponto_disco(double r, float a) { vertice((float)r * sinf(a * GRAUS), (float)r * cosf(a * GRAUS), 0); }
void gluPartialDisk(GLUquadric *q, GLdouble dentro_, GLdouble fora, GLint fatias, GLint aneis, GLdouble inicio, GLdouble volta) {
    int i, contorno = ((struct quadrica *)q)->estilo == GLU_SILHOUETTE || ((struct quadrica *)q)->estilo == GLU_LINE;
    (void)aneis;
    if (fatias < 2) return;
    if (volta > 360) volta = 360;
    if (volta < -360) volta = -360;
    if (contorno) {
        double r = fora;
        for (i = 0; i < 2; i++, r = dentro_) {
            int k; if (r <= 0) continue;
            glBegin(GL_LINE_STRIP);
            for (k = 0; k <= fatias; k++) ponto_disco(r, inicio + volta * k / fatias);
            glEnd();
        }
        return;
    }
    for (i = 0; i < fatias; i++) {
        float a = inicio + volta * i / fatias, b = inicio + volta * (i+1) / fatias;
        glBegin(GL_POLYGON);
        ponto_disco(fora, a); ponto_disco(fora, b);
        if (dentro_ > 0) { ponto_disco(dentro_, b); ponto_disco(dentro_, a); } else ponto_disco(0, a);
        glEnd();
    }
}
void gluDisk(GLUquadric *q, GLdouble d, GLdouble f, GLint fatias, GLint aneis) { gluPartialDisk(q, d, f, fatias, aneis, 0, 360); }
static void superficie(float r0, float z0, float r1, float z1, int fatias, float n0z, float n1z) {
    int i;
    glBegin(GL_QUAD_STRIP);
    for (i = 0; i <= fatias; i++) {
        float a = 360.f * i / fatias * GRAUS, s = sinf(a), c = cosf(a), h0 = sqrtf(1 - n0z*n0z), h1 = sqrtf(1 - n1z*n1z);
        normal(s*h0, c*h0, n0z); vertice(s*r0, c*r0, z0);
        normal(s*h1, c*h1, n1z); vertice(s*r1, c*r1, z1);
    }
    glEnd();
}
void gluCylinder(GLUquadric *q, GLdouble base, GLdouble cima, GLdouble altura, GLint fatias, GLint pilhas) {
    GLenum antes = g.poli; (void)pilhas;
    if (((struct quadrica *)q)->estilo != GLU_FILL) g.poli = GL_LINE;
    superficie(base, 0, cima, altura, fatias, 0, 0);
    g.poli = antes;
}
void gluSphere(GLUquadric *q, GLdouble r, GLint fatias, GLint pilhas) {
    GLenum antes = g.poli; int i;
    if (((struct quadrica *)q)->estilo != GLU_FILL) g.poli = GL_LINE;
    for (i = 0; i < pilhas; i++) {
        float a = (-90 + 180.f * i / pilhas) * GRAUS, b = (-90 + 180.f * (i+1) / pilhas) * GRAUS;
        superficie(r * cosf(a), r * sinf(a), r * cosf(b), r * sinf(b), fatias, sinf(a), sinf(b));
    }
    g.poli = antes;
}
static int inverte(const double *m, double *r) {
    double a[4][8]; int i, j, k;
    for (i = 0; i < 4; i++) for (j = 0; j < 8; j++) a[i][j] = j < 4 ? m[j*4+i] : (j - 4 == i);
    for (i = 0; i < 4; i++) {
        int p = i; for (k = i+1; k < 4; k++) if (fabs(a[k][i]) > fabs(a[p][i])) p = k;
        if (a[p][i] == 0) return 0;
        for (j = 0; j < 8; j++) { double t = a[i][j]; a[i][j] = a[p][j]; a[p][j] = t; }
        for (j = 7; j >= 0; j--) a[i][j] /= a[i][i];
        for (k = 0; k < 4; k++) if (k != i) { double f = a[k][i]; for (j = 0; j < 8; j++) a[k][j] -= f * a[i][j]; }
    }
    for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) r[j*4+i] = a[i][j+4];
    return 1;
}
GLint gluUnProject(GLdouble x, GLdouble y, GLdouble z, const GLdouble *mv, const GLdouble *pr, const GLint *vp,
                   GLdouble *ox, GLdouble *oy, GLdouble *oz) {
    double m[16], inv[16], e[4], s[4]; int i, j, k;
    for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) { m[i*4+j] = 0; for (k = 0; k < 4; k++) m[i*4+j] += pr[k*4+j] * mv[i*4+k]; }
    if (!inverte(m, inv)) return GL_FALSE;
    e[0] = (x - vp[0]) * 2 / vp[2] - 1; e[1] = (y - vp[1]) * 2 / vp[3] - 1; e[2] = 2*z - 1; e[3] = 1;
    for (i = 0; i < 4; i++) s[i] = inv[i]*e[0] + inv[4+i]*e[1] + inv[8+i]*e[2] + inv[12+i]*e[3];
    if (s[3] == 0) return GL_FALSE;
    *ox = s[0]/s[3]; *oy = s[1]/s[3]; *oz = s[2]/s[3];
    return GL_TRUE;
}
GLint gluScaleImage(GLenum formato, GLsizei li, GLsizei ai, GLenum ti, const void *in_, GLsizei lo, GLsizei ao, GLenum to, GLvoid *out) {
    int n = formato == GL_RGB ? 3 : (formato == GL_LUMINANCE || formato == GL_ALPHA ? 1 : 4), x, y;
    if (ti != GL_UNSIGNED_BYTE || to != GL_UNSIGNED_BYTE) return GLU_INVALID_ENUM;
    for (y = 0; y < ao; y++) for (x = 0; x < lo; x++)
        memcpy((char *)out + (y*lo + x) * n, (const char *)in_ + ((y*ai/ao)*li + x*li/lo) * n, n);
    return 0;
}
GLint gluBuild2DMipmaps(GLenum a, GLint b, GLsizei c, GLsizei d, GLenum e, GLenum f, const void *p)
{ (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)p; return 0; }
