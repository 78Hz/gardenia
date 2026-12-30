/* SPDX-License-Identifier: MPL-2.0 */
/* GARDENIA — the voices. Each is, in order:
 *
 *   OSC 2 (sine > triangle > square > saw, HARMONICS) --.-- its sine --> OSC 1's frequency (linear, through zero)
 *                                                       '-- each cycle: OSC 1 turns round (flip sync)
 *   OSC 1 (the same shapes) -> FOLD --.
 *   OSC 2 ----------------------------+-- mixer, saturating -> high-pass, 3 poles -> low-pass, 4 poles -> amplifier
 *   white noise ----------------------'                        (both resonant, both with linear FM)
 *
 * The oscillators and the folder run at four times the rate and come down through two halfbands. A voice works out
 * its envelopes, LFOs, matrix and morph once every CR samples; the gains and cutoffs glide between. */
#include "engine.h"
#include "plat.h"

#define FS CO_FS
#define CR 16u
#define OS 4u
#define DT ((float)CR / FS)
#define MAXST (CO_BLOCK_MAX / CR + 1u)

enum { ST_IDLE, ST_DEL, ST_ATT, ST_HOLD, ST_DEC, ST_SUS, ST_REL };
typedef struct { float lvl, t; uint8_t st; } env_t;

typedef struct {
    uint8_t used, gate, pedal, core2, dead, part, uni, member;
    int8_t key, ch, zone, dir;             /* dir: which way OSC 1 runs (flip sync) */
    uint8_t at_has;
    uint32_t age, rng;
    float vel, rvel, at, side, udet;       /* side: the spread's place -1..1; udet: the unison's -1..1 */
    float pitch, pitch_to;
    env_t e[3];
    float lph[3], lage;
    uint32_t lcyc[3];
    float rnd[2][CO_MTX_ROWS];             /* SCATTER: a value of its own for every row of either part */
    uint32_t ph1, ph2;
    float g1, g2, gn, ga, gh, gl;          /* gains (mixer, amplifier) and cutoffs where the last step ended */
    float sf[7];                           /* the filters' states */
    float h4[6], h2[14];                   /* the decimators' */
    uint8_t fresh;
    float o_morph, o_fm, o_fold, o_w1, o_w2;
} voice_t;

typedef struct {                           /* a core's scratch */
    float p[NP], s2[OS * CR], y1[OS * CR], y2[OS * CR], x4[6 + OS * CR], x2[14 + 2 * CR], y[CR], m[CR];
    uint8_t wrap[OS * CR];
} work_t;
static work_t W[2];

static voice_t V[CO_VOICES];
static co_prog_t P;
static float PF[2][NP];                    /* the parts' values as floats */
static co_global_t G = {44000, TS_EQUAL, 12, 0, 2, 2, CO_VOICES, 0, {0, 0, 0}};
static co_meter_t meter;

typedef struct { float bend, range, press, at, timbre; uint8_t has_press, has_at, has_timbre; } chx_t;
static struct {
    chx_t chx[16];
    uint8_t zone_press[2];
    float wheel, exp1, exp2, macro, macro_to;
    int sustain, last_voice, allowed, shed_hold;
    uint32_t ok_blocks, age;
    float last_pitch[2], shph[2][3];       /* the shared LFOs' phases (MONO, FREE) */
    uint32_t shcyc[2][3];
    struct { int8_t k[16]; float v[16]; int n; } stk[2];   /* MONO / LEGATO: the keys down */
    int side;
    float gm[D_P0];                        /* the matrix on the program's own values, from the last note */
} S;

/* ------------------------------------------------------------------------------------- the numbers --- */
static inline float env_t_s(float v, float slow) { return v < 0.5f ? 0.0005f : slow * 0.001f * fm_exp2f(12.2877f / 99.0f * v); }
static inline float lfo_hz(float v) { return 0.1f * fm_exp2f(6.643856f / 99.0f * v); }        /* 0.1 .. 10 Hz */
static inline float mix_gain(float l)     /* 1 at 75; from there twice as steep, into the mixer's saturation */
{
    float x = l < 0.0f ? 0.0f : l * (1.0f / 75.0f);
    return x * fm_sqrtf(x) * (l > 75.0f ? 1.0f + (l - 75.0f) * (1.0f / 24.0f) : 1.0f);
}
static inline float unit(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }

/* ----------------------------------------------------------------------------------- the envelopes --- */
/* delay, attack, hold, decay, sustain, release. LOOP: the first four again and again while the key is down, S the
 * depth of it */
static float env_step(env_t *e, const float *p)
{
    float slow = p[7] > 0.5f ? 4.0f : 1.0f, sus = p[2] * (1.0f / 99.0f), t;
    int loop = p[6] > 0.5f;
    if (e->st == ST_DEL) {
        e->t += DT;
        if (p[4] < 0.5f || e->t >= env_t_s(p[4], slow)) e->st = ST_ATT;
    }
    switch (e->st) {
    case ST_ATT:
        t = env_t_s(p[0], slow);
        e->lvl += DT / (t < DT ? DT : t);
        if (e->lvl >= 1.0f) { e->lvl = 1.0f; e->t = 0.0f; e->st = ST_HOLD; }
        break;
    case ST_HOLD:
        e->t += DT;
        if (p[5] >= 0.5f && e->t < env_t_s(p[5], slow)) break;
        e->st = ST_DEC;                    /* fall through */
    case ST_DEC: {
        float to = loop ? 0.0f : sus;
        t = env_t_s(p[1], slow);
        e->lvl = to + (e->lvl - to) * fm_expf(-4.6f * DT / t);
        if (loop && e->lvl < 0.01f) { e->t = 0.0f; e->st = ST_DEL; }
        else if (!loop && fm_fabsf(e->lvl - sus) < 0.0005f) e->st = ST_SUS;
        break;
    }
    case ST_SUS: e->lvl += (sus - e->lvl) * 0.1f; if (loop) e->st = ST_DEC; break;
    case ST_REL:
        t = env_t_s(p[3], slow);
        e->lvl *= fm_expf(-6.9f * DT / t);
        if (e->lvl < 0.0003f) { e->lvl = 0.0f; e->st = ST_IDLE; }
        break;
    default: break;
    }
    return loop && e->st != ST_REL && e->st != ST_IDLE ? e->lvl * sus : e->lvl;
}

