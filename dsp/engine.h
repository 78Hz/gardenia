/* SPDX-License-Identifier: MPL-2.0 */
/* GARDENIA — what the engine's files share. */
#pragma once
#include "gardenia.h"
#include "fastmath.h"
#define memset __builtin_memset
#define memcpy __builtin_memcpy
#define CH_LOCAL 16                        /* notes from the FM-1's own keys */
#define CH_SEQ 17                          /* from the arpeggiators and sequencers */

/* the voices (engine.c); vel 0..1 */
void eng_note_on(int part, int key, float vel, int ch);
void eng_note_off(int part, int key, int relvel, int ch);
void eng_all_off(void);
float eng_vel(int v);
void eng_poly_pressure(int key, int ch, int v);
enum { SQ_WHEEL = 1, SQ_SUSTAIN = 3, SQ_CC0 = 16 };
void eng_ctl(int type, int a);
enum { EX_BEND, EX_PRESS, EX_AT, EX_TIMBRE, EX_RANGE, EX_RESET };
void eng_expr(int ch, int kind, int v);

/* the keys on their way to the voices: the parts, the arpeggiators, the sequencers (seq.c) */
void seq_init(void);
void seq_set(const co_prog_t *p, int panic);
void seq_note_on(int key, int vel, int ch);
void seq_note_off(int key, int relvel, int ch);
#define seq_expr eng_expr
#define seq_ctl eng_ctl
void seq_block(uint32_t n);
void seq_play(void);
void seq_clock(int what);
void seq_panic(void);
float seq_bpm(void);
float seq_beat(void);
void seq_meter(co_meter_t *m);
float co_div_beats(int i);                 /* a note value, in beats */
#define NDIV 13

/* MIDI and MPE in (mpe.c) */
void mpe_init(void);
void mpe_set_mode(int midi);
void mpe_midi(int status, int d1, int d2);
int mpe_zone_of(int ch);
int mpe_is_member(int ch);
void mpe_meter(co_meter_t *m);

/* the tuning (tuning.c) */
void tuning_set(const co_global_t *g);
float tuning_l2(float steps);
int tuning_edo(void);
int tuning_interval(int semis);
void tuning_cents(int system, int root, float out[12]);

/* the distortion and the two effects (fx.c) */
typedef struct { float drive, post; struct { int t, sync; float time, par, wet; } s[2]; float bpm; } fx_ctl_t;
void fx_init(void);
void fx_clear(void);
void fx_process(float *l, float *r, uint32_t n, const fx_ctl_t *c);

static inline uint32_t eng_rand(uint32_t *s) { uint32_t x = *s; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return *s = x; }
static inline float eng_frand(uint32_t *s) { return (float)(int32_t)eng_rand(s) * (1.0f / 2147483648.0f); }
static inline float csat(float x)          /* straight near 0, round to +-1 at +-1.5, held there */
{
    x = x > 1.5f ? 1.5f : x < -1.5f ? -1.5f : x;
    return x - 0.1481481f * x * x * x;
}
