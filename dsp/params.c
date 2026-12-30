/* SPDX-License-Identifier: MPL-2.0 */
/* GARDENIA — the one table of values, and how each reads on the panel. */
#include "engine.h"

#define ENVP(n) \
    {"A" n, "ATTACK " n, 0, 99, 0, U_TIME, 1}, {"D" n, "DECAY " n, 0, 99, 60, U_TIME, 1}, \
    {"S" n, "SUSTAIN " n, 0, 99, 99, U_NUM, 1}, {"R" n, "RELEASE " n, 0, 99, 40, U_TIME, 1}, \
    {"DEL" n, "DELAY " n, 0, 99, 0, U_TIME, 0}, {"H" n, "HOLD " n, 0, 99, 0, U_TIME, 0}, \
    {"LOOP" n, "LOOP " n, 0, 1, 0, U_SW, 0}, {"SLOW" n, "SLOWER " n, 0, 1, 0, U_SW, 0}
#define LFOP(n) \
    {"RATE" n, "LFO" n " RATE", 0, 99, 60, U_LRATE, 1}, {"WAVE" n, "LFO" n " WAVE", 0, 100, 20, U_LWAVE, 1}, \
    {"AMP" n, "LFO" n " AMP", 0, 99, 99, U_NUM, 1}, {"DLY" n, "LFO" n " DELAY", 0, 99, 0, U_TIME, 0}, \
    {"BEND" n, "LFO" n " BEND", -99, 99, 0, U_BIP, 1}, {"PHAS" n, "LFO" n " PHASE", 0, 99, 0, U_NUM, 1}, \
    {"MODE" n, "LFO" n " MODE", 0, NLM - 1, 0, U_LMODE, 0}, {"UNI" n, "LFO" n " UNIPOLAR", 0, 1, 0, U_SW, 0}

const co_pdef_t CO_P[NP] = {
    {"OCT", "OSC1 OCTAVE", -1, 2, 0, U_OCT, 0},
    {"WAVE", "OSC1 WAVE", 0, 99, 0, U_WAVE, 1},
    {"SEMI", "OSC1 SEMI", -24, 24, 0, U_BIP, 1},
    {"SYNC", "FLIP SYNC", 0, 1, 0, U_SW, 0},
    {"FM", "THRU-ZERO FM", 0, 99, 0, U_NUM, 1},
    {"FM ENV", "FM ENVELOPE", -99, 99, 0, U_BIP, 1},
    {"SMOOTH", "SMOOTH FM", 0, 1, 0, U_SW, 0},
    {"FOLD", "FOLD", 0, 99, 0, U_NUM, 1},
    {"TRACK", "OSC1 TRACK", 0, 100, 50, U_PCT2, 1},
    {"OCT", "OSC2 OCTAVE", -1, 3, 0, U_OCT, 0},
    {"WAVE", "OSC2 WAVE", 0, 99, 0, U_WAVE, 1},
    {"HARM", "HARMONICS", -99, 99, 0, U_BIP, 1},
    {"FINE", "OSC2 FINE", -99, 99, 0, U_FINE, 1},
    {"HZ", "OSC2 HERTZ", -75, 75, 0, U_HZ, 1},
    {"TRACK", "OSC2 TRACK", 0, 100, 50, U_PCT2, 1},
    {"OSC 1", "OSC1 LEVEL", 0, 99, 75, U_NUM, 1},
    {"OSC 2", "OSC2 LEVEL", 0, 99, 0, U_NUM, 1},
    {"NOISE", "NOISE LEVEL", 0, 99, 0, U_NUM, 1},
    {"HPF", "HIGH PASS", 0, 127, 0, U_CUT, 1},
    {"H RES", "HPF RESO", 0, 99, 0, U_NUM, 1},
    {"LPF", "LOW PASS", 0, 127, 127, U_CUT, 1},
    {"L RES", "LPF RESO", 0, 99, 0, U_NUM, 1},
    {"FM", "FILTER FM", 0, 99, 0, U_NUM, 1},
    {"SOURCE", "FILTER FM SOURCE", 0, 2, 1, U_SRC3, 0},
    {"TO", "FILTER FM TO", 0, 2, 1, U_DST, 0},
    {"ENV>H", "ENVELOPE TO HPF", -99, 99, 0, U_BIP, 1},
    {"ENV>L", "ENVELOPE TO LPF", -99, 99, 0, U_BIP, 1},
    {"TRK>H", "HPF TRACK", -100, 100, 0, U_PCT2, 1},
    {"TRK>L", "LPF TRACK", -100, 100, 0, U_PCT2, 1},
    ENVP("1"), ENVP("2"), ENVP("3"),
    LFOP("1"), LFOP("2"), LFOP("3"),
    {"AMP", "AMP", 0, 99, 75, U_NUM, 1},
    {"PAN", "PAN", -99, 99, 0, U_BIP, 1},
    {"SPREAD", "SPREAD", 0, 99, 0, U_NUM, 0},
    {"VOICE", "VOICE MODE", 0, NVM - 1, 0, U_VMODE, 0},
    {"UNISON", "UNISON", 1, 8, 1, U_ONE, 0},
    {"DETUNE", "UNISON DETUNE", 0, 99, 20, U_NUM, 1},
    {"GLIDE", "GLIDE", 0, 99, 0, U_NUM, 0},
    {"BEND", "BEND RANGE", 0, 24, 2, U_ONE, 0},
    {"ARP", "ARPEGGIATOR", 0, 1, 0, U_SW, 0},
    {"MODE", "ARP MODE", 0, NAM - 1, 0, U_AMODE, 0},
    {"OCTS", "ARP OCTAVES", 1, 4, 1, U_ONE, 0},
    {"NOTE", "NOTE VALUE", 0, NDIV - 1, 9, U_DIV, 0},
    {"GATE", "GATE", 1, 99, 50, U_NUM, 0},
    {"SWING", "SWING", 0, 99, 0, U_NUM, 0},
    {"HOLD", "ARP HOLD", 0, 1, 0, U_SW, 0},
    {"SLOT", "SEQUENCE", 0, CO_SEQ_SLOTS - 1, 0, U_ONE, 0},
};

