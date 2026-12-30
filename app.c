/* SPDX-License-Identifier: MPL-2.0 */
/* GARDENIA — the FM-1's panel and screen around the engine (dsp/).
 *
 *   HOME   the flower, and FM, FOLD, LOW PASS, MORPH on K1..K4; HOME again: the other part (A <-> B)
 *   SEL    OSC 1 -> OSC 2 -> MIXER -> FILTER        ENV   FM -> FILTER -> AMP
 *   LFO    1 -> 2 -> 3        EDIT  VOICE -> MATRIX -> PROGRAM        FX    DRIVE and FX 1 -> FX 2
 *   ARP    its page; there again: HOLD              SEQ   its page; there again: the next slot
 *   REC    the keys go into the sequence (SEQ a rest); REC ends it    PLAY  the sequencers start, stop
 *   GLO    SETUP -> TUNING    SAVE  the WRITE page; there again: does what K4 says
 *   SELECT every row of every page; K1..K4 the row's values; PRESETS the sounds; ALGORITHM the MACRO (on MATRIX: the row)
 *   OCT- OCT+  the keys' octave; both: back to 0.
 * Part of the unity build, after the platform: gfx.c and announce.c are in scope. */
#include <stddef.h>
#include "fastmath.h"
#include "gardenia.h"

#define SET_MAGIC 0x314E4447u            /* "GDN1" */
#define BANK_MAGIC 0x314B4243u           /* "CBK1" */
#define BANK_N 9
#define NBANKS 6
#define NUSER (BANK_N * NBANKS)
#define NPROG (CO_PRESETS + NUSER)

typedef struct {
    uint32_t magic;
    uint16_t size, prog;
    co_global_t glob;
    uint8_t usb_host;
    int8_t octave;
    uint8_t rsv[2];
    co_prog_t edit;
} settings_t;
typedef struct { uint32_t magic; uint32_t count; co_prog_t p[BANK_N]; } bank_t;
typedef char bank_fits[sizeof(bank_t) <= PLAT_STORE_MAX ? 1 : -1];
static settings_t set;
static bank_t banks[NBANKS];
static co_prog_t cur, loaded;
static uint8_t backup_hold;

/* ---------------------------------------------------------------------------------- the pages --- */
/* a cell: a part's value (0..NP-1), a program's (C_G + G_*), or one of these */
enum { C_G = 128, C_XSRC = 170, C_XDST, C_XAMT, C_XROW, C_SLEN, C_MIDI = 180, C_VCRV, C_ACRV, C_VOX, C_OCTV, C_USB, C_AHZ, C_ACENT,
       C_SYS, C_ROOT, C_EDO, C_WSLOT = 200, C_WCUR, C_WCHR, C_WACT, C_NO = 255 };
#define GG(x) (C_G + (x))
#define NO4 {C_NO, C_NO, C_NO, C_NO}
#define ENVR(e) {{(e), (e) + 1, (e) + 2, (e) + 3}, {(e) + 4, (e) + 5, (e) + 6, (e) + 7}}
#define LFOR(e) {{(e), (e) + 1, (e) + 2, (e) + 3}, {(e) + 4, (e) + 5, (e) + 6, (e) + 7}}
enum { PG_HOME, PG_OSC1, PG_OSC2, PG_MIX, PG_FILT, PG_E1, PG_E2, PG_E3, PG_L1, PG_L2, PG_L3, PG_VOICE, PG_MTX, PG_PROG, PG_FX1, PG_FX2,
       PG_ARP, PG_SEQ, PG_SETUP, PG_TUNE, PG_WRITE, NPG };
static const struct { const char *name; uint8_t c[3][4]; } PAGE[NPG] = {
    [PG_HOME] = {"HOME", {{P_FM, P_FOLD, P_LPF, GG(G_MORPH)}}},
    [PG_OSC1] = {"OSC 1", {{P_WAVE1, P_FM, P_FOLD, P_OCT1}, {P_SEMI1, P_SYNC, P_SMOOTH, P_KT1}}},
    [PG_OSC2] = {"OSC 2", {{P_WAVE2, P_HARM, P_FINE, P_OCT2}, {P_HZ, P_KT2, C_NO, C_NO}}},
    [PG_MIX] = {"MIXER", {{P_L1, P_L2, P_LN, P_AMP}, {P_PAN, P_SPREAD, C_NO, C_NO}}},
    [PG_FILT] = {"FILTER", {{P_HPF, P_HRES, P_LPF, P_LRES}, {P_ENVH, P_ENVL, P_TRKH, P_TRKL}, {P_FFM, P_FFSRC, P_FFDST, C_NO}}},
    [PG_E1] = {"FM ENVELOPE", {{P_E1, P_E1 + 1, P_E1 + 2, P_E1 + 3}, {P_FMENV, P_E1 + 4, P_E1 + 5, C_NO}, {P_E1 + 6, P_E1 + 7, C_NO, C_NO}}},
    [PG_E2] = {"FILTER ENVELOPE", {{P_E2, P_E2 + 1, P_E2 + 2, P_E2 + 3}, {P_ENVH, P_ENVL, P_E2 + 4, P_E2 + 5}, {P_E2 + 6, P_E2 + 7, C_NO, C_NO}}},
    [PG_E3] = {"AMP ENVELOPE", ENVR(P_E3)},
    [PG_L1] = {"LFO 1", LFOR(P_LF1)}, [PG_L2] = {"LFO 2", LFOR(P_LF2)}, [PG_L3] = {"LFO 3", LFOR(P_LF3)},
    [PG_VOICE] = {"VOICE", {{P_VMODE, P_UNISON, P_UDET, P_GLIDE}, {P_BEND, C_NO, C_NO, C_NO}}},
    [PG_MTX] = {"MATRIX", {{C_XROW, C_XSRC, C_XDST, C_XAMT}}},
    [PG_PROG] = {"PROGRAM", {{GG(G_MODE), GG(G_MORPH), GG(G_SPLIT), GG(G_VOICESA)}, {GG(G_MACRO), GG(G_BPM2), C_NO, C_NO}}},
    [PG_FX1] = {"DRIVE + FX 1", {{GG(G_DRIVE), GG(G_POST), C_NO, C_NO}, {GG(G_T1), GG(G_TIME1), GG(G_PAR1), GG(G_WET1)}, {GG(G_SYN1), C_NO, C_NO, C_NO}}},
    [PG_FX2] = {"FX 2", {{GG(G_T2), GG(G_TIME2), GG(G_PAR2), GG(G_WET2)}, {GG(G_SYN2), C_NO, C_NO, C_NO}}},
    [PG_ARP] = {"ARPEGGIATOR", {{P_ARP, P_AMODE, P_AOCT, P_ADIV}, {P_AGATE, P_ASWING, P_AHOLD, GG(G_BPM2)}}},
    [PG_SEQ] = {"SEQUENCER", {{P_SLOT, C_SLEN, P_ADIV, P_AGATE}, {P_ASWING, GG(G_BPM2), C_NO, C_NO}}},
    [PG_SETUP] = {"SETUP", {{C_MIDI, C_VCRV, C_ACRV, C_VOX}, {C_OCTV, C_USB, C_NO, C_NO}}},
    [PG_TUNE] = {"TUNING", {{C_AHZ, C_ACENT, C_SYS, C_ROOT}}},
    [PG_WRITE] = {"WRITE", {{C_WSLOT, C_WCUR, C_WCHR, C_WACT}}},
};
static int page_rows(int p)
{
    int r = 1;
    while (r < 3 && (PAGE[p].c[r][0] | PAGE[p].c[r][1]) != 0) r++;
    return r;
}