/* ---------------------------------------------------------------------------------------- the LFOs --- */
static inline float lfo_rnd(uint32_t seed, uint32_t c)
{
    uint32_t x = seed + c * 0x9E3779B9u;
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return (float)(int32_t)x * (1.0f / 2147483648.0f);
}
static float lfo_one(int w, float ph, uint32_t seed, uint32_t c)
{
    switch (w) {
    case 0: { float a = lfo_rnd(seed, c), b = lfo_rnd(seed, c + 1u), k = ph * ph * (3.0f - 2.0f * ph); return a + (b - a) * k; }
    case 1: return fm_sin_turns(ph);
    case 2: return ph < 0.25f ? 4.0f * ph : ph < 0.75f ? 2.0f - 4.0f * ph : 4.0f * ph - 4.0f;
    case 3: return 1.0f - 2.0f * ph;
    case 4: return ph < 0.5f ? 1.0f : -1.0f;
    default: return lfo_rnd(seed, c);
    }
}
/* the shapes in a row, one running into the next: drifting random, sine, triangle, saw, square, stepped random */
static float lfo_val(const float *p, float ph, uint32_t seed, uint32_t c, int oneshot)
{
    float w = unit(p[1], 0.0f, 100.0f) * 0.05f, f, b = 0.5f + 0.0045f * unit(p[4], -99.0f, 99.0f), v;
    int i = (int)w;
    if (!oneshot) {
        ph += unit(p[5], 0.0f, 99.0f) * (1.0f / 99.0f);
        if (ph >= 1.0f) { ph -= 1.0f; c++; }
        if (ph >= 1.0f) ph -= 1.0f;
    }
    ph = ph < b ? 0.5f * ph / b : 0.5f + 0.5f * (ph - b) / (1.0f - b);
    if (oneshot) {                         /* once up and down, from nothing: one unipolar cycle */
        ph += 0.75f;
        if (ph >= 1.0f) ph -= 1.0f;
    }
    f = w - (float)i;
    v = lfo_one(i, ph, seed, c);
    if (f > 0.001f) v += f * (lfo_one(i + 1, ph, seed, c) - v);
    if (oneshot || p[7] > 0.5f) v = 0.5f + 0.5f * v;
    return v * p[2] * (1.0f / 99.0f);
}

/* ------------------------------------------------------------------------------------- modulation --- */
static int local_ch(void) { return G.midi >= 1 && G.midi <= 16 ? G.midi - 1 : 0; }
static float voice_bend(const voice_t *v, float range)
{
    int c = v->ch < 16 ? v->ch : local_ch();
    const chx_t *x = &S.chx[c];
    float b = x->bend * (x->range > 0.0f ? x->range : range);
    if (v->member && v->zone >= 0) {
        const chx_t *m = &S.chx[v->zone ? 15 : 0];
        b += m->bend * (m->range > 0.0f ? m->range : range);
    }
    return b;
}
static float voice_touch(const voice_t *v)
{
    int c = v->ch < 16 ? v->ch : local_ch();
    if (v->member && v->zone >= 0 && S.zone_press[v->zone]) return S.chx[c].press;
    if (v->at_has) return v->at;
    return S.chx[v->member && v->zone >= 0 ? (v->zone ? 15 : 0) : c].at;
}

typedef struct { float src[NSRC], pitch, pitch1, pitch2, cuts, morph; } mod_t;

static void sources(const voice_t *v, mod_t *m)
{
    int c = v->ch < 16 ? v->ch : local_ch(), k;
    for (k = 0; k < NSRC; k++) m->src[k] = 0.0f;
    m->src[S_VEL] = v->vel;
    m->src[S_RVEL] = v->rvel;
    m->src[S_AT] = voice_touch(v);
    m->src[S_KEY] = unit(((float)v->key - 60.0f) * (1.0f / 48.0f), -1.0f, 1.0f);   /* C4 the pivot */
    m->src[S_WHEEL] = S.wheel;
    m->src[S_BEND] = S.chx[c].bend;
    m->src[S_MACRO] = S.macro;
    m->src[S_EXP1] = S.exp1;
    m->src[S_EXP2] = S.exp2;
    m->src[S_TIMBRE] = S.chx[c].timbre;
}

/* a part's rows into the values p (k: the part's share, when the two are morphed) */
static void matrix(const voice_t *v, int part, float k, mod_t *m, float *p, int only_morph)
{
    int r;
    for (r = 0; r < CO_MTX_ROWS; r++) {
        int s = P.part[part].x[r].src, d = P.part[part].x[r].dst;
        float a;
        if (!s || !d || (only_morph != (d == D_MORPH))) continue;
        a = (float)P.part[part].x[r].amt * (1.0f / 99.0f) * k;
        a *= s == S_POLYMOVE ? v->rnd[part][r] : m->src[s];
        if (d >= D_P0) {
            const co_pdef_t *q = &CO_P[d - D_P0];
            p[d - D_P0] += a * (float)(q->hi - q->lo) * (q->lo < 0 ? 0.5f : 1.0f);
        } else switch (d) {                /* pitch: an octave or two at the ends, cents near the middle */
            float aa;
            case D_PITCH: aa = (float)P.part[part].x[r].amt * (1.0f / 99.0f); m->pitch += 24.0f * a * fm_fabsf(aa); break;
            case D_PITCH1: aa = (float)P.part[part].x[r].amt * (1.0f / 99.0f); m->pitch1 += 24.0f * a * fm_fabsf(aa); break;
            case D_PITCH2: aa = (float)P.part[part].x[r].amt * (1.0f / 99.0f); m->pitch2 += 24.0f * a * fm_fabsf(aa); break;
            case D_CUTS: m->cuts += 127.0f * a; break;
            case D_MORPH: m->morph += a; break;
            default: break;                /* the program's: S.gm, once a block */
        }
    }
}

/* where a voice's values are now: its part's, or between the two; the envelopes and LFOs run on the way */
static void voice_values(voice_t *v, float *p, mod_t *m, uint32_t step, float *ev)
{
    int i, pt = v->part;
    float k = 0.0f;
    sources(v, m);
    m->pitch = m->pitch1 = m->pitch2 = m->cuts = m->morph = 0.0f;
    if (P.g[G_MODE] == MD_MORPH) {         /* every voice at its own place between A and B */
        matrix(v, 0, 1.0f, m, p, 1);
        k = unit((float)P.g[G_MORPH] * (1.0f / 99.0f) + m->morph, 0.0f, 1.0f);
        for (i = 0; i < NP; i++)
            p[i] = CO_P[i].mod ? PF[0][i] + k * (PF[1][i] - PF[0][i]) : PF[k >= 0.5f][i];
    } else {
        memcpy(p, PF[pt], sizeof PF[0]);
    }
    v->o_morph = k;
    /* the envelopes and LFOs first, from their values as set: a row that moves them acts on the next */
    for (i = 0; i < 3; i++) {
        const float *q = p + P_E1 + 8 * i;
        ev[i] = env_step(&v->e[i], q);
        m->src[S_ENV1 + i] = ev[i];
    }
    v->lage += DT;
    for (i = 0; i < 3; i++) {
        const float *q = p + P_LF1 + 8 * i;
        int mode = (int)(q[6] + 0.5f);
        float ph, hz = lfo_hz(q[0]), a = 1.0f;
        uint32_t cyc, seed = v->rng + (uint32_t)i * 77u;
        if (mode == LM_MONO || mode == LM_FREE) {
            ph = S.shph[pt][i] + hz * DT * (float)step;
            cyc = S.shcyc[pt][i];
            seed = 1234u + (uint32_t)i;
        } else if (mode == LM_SYNC) {      /* RATE walks the note values; the phase is the beat's */
            float len = co_div_beats((int)(q[0] * (float)(NDIV - 1) / 99.0f + 0.5f));
            float b = (seq_beat() + (float)step * DT * seq_bpm() / 60.0f) / len;
            cyc = (uint32_t)b;
            ph = b - (float)cyc;
            seed = 1234u + (uint32_t)i;
        } else {
            v->lph[i] += hz * DT;
            if (mode == LM_ENV) {
                if (v->lph[i] > 1.0f) v->lph[i] = 1.0f;
            } else if (v->lph[i] >= 1.0f) {
                v->lph[i] -= 1.0f;
                v->lcyc[i]++;
            }
            ph = v->lph[i];
            cyc = v->lcyc[i];
        }
        while (ph >= 1.0f && mode != LM_ENV) { ph -= 1.0f; cyc++; }
        if (mode == LM_ENV) {
            m->src[S_LFO1 + i] = ph >= 1.0f ? 0.0f : lfo_val(q, ph, seed, cyc, 1);
        } else {
            if (q[3] >= 0.5f) { float t = env_t_s(q[3], 1.0f); a = v->lage >= t ? 1.0f : v->lage / t; }
            m->src[S_LFO1 + i] = a * lfo_val(q, ph, seed, cyc, 0);
        }
    }
    if (P.g[G_MODE] == MD_MORPH) {
        matrix(v, 0, 1.0f - k, m, p, 0);
        matrix(v, 1, k, m, p, 0);
    } else {
        matrix(v, pt, 1.0f, m, p, 0);
    }
}