const co_pdef_t CO_G[NG] = {
    {"MODE", "PROGRAM MODE", 0, NMD - 1, 0, U_MODE, 0},
    {"MORPH", "MORPH", 0, 99, 0, U_NUM, 1},
    {"SPLIT", "SPLIT KEY", 0, 127, 60, U_KEY, 0},
    {"VOX A", "VOICES OF A", 1, 7, 4, U_ONE, 0},
    {"TEMPO", "TEMPO", 15, 150, 60, U_BPM2, 0},
    {"MACRO", "MACRO", 0, 198, 99, U_BIP, 0},
    {"DRIVE", "DRIVE", 0, 99, 0, U_NUM, 1},
    {"POST", "POST", 0, 99, 80, U_NUM, 1},
    {"FX 1", "EFFECT 1", 0, NFX - 1, 0, U_FX, 0},
    {"TIME", "FX1 TIME", 0, 99, 40, U_NUM, 1},
    {"PARAM", "FX1 PARAM", 0, 99, 30, U_NUM, 1},
    {"WET", "FX1 WET", 0, 99, 40, U_NUM, 1},
    {"SYNC", "FX1 SYNC", 0, 1, 0, U_SW, 0},
    {"FX 2", "EFFECT 2", 0, NFX - 1, 0, U_FX, 0},
    {"TIME", "FX2 TIME", 0, 99, 40, U_NUM, 1},
    {"PARAM", "FX2 PARAM", 0, 99, 30, U_NUM, 1},
    {"WET", "FX2 WET", 0, 99, 40, U_NUM, 1},
    {"SYNC", "FX2 SYNC", 0, 1, 0, U_SW, 0},
};

static const char *const N_SRC[NSRC] = {"OFF", "ENV 1", "ENV 2", "ENV 3", "LFO 1", "LFO 2", "LFO 3", "VEL", "VEL OFF",
                                        "TOUCH", "KEY", "WHEEL", "BEND", "MACRO", "SCATTER", "EXP 1", "EXP 2", "TIMBRE"};
static const char *const N_DST[D_P0] = {"OFF", "PITCH", "OSC1 PITCH", "OSC2 PITCH", "BOTH CUTOFFS", "MORPH", "DRIVE",
                                        "POST", "FX1 TIME", "FX1 PARAM", "FX1 WET", "FX2 TIME", "FX2 PARAM", "FX2 WET",
                                        "", ""};
