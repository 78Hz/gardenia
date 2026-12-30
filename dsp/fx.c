/* SPDX-License-Identifier: MPL-2.0 */
/* GARDENIA — after the voices: a stereo distortion (DRIVE, POST), then two effects one into the other, each a chorus
 * (CHO 1), a chorus whose level moves with its LFO (CHO 2), a short stereo delay (DLY 1) or a long ping-pong one (DLY 2). */
#include "engine.h"
#include "rv_common.h"
#include "plat.h"

#define FS CO_FS
#define LINE 26000                         /* 0.59 s; DLY 2 keeps it at half the rate: 1.18 s */
static uint16_t line[2][2][LINE] PLAT_POOL;

typedef struct {
    int t, w, half;
    float ph, d, lp[2], hp[2], hold[2], acc[2], fade;
} slot_t;
static struct {
    slot_t s[2];
    float gain, post, bias_x[2], bias_y[2];
} F;
static float os_l[2 * CO_BLOCK_MAX], os_r[2 * CO_BLOCK_MAX];
static hb_t hbl, hbr, hbu;

static void slot_clear(int i)
{
    slot_t *s = &F.s[i];
    memset(line[i], 0, sizeof line[i]);
    s->w = s->half = 0;
    s->d = 0.0f;
    s->lp[0] = s->lp[1] = s->hp[0] = s->hp[1] = s->hold[0] = s->hold[1] = s->acc[0] = s->acc[1] = 0.0f;
}
void fx_clear(void) { slot_clear(0); slot_clear(1); }
void fx_init(void)
{
    memset(&F, 0, sizeof F);
    memset(&hbl, 0, sizeof hbl);
    memset(&hbr, 0, sizeof hbr);
    memset(&hbu, 0, sizeof hbu);
    F.gain = 1.0f;
    F.post = 1.0f;
    fx_clear();
}

float fx_time_ms(int t, float v)
{
    switch (t) {
    case FX_DLY1: return 15.0f * fm_exp2f(v * (5.25f / 99.0f));      /* 15 .. 571 ms */
    case FX_DLY2: return 60.0f * fm_exp2f(v * (4.25f / 99.0f));      /* 60 ms .. 1.14 s */
    default: return 0.0f;
    }
}
static float synced_ms(int t, float v, float bpm)      /* TIME walks the note values; halved until it fits */
{
    float ms = co_div_beats(NDIV - 1 - (int)(v * (float)(NDIV - 1) / 99.0f + 0.5f)) * 60000.0f / bpm;
    float top = t == FX_DLY2 ? 1170.0f : 580.0f;
    while (ms > top) ms *= 0.5f;
    return ms;
}

static inline float rd(const uint16_t *b, int w, float d)
{
    float r = (float)w - d, f;
    int i, j;
    if (r < 0.0f) r += (float)LINE;
    i = (int)r;
    f = r - (float)i;
    if (i >= LINE) i -= LINE;
    j = i + 1 >= LINE ? 0 : i + 1;
    r = h_dec(b[i]);
    return r + f * (h_dec(b[j]) - r);
}
static inline float tri(float p) { p -= (float)(int)p; return p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p; }