/* ---------------------------------------------------------------------------------- the oscillators --- */
/* a cycle from a signed 32-bit phase, f in -1..1. The triangle t is the core; the sine is made from it, the square is it
 * clipped, its edges two samples long (at 4x); the saw is the ramp, its return as steep */
static inline __attribute__((always_inline)) float w_sin(float t) { float q = t * t; return t * (1.5706268f - q * (0.6432292f - q * 0.0727102f)); }
static inline __attribute__((always_inline)) float w_saw(uint32_t ph, float ks)
{
    float f = (float)(int32_t)(ph - 0x40000000u) * (1.0f / 2147483648.0f), a = fm_fabsf(f), b = (1.0f - a) * ks;
    a = a < b ? a : b;
    return f < 0.0f ? -a : a;
}
static inline __attribute__((always_inline)) float w_mix(uint32_t ph, int seg, float k, float gs, float ks, float duty, float hc)
{
    float t = 2.0f * fm_fabsf((float)(int32_t)ph * (1.0f / 2147483648.0f)) - 1.0f, a, b;
    if (seg == 0) {
        a = w_sin(t);
        b = t;
    } else if (seg == 1) {
        a = t;
        b = (t - duty) * gs;
        b = b > 1.0f ? 1.0f : b < -1.0f ? -1.0f : b;
    } else {
        a = (t - duty) * gs;
        a = a > 1.0f ? 1.0f : a < -1.0f ? -1.0f : a;
        b = w_saw(ph, ks);
        if (hc != 0.0f) b += hc * w_saw(ph + 0x80000000u, ks);   /* + : the octave above; - : towards the square */
    }
    return a + k * (b - a);
}
static inline __attribute__((always_inline)) float fold1(float z)   /* turned back at +-1 as often as it takes */
{
    float u = 0.25f * z + 8.25f;
    u -= (float)(int)u;
    u -= 0.5f;
    return 1.0f - 4.0f * fm_fabsf(u);
}

#define SEG_LOOP(BODY) do { if (seg == 0) { BODY(0) } else if (seg == 1) { BODY(1) } else { BODY(2) } } while (0)

static void osc2_run(voice_t *v, work_t *w, uint32_t nn, uint32_t inc, float wave, float harm, int shape, int want_sin)
{
    float x = unit(wave, 0.0f, 99.0f) * (1.0f / 33.0f), dt = (float)inc * (1.0f / 4294967296.0f), k, gs, ks, h, duty, hc, wd;
    int seg = (int)x;
    uint32_t j, ph = v->ph2, q;
    if (seg > 2) seg = 2;
    k = x - (float)seg;
    wd = 2.0f * dt < 0.0005f ? 0.0005f : 2.0f * dt;
    gs = 0.5f / wd;
    ks = (1.0f - wd) / wd;
    h = unit(harm, -99.0f, 99.0f) * (1.0f / 99.0f);
    duty = 0.92f * h;
    hc = -h;
    q = ph;
    if (shape) {
#define B2(s) for (j = 0; j < nn; j++) { ph += inc; w->y2[j] = w_mix(ph, s, k, gs, ks, duty, hc); }
        SEG_LOOP(B2);
    } else {
        ph += inc * nn;
    }
    v->ph2 = ph;
    if (want_sin)
        for (j = 0, ph = q; j < nn; j++) {
            uint32_t was = ph;
            ph += inc;
            w->wrap[j] = ph < was;
            w->s2[j] = w_sin(2.0f * fm_fabsf((float)(int32_t)ph * (1.0f / 2147483648.0f)) - 1.0f);
        }
}

static void osc1_run(voice_t *v, work_t *w, uint32_t nn, float base, float dev, float wave, float fold, int sync, float smooth)
{
    float x = unit(wave, 0.0f, 99.0f) * (1.0f / 33.0f), k, gs, ks, wd = (base + 0.5f * dev) * (2.0f / 4294967296.0f);
    float fg = 1.0f + 7.0f * (fold * (1.0f / 99.0f)) * (fold * (1.0f / 99.0f));
    int seg = (int)x, mod = dev > 0.5f || sync;
    uint32_t j, ph = v->ph1;
    if (seg > 2) seg = 2;
    k = x - (float)seg;
    if (wd < 0.0005f) wd = 0.0005f;
    if (wd > 0.5f) wd = 0.5f;
    gs = 0.5f / wd;
    ks = (1.0f - wd) / wd;
    if (!mod) {
        uint32_t inc = (uint32_t)((int32_t)base * v->dir);
#define B1(s) for (j = 0; j < nn; j++) { ph += inc; w->y1[j] = w_mix(ph, s, k, gs, ks, 0.0f, 0.0f); }
        SEG_LOOP(B1);
    } else {
        int32_t dir = v->dir;
        /* the frequency itself moves, in hertz, and may pass through zero: the phase then runs backwards */
#define B1M(s) for (j = 0; j < nn; j++) { \
            int32_t inc = (int32_t)(base + dev * w->s2[j]); \
            if (sync && w->wrap[j]) dir = -dir; \
            ph += (uint32_t)(dir < 0 ? -inc : inc); \
            w->y1[j] = w_mix(ph, s, k, gs, ks, 0.0f, 0.0f); }
        SEG_LOOP(B1M);
        v->dir = (int8_t)dir;
    }
    v->ph1 = ph;
    if (fold > 0.5f)
        for (j = 0; j < nn; j++) w->y1[j] = fold1(w->y1[j] * fg);
    if (smooth > 0.0f)                     /* quieter where OSC 2 slows OSC 1 most: the hard edges' crackle there goes */
        for (j = 0; j < nn; j++) w->y1[j] *= 1.0f - smooth * (0.5f - 0.5f * w->s2[j]);
}

