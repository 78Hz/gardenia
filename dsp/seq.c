/* SPDX-License-Identifier: MPL-2.0 */
/* GARDENIA — between the keys and the voices: which part a key plays (SINGLE, MORPH, DUAL, SPLIT), and each part's
 * arpeggiator and 16-step sequencer, on one tempo (its own, or MIDI clock's). Runs in the render, a block at a time. */
#include "engine.h"

#define FS CO_FS
#define LISTN 16

typedef struct {
    int8_t list[LISTN];                    /* the keys down (or held), in the order played */
    uint8_t lvel[LISTN];
    int n, phys;                           /* phys: keys really down */
    int idx, dir;
    int sounding;                          /* its note now, -1 none */
    float next, gate;                      /* beats to the next step, to the note's end */
    int odd;                               /* the swing's off beat */
    int step;                              /* the sequencer's */
} trk_t;
static trk_t T[2];
static struct {
    int play;
    float beat;                            /* 0 .. 192, wraps */
    float bpm, ext_bpm;
    int ext, run;                          /* MIDI clock heard lately; its transport */
    uint32_t samp, last, pulses;
    float pend;                            /* clock pulses not yet played, in beats */
    uint32_t rng;
} C;
static co_part_t const *PT[2];
static co_prog_t cur;

void seq_init(void)
{
    memset(&C, 0, sizeof C);
    memset(T, 0, sizeof T);
    T[0].sounding = T[1].sounding = -1;
    C.rng = 0xC0A0113Au;
    co_prog_init(&cur);
    PT[0] = &cur.part[0];
    PT[1] = &cur.part[1];
}

static void stop_note(int k)
{
    if (T[k].sounding >= 0) eng_note_off(k, T[k].sounding, 64, CH_SEQ);
    T[k].sounding = -1;
}
void seq_panic(void)
{
    int k;
    for (k = 0; k < 2; k++) { T[k].n = T[k].phys = 0; T[k].sounding = -1; }
    C.play = 0;
}
void seq_set(const co_prog_t *p, int panic)
{
    int k;
    for (k = 0; k < 2; k++) {
        if (panic || (PT[k]->v[P_ARP] && !p->part[k].v[P_ARP])) { if (!C.play) stop_note(k); T[k].n = 0; T[k].phys = 0; }
        if (panic) stop_note(k);
        if (!p->part[k].v[P_AHOLD] && PT[k]->v[P_AHOLD] && !T[k].phys) T[k].n = 0;
    }
    if (panic) C.play = 0;
    cur = *p;
}

/* ------------------------------------------------------------------------------- the arpeggiators --- */
static int sorted(const trk_t *t, int8_t *s)
{
    int i, j;
    for (i = 0; i < t->n; i++) {
        for (j = i; j > 0 && s[j - 1] > t->list[i]; j--) s[j] = s[j - 1];
        s[j] = t->list[i];
    }
    return t->n;
}
static int arp_next(int k, int *vel)
{
    trk_t *t = &T[k];
    const int8_t *v = PT[k]->v;
    int8_t s[LISTN];
    int n = sorted(t, s), tot = n * v[P_AOCT], i, key;
    if (!n) return -1;
    switch (v[P_AMODE]) {
    case AM_DOWN: t->idx = t->idx <= 0 || t->idx > tot ? tot - 1 : t->idx - 1; break;
    case AM_UPDN:
        if (tot < 2) { t->idx = 0; break; }
        if (t->idx >= tot - 1) t->dir = -1;
        if (t->idx <= 0) t->dir = 1;
        if (t->idx < 0) t->idx = 0; else t->idx += t->dir;
        if (t->idx >= tot) t->idx = tot - 1;
        break;
    case AM_RND: t->idx = (int)(eng_rand(&C.rng) % (uint32_t)tot); break;
    default: t->idx = t->idx + 1 >= tot ? 0 : t->idx + 1; break;
    }
    key = s[t->idx % n];
    *vel = 100;
    for (i = 0; i < t->n; i++) if (t->list[i] == key) *vel = t->lvel[i];
    key += tuning_interval(12 * (t->idx / n));
    return key > 127 ? -1 : key;
}

/* a step: the sequencer's while it plays, else the arpeggiator's */
static void step(int k)
{
    trk_t *t = &T[k];
    const co_part_t *p = PT[k];
    float len = co_div_beats(p->v[P_ADIV]), sw = 0.0066f * (float)p->v[P_ASWING];
    int key = -1, vel = 100, slot = p->v[P_SLOT];
    stop_note(k);
    if (C.play && p->len[slot]) {
        if (t->step >= p->len[slot]) t->step = 0;
        key = p->seq[slot][t->step++];
    } else if (p->v[P_ARP]) {
        key = arp_next(k, &vel);
    }
    len *= t->odd ? 1.0f - sw : 1.0f + sw;
    t->odd = !t->odd;
    t->next += len;
    t->gate = len * 0.01f * (float)p->v[P_AGATE];
    if (key >= 0) {
        eng_note_on(k, key, eng_vel(vel), CH_SEQ);
        t->sounding = key;
    }
}
static int running(int k)
{
    if (C.play && PT[k]->len[PT[k]->v[P_SLOT]] && (k == 0 || cur.g[G_MODE] >= MD_DUAL)) return 1;
    return PT[k]->v[P_ARP] && T[k].n > 0;
}