static void slot_run(int i, float *l, float *r, uint32_t n, const fx_ctl_t *c)
{
    slot_t *s = &F.s[i];
    int t = c->s[i].t;
    float wet = c->s[i].wet * (1.0f / 99.0f), par = c->s[i].par * (1.0f / 99.0f), dry, inc, base, dep, fb, d_to;
    uint32_t j;
    if (t != s->t) {                       /* another effect: the old one fades, then the line is cleared */
        s->fade -= (float)n * (1.0f / 1500.0f);
        if (s->fade <= 0.0f || s->t == FX_OFF) { s->fade = 0.0f; s->t = t; slot_clear(i); }
    } else if (s->fade < 1.0f) {
        s->fade += (float)n * (1.0f / 1500.0f);
        if (s->fade > 1.0f) s->fade = 1.0f;
    }
    t = s->t;
    if (t == FX_OFF) return;
    wet *= s->fade;
    dry = 1.0f - 0.5f * wet * wet;
    if (t <= FX_CHO2) {                    /* TIME the LFO's speed, PARAM the feedback */
        inc = 0.06f * fm_exp2f(c->s[i].time * (6.6f / 99.0f)) / FS;
        if (c->s[i].sync) inc = c->bpm / 60.0f / co_div_beats((int)(c->s[i].time * (float)(NDIV - 1) / 99.0f + 0.5f)) / FS;
        base = 0.009f * FS;
        dep = 0.0032f * FS / (1.0f + 6000.0f * inc * 4.0f);
        fb = 0.75f * par;
        for (j = 0; j < n; j++) {
            float a, b, x, y, m1 = tri(s->ph), m2 = tri(s->ph + 0.25f);
            s->ph += inc;
            if (s->ph >= 1.0f) s->ph -= 1.0f;
            a = rd(line[i][0], s->w, base + dep * m1);
            b = rd(line[i][1], s->w, base * 1.13f + dep * m2);
            x = csat(l[j] + fb * a);
            y = csat(r[j] + fb * b);
            line[i][0][s->w] = h_enc(x);
            line[i][1][s->w] = h_enc(y);
            if (++s->w >= LINE) s->w = 0;
            if (t == FX_CHO2) { a *= 1.0f + 0.7f * m2; b *= 1.0f - 0.7f * m2; }
            s->hp[0] += 0.015f * (a - s->hp[0]);
            s->hp[1] += 0.015f * (b - s->hp[1]);
            l[j] = dry * l[j] + wet * (a - s->hp[0]);
            r[j] = dry * r[j] + wet * (b - s->hp[1]);
        }
        return;
    }
    d_to = (c->s[i].sync ? synced_ms(t, c->s[i].time, c->bpm) : fx_time_ms(t, c->s[i].time)) * 0.001f * FS;
    fb = 0.98f * par;
    if (t == FX_DLY1) {
        if (d_to > (float)LINE - 4.0f) d_to = (float)LINE - 4.0f;
        if (s->d < 1.0f) s->d = d_to;
        for (j = 0; j < n; j++) {
            float a, b;
            s->d += (d_to - s->d) * 0.0002f;   /* the time moves as a tape's would: the pitch bends */
            a = rd(line[i][0], s->w, s->d);
            b = rd(line[i][1], s->w, s->d * 0.93f + 1.0f);
            s->lp[0] += 0.55f * (a - s->lp[0]);
            s->lp[1] += 0.55f * (b - s->lp[1]);
            s->hp[0] += 0.008f * (s->lp[0] - s->hp[0]);
            s->hp[1] += 0.008f * (s->lp[1] - s->hp[1]);
            line[i][0][s->w] = h_enc(csat(l[j] + fb * (s->lp[0] - s->hp[0])));
            line[i][1][s->w] = h_enc(csat(r[j] + fb * (s->lp[1] - s->hp[1])));
            if (++s->w >= LINE) s->w = 0;
            l[j] = dry * l[j] + wet * a;
            r[j] = dry * r[j] + wet * b;
        }
        return;
    }
    d_to *= 0.5f;                          /* DLY 2: in at the left, then side to side; half the rate, so darker */
    if (d_to > (float)LINE - 4.0f) d_to = (float)LINE - 4.0f;
    if (s->d < 1.0f) s->d = d_to;
    for (j = 0; j < n; j++) {
        float a, b;
        s->acc[0] += 0.5f * (0.5f * (l[j] + r[j]) - s->acc[0]);
        if ((s->half ^= 1) != 0) {
            s->d += (d_to - s->d) * 0.0004f;
            a = rd(line[i][0], s->w, s->d);
            b = rd(line[i][1], s->w, s->d);
            s->hp[0] += 0.016f * (b - s->hp[0]);
            line[i][0][s->w] = h_enc(csat(s->acc[0] + fb * (b - s->hp[0])));
            line[i][1][s->w] = h_enc(a);
            if (++s->w >= LINE) s->w = 0;
            s->hold[0] = a;
            s->hold[1] = b;
        }
        s->lp[0] += 0.42f * (s->hold[0] - s->lp[0]);
        s->lp[1] += 0.42f * (s->hold[1] - s->lp[1]);
        l[j] = dry * l[j] + wet * s->lp[0];
        r[j] = dry * r[j] + wet * s->lp[1];
    }
}

static inline float shape(float x)         /* a little lopsided, as a circuit is: even harmonics with the odd */
{
    x += 0.12f;
    x = x > 1.5f ? 1.0f : x < -1.5f ? -1.0f : x - 0.1481481f * x * x * x;
    return x - 0.119744f;
}
static void drive(float *l, float *r, uint32_t n, float amt, float post)
{
    float g_to = fm_exp2f(amt * (5.2f / 99.0f)), p_to = post * (1.0f / 80.0f), mk;
    uint32_t j;
    p_to = p_to * fm_sqrtf(p_to);
    if (amt < 0.5f && F.gain < 1.001f) {   /* off: only POST */
        for (j = 0; j < n; j++) {
            F.post += (p_to - F.post) * 0.002f;
            l[j] *= F.post;
            r[j] *= F.post;
        }
        return;
    }
    if (g_to < 1.0f) g_to = 1.0f;
    for (j = 0; j < n; j++) { hb_push(&hbu, l[j], r[j]); hb_up(&hbu, 1, &os_l[2 * j], &os_r[2 * j]); hb_up(&hbu, 0, &os_l[2 * j + 1], &os_r[2 * j + 1]); }
    for (j = 0; j < n; j++) {
        float a, b;
        F.gain += (g_to - F.gain) * 0.002f;
        F.post += (p_to - F.post) * 0.002f;
        mk = F.post * (F.gain > 1.0f ? fm_rsqrtf(F.gain) * 1.25f : 1.0f);
        hb_in(&hbl, shape(os_l[2 * j] * F.gain * 0.7f));
        a = hb_down(&hbl, shape(os_l[2 * j + 1] * F.gain * 0.7f));
        hb_in(&hbr, shape(os_r[2 * j] * F.gain * 0.7f));
        b = hb_down(&hbr, shape(os_r[2 * j + 1] * F.gain * 0.7f));
        F.bias_y[0] = a - F.bias_x[0] + 0.9993f * F.bias_y[0]; F.bias_x[0] = a;
        F.bias_y[1] = b - F.bias_x[1] + 0.9993f * F.bias_y[1]; F.bias_x[1] = b;
        l[j] = F.bias_y[0] * mk;
        r[j] = F.bias_y[1] * mk;
    }
    F.bias_y[0] = fm_flush(F.bias_y[0]);
    F.bias_y[1] = fm_flush(F.bias_y[1]);
}

void fx_process(float *l, float *r, uint32_t n, const fx_ctl_t *c)
{
    drive(l, r, n, c->drive, c->post);
    slot_run(0, l, r, n, c);
    slot_run(1, l, r, n, c);
}