/* ----------------------------------------------------------------------------------------- a voice --- */
#define HB1 0.300794f
#define HB3 (-0.06271f)
#define HB5 0.012712f
#define HB7 (-0.000676f)
static inline float cut_g(float note)      /* a cutoff in keys to the filters' coefficient */
{
    float hz = 8.1757989f * fm_exp2f(note * (1.0f / 12.0f));
    if (hz < 12.0f) hz = 12.0f;
    if (hz > 0.45f * FS) hz = 0.45f * FS;
    return fm_tanf(FM_PI * hz / FS);
}

static void voice_block(voice_t *v, float *ol, float *or_, uint32_t n, work_t *w)
{
    uint32_t done = 0, step = 0;
    float *p = w->p;
    while (done < n) {
        uint32_t k = n - done < CR ? n - done : CR, nn = OS * k, j;
        mod_t m;
        float ev[3], st, l2, hz1, hz2, fm, dev, fold, smooth, g1, g2, gn, ga, gh, gl, inv, kh, kl, bend;
        int sync, need2, sil1;
        voice_values(v, p, &m, step++, ev);
        /* the pitches, in steps of the tuning */
        if (v->pitch != v->pitch_to) {     /* GLIDE: so long an octave, whatever the leap */
            float gt = p[P_GLIDE], dp = gt < 0.5f ? 1e9f : 12.0f * DT / (0.005f * fm_exp2f(gt * (1.0f / 11.0f)));
            if (v->pitch < v->pitch_to) v->pitch = v->pitch + dp > v->pitch_to ? v->pitch_to : v->pitch + dp;
            else v->pitch = v->pitch - dp < v->pitch_to ? v->pitch_to : v->pitch - dp;
        }
        bend = voice_bend(v, p[P_BEND]) + m.pitch + v->udet * 0.005f * p[P_UDET];
        st = v->pitch - 60.0f;
        l2 = tuning_l2(60.0f + st * 0.02f * p[P_KT1] + bend + m.pitch1) + p[P_OCT1] + p[P_SEMI1] * (1.0f / 12.0f);
        hz1 = fm_exp2f(l2);
        l2 = tuning_l2(60.0f + st * 0.02f * p[P_KT2] + bend + m.pitch2) + p[P_OCT2] + p[P_FINE] * (7.02f / 99.0f / 12.0f);
        hz2 = fm_exp2f(l2) + 0.02f * p[P_HZ];
        hz1 = unit(hz1, 0.5f, 16000.0f);
        hz2 = unit(hz2, 0.1f, 16000.0f);
        fm = unit(p[P_FM] + p[P_FMENV] * ev[0], 0.0f, 99.0f) * (1.0f / 99.0f);
        dev = 7000.0f * fm * fm;           /* in hertz: the same for every key, so stronger down low */
        fold = unit(p[P_FOLD], 0.0f, 99.0f);
        sync = p[P_SYNC] > 0.5f;
        smooth = p[P_SMOOTH] > 0.5f ? (dev > hz1 ? 1.0f : dev / hz1) : 0.0f;
        v->o_fm = fm; v->o_fold = fold; v->o_w1 = p[P_WAVE1]; v->o_w2 = p[P_WAVE2];
        /* the gains and the cutoffs at this step's end */
        g1 = mix_gain(unit(p[P_L1], 0.0f, 99.0f));
        g2 = mix_gain(unit(p[P_L2], 0.0f, 99.0f));
        gn = 0.7f * mix_gain(unit(p[P_LN], 0.0f, 99.0f));
        ga = unit(p[P_AMP], 0.0f, 99.0f) * (1.0f / 99.0f);
        ga = ga * fm_sqrtf(ga) * ev[2];
        gh = cut_g(12.0f + p[P_HPF] + m.cuts + p[P_ENVH] * ev[1] + 0.02f * p[P_TRKH] * st);
        gl = cut_g(12.0f + p[P_LPF] + m.cuts + p[P_ENVL] * ev[1] + 0.02f * p[P_TRKL] * st);
        kh = unit(p[P_HRES], 0.0f, 99.0f) * (1.0f / 99.0f);
        kh = 1.0f - 1.03f * kh * (1.6f - 0.6f * kh);          /* from Butterworth's 1 to just past ringing */
        kl = unit(p[P_LRES], 0.0f, 99.0f) * (1.0f / 99.0f);
        kl = 0.7654f - 0.79f * kl * (1.6f - 0.6f * kl);
        if (v->fresh) { v->g1 = g1; v->g2 = g2; v->gn = gn; v->gh = gh; v->gl = gl; v->fresh = 0; }
        inv = 1.0f / (float)k;
        /* the oscillators */
        sil1 = g1 < 1e-5f && v->g1 < 1e-5f && !(p[P_FFM] > 0.0f && p[P_FFSRC] < 0.5f);
        need2 = g2 > 1e-5f || v->g2 > 1e-5f || (p[P_FFM] > 0.0f && fm_fabsf(p[P_FFSRC] - 1.0f) < 0.5f);
        osc2_run(v, w, nn, (uint32_t)(hz2 * (4294967296.0f / (OS * FS))), p[P_WAVE2], p[P_HARM], need2,
                 !sil1 && (dev > 0.5f || sync || smooth > 0.0f));
        if (!sil1)
            osc1_run(v, w, nn, hz1 * (4294967296.0f / (OS * FS)), dev * (4294967296.0f / (OS * FS)), p[P_WAVE1], fold,
                     sync, smooth);
        for (j = 0; j < 6u; j++) w->x4[j] = v->h4[j];
        {
            float a = v->g1, b = v->g2, da = (g1 - a) * inv * (1.0f / OS), db = (g2 - b) * inv * (1.0f / OS), *x = w->x4 + 6;
            if (sil1) for (j = 0; j < nn; j++) x[j] = 0.0f;
            else for (j = 0; j < nn; j++) { x[j] = w->y1[j] * a; a += da; }
            if (need2) for (j = 0; j < nn; j++) { x[j] += w->y2[j] * b; b += db; }
        }
        for (j = 0; j < 6u; j++) v->h4[j] = w->x4[nn + j];
        for (j = 0; j < 14u; j++) w->x2[j] = v->h2[j];
        for (j = 0; j < 2u * k; j++) {
            const float *a = w->x4 + 2 * j;
            w->x2[14 + j] = 0.5f * a[3] + 0.28125f * (a[2] + a[4]) - 0.03125f * (a[0] + a[6]);
        }
        for (j = 0; j < 14u; j++) v->h2[j] = w->x2[2 * k + j];
        for (j = 0; j < k; j++) {
            const float *d = w->x2 + 2 * j;
            w->y[j] = 0.5f * d[7] + HB1 * (d[6] + d[8]) + HB3 * (d[4] + d[10]) + HB5 * (d[2] + d[12]) + HB7 * (d[0] + d[14]);
        }
        /* the filters' FM signal, then the noise into the mix */
        {
            float fa = unit(p[P_FFM], 0.0f, 99.0f) * (1.0f / 99.0f), fh, fl, amt;
            int src = (int)(p[P_FFSRC] + 0.5f), dst = (int)(p[P_FFDST] + 0.5f), on = fa > 0.002f;
            float a = v->gn, da = (gn - a) * inv;
            amt = 4.0f * fa * fa;
            fh = dst != 1 ? amt : 0.0f;
            fl = dst != 0 ? amt : 0.0f;
            if (on && src < 2) { const float *y = src ? w->y2 : w->y1; for (j = 0; j < k; j++) w->m[j] = y[OS * j]; }
            if (gn > 1e-5f || a > 1e-5f || (on && src == 2)) {
                for (j = 0; j < k; j++) {
                    float r = eng_frand(&v->rng);
                    w->y[j] += r * a;
                    if (on && src == 2) w->m[j] = r;
                    a += da;
                }
            }
            /* saturation, high-pass (one pole, then two that ring), low-pass (two pairs, the second rings) */
            {
                float s0 = v->sf[0], s1 = v->sf[1], s2 = v->sf[2], s3 = v->sf[3], s4 = v->sf[4], s5 = v->sf[5], s6 = v->sf[6];
                float ch = v->gh, cl = v->gl, dh = (gh - ch) * inv, dl = (gl - cl) * inv, gc = v->ga, dg = (ga - gc) * inv;
                float o1 = 0, a1 = 0, a2 = 0, a3 = 0, b1 = 0, b2 = 0, b3 = 0, c1 = 0, c2 = 0, c3 = 0;
                float pan = unit(p[P_PAN] * (1.0f / 99.0f) + v->side * p[P_SPREAD] * (1.0f / 99.0f), -1.0f, 1.0f);
                float pl = 0.3f * (1.0f - 0.3f * pan - 0.2f * pan * pan), pr = 0.3f * (1.0f + 0.3f * pan - 0.2f * pan * pan);
                if (pan < 0.0f) pr *= 1.0f + pan; else pl *= 1.0f - pan;
                for (j = 0; j < k; j++) {
                    float x = 2.2f * csat(w->y[j] * 0.4545455f), v1, v2, v3, h;
                    if (on || !(j & 7u)) {
                        float g = ch, q = cl;
                        if (on) {
                            g *= 1.0f + fh * w->m[j];
                            q *= 1.0f + fl * w->m[j];
                            g = g < 0.0008f ? 0.0008f : g > 6.0f ? 6.0f : g;
                            q = q < 0.0008f ? 0.0008f : q > 6.0f ? 6.0f : q;
                        }
                        o1 = g / (1.0f + g);
                        a1 = 1.0f / (1.0f + g * (g + kh)); a2 = g * a1; a3 = g * a2;
                        b1 = 1.0f / (1.0f + q * (q + 1.8478f)); b2 = q * b1; b3 = q * b2;
                        c1 = 1.0f / (1.0f + q * (q + kl)); c2 = q * c1; c3 = q * c2;
                    }
                    h = (x - s0) * o1;
                    x -= h + s0;
                    s0 += 2.0f * h;
                    v3 = x - s2;
                    v1 = a1 * s1 + a2 * v3;
                    v2 = s2 + a2 * s1 + a3 * v3;
                    s1 = 3.0f * csat((2.0f * v1 - s1) * 0.3333333f);
                    s2 = 2.0f * v2 - s2;
                    x = x - kh * v1 - v2;
                    v3 = x - s4;
                    v1 = b1 * s3 + b2 * v3;
                    v2 = s4 + b2 * s3 + b3 * v3;
                    s3 = 2.0f * v1 - s3;
                    s4 = 2.0f * v2 - s4;
                    v3 = v2 - s6;
                    v1 = c1 * s5 + c2 * v3;
                    v2 = s6 + c2 * s5 + c3 * v3;
                    s5 = 2.5f * csat((2.0f * v1 - s5) * 0.4f);
                    s6 = 2.0f * v2 - s6;
                    x = v2 * gc;
                    ol[done + j] += x * pl;
                    or_[done + j] += x * pr;
                    gc += dg; ch += dh; cl += dl;
                }
                v->sf[0] = fm_flush(s0); v->sf[1] = fm_flush(s1) + 1e-9f; v->sf[2] = fm_flush(s2); v->sf[3] = fm_flush(s3);
                v->sf[4] = fm_flush(s4); v->sf[5] = fm_flush(s5) + 1e-9f; v->sf[6] = fm_flush(s6);
            }
        }
        v->g1 = g1; v->g2 = g2; v->gn = gn; v->ga = ga; v->gh = gh; v->gl = gl;
        done += k;
    }
    if (!v->gate && v->e[2].st == ST_IDLE) v->dead = 1;
}

