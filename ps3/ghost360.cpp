/* A "janela" do Blender no Xbox 360: uma tela 1280x720 e o controle fazendo papel de mouse e teclado. */
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#ifdef PLACA_PS3
#include <sys/time.h>
#endif
#include "GHOST_System.h"
#include "GHOST_Window.h"
#include "GHOST_WindowManager.h"
#include "GHOST_TimerManager.h"
#include "GHOST_EventCursor.h"
#include "GHOST_EventButton.h"
#include "GHOST_EventKey.h"
#include "placa.h"

extern "C" void gl360_troca(void);
extern "C" void gl360_mostra(void);
extern "C" void gl360_mudo(int);

static void poe_na_frente(GHOST_IWindow* j, bool frente);

class Janela360 : public GHOST_Window
{
public:
	Janela360(const STR_String& titulo, GHOST_TWindowState estado, bool estereo)
		: GHOST_Window(titulo, 0, 0, TELA_L, TELA_A, estado, GHOST_kDrawingContextTypeNone, estereo), m_titulo(titulo)
	{ setDrawingContextType(GHOST_kDrawingContextTypeOpenGL); }
	virtual bool getValid() const { return true; }
	virtual void setTitle(const STR_String& t) { m_titulo = t; }
	virtual void getTitle(STR_String& t) const { t = m_titulo; }
	virtual void getWindowBounds(GHOST_Rect& r) const { getClientBounds(r); }
	virtual void getClientBounds(GHOST_Rect& r) const { r.m_l = 0; r.m_t = 0; r.m_r = TELA_L; r.m_b = TELA_A; }
	virtual GHOST_TSuccess setClientWidth(GHOST_TUns32) { return GHOST_kFailure; }
	virtual GHOST_TSuccess setClientHeight(GHOST_TUns32) { return GHOST_kFailure; }
	virtual GHOST_TSuccess setClientSize(GHOST_TUns32, GHOST_TUns32) { return GHOST_kFailure; }
	virtual void screenToClient(GHOST_TInt32 ix, GHOST_TInt32 iy, GHOST_TInt32& ox, GHOST_TInt32& oy) const { ox = ix; oy = iy; }
	virtual void clientToScreen(GHOST_TInt32 ix, GHOST_TInt32 iy, GHOST_TInt32& ox, GHOST_TInt32& oy) const { ox = ix; oy = iy; }
	virtual GHOST_TWindowState getState() const { return GHOST_kWindowStateNormal; }
	virtual GHOST_TSuccess setState(GHOST_TWindowState) { return GHOST_kSuccess; }
	virtual GHOST_TSuccess setOrder(GHOST_TWindowOrder o);
	virtual GHOST_TSuccess swapBuffers();
	virtual GHOST_TSuccess activateDrawingContext();
	virtual GHOST_TSuccess invalidate() { return GHOST_kSuccess; }
protected:
	virtual GHOST_TSuccess installDrawingContext(GHOST_TDrawingContextType) { return GHOST_kSuccess; }
	virtual GHOST_TSuccess removeDrawingContext() { return GHOST_kSuccess; }
	virtual GHOST_TSuccess setWindowCursorVisibility(bool) { return GHOST_kSuccess; }
	virtual GHOST_TSuccess setWindowCursorShape(GHOST_TStandardCursor) { return GHOST_kSuccess; }
	virtual GHOST_TSuccess setWindowCustomCursorShape(GHOST_TUns8[16][2], GHOST_TUns8[16][2], int, int) { return GHOST_kSuccess; }
	STR_String m_titulo;
};

GHOST_TSuccess Janela360::setOrder(GHOST_TWindowOrder o)
{ poe_na_frente(this, o == GHOST_kWindowOrderTop); return GHOST_kSuccess; }

static const GHOST_IWindow *na_frente = 0, *desenhando = 0;
static void confere_coberta() { gl360_mudo(desenhando && desenhando != na_frente); }
GHOST_TSuccess Janela360::swapBuffers() { if (this == na_frente) gl360_troca(); return GHOST_kSuccess; }
GHOST_TSuccess Janela360::activateDrawingContext() { desenhando = this; confere_coberta(); return GHOST_kSuccess; }

static float zona(float v) { return v > 0.22f ? (v - 0.22f) / 0.78f : (v < -0.22f ? (v + 0.22f) / 0.78f : 0.0f); }