static const char *const N_DIV[NDIV] = {"2/1", "1/1", "1/2.", "1/2", "1/2T", "1/4.", "1/4", "1/4T", "1/8.", "1/8",
                                        "1/8T", "1/16", "1/16T"};
static const float DIVB[NDIV] = {8.0f, 4.0f, 3.0f, 2.0f, 1.3333333f, 1.5f, 1.0f, 0.6666667f, 0.75f, 0.5f, 0.3333333f,
                                 0.25f, 0.1666667f};
float co_div_beats(int i) { return DIVB[i < 0 ? 0 : i >= NDIV ? NDIV - 1 : i]; }

const char *co_src_name(int s) { return s >= 0 && s < NSRC ? N_SRC[s] : "?"; }
int co_dst_ok(int d) { return d >= 0 && (d <= D_WET2 || (d >= D_P0 && d < NDEST && CO_P[d - D_P0].mod)); }

static int put_s(char *o, int n, const char *s) { while (*s) o[n++] = *s++; o[n] = 0; return n; }
static int put_i(char *o, int n, int x)
{
    char t[8];
    int i = 0;
    if (x < 0) { o[n++] = '-'; x = -x; }
    do { t[i++] = (char)('0' + x % 10); x /= 10; } while (x);
    while (i) o[n++] = t[--i];
    o[n] = 0;
    return n;
}
static int put_f(char *o, int n, float x)   /* one decimal below 10 */
{
    int t;
    if (x < 0.0f) { o[n++] = '-'; x = -x; }
    if (x >= 9.95f) return put_i(o, n, (int)(x + 0.5f));
    t = (int)(x * 10.0f + 0.5f);
    n = put_i(o, n, t / 10);
    o[n++] = '.';
    o[n++] = (char)('0' + t % 10);
    o[n] = 0;
    return n;
}
static void put_hz(char *o, float hz)
{
    if (hz >= 1000.0f) put_s(o, put_f(o, 0, hz * 0.001f), "kHz");
    else put_s(o, put_f(o, 0, hz), "Hz");
}
void co_dst_name(int d, char *o) { put_s(o, 0, d < 0 || d >= NDEST ? "?" : d < D_P0 ? N_DST[d] : CO_P[d - D_P0].full); }