/* ------------------------------------------------------------------------------------------- notes --- */
static int quota(int part)
{
    int n = S.allowed, a;
    if (P.g[G_MODE] < MD_DUAL) return part ? 0 : n;
    a = P.g[G_VOICESA];
    if (a > n - 1) a = n - 1;
    return part ? n - a : a;
}

static voice_t *voice_alloc(int part)
{
    int i, n = 0, tot = 0, best = -1, q = quota(part);
    uint32_t a = 0xFFFFFFFFu;
    for (i = 0; i < CO_VOICES; i++) {
        tot += V[i].used;
        n += V[i].used && V[i].part == part;
    }
    if (n < q && tot < S.allowed)
        for (i = 0; i < CO_VOICES; i++)
            if (!V[i].used) return &V[i];
    /* the oldest let go of this part's, else its oldest held, else the oldest of all */
    for (i = 0; i < CO_VOICES; i++)
        if (V[i].used && V[i].part == part && !V[i].gate && V[i].age < a) { a = V[i].age; best = i; }
    if (best < 0)
        for (i = 0; i < CO_VOICES; i++)
            if (V[i].used && V[i].part == part && V[i].age < a) { a = V[i].age; best = i; }
    if (best < 0)
        for (i = 0; i < CO_VOICES; i++)
            if (V[i].used && V[i].age < a) { a = V[i].age; best = i; }
    return &V[best < 0 ? 0 : best];
}

static void set_ch(voice_t *v, int ch)
{
    v->ch = (int8_t)ch;
    v->zone = (int8_t)(ch < 16 ? mpe_zone_of(ch) : -1);
    v->member = (uint8_t)(ch < 16 && mpe_is_member(ch));
    v->at_has = 0;
    v->at = 0.0f;
}

static void scatter(voice_t *v)
{
    int r;
    for (r = 0; r < CO_MTX_ROWS; r++) { v->rnd[0][r] = eng_frand(&v->rng); v->rnd[1][r] = eng_frand(&v->rng); }
}

static void env_start(voice_t *v)
{
    int i;
    for (i = 0; i < 3; i++) { v->e[i].st = ST_DEL; v->e[i].t = 0.0f; v->lph[i] = 0.0f; v->lcyc[i] = 0; }
    v->lage = 0.0f;
}