static struct {
    int pg, row, part, xrow;
    int l_sel, l_env, l_lfo, l_edit;     /* where each button was last */
    int w_slot, w_cur, w_act;
    int rec, rec_n;                      /* writing the sequence, its steps so far */
    char msg[2][28];
    uint32_t msg_until, keys, btn, prog_turned, meter_t;
    uint8_t prs[NKEYS], redraw;
    int pending;
    float spin;
} ui;

/* ----------------------------------------------------------------------------------- the engine --- */
static volatile int pc_req = -1;
#define CCQ 64u
static volatile uint16_t ccq[CCQ];
static volatile uint32_t ccq_w, ccq_r;
/* the part shown takes these CCs, in the value's own range; and sends them (USB) as a knob turns */
static const uint8_t CCMAP[][2] = {
    {14, P_WAVE1}, {15, P_FM}, {16, P_FMENV}, {17, P_FOLD}, {18, P_SEMI1}, {19, P_SYNC}, {20, P_WAVE2}, {21, P_HARM}, {22, P_FINE}, {23, P_HZ},
    {24, P_L1}, {25, P_L2}, {26, P_LN}, {27, P_HPF}, {28, P_HRES}, {74, P_LPF}, {71, P_LRES}, {29, P_FFM}, {30, P_ENVH}, {31, P_ENVL},
    {34, P_E1}, {35, P_E1 + 1}, {36, P_E1 + 2}, {37, P_E1 + 3}, {39, P_E2}, {40, P_E2 + 1}, {41, P_E2 + 2}, {42, P_E2 + 3},
    {73, P_E3}, {75, P_E3 + 1}, {79, P_E3 + 2}, {72, P_E3 + 3}, {76, P_LF1}, {77, P_LF1 + 2}, {78, P_LF2}, {80, P_LF2 + 2}, {81, P_LF3}, {82, P_LF3 + 2},
    {7, P_AMP}, {10, P_PAN}, {5, P_GLIDE}, {94, P_UDET}, {12, GG(G_MORPH)}, {13, GG(G_MACRO)}, {83, GG(G_DRIVE)}, {84, GG(G_POST)},
    {85, GG(G_TIME1)}, {86, GG(G_PAR1)}, {93, GG(G_WET1)}, {87, GG(G_TIME2)}, {88, GG(G_PAR2)}, {91, GG(G_WET2)},
};
#define NCC ((int)(sizeof CCMAP / sizeof CCMAP[0]))

static int part_channel(uint32_t ch)
{
    const co_meter_t *m = co_meter();
    int lo = m->mpe_lower, up = m->mpe_upper, c = (int)ch;
    if (set.glob.midi >= 1 && set.glob.midi <= 16) return c == set.glob.midi - 1;
    if (set.glob.midi == CO_MIDI_MPE) return !((lo > 0 && c >= 1 && c <= lo) || (up > 0 && c >= 15 - up && c <= 14));
    return 1;
}
static void midi_in(void)                /* audio interrupt */
{
    uint32_t pkt;
    int port, i;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = (pkt >> 24) & 0x7Fu;
        if (st == 0xF8u || st == 0xFAu || st == 0xFCu) { co_clock_isr((int)st); continue; }
        if (st < 0x80u || st >= 0xF0u) continue;
        if ((st & 0xF0u) == 0xC0u) { if (part_channel(st & 15u)) pc_req = (int)d1; continue; }
        if ((st & 0xF0u) == 0xB0u && part_channel(st & 15u) && !(set.glob.midi == CO_MIDI_MPE && (d1 == 74u || d1 == 87u)))
            for (i = 0; i < NCC; i++)
                if (CCMAP[i][0] == d1 && ccq_w - ccq_r < CCQ) { ccq[ccq_w % CCQ] = (uint16_t)((uint32_t)i << 8 | d2); ccq_w++; }
        co_midi_isr((int)st, (int)d1, (int)d2);
    }
    if (plat_usb_lost())
        co_midi_isr(0xB0 | (set.glob.midi >= 1 && set.glob.midi <= 16 ? set.glob.midi - 1 : 0), 123, 0);
}
static float out_l[APP_BLOCK], out_r[APP_BLOCK];
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    static float gn;
    float g = (float)master_q12 * (7000000.0f / 4096.0f);
    uint32_t i;
    midi_in();
    co_render(out_l, out_r, n);
    for (i = 0; i < n; i++) {
        gn += (g - gn) * 0.004f;
        lr[2 * i] = (int32_t)(fm_tanhf(out_l[i] * 0.9f) * gn);
        lr[2 * i + 1] = (int32_t)(fm_tanhf(out_r[i] * 0.9f) * gn);
    }
}
void app_panic(void) { co_panic(); }
void app_overload(void) { co_shed(); }

/* ------------------------------------------------------------------------------- sounds, the setup --- */
static int same(const void *a, const void *b, uint32_t n)
{
    const uint8_t *x = a, *y = b;
    while (n--) if (*x++ != *y++) return 0;
    return 1;
}
static int user_empty(int u) { return !banks[u / BANK_N].p[u % BANK_N].name[0]; }
static void prog_get(int n, co_prog_t *p)
{
    if (n < CO_PRESETS) co_preset(n, p);
    else if (user_empty(n - CO_PRESETS)) co_prog_init(p);
    else { *p = banks[(n - CO_PRESETS) / BANK_N].p[(n - CO_PRESETS) % BANK_N]; co_prog_clamp(p); }
}
static void changed(void) { co_set_prog(&cur); ui.redraw = 1; }
static void load_prog(int n)
{
    set.prog = (uint16_t)n;
    prog_get(n, &cur);
    loaded = cur;
    if (cur.g[G_MODE] == MD_SINGLE) ui.part = 0;
    ui.rec = 0;
    changed();
}
static void settings_defaults(void)
{
    memset(&set, 0, sizeof set);
    set.magic = SET_MAGIC;
    set.size = sizeof set;
    set.glob.a_hz100 = 44000;
    set.glob.edo = 12;
    set.glob.vel_curve = set.glob.at_curve = 2;
    set.glob.voices = CO_VOICES;
    co_preset(0, &set.edit);
}
static int settings_ok(void)
{
    const co_global_t *g = &set.glob;
    return set.magic == SET_MAGIC && set.size == sizeof set && g->a_hz100 >= 30000 && g->a_hz100 <= 50099 && g->system < NTS && g->edo >= 5 &&
           g->edo <= 72 && g->root < 12 && g->vel_curve <= 6 && g->at_curve <= 5 && g->midi <= CO_MIDI_MPE && set.usb_host <= 1 && g->voices >= 2 &&
           g->voices <= CO_VOICES && set.octave >= -3 && set.octave <= 3 && set.prog < NPROG;
}
static void store_load(void)
{
    int b;
    for (b = 0; b < NBANKS; b++)
        if (plat_store_load(OBJ_BANK0 + (uint32_t)b, &banks[b], sizeof banks[b]) != (int)sizeof banks[b] || banks[b].magic != BANK_MAGIC || banks[b].count != BANK_N) {
            memset(&banks[b], 0, sizeof banks[b]);
            banks[b].magic = BANK_MAGIC;
            banks[b].count = BANK_N;
        }
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) != (int)sizeof set || !settings_ok()) settings_defaults();
    co_prog_clamp(&set.edit);
    co_set_global(&set.glob);
    prog_get(set.prog, &loaded);
    cur = set.edit;
    changed();
}
void app_init(void)
{
    co_init();
    store_load();
    plat_cpu2_set(1);
    if (set.usb_host) plat_usb_host(1);
}