/* ------------------------------------------------------------------------------------------ the keys --- */
static void part_on(int k, int key, int vel, int ch)
{
    trk_t *t = &T[k];
    int i;
    if (!PT[k]->v[P_ARP]) { eng_note_on(k, key, eng_vel(vel), ch); return; }
    if (PT[k]->v[P_AHOLD] && t->phys == 0) t->n = 0;   /* held: a new chord starts the list again */
    t->phys++;
    for (i = 0; i < t->n; i++) if (t->list[i] == key) return;
    if (t->n == LISTN) return;
    i = running(k);
    t->list[t->n] = (int8_t)key;
    t->lvel[t->n++] = (uint8_t)vel;
    if (!i) { t->next = 0.0f; t->idx = -1; t->dir = 1; t->odd = 0; }   /* the first key plays at once */
}
static void part_off(int k, int key, int rel, int ch)
{
    trk_t *t = &T[k];
    int i, j;
    if (!PT[k]->v[P_ARP]) { eng_note_off(k, key, rel, ch); return; }
    if (t->phys > 0) t->phys--;
    if (PT[k]->v[P_AHOLD]) return;
    for (i = j = 0; i < t->n; i++)
        if (t->list[i] != key) { t->list[j] = t->list[i]; t->lvel[j++] = t->lvel[i]; }
    t->n = j;
    if (!j && !running(k)) stop_note(k);
}
void seq_note_on(int key, int vel, int ch)
{
    int m = cur.g[G_MODE];
    if (m == MD_DUAL) { part_on(0, key, vel, ch); part_on(1, key, vel, ch); }
    else part_on(m == MD_SPLIT && key >= cur.g[G_SPLIT], key, vel, ch);
}
void seq_note_off(int key, int rel, int ch)
{
    int m = cur.g[G_MODE];
    if (m == MD_DUAL) { part_off(0, key, rel, ch); part_off(1, key, rel, ch); }
    else part_off(m == MD_SPLIT && key >= cur.g[G_SPLIT], key, rel, ch);
}

/* -------------------------------------------------------------------------------------------- time --- */
void seq_play(void)
{
    int k;
    C.play = !C.play;
    for (k = 0; k < 2; k++) { stop_note(k); T[k].step = 0; T[k].next = 0.0f; T[k].odd = 0; }
    if (C.play) C.beat = 0.0f;
}
void seq_clock(int what)
{
    int k;
    if (what == 0xFA) {
        C.beat = 0.0f; C.pend = 0.0f; C.pulses = 0;
        if (C.play) C.play = 0;
        seq_play();
    } else if (what == 0xFC) {
        if (C.play) seq_play();
        for (k = 0; k < 2; k++) stop_note(k);
    } else {
        if (C.pulses && C.samp - C.last < 8u * 24u * 2000u && ++C.pulses > 24u) {   /* the tempo, over a beat */
            float b = 60.0f * FS / (float)(C.samp - C.last);
            if (b > 20.0f && b < 400.0f) C.ext_bpm = C.ext_bpm > 0.0f ? C.ext_bpm + 0.5f * (b - C.ext_bpm) : b;
            C.last = C.samp;
            C.pulses = 1;
        } else if (!C.pulses) {
            C.last = C.samp;
            C.pulses = 1;
        }
        C.pend += 1.0f / 24.0f;
        C.ext = (int)(FS * 0.5f);          /* the clock is in charge until half a second without it */
    }
}
float seq_bpm(void) { return C.ext > 0 && C.ext_bpm > 0.0f ? C.ext_bpm : 2.0f * (float)cur.g[G_BPM2]; }
float seq_beat(void) { return C.beat; }

void seq_block(uint32_t n)
{
    float d;
    int k, guard;
    C.samp += n;
    if (C.ext > 0) {
        C.ext -= (int)n;
        d = C.pend;
        C.pend = 0.0f;
        if (C.ext <= 0) { C.pulses = 0; C.ext_bpm = 0.0f; }
    } else {
        d = (float)n / FS * seq_bpm() / 60.0f;
    }
    C.beat += d;
    if (C.beat >= 192.0f) C.beat -= 192.0f;
    for (k = 0; k < 2; k++) {
        trk_t *t = &T[k];
        if (t->sounding >= 0) {
            t->gate -= d;
            if (t->gate <= 0.0f) stop_note(k);
        }
        if (!running(k)) continue;
        t->next -= d;
        for (guard = 0; t->next <= 0.0f && guard < 4; guard++) step(k);
    }
}
void seq_meter(co_meter_t *m)
{
    m->play = (uint8_t)C.play;
    m->step[0] = (uint8_t)T[0].step;
    m->step[1] = (uint8_t)T[1].step;
}