static void voice_start(voice_t *v, int part, int key, float vel, int ch, int u, int nu, int glide)
{
    int i, was = v->used;
    if (!was) {
        memset(v, 0, sizeof *v);
        v->rng = 0x9E3779B9u ^ ((uint32_t)key * 2654435761u) ^ (S.age * 7919u + 1u);
        if (!v->rng) v->rng = 1u;
        v->dir = 1;
        v->fresh = 1;
        v->ph1 = eng_rand(&v->rng);        /* free-running oscillators: no two notes start alike */
        v->ph2 = eng_rand(&v->rng);
    }
    v->used = v->gate = 1;
    v->dead = v->pedal = 0;
    v->part = (uint8_t)part;
    v->uni = (uint8_t)u;
    v->key = (int8_t)key;
    v->vel = vel;
    v->rvel = 0.0f;
    v->age = ++S.age;
    v->udet = nu > 1 ? 2.0f * (float)u / (float)(nu - 1) - 1.0f : 0.0f;
    set_ch(v, ch);
    S.side = !S.side;
    v->side = nu > 1 ? ((u & 1) ? 1.0f : -1.0f) * (float)(nu - u / 2) / (float)nu : S.side ? 1.0f : -1.0f;
    v->pitch_to = (float)key;
    v->pitch = glide && P.part[part].v[P_GLIDE] && S.last_pitch[part] > 0.0f ? S.last_pitch[part] : (float)key;
    scatter(v);
    env_start(v);
    for (i = 0; i < 3; i++) if (!was) v->e[i].lvl = 0.0f;
    S.last_voice = (int)(v - V);
}

static void release(voice_t *v);
static int any_gate(int part)
{
    int i;
    for (i = 0; i < CO_VOICES; i++)
        if (V[i].used && V[i].gate && V[i].part == part) return 1;
    return 0;
}

void eng_note_on(int part, int key, float vel, int ch)
{
    const int8_t *q = P.part[part].v;
    int nu = q[P_UNISON], u, i, mode = q[P_VMODE], held = any_gate(part), lim = quota(part);
    if (key < 0 || key > 127) return;
    if (nu > lim) nu = lim;
    if (nu < 1) nu = 1;
    if (!held)                             /* a first key: the MONO LFOs start again */
        for (i = 0; i < 3; i++)
            if (q[P_LF1 + 8 * i + 6] == LM_MONO) { S.shph[part][i] = 0.0f; S.shcyc[part][i]++; }
    if (mode != VM_POLY) {
        int was = S.stk[part].n, moved = 0, j;
        for (i = j = 0; i < S.stk[part].n; i++)
            if (S.stk[part].k[i] != key) { S.stk[part].k[j] = S.stk[part].k[i]; S.stk[part].v[j++] = S.stk[part].v[i]; }
        if (j == 16) { for (i = 1; i < 16; i++) { S.stk[part].k[i - 1] = S.stk[part].k[i]; S.stk[part].v[i - 1] = S.stk[part].v[i]; } j = 15; }
        S.stk[part].k[j] = (int8_t)key;
        S.stk[part].v[j] = vel;
        S.stk[part].n = j + 1;
        for (i = 0; i < CO_VOICES; i++) {
            voice_t *v = &V[i];
            if (!v->used || v->part != part || moved >= nu) continue;
            if (mode == VM_LEGATO && was > 0 && v->gate) {      /* played legato: only the pitch moves */
                v->pitch_to = (float)key;
                if (!q[P_GLIDE]) v->pitch = v->pitch_to;
                v->key = (int8_t)key;
                set_ch(v, ch);
                v->age = ++S.age;
            } else {
                float from = v->pitch;
                voice_start(v, part, key, vel, ch, moved, nu, 0);
                if (q[P_GLIDE] && mode == VM_MONO) v->pitch = from;
            }
            S.last_voice = i;
            moved++;
        }
        for (; moved < nu; moved++)
            voice_start(voice_alloc(part), part, key, vel, ch, moved, nu, mode == VM_MONO);
        S.last_pitch[part] = (float)key;
        return;
    }
    for (i = 0; i < CO_VOICES; i++)        /* the same key again: its own voices, while they ring */
        if (V[i].used && V[i].part == part && V[i].key == key && V[i].ch == ch) { V[i].pedal = 0; release(&V[i]); }
    for (u = 0; u < nu; u++)
        voice_start(voice_alloc(part), part, key, vel, ch, u, nu, 1);
    S.last_pitch[part] = (float)key;
}

static void release(voice_t *v)
{
    int i;
    v->gate = 0;
    for (i = 0; i < 3; i++) {
        const int8_t *q = &P.part[v->part].v[P_E1 + 8 * i];
        if (v->e[i].st == ST_IDLE) continue;
        if (q[6] && v->e[i].st != ST_REL) v->e[i].lvl *= (float)q[2] * (1.0f / 99.0f);   /* a loop: from its depth */
        v->e[i].st = ST_REL;
    }
}
static void let_go(voice_t *v)
{
    if (S.sustain) v->pedal = 1;
    else release(v);
}

void eng_note_off(int part, int key, int relvel, int ch)
{
    int i, j;
    if (P.part[part].v[P_VMODE] != VM_POLY) {
        int n = S.stk[part].n, top = n && S.stk[part].k[n - 1] == key;
        for (i = j = 0; i < n; i++)
            if (S.stk[part].k[i] != key) { S.stk[part].k[j] = S.stk[part].k[i]; S.stk[part].v[j++] = S.stk[part].v[i]; }
        S.stk[part].n = j;
        for (i = 0; i < CO_VOICES; i++) {
            voice_t *v = &V[i];
            if (!v->used || !v->gate || v->part != part) continue;
            if (!j) {
                v->rvel = (float)relvel / 127.0f;
                let_go(v);
            } else if (top) {              /* back to the key still down */
                v->key = S.stk[part].k[j - 1];
                v->pitch_to = (float)v->key;
                if (!P.part[part].v[P_GLIDE]) v->pitch = v->pitch_to;
                S.last_pitch[part] = v->pitch_to;
            }
        }
        return;
    }
    for (i = 0; i < CO_VOICES; i++)
        if (V[i].used && V[i].gate && V[i].part == part && V[i].key == key && V[i].ch == ch) {
            V[i].rvel = (float)relvel / 127.0f;
            let_go(&V[i]);
        }
}

void eng_all_off(void)
{
    int i;
    S.sustain = 0;
    S.stk[0].n = S.stk[1].n = 0;
    for (i = 0; i < CO_VOICES; i++)
        if (V[i].used && V[i].gate) let_go(&V[i]);
}

void eng_ctl(int type, int a)
{
    int i;
    switch (type) {
    case SQ_WHEEL: S.wheel = (float)a / 127.0f; break;
    case SQ_SUSTAIN:
        S.sustain = a >= 64;
        if (!S.sustain)
            for (i = 0; i < CO_VOICES; i++)
                if (V[i].used && V[i].pedal) { V[i].pedal = 0; let_go(&V[i]); }
        break;
    case SQ_CC0 + 11: S.exp1 = (float)a / 127.0f; break;   /* the expression pedals: CC 11 and CC 4 */
    case SQ_CC0 + 4: S.exp2 = (float)a / 127.0f; break;
    default: break;
    }
}

static float curve(int v, int c)
{
    static const float E[6] = {0.45f, 0.65f, 1.0f, 1.4f, 2.0f, 2.8f};
    if (c >= 6) return 1.0f;
    return v <= 0 ? 0.0f : fm_powf((float)v / 127.0f, E[c]);
}
float eng_vel(int v) { return curve(v < 1 ? 1 : v, G.vel_curve); }