/* -------------------------------------------------------------------------------------- the cells --- */
static void cat(char *d, const char *s) { while (*d) d++; while (*s) *d++ = *s++; *d = 0; }
static void num(int v, char *b)
{
    char t[12];
    int n = 0;
    if (v < 0) { *b++ = '-'; v = -v; }
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n) *b++ = t[--n];
    *b = 0;
}
static void prog_text(int n, char *b)
{
    int u = n >= CO_PRESETS;
    if (u) n -= CO_PRESETS;
    b[0] = u ? 'U' : 'P'; b[1] = (char)('0' + n / 10); b[2] = (char)('0' + n % 10); b[3] = 0;
}
static void name_text(const co_prog_t *p, char *b)
{
    int i;
    for (i = 0; i < 10; i++) b[i] = p->name[i];
    for (b[i] = 0; i > 0 && (b[i - 1] == ' ' || !b[i - 1]); i--) b[i - 1] = 0;
    if (!b[0]) cat(b, "--");
}
static void prog_name(int n, char *b)
{
    static co_prog_t p;
    b[0] = 0;
    if (n >= CO_PRESETS && user_empty(n - CO_PRESETS)) { cat(b, "EMPTY"); return; }
    prog_get(n, &p);
    name_text(&p, b);
}

static co_part_t *pt(void) { return &cur.part[ui.part]; }
static const co_pdef_t EXTRA[] = {
    {"SOURCE", "SOURCE", 0, NSRC - 1, 0, 0, 0}, {"TO", "TO", 0, NDEST - 1, 0, 0, 0}, {"AMOUNT", "AMOUNT", -99, 99, 0, U_BIP, 0}, {"ROW", "ROW", 1, CO_MTX_ROWS, 1, U_ONE, 0},
    {"STEPS", "STEPS", 0, CO_SEQ_STEPS, 0, U_ONE, 0}};
static const co_pdef_t GLOB[] = {
    {"MIDI", "MIDI", 0, CO_MIDI_MPE, 0, 0, 0}, {"VEL", "VELOCITY CURVE", 0, 6, 0, 0, 0}, {"TOUCH", "TOUCH CURVE", 0, 5, 0, 0, 0}, {"VOICES", "VOICES", 2, CO_VOICES, 0, U_ONE, 0},
    {"OCTAVE", "OCTAVE", -3, 3, 0, U_BIP, 0}, {"USB", "USB", 0, 1, 0, 0, 0}, {"A HZ", "A HERTZ", 300, 500, 0, U_ONE, 0}, {".01", "HUNDREDTHS", 0, 99, 0, U_ONE, 0},
    {"SYSTEM", "SYSTEM", 0, NTS - 1, 0, 0, 0}, {"ROOT", "ROOT", 0, 11, 0, 0, 0}, {"STEPS", "STEPS", 5, 72, 0, U_ONE, 0}};