class Sistema360 : public GHOST_System
{
public:
	Sistema360() : m_janela(0), m_principal(0), m_x(TELA_L / 2), m_y(TELA_A / 2), m_antes(0), m_rato(0), m_mods(0), m_ultimo(0)
	{ memset(&m_c, 0, sizeof m_c); memset(m_repete, 0, sizeof m_repete); }
	GHOST_TSuccess liga() { return init(); }

	/* O getMilliSeconds original usa clock(), que no 360 nao anda. Sem tempo passando, o cursor nao se mexe. */
	virtual GHOST_TUns64 getMilliSeconds() const
	{
#ifdef PLACA_PS3
		struct timeval t;
		gettimeofday(&t, 0);
		return (GHOST_TUns64)t.tv_sec * 1000 + t.tv_usec / 1000;
#else
		struct timespec t;
		clock_gettime(CLOCK_MONOTONIC, &t);
		return (GHOST_TUns64)t.tv_sec * 1000 + t.tv_nsec / 1000000;
#endif
	}
	virtual GHOST_TUns8 getNumDisplays() const { return 1; }
	virtual void getMainDisplayDimensions(GHOST_TUns32& l, GHOST_TUns32& a) const { l = TELA_L; a = TELA_A; }
	virtual GHOST_IWindow* createWindow(const STR_String& titulo, GHOST_TInt32, GHOST_TInt32, GHOST_TUns32, GHOST_TUns32,
		GHOST_TWindowState estado, GHOST_TDrawingContextType, const bool estereo)
	{
		/* a tela e uma so: a janela mais nova (a do render) cobre a principal */
		Janela360* j = new Janela360(titulo, estado, estereo);
		m_windowManager->addWindow(j);
		if (!m_principal) m_principal = j;
		mostra_janela(j);
		return j;
	}
	virtual GHOST_TSuccess disposeWindow(GHOST_IWindow* j)
	{
		const bool era_principal = j == m_principal, era_da_frente = j == m_janela;
		GHOST_TSuccess r = GHOST_System::disposeWindow(j);
		if (era_principal) m_principal = 0;
		if (desenhando == j) desenhando = 0;
		if (era_da_frente) { m_janela = 0; if (m_principal) mostra_janela(m_principal); }
		return r;
	}
	void mostra_janela(Janela360* j)
	{
		m_janela = j;
		na_frente = j;
		confere_coberta();
		m_windowManager->setActiveWindow(j);
		evento(GHOST_kEventWindowActivate);
		evento(GHOST_kEventWindowSize);
		evento(GHOST_kEventWindowUpdate);
	}
	void ordem(Janela360* j, bool frente)
	{
		if (!frente) { if (j != m_janela || j == m_principal) return; j = m_principal; }
		if (j && j != m_janela) mostra_janela(j);
	}
	virtual GHOST_TSuccess getCursorPosition(GHOST_TInt32& x, GHOST_TInt32& y) const
	{ atualiza(); x = (GHOST_TInt32)m_x; y = (GHOST_TInt32)m_y; return GHOST_kSuccess; }
	virtual GHOST_TSuccess setCursorPosition(GHOST_TInt32 x, GHOST_TInt32 y) const
	{ const_cast<Sistema360*>(this)->m_x = x; const_cast<Sistema360*>(this)->m_y = y; placa_cursor(x, y); return GHOST_kSuccess; }
	virtual GHOST_TSuccess getModifierKeys(GHOST_ModifierKeys& k) const
	{ k.set(GHOST_kModifierKeyLeftShift, (m_antes & B_L3) != 0);
#ifdef PLACA_PS3
	  if (m_mods & 1) k.set(GHOST_kModifierKeyLeftShift, true);
	  k.set(GHOST_kModifierKeyLeftControl, (m_mods & 2) != 0);
	  k.set(GHOST_kModifierKeyLeftAlt, (m_mods & 4) != 0);
#endif
	  return GHOST_kSuccess; }
	virtual GHOST_TSuccess getButtons(GHOST_Buttons& b) const
	{
		atualiza();
		b.set(GHOST_kButtonMaskLeft, (m_antes & B_A) != 0 || (m_rato & 1) != 0);
		b.set(GHOST_kButtonMaskMiddle, (m_antes & B_LB) != 0 || (m_rato & 4) != 0);
		b.set(GHOST_kButtonMaskRight, (m_antes & B_X) != 0 || (m_rato & 2) != 0);
		return GHOST_kSuccess;
	}
	/* Ao arrastar um controle deslizante, o Blender fica num laco perguntando botao e posicao sem
	   processar eventos (no PC quem responde e o servidor grafico). Entao a pergunta tambem le o controle. */
	void atualiza() const
	{
		Sistema360* s = const_cast<Sistema360*>(this);
		if (getMilliSeconds() - s->m_ultimo >= 8) s->le_controle();
		else placa_dorme(1);
	}
	virtual bool processEvents(bool espera)
	{
		bool houve = false;
		for (;;) {
			houve = le_controle();
			if (getTimerManager()->fireTimers(getMilliSeconds())) houve = true;
			if (getEventManager()->getNumEvents()) houve = true;
			if (houve || !espera) break;
			gl360_mostra();                   /* parado: garante que a tela esta em dia */
			placa_dorme(8);
		}
		return houve;
	}

private:
	Janela360 *m_janela, *m_principal;
	float m_x, m_y;
	unsigned m_antes;
	unsigned m_rato, m_mods;
	GHOST_TUns64 m_ultimo, m_repete[8];
	PControle m_c;

