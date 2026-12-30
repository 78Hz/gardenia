/* SPDX-License-Identifier: MPL-2.0 */
/* GARDENIA — a through-zero FM polysynth for the M-VAVE FM-1, after the architecture of Frap Tools' Magnolia.
 * The engine's interface: the program (two parts), notes and controllers in, audio out.
 *
 * Every value of a part is one signed byte in co_part_t.v[], described by one table (dsp/params.c). The panel, the
 * matrix, the morph between the parts, the CC map and the range checks all read that table.
 *
 * Threads: co_render() runs in the audio interrupt. The main loop reaches it through a small lock-free queue and a
 * double-buffered program, taken at the next block. */
#pragma once
#include <stdint.h>

#define CO_FS 44117.647f                   /* the FM-1's real rate: 24 MHz / 544 */
#define CO_VOICES 8
#define CO_BLOCK_MAX 256u
#define CO_MTX_ROWS 12
#define CO_SEQ_SLOTS 4
#define CO_SEQ_STEPS 16
#define CO_MIDI_MPE 17                     /* the part's MIDI: 0 omni, 1..16 one channel, 17 MPE */

/* ------------------------------------------------------------------------------ a part's values --- */
enum {
    P_OCT1, P_WAVE1, P_SEMI1, P_SYNC, P_FM, P_FMENV, P_SMOOTH, P_FOLD, P_KT1,
    P_OCT2, P_WAVE2, P_HARM, P_FINE, P_HZ, P_KT2,
    P_L1, P_L2, P_LN,
    P_HPF, P_HRES, P_LPF, P_LRES, P_FFM, P_FFSRC, P_FFDST, P_ENVH, P_ENVL, P_TRKH, P_TRKL,
    P_E1, P_E1A = P_E1, P_E1D, P_E1S, P_E1R, P_E1DEL, P_E1H, P_E1LOOP, P_E1SLOW,
    P_E2, P_E3 = P_E2 + 8,
    P_LF1 = P_E3 + 8, P_LRATE = P_LF1, P_LWAVE, P_LAMP, P_LDEL, P_LBEND, P_LPHASE, P_LMODE, P_LUNI,
    P_LF2, P_LF3 = P_LF2 + 8,
    P_AMP = P_LF3 + 8, P_PAN, P_SPREAD, P_VMODE, P_UNISON, P_UDET, P_GLIDE, P_BEND,
    P_ARP, P_AMODE, P_AOCT, P_ADIV, P_AGATE, P_ASWING, P_AHOLD, P_SLOT,
    NP
};
enum { VM_POLY, VM_MONO, VM_LEGATO, NVM };
enum { LM_POLY, LM_MONO, LM_FREE, LM_SYNC, LM_ENV, NLM };
enum { AM_UP, AM_DOWN, AM_UPDN, AM_RND, NAM };
/* the program's own values (bytes, unsigned) */
enum { G_MODE, G_MORPH, G_SPLIT, G_VOICESA, G_BPM2, G_MACRO, G_DRIVE, G_POST,
       G_T1, G_TIME1, G_PAR1, G_WET1, G_SYN1, G_T2, G_TIME2, G_PAR2, G_WET2, G_SYN2, NG };
enum { MD_SINGLE, MD_MORPH, MD_DUAL, MD_SPLIT, NMD };
enum { FX_OFF, FX_CHO1, FX_CHO2, FX_DLY1, FX_DLY2, NFX };
/* the matrix's sources: Magnolia's sixteen, and MPE's timbre */
enum { S_NONE, S_ENV1, S_ENV2, S_ENV3, S_LFO1, S_LFO2, S_LFO3, S_VEL, S_RVEL, S_AT, S_KEY, S_WHEEL, S_BEND, S_MACRO,
       S_POLYMOVE, S_EXP1, S_EXP2, S_TIMBRE, NSRC };
/* its destinations: a few of their own, then the part's values (D_P0 + P_*), those the table lets it move */
enum { D_NONE, D_PITCH, D_PITCH1, D_PITCH2, D_CUTS, D_MORPH, D_DRIVE, D_POST, D_TIME1, D_PAR1, D_WET1, D_TIME2, D_PAR2,
       D_WET2, D_P0 = 16, NDEST = D_P0 + NP };

/* how a value reads on the panel */
enum { U_NUM, U_BIP, U_SW, U_OCT, U_WAVE, U_HZ, U_CUT, U_SRC3, U_DST, U_PCT2, U_TIME, U_LWAVE, U_LRATE, U_LMODE, U_VMODE,
       U_AMODE, U_DIV, U_MODE, U_KEY, U_BPM2, U_FX, U_FINE, U_ONE };
typedef struct {
    const char *label, *full;
    int16_t lo, hi, def;
    uint8_t unit, mod;                     /* mod: morphs and takes the matrix; else a choice */
} co_pdef_t;
extern const co_pdef_t CO_P[NP], CO_G[NG];

typedef struct {
    int8_t v[NP];
    struct { uint8_t src, dst; int8_t amt; } x[CO_MTX_ROWS];
    int8_t seq[CO_SEQ_SLOTS][CO_SEQ_STEPS];   /* a key, or -1 a rest */
    uint8_t len[CO_SEQ_SLOTS];
} co_part_t;
typedef struct {
    char name[10];
    uint8_t g[NG];
    co_part_t part[2];
} co_prog_t;

/* the tunings (dsp/tuning.c, KIST's) */
enum { TS_EQUAL, TS_WERCKMEISTER3, TS_MEANTONE, TS_KIRNBERGER3, TS_VALLOTTI, NTS };
typedef struct {
    uint16_t a_hz100;
    uint8_t system, edo, root, vel_curve, at_curve, voices, midi, rsv[3];
} co_global_t;

typedef struct {
    uint32_t voices, allowed;
    float load, bpm;
    uint32_t sounding[4];
    uint8_t cpu2, rec, play, step[2];      /* the sequencer: recording, playing, each part's step now */
    uint8_t rec_n;
    uint8_t mpe_lower, mpe_upper;
    float morph, fm, fold, w1, w2;         /* the last voice's, for the screen */
} co_meter_t;

void co_init(void);
void co_set_prog(const co_prog_t *p);
void co_set_global(const co_global_t *g);
void co_render(float *l, float *r, uint32_t n);
void co_panic(void);
void co_shed(void);
const co_meter_t *co_meter(void);
void co_note_on(int key, int vel);
void co_note_off(int key);
void co_pressure(int key, int v);
void co_play(void);                        /* the sequencers start / stop */
void co_midi_isr(int status, int d1, int d2);
void co_clock_isr(int what);

/* names and texts (dsp/params.c) */
void co_part_init(co_part_t *p);
void co_prog_init(co_prog_t *p);
void co_prog_clamp(co_prog_t *p);
void co_text(const co_pdef_t *d, int v, char *out);
const char *co_src_name(int s);
void co_dst_name(int d, char *out);
int co_dst_ok(int d);
/* the oscillators' shapes, for the screen: phase in turns; wave, harm, fold as the panel's values */
float co_shape(float turns, float wave, float harm, float fold);
float co_lfo_shape(const int8_t *q, float turns);
float fx_time_ms(int t, float v);
/* the factory sounds (dsp/presets.c) */
extern const int CO_PRESETS;
void co_preset(int n, co_prog_t *p);