static const co_pdef_t WR[] = {{"SLOT", "SLOT", 0, NUSER - 1, 0, 0, 0}, {"PLACE", "PLACE", 0, 9, 0, 0, 0}, {"LETTER", "LETTER", 0, 41, 0, 0, 0}, {"DO", "DO", 0, 4, 0, 0, 0}};
static const char LETTERS[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-+./";
static const char *const ACT[5] = {"WRITE", "INIT", "REVERT", "A > B", "SETUP"};

static int cell_id(int pg, int r, int k)
{
    int c = PAGE[pg].c[r][k];
    return c == C_ROOT && set.glob.system == TS_EQUAL ? C_EDO : c;
}
static const co_pdef_t *cell_def(int c)
{
    if (c < NP) return &CO_P[c];
    if (c >= C_G && c < C_G + NG) return &CO_G[c - C_G];
    if (c >= C_XSRC && c <= C_SLEN) return &EXTRA[c - C_XSRC];
    if (c >= C_MIDI && c <= C_EDO) return &GLOB[c - C_MIDI];
    if (c >= C_WSLOT && c <= C_WACT) return &WR[c - C_WSLOT];
    return 0;
}
static int cell_get(int c)
{
    int i;
    if (c < NP) return pt()->v[c];
    if (c >= C_G && c < C_G + NG) return cur.g[c - C_G];
    switch (c) {
    case C_XSRC: return pt()->x[ui.xrow].src;
    case C_XDST: return pt()->x[ui.xrow].dst;
    case C_XAMT: return pt()->x[ui.xrow].amt;
    case C_XROW: return ui.xrow + 1;
    case C_SLEN: return pt()->len[pt()->v[P_SLOT]];
    case C_MIDI: return set.glob.midi;
    case C_VCRV: return set.glob.vel_curve;
    case C_ACRV: return set.glob.at_curve;
    case C_VOX: return set.glob.voices;
    case C_OCTV: return set.octave;
    case C_USB: return set.usb_host;
    case C_AHZ: return set.glob.a_hz100 / 100;
    case C_ACENT: return set.glob.a_hz100 % 100;
    case C_SYS: return set.glob.system;
    case C_ROOT: return set.glob.root;
    case C_EDO: return set.glob.edo;
    case C_WSLOT: return ui.w_slot;
    case C_WCUR: return ui.w_cur;
    case C_WCHR: for (i = 0; i < 41; i++) if (LETTERS[i] == cur.name[ui.w_cur]) return i; return 0;
    case C_WACT: return ui.w_act;
    default: return 0;
    }
}
static void keys_off(void);
static void cell_set(int c, int v)
{
    const co_pdef_t *d = cell_def(c);
    if (!d) return;
    v = clamp(v, d->lo, d->hi);
    if (c < NP) { pt()->v[c] = (int8_t)v; changed(); return; }
    if (c >= C_G && c < C_G + NG) { cur.g[c - C_G] = (uint8_t)v; changed(); return; }
    switch (c) {
    case C_XSRC: pt()->x[ui.xrow].src = (uint8_t)v; break;
    case C_XDST: {
        int old = pt()->x[ui.xrow].dst, s = v < old ? -1 : 1;
        while (!co_dst_ok(v)) { v += s; if (v < 0 || v >= NDEST) { v = old; break; } }
        pt()->x[ui.xrow].dst = (uint8_t)v;
        break;
    }
    case C_XAMT: pt()->x[ui.xrow].amt = (int8_t)v; break;
    case C_XROW: ui.xrow = v - 1; ui.redraw = 1; return;
    case C_SLEN: pt()->len[pt()->v[P_SLOT]] = (uint8_t)v; break;
    case C_MIDI: set.glob.midi = (uint8_t)v; break;
    case C_VCRV: set.glob.vel_curve = (uint8_t)v; break;
    case C_ACRV: set.glob.at_curve = (uint8_t)v; break;
    case C_VOX: set.glob.voices = (uint8_t)v; break;
    case C_OCTV: keys_off(); set.octave = (int8_t)v; break;
    case C_USB: set.usb_host = (uint8_t)v; plat_usb_host(v); break;
    case C_AHZ: set.glob.a_hz100 = (uint16_t)(v * 100 + set.glob.a_hz100 % 100); break;
    case C_ACENT: set.glob.a_hz100 = (uint16_t)(set.glob.a_hz100 / 100 * 100 + v); break;
    case C_SYS: set.glob.system = (uint8_t)v; break;
    case C_ROOT: set.glob.root = (uint8_t)v; break;
    case C_EDO: set.glob.edo = (uint8_t)v; break;
    case C_WSLOT: ui.w_slot = v; break;
    case C_WCUR: ui.w_cur = v; break;
    case C_WCHR: cur.name[ui.w_cur] = LETTERS[v > 40 ? 40 : v]; break;
    case C_WACT: ui.w_act = v; break;
    default: return;
    }
    if (c >= C_MIDI && c <= C_EDO) co_set_global(&set.glob);
    changed();
}
static void cell_text(int c, int v, char *t)
{
    static const char *const PC[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B"};
    static const char *const SY[NTS] = {"EQUAL", "WERCK", "MEANT", "KIRNB", "VALLOT"};
    const co_pdef_t *d = cell_def(c);
    t[0] = 0;
    if (!d) return;
    switch (c) {
    case C_XSRC: cat(t, co_src_name(v)); return;
    case C_XDST: co_dst_name(v, t); return;
    case C_MIDI: if (!v) cat(t, "OMNI"); else if (v == CO_MIDI_MPE) cat(t, "MPE"); else num(v, t); return;
    case C_VCRV: case C_ACRV: if (v == 6) cat(t, "FULL"); else num(v + 1, t); return;
    case C_USB: cat(t, v ? "HOST" : "DEVICE"); return;
    case C_SYS: cat(t, SY[v]); return;
    case C_ROOT: cat(t, PC[v]); return;
    case C_WSLOT: prog_text(CO_PRESETS + v, t); return;
    case C_WCUR: num(v + 1, t); return;
    case C_WCHR: t[0] = v ? LETTERS[v > 40 ? 40 : v] : '_'; t[1] = 0; return;
    case C_WACT: cat(t, ACT[v]); return;
    default: break;
    }
    if ((c == GG(G_TIME1) || c == GG(G_TIME2))) {
        int k = c == GG(G_TIME2), ty = cur.g[k ? G_T2 : G_T1];
        if (ty >= FX_DLY1 && !cur.g[k ? G_SYN2 : G_SYN1]) { num((int)(fx_time_ms(ty, (float)v) + 0.5f), t); cat(t, "ms"); return; }
    }
    co_text(d, v, t);
}
static void cc_out(int c)
{
    int i;
    for (i = 0; i < NCC; i++)
        if (CCMAP[i][1] == c) {
            const co_pdef_t *d = cell_def(c);
            uint32_t ch = set.glob.midi >= 1 && set.glob.midi <= 16 ? set.glob.midi - 1u : 0u;
            uint32_t v = (uint32_t)((cell_get(c) - d->lo) * 127 / (d->hi - d->lo));
            plat_midi_send(0x0Bu | (0xB0u | ch) << 8 | (uint32_t)CCMAP[i][0] << 16 | v << 24, TO_USB);
        }
}

/* ------------------------------------------------------------------------------------------ input --- */
void app_say(const char *a, const char *b)
{
    int i;
    char t[64];
    for (i = 0; i < 27 && a && a[i]; i++) ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 27 && b && b[i]; i++) ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1300u;
    ui.redraw = 1;
    if (ann_on()) { t[0] = 0; cat(t, ui.msg[0]); cat(t, " "); cat(t, ui.msg[1]); ann_say(t, 0, ANN_NOW); }
}
static void go(int pg, int row)
{
    ui.pg = pg;
    ui.row = row < page_rows(pg) ? row : 0;
    if (pg >= PG_OSC1 && pg <= PG_FILT) ui.l_sel = pg;
    if (pg >= PG_E1 && pg <= PG_E3) ui.l_env = pg;
    if (pg >= PG_L1 && pg <= PG_L3) ui.l_lfo = pg;
    if (pg >= PG_VOICE && pg <= PG_PROG) ui.l_edit = pg;
    if (pg == PG_WRITE && set.prog >= CO_PRESETS) ui.w_slot = set.prog - CO_PRESETS;
    ui.msg_until = 0;
    ui.redraw = 1;
    if (ann_on()) ann_say(PAGE[pg].name, 0, ANN_NOW);
}
static void cycle(int lo, int hi, int last) { go(ui.pg >= lo && ui.pg <= hi ? (ui.pg == hi ? lo : ui.pg + 1) : last ? last : lo, 0); }
static int note_of(uint32_t k)            /* key 0 is F3 (53) */
{
    int n = 53 + (int)k + (set.glob.system == TS_EQUAL ? set.glob.edo : 12) * set.octave;
    return n < 0 ? 0 : n > 127 ? 127 : n;
}
static void keys_off(void)
{
    uint32_t k;
    for (k = 0; k < NKEYS; k++) if (ui.keys >> k & 1u) co_note_off(note_of(k));
    ui.keys = 0;
}
static void rec_step(int key)             /* a key, or -1 a rest */
{
    int s = pt()->v[P_SLOT];
    char t[8];
    pt()->seq[s][ui.rec_n++] = (int8_t)key;
    pt()->len[s] = (uint8_t)ui.rec_n;
    changed();
    num(ui.rec_n, t);
    if (ui.rec_n >= CO_SEQ_STEPS) { ui.rec = 0; app_say("SEQUENCE", "FULL"); }
    else app_say(key < 0 ? "REST" : "STEP", t);
}
static void do_write(void)
{
    char t[8];
    int r = 0;
    if (backup_hold) { app_say("NOT SAVED", "backup running"); return; }
    if (ui.w_act == 0) {
        int b = ui.w_slot / BANK_N;
        if (!cur.name[0]) cur.name[0] = ' ';
        banks[b].p[ui.w_slot % BANK_N] = cur;
        r = plat_store_save(OBJ_BANK0 + (uint32_t)b, &banks[b], sizeof banks[b]);
        if (!r) {
            set.prog = (uint16_t)(CO_PRESETS + ui.w_slot);
            set.edit = loaded = cur;
            r = plat_store_save(OBJ_SETTINGS, &set, sizeof set);
            prog_text(set.prog, t);
            if (!r) app_say("WRITTEN", t);
        }
    } else if (ui.w_act == 1) {
        co_prog_init(&cur); ui.part = 0; changed(); app_say("INIT", "a new sound");
    } else if (ui.w_act == 2) {
        cur = loaded; changed(); app_say("REVERT", "as loaded");
    } else if (ui.w_act == 3) {
        cur.part[1] = cur.part[0]; changed(); app_say("PART A", "copied to B");
    } else {
        set.edit = cur;
        r = plat_store_save(OBJ_SETTINGS, &set, sizeof set);
        if (!r) app_say("SAVED", "for power-on");
    }
    if (r) app_say("NOT SAVED", r == -9 ? "flash unknown" : "store full");
}
static void button(uint32_t k, uint32_t btn)
{
    switch (k) {
    case B_HOME:
        if (ui.pg == PG_HOME) { ui.part ^= 1; app_say("PART", ui.part ? "B" : "A"); }
        else go(PG_HOME, 0);
        break;
    case B_SEL: cycle(PG_OSC1, PG_FILT, ui.l_sel); break;
    case B_ENV: cycle(PG_E1, PG_E3, ui.l_env); break;
    case B_LFO: cycle(PG_L1, PG_L3, ui.l_lfo); break;
    case B_EDIT: cycle(PG_VOICE, PG_PROG, ui.l_edit); break;
    case B_FX: cycle(PG_FX1, PG_FX2, 0); break;
    case B_GLO: cycle(PG_SETUP, PG_TUNE, 0); break;
    case B_ARP:
        if (ui.pg == PG_ARP) { cell_set(P_AHOLD, !pt()->v[P_AHOLD]); app_say("ARP HOLD", pt()->v[P_AHOLD] ? "ON" : "OFF"); }
        else go(PG_ARP, 0);
        break;
    case B_SEQ:
        if (ui.rec) rec_step(-1);
        else if (ui.pg == PG_SEQ) cell_set(P_SLOT, (pt()->v[P_SLOT] + 1) % CO_SEQ_SLOTS);
        else go(PG_SEQ, 0);
        break;
    case B_REC:
        ui.rec = !ui.rec;
        if (ui.rec) {
            if (co_meter()->play) co_play();
            ui.rec_n = 0; pt()->len[pt()->v[P_SLOT]] = 0; changed(); go(PG_SEQ, 0); app_say("PLAY THE KEYS", "SEQ rests");
        } else app_say("SEQUENCE", "DONE");
        break;
    case B_PLAY: ui.rec = 0; co_play(); break;
    case B_SAVE: if (ui.pg == PG_WRITE) do_write(); else go(PG_WRITE, 0); break;
    case B_OCTDN: case B_OCTUP: {
        char t[8];
        cell_set(C_OCTV, btn >> (k == B_OCTDN ? B_OCTUP : B_OCTDN) & 1u ? 0 : set.octave + (k == B_OCTDN ? -1 : 1));
        cell_text(C_OCTV, set.octave, t);
        app_say("OCTAVE", t);
        break;
    }
    default: break;
    }
}
static void turn_cell(int c, int32_t e)
{
    const co_pdef_t *d = cell_def(c);
    char t[24];
    if (!d) return;
    if (c == C_WCHR || c == C_WACT) cell_set(c, (cell_get(c) + (int)e % (d->hi + 1) + d->hi + 1) % (d->hi + 1));
    else cell_set(c, cell_get(c) + (int)e);
    cell_text(c, cell_get(c), t);
    app_say(d->full, t);
    cc_out(c);
}
static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k, now = plat_ms();
    int32_t e;
    char t[24], n[16];
    touch_poll();
    keys = touch_keys();
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        int nt = note_of(k);
        if ((keys & bit) && !(ui.keys & bit)) {
            uint32_t v = touch_vel(k);
            ui.prs[k] = 0;
            co_note_on(nt, (int)v);
            if (ui.rec) rec_step(nt);
            plat_midi_send(0x09u | 0x90u << 8 | (uint32_t)nt << 16 | v << 24, TO_USB);
        } else if (!(keys & bit) && (ui.keys & bit)) {
            co_note_off(nt);
            plat_midi_send(0x08u | 0x80u << 8 | (uint32_t)nt << 16, TO_USB);
        } else if ((keys & bit) && touch_pressure(k) != ui.prs[k]) {
            ui.prs[k] = touch_pressure(k);
            co_pressure(nt, ui.prs[k]);
            plat_midi_send(0x0Au | 0xA0u << 8 | (uint32_t)nt << 16 | (uint32_t)ui.prs[k] << 24, TO_USB);
        }
    }
    if (keys != ui.keys || btn != ui.btn) ui.redraw = 1;
    ui.keys = keys;
    for (k = 0; k < NB; k++) if ((btn >> k & 1u) && !(ui.btn >> k & 1u)) button(k, btn);
    ui.btn = btn;
    for (k = 0; k < NE; k++) {
        if ((e = plat_enc((int)k)) == 0) continue;
        if (k == EN_SELECT) {
            int p = ui.pg, r = ui.row;
            for (; e > 0; e--) if (++r >= page_rows(p)) { r = 0; p = (p + 1) % NPG; }
            for (; e < 0; e++) if (--r < 0) { p = (p + NPG - 1) % NPG; r = page_rows(p) - 1; }
            go(p, r);
        } else if (k == EN_PRESET) {
            ui.pending = (((ui.pending >= 0 ? ui.pending : set.prog) + (int)e) % NPROG + NPROG) % NPROG;
            ui.prog_turned = now;
            prog_text(ui.pending, t);
            prog_name(ui.pending, n);
            app_say(t, n);
        } else if (k == EN_ALGO) {
            turn_cell(ui.pg == PG_MTX ? C_XROW : GG(G_MACRO), e);
        } else {
            turn_cell(cell_id(ui.pg, ui.row, (int)(k - EN_K1)), e);
        }
    }
    while (ccq_r != ccq_w) {
        uint16_t q = ccq[ccq_r % CCQ];
        int c = CCMAP[q >> 8][1];
        const co_pdef_t *d = cell_def(c);
        ccq_r++;
        cell_set(c, d->lo + ((q & 127) * (d->hi - d->lo) + 63) / 127);
    }
    if (pc_req >= 0) { int p = pc_req; pc_req = -1; if (p < NPROG) load_prog(p); }
    if (ui.pending >= 0 && now - ui.prog_turned >= 250u) { load_prog(ui.pending); ui.pending = -1; }
    {
        const co_meter_t *m = co_meter();
        uint32_t lit = 0, kl = 0;
        int p = ui.pg;
        if (p == PG_HOME) lit |= 1u << B_HOME;
        if (p >= PG_OSC1 && p <= PG_FILT) lit |= 1u << B_SEL;
        if (p >= PG_E1 && p <= PG_E3) lit |= 1u << B_ENV;
        if (p >= PG_L1 && p <= PG_L3) lit |= 1u << B_LFO;
        if (p >= PG_VOICE && p <= PG_PROG) lit |= 1u << B_EDIT;
        if (p == PG_FX1 || p == PG_FX2) lit |= 1u << B_FX;
        if (p == PG_SETUP || p == PG_TUNE) lit |= 1u << B_GLO;
        if (p == PG_SEQ) lit |= 1u << B_SEQ;
        if (p == PG_ARP || cur.part[0].v[P_ARP] || (cur.g[G_MODE] && cur.part[1].v[P_ARP])) lit |= 1u << B_ARP;
        if (p == PG_WRITE || !same(&cur, &loaded, sizeof cur)) lit |= 1u << B_SAVE;
        if (ui.rec) lit |= 1u << B_REC;
        if (m->play) lit |= LED_PLAY_GREEN;
        for (k = 0; k < NKEYS; k++) { int nt = note_of(k); if (m->sounding[nt >> 5] >> (nt & 31) & 1u) kl |= 1u << k; }
        plat_glow(1);
        plat_leds(lit, kl);
    }
}
void app_input_only(void) { input(); }