void eng_expr(int ch, int kind, int v)
{
    chx_t *c;
    int i;
    if (ch < 0 || ch > 15) return;
    c = &S.chx[ch];
    switch (kind) {
    case EX_BEND: c->bend = (float)v / (v < 0 ? 8192.0f : 8191.0f); break;
    case EX_PRESS:
        c->press = (float)v / 16383.0f;
        if (mpe_zone_of(ch) >= 0) S.zone_press[mpe_zone_of(ch)] = 1;
        break;
    case EX_AT: c->at = curve(v >> 7, G.at_curve % 6); break;
    case EX_TIMBRE: c->timbre = (float)v / 16383.0f; break;
    case EX_RANGE: c->range = 0.01f * (float)v; break;
    case EX_RESET:
        c->bend = c->press = c->at = c->timbre = 0.0f;
        if (mpe_zone_of(ch) >= 0) S.zone_press[mpe_zone_of(ch)] = 0;
        for (i = 0; i < CO_VOICES; i++)
            if (V[i].used && V[i].gate && V[i].ch == ch) let_go(&V[i]);
        break;
    default: break;
    }
}
void eng_poly_pressure(int key, int ch, int v)
{
    int i;
    for (i = 0; i < CO_VOICES; i++)
        if (V[i].used && V[i].gate && V[i].key == key && (V[i].ch == ch || V[i].ch == CH_SEQ)) {
            V[i].at = curve(v, G.at_curve % 6);
            V[i].at_has = 1;
        }
}

/* ----------------------------------------------------------------------- the queue, the program --- */
enum { EV_ON, EV_OFF, EV_PRESS, EV_PLAY };
#define QN 64u
static struct { uint8_t t, a, b; } q[QN];
static volatile uint32_t q_w, q_r;
static void put(int t, int a, int b)
{
    uint32_t w = q_w;
    if (w - q_r >= QN) return;
    q[w % QN].t = (uint8_t)t; q[w % QN].a = (uint8_t)a; q[w % QN].b = (uint8_t)b;
    __asm__ volatile("" ::: "memory");
    q_w = w + 1;
}
void co_note_on(int key, int vel) { put(EV_ON, key, vel); }
void co_note_off(int key) { put(EV_OFF, key, 0); }
void co_pressure(int key, int v) { put(EV_PRESS, key, v); }
void co_play(void) { put(EV_PLAY, 0, 0); }
void co_midi_isr(int status, int d1, int d2) { mpe_midi(status, d1, d2); }
void co_clock_isr(int what) { seq_clock(what); }

static co_prog_t pbuf[2];
static co_global_t gbuf;
static volatile int p_cur, p_new, g_new;
void co_set_prog(const co_prog_t *p)
{
    int w;
    p_new = 0;                             /* (the render leaves the buffers alone while one is written) */
    __asm__ volatile("" ::: "memory");
    w = !p_cur;
    pbuf[w] = *p;
    __asm__ volatile("" ::: "memory");
    p_cur = w;
    p_new = 1;
}
void co_set_global(const co_global_t *g) { gbuf = *g; __asm__ volatile("" ::: "memory"); g_new = 1; }

/* --------------------------------------------------------------------------------------- the render --- */
static float c2_l[CO_BLOCK_MAX], c2_r[CO_BLOCK_MAX], mix_l[CO_BLOCK_MAX], mix_r[CO_BLOCK_MAX];
static uint32_t job_n;
static volatile int shed_req;

static void cpu2_job(uint32_t arg)
{
    uint32_t i;
    (void)arg;
    for (i = 0; i < job_n; i++) c2_l[i] = c2_r[i] = 0.0f;
    for (i = 0; i < CO_VOICES; i++)
        if (V[i].used && V[i].core2) voice_block(&V[i], c2_l, c2_r, job_n, &W[1]);
}
static int bounded(const float *x, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++)
        if (!(x[i] > -64.0f && x[i] < 64.0f)) return 0;
    return 1;
}
static void voice_free(voice_t *v) { v->used = v->gate = v->dead = v->pedal = 0; }

/* the matrix on the program's own values: Magnolia takes the highest of the voices, GARDENIA the last note's */
static void prog_mods(void)
{
    const voice_t *v = &V[S.last_voice];
    mod_t m;
    int pt, r, i;
    for (r = 0; r < D_P0; r++) S.gm[r] = 0.0f;
    sources(v, &m);
    for (i = 0; i < 3; i++) m.src[S_ENV1 + i] = v->used ? v->e[i].lvl : 0.0f;
    for (i = 0; i < 3; i++) {
        const float *f = PF[v->part] + P_LF1 + 8 * i;
        int sh = f[6] > 0.5f && f[6] < 2.5f;
        float ph = sh ? S.shph[v->part][i] : v->lph[i];
        m.src[S_LFO1 + i] = lfo_val(f, ph >= 1.0f ? 0.0f : ph, sh ? 1234u + (uint32_t)i : v->rng + (uint32_t)i * 77u,
                                    sh ? S.shcyc[v->part][i] : v->lcyc[i], 0);
    }
    for (pt = 0; pt < (P.g[G_MODE] == MD_SINGLE ? 1 : 2); pt++)
        for (r = 0; r < CO_MTX_ROWS; r++) {
            int s = P.part[pt].x[r].src, d = P.part[pt].x[r].dst;
            if (s && d >= D_DRIVE && d <= D_WET2)
                S.gm[d] += (float)P.part[pt].x[r].amt * (s == S_POLYMOVE ? v->rnd[pt][r] : m.src[s]);
        }
}