	void evento(GHOST_TEventType t) { pushEvent(new GHOST_Event(getMilliSeconds(), t, m_janela)); }
	void tecla(GHOST_TKey k, bool baixou, char letra = 0)
	{ pushEvent(new GHOST_EventKey(getMilliSeconds(), baixou ? GHOST_kEventKeyDown : GHOST_kEventKeyUp, m_janela, k, baixou ? letra : 0)); }
	void clique(GHOST_TButtonMask m, bool baixou)
	{ pushEvent(new GHOST_EventButton(getMilliSeconds(), baixou ? GHOST_kEventButtonDown : GHOST_kEventButtonUp, m_janela, m)); }
	/* direcao segurada: repete a tecla (primeiro um toque, depois continuo) */
	bool repete(int i, bool segurando, GHOST_TKey k, int intervalo)
	{
		GHOST_TUns64 agora = getMilliSeconds();
		if (!segurando) { m_repete[i] = 0; return false; }
		if (agora < m_repete[i]) return false;
		m_repete[i] = agora + (m_repete[i] ? intervalo : 250);
		tecla(k, true); tecla(k, false);
		return true;
	}
	bool le_controle()
	{
		static const struct { unsigned bit; GHOST_TKey tecla; char letra; } teclas[] = {
			{ B_B, GHOST_kKeyEsc, 0 },     { B_Y, GHOST_kKeySpace, ' ' },  { B_RB, GHOST_kKeyG, 'g' },
			{ B_START, GHOST_kKeyF12, 0 }, { B_CIMA, GHOST_kKeyTab, 0 },   { B_BAIXO, GHOST_kKeyA, 'a' },
			{ B_ESQ, GHOST_kKeyR, 'r' },   { B_DIR, GHOST_kKeyS, 's' },    { B_L3, GHOST_kKeyLeftShift, 0 },
			{ B_R3, GHOST_kKeyZ, 'z' } };
		if (!m_janela) return false;
		GHOST_TUns64 agora = getMilliSeconds();
		float dt = m_ultimo ? (agora - m_ultimo) / 1000.0f : 0.016f;
		m_ultimo = agora;
		if (dt > 0.05f) dt = 0.05f;
		placa_controle(&m_c);
		unsigned b = m_c.botoes, mudou = b ^ m_antes;
		bool houve = false;
		if ((b & (B_BACK | B_START)) == (B_BACK | B_START)) exit_programa();

		float ax = zona(m_c.rx), ay = zona(m_c.ry);
		if (ax || ay) {                       /* analogico direito: cursor, mais rapido quanto mais inclinado */
			float v = 900.0f * sqrtf(ax * ax + ay * ay) * dt;
			m_x += ax * v; m_y -= ay * v;
			if (m_x < 0) m_x = 0;
			if (m_x > TELA_L - 1) m_x = TELA_L - 1;
			if (m_y < 0) m_y = 0;
			if (m_y > TELA_A - 1) m_y = TELA_A - 1;
			pushEvent(new GHOST_EventCursor(agora, GHOST_kEventCursorMove, m_janela, (GHOST_TInt32)m_x, (GHOST_TInt32)m_y));
			placa_cursor((int)m_x, (int)m_y);
			gl360_mostra();
			houve = true;
		}
		m_antes = b;
		if (mudou & B_A) clique(GHOST_kButtonMaskLeft, (b & B_A) != 0), houve = true;
		if (mudou & B_X) clique(GHOST_kButtonMaskRight, (b & B_X) != 0), houve = true;
		if (mudou & B_LB) clique(GHOST_kButtonMaskMiddle, (b & B_LB) != 0), houve = true;
		for (unsigned i = 0; i < sizeof teclas / sizeof teclas[0]; i++)
			if (mudou & teclas[i].bit) tecla(teclas[i].tecla, (b & teclas[i].bit) != 0, teclas[i].letra), houve = true;

		/* analogico esquerdo: girar a vista (numpad 4 6 8 2); gatilhos: zoom */
		float ex = zona(m_c.lx), ey = zona(m_c.ly);
		houve |= repete(0, ex < -0.3f, GHOST_kKeyNumpad4, 80);
		houve |= repete(1, ex > 0.3f, GHOST_kKeyNumpad6, 80);
		houve |= repete(2, ey > 0.3f, GHOST_kKeyNumpad8, 80);
		houve |= repete(3, ey < -0.3f, GHOST_kKeyNumpad2, 80);
		houve |= repete(4, m_c.rt > 0.3f, GHOST_kKeyNumpadPlus, 120);
		houve |= repete(5, m_c.lt > 0.3f, GHOST_kKeyNumpadMinus, 120);
#ifdef PLACA_PS3
		houve |= le_rato_e_teclado(agora);
#endif
		return houve;
	}
#ifdef PLACA_PS3
	bool le_rato_e_teclado(GHOST_TUns64 agora)
	{
		bool houve = false;
		PRato r; placa_rato(&r);
		PTeclas t; placa_teclado(&t);
		if (r.dx || r.dy) {
			m_x += r.dx; m_y += r.dy;
			if (m_x < 0) m_x = 0;
			if (m_x > TELA_L - 1) m_x = TELA_L - 1;
			if (m_y < 0) m_y = 0;
			if (m_y > TELA_A - 1) m_y = TELA_A - 1;
			pushEvent(new GHOST_EventCursor(agora, GHOST_kEventCursorMove, m_janela, (GHOST_TInt32)m_x, (GHOST_TInt32)m_y));
			placa_cursor((int)m_x, (int)m_y);
			gl360_mostra();
			houve = true;
		}
		/* modificadores antes das letras e dos cliques */
		unsigned mudou = t.mods ^ m_mods;
		m_mods = t.mods;
		if (mudou & 1) tecla(GHOST_kKeyLeftShift, (t.mods & 1) != 0), houve = true;
		if (mudou & 2) tecla(GHOST_kKeyLeftControl, (t.mods & 2) != 0), houve = true;
		if (mudou & 4) tecla(GHOST_kKeyLeftAlt, (t.mods & 4) != 0), houve = true;
		mudou = r.botoes ^ m_rato;
		m_rato = r.botoes;
		if (mudou & 1) clique(GHOST_kButtonMaskLeft, (m_rato & 1) != 0), houve = true;
		if (mudou & 2) clique(GHOST_kButtonMaskRight, (m_rato & 2) != 0), houve = true;
		if (mudou & 4) clique(GHOST_kButtonMaskMiddle, (m_rato & 4) != 0), houve = true;
		if (r.roda) {                                   /* rodinha: zoom */
			GHOST_TKey k = r.roda > 0 ? GHOST_kKeyNumpadPlus : GHOST_kKeyNumpadMinus;
			tecla(k, true); tecla(k, false); houve = true;
		}
		for (int i = 0; i < t.n; i++) houve |= digita(t.codigo[i]);
		return houve;
	}
	/* codigo do PS3: 0x8000 = tecla sem letra (numero USB), 0x4000 = teclado numerico, senao o caractere */
	bool digita(unsigned c)
	{
		unsigned v = c & 0xff;
		GHOST_TKey k = GHOST_kKeyUnknown;
		char letra = 0;
		if (c & 0x8000) {
			if (v >= 0x3A && v <= 0x45) k = (GHOST_TKey)(GHOST_kKeyF1 + (v - 0x3A));
			else if (v >= 0x59 && v <= 0x61) k = (GHOST_TKey)(GHOST_kKeyNumpad1 + (v - 0x59));
			else switch (v) {
				case 0x28: k = GHOST_kKeyEnter; break;      case 0x29: k = GHOST_kKeyEsc; break;
				case 0x2A: k = GHOST_kKeyBackSpace; break;  case 0x2B: k = GHOST_kKeyTab; break;
				case 0x49: k = GHOST_kKeyInsert; break;     case 0x4A: k = GHOST_kKeyHome; break;
				case 0x4B: k = GHOST_kKeyUpPage; break;     case 0x4C: k = GHOST_kKeyDelete; break;
				case 0x4D: k = GHOST_kKeyEnd; break;        case 0x4E: k = GHOST_kKeyDownPage; break;
				case 0x4F: k = GHOST_kKeyRightArrow; break; case 0x50: k = GHOST_kKeyLeftArrow; break;
				case 0x51: k = GHOST_kKeyDownArrow; break;  case 0x52: k = GHOST_kKeyUpArrow; break;
				case 0x54: k = GHOST_kKeyNumpadSlash; break; case 0x55: k = GHOST_kKeyNumpadAsterisk; break;
				case 0x56: k = GHOST_kKeyNumpadMinus; break; case 0x57: k = GHOST_kKeyNumpadPlus; break;
				case 0x58: k = GHOST_kKeyNumpadEnter; break; case 0x62: k = GHOST_kKeyNumpad0; break;
				case 0x63: k = GHOST_kKeyNumpadPeriod; break;
			}
		} else if (c & 0x4000) {
			if (v >= '0' && v <= '9') k = (GHOST_TKey)(GHOST_kKeyNumpad0 + (v - '0'));
			else if (v == '+') k = GHOST_kKeyNumpadPlus;
			else if (v == '-') k = GHOST_kKeyNumpadMinus;
			else if (v == '*') k = GHOST_kKeyNumpadAsterisk;
			else if (v == '/') k = GHOST_kKeyNumpadSlash;
			else if (v == '.') k = GHOST_kKeyNumpadPeriod;
			else if (v == 10 || v == 13) k = GHOST_kKeyNumpadEnter;
		} else {
			letra = (char)v;
			if (v >= 'a' && v <= 'z') k = (GHOST_TKey)(GHOST_kKeyA + (v - 'a'));
			else if (v >= 'A' && v <= 'Z') k = (GHOST_TKey)(GHOST_kKeyA + (v - 'A'));
			else if (v >= '0' && v <= '9') k = (GHOST_TKey)(GHOST_kKey0 + (v - '0'));
			else switch (v) {
				case ' ': k = GHOST_kKeySpace; break;       case 10: case 13: k = GHOST_kKeyEnter; break;
				case 27: k = GHOST_kKeyEsc; break;          case 8: k = GHOST_kKeyBackSpace; break;
				case 9: k = GHOST_kKeyTab; break;           case 127: k = GHOST_kKeyDelete; break;
				case ',': k = GHOST_kKeyComma; break;       case '.': k = GHOST_kKeyPeriod; break;
				case '-': k = GHOST_kKeyMinus; break;       case '=': k = GHOST_kKeyEqual; break;
				case '/': k = GHOST_kKeySlash; break;       case ';': k = GHOST_kKeySemicolon; break;
				case '[': k = GHOST_kKeyLeftBracket; break; case ']': k = GHOST_kKeyRightBracket; break;
				case '`': k = GHOST_kKeyAccentGrave; break;
			}
		}
		if (k == GHOST_kKeyUnknown && !letra) return false;
		tecla(k, true, letra); tecla(k, false);
		return true;
	}
#endif
	void exit_programa() { placa_log("saindo (Back + Start)"); ::exit(0); }
};

GHOST_ISystem* GHOST_ISystem::m_system = 0;

static void poe_na_frente(GHOST_IWindow* j, bool frente)
{
	Sistema360* s = static_cast<Sistema360*>(GHOST_ISystem::getSystem());
	if (s) s->ordem(static_cast<Janela360*>(j), frente);
}

GHOST_TSuccess GHOST_ISystem::createSystem()
{
	if (m_system) return GHOST_kFailure;
	Sistema360 *s = new Sistema360();
	m_system = s;
	return s->liga();
}
GHOST_TSuccess GHOST_ISystem::disposeSystem()
{
	if (!m_system) return GHOST_kFailure;
	delete m_system;
	m_system = 0;
	return GHOST_kSuccess;
}
GHOST_ISystem* GHOST_ISystem::getSystem() { return m_system; }