/* ---------------------------------------------------------------------------------------- drawing --- */
/* a night garden: near-black green, petals in rose (OSC 1) and gold (OSC 2), text in cream */
#define C_BG RGB(9, 18, 15)
#define C_PAN RGB(20, 36, 30)
#define G_LINE RGB(40, 66, 55)
#define G_DIM RGB(112, 138, 122)
#define C_CREAM RGB(244, 236, 218)
#define C_ROSE RGB(246, 134, 160)
#define C_ROSED RGB(140, 70, 92)
#define C_GOLD RGB(238, 188, 92)
#define C_GOLDD RGB(136, 104, 50)

static void text_c(int32_t cx, int32_t y, const felucca_font_t *f, const char *s, uint16_t c) { cv_text(cx - text_w(f, s) / 2, y, f, s, c); }
static void thick(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c) { cv_line(x0, y0, x1, y1, c); cv_line(x0, y0 + 1, x1, y1 + 1, c); }

/* a wave bent round into a flower: its height the petal's length, n petals */
static void flower(int32_t cx, int32_t cy, float r0, float amp, float n, float wave, float harm, float fold, float spin, uint16_t c)
{
    int i;
    int32_t px = 0, py = 0;
    for (i = 0; i <= 180; i++) {
        float a = (float)i / 180.0f, v = co_shape(a * n, wave, harm, fold), r = r0 + amp * v;
        int32_t x = cx + (int32_t)(r * fm_sin_turns(a + spin)), y = cy - (int32_t)(r * fm_sin_turns(a + spin + 0.25f));
        if (i) cv_line(px, py, x, y, c);
        px = x; py = y;
    }
}
static void wave_line(int32_t x, int32_t y, int32_t w, int32_t h, float wave, float harm, float fold, uint16_t c)
{
    int32_t i, py = 0;
    cv_rect(x, y + h / 2, w, 1, G_LINE);
    for (i = 0; i < w; i++) {
        int32_t yy = y + h / 2 - (int32_t)(co_shape((float)i * 2.0f / (float)w, wave, harm, fold) * (float)(h / 2 - 2));
        if (i) thick(x + i - 1, py, x + i, yy, c);
        py = yy;
    }
}
static float env_x(int v) { return 3.0f + 0.42f * (float)v; }
static void draw_env(const int8_t *q, uint16_t c)
{
    float x[6];
    int32_t i, y0 = 116, y[6], ys = 116 - q[2] * 54 / 99;
    x[0] = 14; x[1] = x[0] + 0.3f * env_x(q[4]); x[2] = x[1] + env_x(q[0]); x[3] = x[2] + 0.3f * env_x(q[5]); x[4] = x[3] + env_x(q[1]); x[5] = x[4] + 26;
    y[0] = y[1] = y0; y[2] = y[3] = y0 - 54; y[4] = y[5] = q[6] ? y0 : ys;
    cv_rect(12, y0, 216, 1, G_LINE);
    for (i = 0; i < 5; i++) thick((int32_t)x[i], y[i], (int32_t)x[i + 1], y[i + 1], c);
    thick((int32_t)x[5], y[5], (int32_t)(x[5] + env_x(q[3])), y0, c);
    if (q[6]) cv_text(180, 56, &FONT_XS, "LOOP", C_GOLD);
    if (q[7]) cv_text(180, 72, &FONT_XS, "SLOWER", G_DIM);
}
static void draw_filter(const int8_t *v)
{
    int32_t i, py = 0;
    float h = (float)v[P_HPF], l = (float)v[P_LPF];
    for (i = 0; i < 216; i++) {
        float n = (float)i * (127.0f / 215.0f), a = (h - n) / 12.0f, b = (n - l) / 12.0f, db = 0.0f;
        if (h > 1.0f) db -= 9.0f * fm_log2f(1.0f + fm_exp2f(2.0f * a)) - (float)v[P_HRES] * 0.24f / (1.0f + 14.0f * a * a);
        db -= 12.0f * fm_log2f(1.0f + fm_exp2f(2.0f * b)) - (float)v[P_LRES] * 0.24f / (1.0f + 14.0f * b * b);
        { int32_t y = clamp(84 - (int32_t)(db * 1.2f), 50, 117); if (i) thick(12 + i - 1, py, 12 + i, y, C_ROSE); py = y; }
    }
    cv_rect(12, 118, 216, 1, G_LINE);
}
static void draw_lfo(const int8_t *q)
{
    int32_t x, py = 0;
    for (x = 0; x < 216; x++) {
        int32_t y = 84 - (int32_t)(co_lfo_shape(q, (float)x / 72.0f) * 30.0f);
        if (x) thick(12 + x - 1, py, 12 + x, y, C_GOLD);
        py = y;
    }
    cv_rect(12, 84, 216, 1, G_LINE);
}
static void draw_picture(void)
{
    const co_meter_t *m = co_meter();
    const int8_t *v = pt()->v;
    char t[32], u[24];
    int i;
    switch (ui.pg) {
    case PG_HOME: {
        int on = m->voices > 0, mo = cur.g[G_MODE] == MD_MORPH;
        float fold = on ? m->fold : (float)v[P_FOLD], fm = on ? m->fm : (float)v[P_FM] / 99.0f, w1 = on ? m->w1 : (float)v[P_WAVE1], w2 = on ? m->w2 : (float)v[P_WAVE2];
        flower(120, 112, 44.0f, 6.0f + 0.10f * (float)v[P_L2], 5.0f, w2, (float)v[P_HARM], 0.0f, -ui.spin, C_GOLDD);
        flower(120, 112, 30.0f, 12.0f + 14.0f * fm, 5.0f + (float)(int)(fm * 6.9f), w1, 0.0f, fold, ui.spin, C_ROSE);
        for (i = 0; i < CO_VOICES; i++)    /* the voices: eight seeds round the heart */
            cv_rect(119 + (int32_t)(9.0f * fm_sin_turns((float)i / 8.0f)), 111 - (int32_t)(9.0f * fm_sin_turns((float)i / 8.0f + 0.25f)), 3, 3,
                    i < (int)m->voices ? C_CREAM : i < (int)m->allowed ? G_LINE : C_BG);
        if (mo) {
            int32_t x = 24 + (int32_t)((on ? m->morph : (float)cur.g[G_MORPH] / 99.0f) * 192.0f);
            cv_text(10, 170, &FONT_XS, "A", C_ROSE); cv_text(222, 170, &FONT_XS, "B", C_GOLD);
            cv_rect(24, 176, 192, 1, G_LINE); cv_rect(x - 2, 172, 5, 9, C_CREAM);
        }
        break;
    }
    case PG_OSC1: wave_line(12, 52, 216, 64, (float)v[P_WAVE1], 0.0f, (float)v[P_FOLD], C_ROSE); break;
    case PG_OSC2: wave_line(12, 52, 216, 64, (float)v[P_WAVE2], (float)v[P_HARM], 0.0f, C_GOLD); break;
    case PG_MIX:
        for (i = 0; i < 3; i++) {
            int32_t h = v[P_L1 + i] * 60 / 99, x = 52 + i * 56;
            cv_rect(x, 54, 24, 62, C_PAN);
            cv_rect(x, 116 - h, 24, h, i == 0 ? C_ROSE : i == 1 ? C_GOLD : G_DIM);
            cv_rect(x - 4, 116 - 75 * 60 / 99, 32, 1, C_CREAM);
        }
        break;
    case PG_FILT: draw_filter(v); break;
    case PG_E1: draw_env(v + P_E1, C_ROSE); break;
    case PG_E2: draw_env(v + P_E2, C_GOLD); break;
    case PG_E3: draw_env(v + P_E3, C_CREAM); break;
    case PG_L1: case PG_L2: case PG_L3: draw_lfo(v + P_LF1 + 8 * (ui.pg - PG_L1)); break;
    case PG_VOICE: co_text(&CO_P[P_VMODE], v[P_VMODE], t); text_c(120, 66, &FONT_L, t, C_ROSE); break;
    case PG_MTX: {
        int top = clamp(ui.xrow - 3, 0, CO_MTX_ROWS - 8);
        for (i = 0; i < 8; i++) {
            int r = top + i, a = pt()->x[r].amt;
            int32_t y = 50 + i * 16;
            uint16_t c = r == ui.xrow ? C_CREAM : pt()->x[r].src && pt()->x[r].dst ? G_DIM : G_LINE;
            if (r == ui.xrow) cv_rect(4, y - 1, 232, 16, C_PAN);
            num(r + 1, t); cv_text(8, y, &FONT_XS, t, c);
            cv_text(28, y, &FONT_XS, co_src_name(pt()->x[r].src), r == ui.xrow ? C_ROSE : c);
            co_dst_name(pt()->x[r].dst, u); cv_text(86, y, &FONT_XS, u, r == ui.xrow ? C_GOLD : c);
            t[0] = 0; if (a > 0) cat(t, "+"); num(a, u); cat(t, u); cv_text(232 - text_w(&FONT_XS, t), y, &FONT_XS, t, c);
        }
        break;
    }
    case PG_PROG: {
        co_text(&CO_G[G_MODE], cur.g[G_MODE], t);
        text_c(120, 54, &FONT_L, t, C_ROSE);
        text_c(120, 94, &FONT_XS, cur.g[G_MODE] == MD_MORPH ? "EVERY VOICE BETWEEN A AND B" : cur.g[G_MODE] == MD_DUAL ? "A AND B ON EVERY KEY" :
               cur.g[G_MODE] == MD_SPLIT ? "A BELOW THE KEY, B FROM IT" : "PART A ALONE", G_DIM);
        break;
    }
    case PG_FX1: case PG_FX2: {
        int k = ui.pg == PG_FX2, d = !k && !ui.row;
        co_text(&CO_G[G_T1], cur.g[k ? G_T2 : G_T1], t);
        text_c(120, 62, &FONT_L, d ? "DRIVE" : t, d ? (cur.g[G_DRIVE] ? C_ROSE : G_LINE) : cur.g[k ? G_T2 : G_T1] ? C_GOLD : G_LINE);
        break;
    }
    case PG_ARP: co_text(&CO_P[P_AMODE], v[P_AMODE], t); text_c(120, 62, &FONT_L, v[P_ARP] ? t : "OFF", v[P_ARP] ? C_ROSE : G_LINE); break;
    case PG_SEQ: {
        int s = v[P_SLOT], lo = 127, hi = 0, len = pt()->len[s];
        for (i = 0; i < len; i++) { int k = pt()->seq[s][i]; if (k >= 0) { if (k < lo) lo = k; if (k > hi) hi = k; } }
        for (i = 0; i < CO_SEQ_STEPS; i++) {
            int k = pt()->seq[s][i], now = m->play && i == (m->step[ui.part] + len - 1) % (len ? len : 1);
            int32_t x = 13 + i * 13 + (i / 4) * 2;
            cv_rect(x, 116, 10, 2, i < len ? G_DIM : G_LINE);
            if (i < len && k >= 0) cv_rect(x, 104 - (hi > lo ? (k - lo) * 46 / (hi - lo) : 23), 10, 7, now ? C_CREAM : C_ROSE);
            else if (now) cv_rect(x, 113, 10, 2, C_CREAM);
        }
        if (!len) text_c(120, 74, &FONT_XS, "REC, THEN PLAY KEYS. SEQ IS A REST", G_DIM);
        break;
    }
    case PG_SETUP:
        t[0] = 0; cat(t, "LOAD "); num((int)(m->load * 100.0f + 0.5f), u); cat(t, u); cat(t, "%  "); cat(t, m->cpu2 ? "TWO CORES" : "ONE CORE");
        text_c(120, 60, &FONT_S, t, C_ROSE);
        t[0] = 0; cat(t, "VOICES ALLOWED "); num((int)m->allowed, u); cat(t, u);
        text_c(120, 86, &FONT_XS, t, G_DIM);
        break;
    case PG_TUNE: num(set.glob.a_hz100 / 100, t); cat(t, "."); u[0] = (char)('0' + set.glob.a_hz100 / 10 % 10); u[1] = (char)('0' + set.glob.a_hz100 % 10); u[2] = 0; cat(t, u);
        text_c(120, 60, &FONT_L, t, C_ROSE); text_c(120, 98, &FONT_XS, "A, IN HERTZ", G_DIM); break;
    case PG_WRITE:
        prog_name(CO_PRESETS + ui.w_slot, u); t[0] = 0; cat(t, "IN THE SLOT: "); cat(t, u); text_c(120, 52, &FONT_XS, t, G_DIM);
        for (i = 0; i < 10; i++) {
            char c[2] = {cur.name[i] ? cur.name[i] : ' ', 0};
            text_c(39 + i * 18, 72, &FONT_M, c, C_CREAM);
            cv_rect(32 + i * 18, 102, 14, 2, i == ui.w_cur ? C_ROSE : G_LINE);
        }
        text_c(120, 108, &FONT_XS, "SAVE DOES WHAT K4 SAYS", G_DIM);
        break;
    default: break;
    }
}
static void draw_row(int r, int32_t y, int act)
{
    int k;
    if (act) cv_rect(0, y, 240, 52, C_PAN);
    for (k = 0; k < 4; k++) {
        int c = cell_id(ui.pg, r, k);
        const co_pdef_t *d = cell_def(c);
        const felucca_font_t *f = &FONT_M;
        char t[24];
        const char *s;
        int32_t cx = 30 + 60 * k;
        if (!d) continue;
        cell_text(c, cell_get(c), t);
        for (s = t; *s; s++) if (*s >= 'a' && *s <= 'z') f = &FONT_S;   /* (the big faces have capitals only) */
        if (text_w(f, t) > 58) f = &FONT_S;
        if (text_w(f, t) > 58) f = &FONT_XS;
        if (c == C_XDST && text_w(f, t) > 58) { t[7] = '.'; t[8] = 0; }   /* (in full in the list above) */
        text_c(cx, y + 4, &FONT_XS, d->label, act ? RGB(150, 176, 160) : RGB(84, 108, 96));
        text_c(cx, y + (f == &FONT_M ? 21 : 25), f, t, act ? C_CREAM : G_DIM);
    }
}
static void draw_header(void)
{
    char t[24];
    int n = ui.pending >= 0 ? ui.pending : set.prog;
    prog_text(n, t);
    cv_text(8, 4, &FONT_B, t, C_GOLD);
    if (ui.pending >= 0) prog_name(n, t); else name_text(&cur, t);
    cv_text(46, 4, &FONT_B, t, C_CREAM);
    if (ui.pending < 0 && !same(&cur, &loaded, sizeof cur)) cv_rect(46 + text_w(&FONT_B, t) + 5, 12, 4, 4, C_ROSE);
    if (cur.g[G_MODE] || ui.part) {
        cv_text(206, 4, &FONT_B, "A", ui.part ? G_LINE : C_ROSE);
        cv_text(222, 4, &FONT_B, "B", ui.part ? C_ROSE : G_LINE);
    }
    cv_rect(0, 25, 240, 1, G_LINE);
    if (plat_ms() < ui.msg_until) {
        int32_t x = cv_text(8, 28, &FONT_B, ui.msg[0], G_DIM);
        cv_text((x > 236 ? 236 : x) + 8, 28, &FONT_B, ui.msg[1], C_CREAM);
    } else {
        cv_text(8, 28, &FONT_B, ui.pg == PG_HOME ? "" : PAGE[ui.pg].name, G_DIM);
        if (ui.rec) cv_text(200, 30, &FONT_XS, "REC", C_ROSE);
    }
}
static void draw(void)
{
    uint32_t h;
    int rows = page_rows(ui.pg), base = clamp(ui.row - (ui.row == rows - 1 && rows > 1), 0, rows > 2 ? rows - 2 : 0);
    for (h = 0; h < 2u; h++) {
        cv_begin(240, 120, C_BG);
        cv_oy = -(int32_t)(120u * h);
        cv_y0 = 0;
        cv_y1 = 120;
        draw_header();
        draw_picture();
        if (ui.pg == PG_HOME || ui.pg == PG_MTX) draw_row(0, 188, 1);
        else {
            draw_row(base, 126, base == ui.row);
            if (rows > 1) draw_row(base + 1, 184, base + 1 == ui.row);
        }
        cv_blit(0, 120u * h);
    }
}
void app_ui_init(void)
{
    touch_on(1);
    ui.pending = -1;
    lcd_fill(0, 0, 240, 240, C_BG);
    ui.redraw = 1;
}
void app_frame(void)
{
    static uint32_t lastv;
    const co_meter_t *m = co_meter();
    uint32_t now = plat_ms();
    input();
    if (ann_on() && ann_where()) ann_say(PAGE[ui.pg].name, 0, ANN_NOW);
    ann_tick(now);
    if (ui.msg_until && now >= ui.msg_until) { ui.msg_until = 0; ui.redraw = 1; }
    if (now - ui.meter_t >= 50u) {
        ui.meter_t = now;
        if (ui.pg == PG_HOME && m->voices) { ui.spin += 0.0025f; if (ui.spin >= 1.0f) ui.spin -= 1.0f; ui.redraw = 1; }
        if (m->voices != lastv || ui.pg == PG_SETUP || (ui.pg == PG_SEQ && m->play)) ui.redraw = 1;
        lastv = m->voices;
    }
    if (ui.redraw) { ui.redraw = 0; draw(); }
}