void co_text(const co_pdef_t *d, int v, char *o)
{
    static const char *const OCT[5] = {"16'", "8'", "4'", "2'", "1'"};
    static const char *const LW[6] = {"DRIFT", "SINE", "TRI", "SAW", "SQUARE", "STEPS"};
    static const char *const LM[NLM] = {"POLY", "MONO", "FREE", "SYNC", "1-SHOT"};
    static const char *const VMN[NVM] = {"POLY", "MONO", "LEGATO"};
    static const char *const AMN[NAM] = {"UP", "DOWN", "UP-DN", "RANDOM"};
    static const char *const MDN[NMD] = {"SINGLE", "MORPH", "DUAL", "SPLIT"};
    static const char *const FXN[NFX] = {"OFF", "CHO 1", "CHO 2", "DLY 1", "DLY 2"};
    static const char *const SR[3] = {"OSC 1", "OSC 2", "NOISE"}, *const DS[3] = {"HPF", "LPF", "BOTH"};
    static const char *const PC[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B"};
    int n;
    o[0] = 0;
    switch (d->unit) {
    case U_BIP:
        if (d->lo >= 0) v -= 99;           /* (a program's value is unsigned: its middle is 0) */
        n = v > 0 ? put_s(o, 0, "+") : 0;
        put_i(o, n, v);
        break;
    case U_SW: put_s(o, 0, v ? "ON" : "OFF"); break;
    case U_OCT: put_s(o, 0, OCT[(v + 1) % 5]); break;
    case U_WAVE:
        put_s(o, 0, v == 0 ? "SINE" : v == 33 ? "TRI" : v == 66 ? "SQUARE" : v == 99 ? "SAW" : "");
        if (!o[0]) put_i(o, 0, v);
        break;
    case U_HZ: { float h = 0.02f * (float)v; n = h > 0 ? put_s(o, 0, "+") : 0; n = put_f(o, n, h); put_s(o, n, "Hz"); break; }
    case U_FINE: { float c = 7.02f * (float)v / 99.0f; n = c > 0 ? put_s(o, 0, "+") : 0; put_f(o, n, c); break; }
    case U_CUT: put_hz(o, fm_minf(8.1757989f * fm_exp2f((float)(v + 12) / 12.0f), 19800.0f)); break;
    case U_SRC3: put_s(o, 0, SR[v % 3]); break;
    case U_DST: put_s(o, 0, DS[v % 3]); break;
    case U_PCT2: put_s(o, put_i(o, 0, 2 * v), "%"); break;
    case U_TIME: {
        float t = v <= 0 ? 0.0f : fm_exp2f(12.2877f * (float)v / 99.0f);
        if (t >= 1000.0f) put_s(o, put_f(o, 0, t * 0.001f), "s");
        else put_s(o, put_f(o, 0, t), "ms");
        break;
    }
    case U_LWAVE:
        if (v % 20 == 0) put_s(o, 0, LW[v / 20]);
        else put_i(o, 0, v);
        break;
    case U_LRATE: put_hz(o, 0.1f * fm_exp2f(6.643856f * (float)v / 99.0f)); break;
    case U_LMODE: put_s(o, 0, LM[v % NLM]); break;
    case U_VMODE: put_s(o, 0, VMN[v % NVM]); break;
    case U_AMODE: put_s(o, 0, AMN[v % NAM]); break;
    case U_DIV: put_s(o, 0, N_DIV[v % NDIV]); break;
    case U_MODE: put_s(o, 0, MDN[v % NMD]); break;
    case U_KEY: put_i(o, put_s(o, 0, PC[v % 12]), v / 12 - 1); break;
    case U_BPM2: put_i(o, 0, 2 * v); break;
    case U_FX: put_s(o, 0, FXN[v % NFX]); break;
    case U_ONE: put_i(o, 0, d == &CO_P[P_SLOT] ? v + 1 : v); break;
    default: put_i(o, 0, v); break;
    }
}

void co_part_init(co_part_t *p)
{
    int i, s;
    memset(p, 0, sizeof *p);
    for (i = 0; i < NP; i++)
        p->v[i] = (int8_t)CO_P[i].def;
    for (s = 0; s < CO_SEQ_SLOTS; s++)
        for (i = 0; i < CO_SEQ_STEPS; i++)
            p->seq[s][i] = -1;
}

void co_prog_init(co_prog_t *p)
{
    static const char NM[11] = "INIT      ";
    int i;
    for (i = 0; i < 10; i++)
        p->name[i] = NM[i];
    for (i = 0; i < NG; i++)
        p->g[i] = (uint8_t)CO_G[i].def;
    co_part_init(&p->part[0]);
    co_part_init(&p->part[1]);
}

/* every value in its range: a sound from a backup never reaches the engine broken */
void co_prog_clamp(co_prog_t *p)
{
    int k, i, s;
    for (i = 0; i < NG; i++)
        p->g[i] = (uint8_t)(p->g[i] < CO_G[i].lo ? CO_G[i].lo : p->g[i] > CO_G[i].hi ? CO_G[i].hi : p->g[i]);
    for (k = 0; k < 2; k++) {
        co_part_t *q = &p->part[k];
        for (i = 0; i < NP; i++)
            q->v[i] = (int8_t)(q->v[i] < CO_P[i].lo ? CO_P[i].lo : q->v[i] > CO_P[i].hi ? CO_P[i].hi : q->v[i]);
        for (i = 0; i < CO_MTX_ROWS; i++) {
            if (q->x[i].src >= NSRC) q->x[i].src = 0;
            if (!co_dst_ok(q->x[i].dst)) q->x[i].dst = 0;
            if (q->x[i].amt < -99) q->x[i].amt = -99;
            if (q->x[i].amt > 99) q->x[i].amt = 99;
        }
        for (s = 0; s < CO_SEQ_SLOTS; s++) {
            if (q->len[s] > CO_SEQ_STEPS) q->len[s] = 0;
            for (i = 0; i < CO_SEQ_STEPS; i++)
                if (q->seq[s][i] < -1) q->seq[s][i] = -1;
        }
    }
}