void co_render(float *l, float *r, uint32_t n)
{
    uint32_t i, k, nv = 0, t0 = plat_ticks24();
    int use2, handed, pt;
    fx_ctl_t fc;
    if (n > CO_BLOCK_MAX) n = CO_BLOCK_MAX;
    if (g_new) {
        int was = G.midi;
        g_new = 0;
        G = gbuf;
        tuning_set(&G);
        if (G.midi != was) { eng_all_off(); mpe_set_mode(G.midi); }
        if (G.voices < 2 || G.voices > CO_VOICES) G.voices = CO_VOICES;
        if (S.allowed > G.voices || !S.shed_hold) S.allowed = G.voices;
    }
    if (p_new) {
        int md = P.g[G_MODE], v0 = P.part[0].v[P_VMODE], v1 = P.part[1].v[P_VMODE], ch;
        p_new = 0;
        ch = md != pbuf[p_cur].g[G_MODE] || v0 != pbuf[p_cur].part[0].v[P_VMODE] || v1 != pbuf[p_cur].part[1].v[P_VMODE];
        if (ch) eng_all_off();
        seq_set(&pbuf[p_cur], ch);         /* (its notes let go under the old program) */
        P = pbuf[p_cur];
        for (pt = 0; pt < 2; pt++)
            for (i = 0; i < NP; i++) PF[pt][i] = (float)P.part[pt].v[i];
        S.macro_to = ((float)P.g[G_MACRO] - 99.0f) * (1.0f / 99.0f);
    }
    S.macro += (S.macro_to - S.macro) * 0.3f;
    while (q_r != q_w) {
        int t = q[q_r % QN].t, a = q[q_r % QN].a, b = q[q_r % QN].b;
        __asm__ volatile("" ::: "memory");
        q_r++;
        if (t == EV_ON) seq_note_on(a, b, CH_LOCAL);
        else if (t == EV_OFF) seq_note_off(a, 64, CH_LOCAL);
        else if (t == EV_PRESS) eng_poly_pressure(a, CH_LOCAL, b);
        else seq_play();
    }
    seq_block(n);
    if (shed_req) {                        /* the last render ran long: a voice fewer for a while */
        shed_req = 0;
        if (S.allowed > 3) S.allowed--;
        S.shed_hold = 1;
        S.ok_blocks = 0;
        for (i = k = 0; i < CO_VOICES; i++) k += V[i].used;
        if ((int)k > S.allowed) {
            uint32_t a = 0xFFFFFFFFu;
            int best = -1;
            for (i = 0; i < CO_VOICES; i++)
                if (V[i].used && !V[i].gate && V[i].age < a) { a = V[i].age; best = (int)i; }
            if (best >= 0) voice_free(&V[best]);
        }
    }
    for (i = 0; i < n; i++) mix_l[i] = mix_r[i] = 0.0f;
    use2 = plat_cpu2_on();
    for (i = k = 0; i < CO_VOICES; i++) {
        V[i].core2 = 0;
        if (V[i].used) { nv++; V[i].core2 = (uint8_t)(use2 && (k++ & 1u)); }
    }
    job_n = n;
    handed = use2 && nv > 1 && plat_cpu2_run(cpu2_job, 0);
    for (i = 0; i < CO_VOICES; i++)
        if (V[i].used && (!handed || !V[i].core2)) voice_block(&V[i], mix_l, mix_r, n, &W[0]);
    if (handed && plat_cpu2_wait() != 0) { /* given up: its voices here, now */
        handed = 0;
        for (i = 0; i < CO_VOICES; i++)
            if (V[i].used && V[i].core2) voice_block(&V[i], mix_l, mix_r, n, &W[0]);
    }
    if (handed) {
        if (bounded(c2_l, n) && bounded(c2_r, n))
            for (i = 0; i < n; i++) { mix_l[i] += c2_l[i]; mix_r[i] += c2_r[i]; }
        else
            for (i = 0; i < CO_VOICES; i++) if (V[i].used && V[i].core2) voice_free(&V[i]);
    }
    if (!bounded(mix_l, n) || !bounded(mix_r, n)) {    /* never into the speakers */
        for (i = 0; i < CO_VOICES; i++) voice_free(&V[i]);
        for (i = 0; i < n; i++) mix_l[i] = mix_r[i] = 0.0f;
    }
    for (pt = 0; pt < 2; pt++)             /* the shared LFOs go on */
        for (i = 0; i < 3; i++) {
            S.shph[pt][i] += lfo_hz(PF[pt][P_LF1 + 8 * i]) * (float)n / FS;
            if (S.shph[pt][i] >= 1.0f) { S.shph[pt][i] -= 1.0f; S.shcyc[pt][i]++; }
        }
    prog_mods();
    fc.drive = unit((float)P.g[G_DRIVE] + S.gm[D_DRIVE], 0.0f, 99.0f);
    fc.post = unit((float)P.g[G_POST] + S.gm[D_POST], 0.0f, 99.0f);
    fc.bpm = seq_bpm();
    for (i = 0; i < 2; i++) {
        const uint8_t *g = &P.g[i ? G_T2 : G_T1];
        const float *x = &S.gm[i ? D_TIME2 : D_TIME1];
        fc.s[i].t = g[0];
        fc.s[i].time = unit((float)g[1] + x[0], 0.0f, 99.0f);
        fc.s[i].par = unit((float)g[2] + x[1], 0.0f, 99.0f);
        fc.s[i].wet = unit((float)g[3] + x[2], 0.0f, 99.0f);
        fc.s[i].sync = g[4];
    }
    fx_process(mix_l, mix_r, n, &fc);
    for (i = 0; i < n; i++) { l[i] = mix_l[i]; r[i] = mix_r[i]; }
    {
        const voice_t *v = &V[S.last_voice];
        uint32_t snd[4] = {0, 0, 0, 0};
        float load = (float)(plat_ticks24() - t0) / ((float)n * (24000000.0f / FS));
        meter.load += (load - meter.load) * 0.05f;
        if (load < 0.6f && S.shed_hold && ++S.ok_blocks > 1700u) {
            S.ok_blocks = 0;
            if (S.allowed < G.voices) S.allowed++;
            if (S.allowed >= G.voices) S.shed_hold = 0;
        }
        meter.voices = 0;
        for (i = 0; i < CO_VOICES; i++) {
            if (V[i].used && V[i].dead) voice_free(&V[i]);
            if (!V[i].used) continue;
            meter.voices++;
            snd[(V[i].key & 127) >> 5] |= 1u << (V[i].key & 31);
        }
        for (i = 0; i < 4; i++) meter.sounding[i] = snd[i];
        meter.allowed = (uint32_t)S.allowed;
        meter.cpu2 = (uint8_t)use2;
        meter.bpm = fc.bpm;
        meter.morph = v->o_morph; meter.fm = v->o_fm; meter.fold = v->o_fold; meter.w1 = v->o_w1; meter.w2 = v->o_w2;
        seq_meter(&meter);
        mpe_meter(&meter);
    }
}

void co_panic(void)
{
    int i;
    for (i = 0; i < CO_VOICES; i++) voice_free(&V[i]);
    S.stk[0].n = S.stk[1].n = 0;
    S.sustain = 0;
    seq_panic();
    fx_clear();
}
void co_shed(void) { shed_req = 1; }
const co_meter_t *co_meter(void) { return &meter; }

void co_init(void)
{
    int i, pt;
    memset(V, 0, sizeof V);
    memset(&S, 0, sizeof S);
    S.allowed = CO_VOICES;
    co_prog_init(&P);
    for (pt = 0; pt < 2; pt++)
        for (i = 0; i < NP; i++) PF[pt][i] = (float)P.part[pt].v[i];
    mpe_init();
    tuning_set(&G);
    seq_init();
    fx_init();
}

float co_shape(float turns, float wave, float harm, float fold)
{
    float x = unit(wave, 0.0f, 99.0f) * (1.0f / 33.0f), h = harm * (1.0f / 99.0f), y, f = fold * (1.0f / 99.0f);
    int seg = (int)x;
    uint32_t ph;
    turns -= fm_floorf(turns);
    ph = (uint32_t)(turns * 65536.0f) << 16;
    if (seg > 2) seg = 2;
    y = w_mix(ph, seg, x - (float)seg, 25.0f, 49.0f, 0.92f * h, -h);
    return fold > 0.5f ? fold1(y * (1.0f + 7.0f * f * f)) : y;
}
float co_lfo_shape(const int8_t *q, float turns)
{
    float p[8];
    int i, c = (int)turns;
    for (i = 0; i < 8; i++) p[i] = (float)q[i];
    return q[6] == LM_ENV ? (c ? 0.0f : lfo_val(p, turns, 5u, 0, 1)) : lfo_val(p, turns - (float)c, 5u, (uint32_t)c, 0);
}