/* backup and restore over USB (fm1-base device/backup.c) */
int app_backup_playing(void) { return 0; }
void app_backup_flush(void) {}
void app_backup_hold(int on) { backup_hold = (uint8_t)on; }
void app_backup_restored(void) { store_load(); }

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "page")) *got = ui.pg;
    else if (!strcmp(what, "row")) *got = ui.row;
    else if (!strcmp(what, "part")) *got = ui.part;
    else if (!strcmp(what, "prog")) *got = set.prog;
    else if (!strcmp(what, "voices")) *got = (int)co_meter()->voices;
    else if (!strcmp(what, "play")) *got = co_meter()->play;
    else if (!strcmp(what, "edited")) *got = !same(&cur, &loaded, sizeof cur);
    else if (!strcmp(what, "octave")) *got = set.octave;
    else if (!strcmp(what, "seqlen")) *got = pt()->len[pt()->v[P_SLOT]];
    else if (!strcmp(what, "xsrc")) *got = pt()->x[ui.xrow].src;
    else if (!strcmp(what, "k1") || !strcmp(what, "k2") || !strcmp(what, "k3") || !strcmp(what, "k4")) *got = cell_get(cell_id(ui.pg, ui.row, what[1] - '1'));
    else return 0;
    return 1;
}
#endif
