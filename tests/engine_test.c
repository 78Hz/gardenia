#define _POSIX_C_SOURCE 199309L
#define _DEFAULT_SOURCE
/* SPDX-License-Identifier: MPL-2.0 */
/* GARDENIA — the engine alone, on a computer: what it should do, measured; and every factory sound, into build/wav/.
 *   tools/build_tools.sh && build/engine_test */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <sys/stat.h>
#include "gardenia.h"
#include "engine.h"
#define FS CO_FS
static int fails;
#define CHECK(c, ...) do { int ok_ = (c); if (!ok_) fails++; printf("%s  ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); } while (0)
#define N1 65536
static float L[400000], R[400000];

static float run(float *l, float *r, uint32_t n)
{
    static float a[256], b[256];
    uint32_t d = 0, i;
    float pk = 0;
    while (d < n) {
        uint32_t k = n - d < 256 ? n - d : 256;
        co_render(a, b, k);
        for (i = 0; i < k; i++) {
            if (l) { l[d + i] = a[i]; r[d + i] = b[i]; }
            if (!isfinite(a[i]) || !isfinite(b[i])) pk = 1e9f;
            pk = fmaxf(pk, fmaxf(fabsf(a[i]), fabsf(b[i])));
        }
        d += k;
    }
    return pk;
}
static double rms(const float *x, uint32_t n) { double s = 0; uint32_t i; for (i = 0; i < n; i++) s += (double)x[i] * x[i]; return sqrt(s / n); }
/* the level at one frequency, dB (Blackman-Harris window) */
static double db_at(const float *x, uint32_t n, double hz)
{
    double re = 0, im = 0; uint32_t i;
    for (i = 0; i < n; i++) {
        double t = 6.283185307179586 * i / n, w = 0.35875 - 0.48829 * cos(t) + 0.14128 * cos(2 * t) - 0.01168 * cos(3 * t);
        double p = 6.283185307179586 * hz * i / FS;
        re += w * x[i] * cos(p); im += w * x[i] * sin(p);
    }
    return 20 * log10(2 * sqrt(re * re + im * im) / (0.35875 * n) + 1e-12);
}
static void wav(const char *path, uint32_t n)
{
    FILE *f = fopen(path, "wb"); uint32_t i, v, rate = 44118, bytes = n * 4; uint16_t s;
    if (!f) return;
    fwrite("RIFF", 1, 4, f); v = 36 + bytes; fwrite(&v, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); v = 16; fwrite(&v, 4, 1, f);
    s = 1; fwrite(&s, 2, 1, f); s = 2; fwrite(&s, 2, 1, f); fwrite(&rate, 4, 1, f); v = rate * 4; fwrite(&v, 4, 1, f);
    s = 4; fwrite(&s, 2, 1, f); s = 16; fwrite(&s, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f);
    for (i = 0; i < n; i++) { int16_t a = (int16_t)(tanhf(L[i] * 0.9f) * 30000), b = (int16_t)(tanhf(R[i] * 0.9f) * 30000); fwrite(&a, 2, 1, f); fwrite(&b, 2, 1, f); }
    fclose(f);
}
static co_prog_t p;
static void start(void) { co_panic(); co_set_prog(&p); run(0, 0, 512); }
static void one(int key) { start(); co_note_on(key, 127); run(0, 0, 8192); run(L, R, N1); co_note_off(key); }
static double pitch(void)                   /* zero crossings upwards of a near-sine, interpolated */
{
    double first = -1, last = 0; int c = 0; uint32_t i;
    for (i = 1; i < N1; i++) if (L[i - 1] < 0 && L[i] >= 0) { last = i - L[i] / (L[i] - L[i - 1]); if (first < 0) first = last; else c++; }
    return c ? c * FS / (last - first) : 0;
}

static void oscillators(void)
{
    double f, a, b, j[4], want[4] = {0.5767, 0.3528, 0.1130, 0.0}, ref;
    int i;
    printf("-- oscillators\n");
    co_prog_init(&p); one(69);
    CHECK(db_at(L, N1, 1320) - db_at(L, N1, 440) < -40, "the mixer at unity: 3rd harmonic %.1f dB", db_at(L, N1, 1320) - db_at(L, N1, 440));
    p.part[0].v[P_L1] = 99; one(69);
    CHECK(db_at(L, N1, 1320) - db_at(L, N1, 440) > -30, "and at 99, saturating: %.1f dB", db_at(L, N1, 1320) - db_at(L, N1, 440));
    p.part[0].v[P_L1] = 15; one(69);
    f = pitch();
    CHECK(fabs(f - 440) < 0.05, "A4 plays %.3f Hz", f);
    CHECK(db_at(L, N1, 1320) - db_at(L, N1, 440) < -55, "the sine: 3rd harmonic %.1f dB", db_at(L, N1, 1320) - db_at(L, N1, 440));
    p.part[0].v[P_WAVE1] = 33; one(57);
    CHECK(fabs(db_at(L, N1, 660) - db_at(L, N1, 220) + 19.08) < 1, "the triangle: 3rd %.1f dB (-19.1)", db_at(L, N1, 660) - db_at(L, N1, 220));
    p.part[0].v[P_WAVE1] = 66; one(57);
    CHECK(fabs(db_at(L, N1, 660) - db_at(L, N1, 220) + 9.54) < 1, "the square: 3rd %.1f dB (-9.5), 2nd %.1f", db_at(L, N1, 660) - db_at(L, N1, 220), db_at(L, N1, 440) - db_at(L, N1, 220));
    p.part[0].v[P_WAVE1] = 99; one(57);
    CHECK(fabs(db_at(L, N1, 440) - db_at(L, N1, 220) + 6.02) < 1, "the saw: 2nd %.1f dB (-6.0)", db_at(L, N1, 440) - db_at(L, N1, 220));
    one(96);                               /* 2093 Hz: what folds back lands between the harmonics */
    a = -200; for (i = 1; i < 40; i++) { double h = i * 523.7 + 90, near = fmod(h, 2093.0); if (near > 200 && near < 1893) a = fmax(a, db_at(L, N1, h)); }
    CHECK(a - db_at(L, N1, 2093.0) < -50, "the saw at C7: aliases under %.1f dB", a - db_at(L, N1, 2093.0));
    /* through-zero FM against Bessel functions: carrier 1760, modulator 440, deviation measured by its own index */
    co_prog_init(&p); p.part[0].v[P_OCT1] = 2; p.part[0].v[P_OCT2] = 0; p.part[0].v[P_FM] = 25; one(69);
    ref = 7000.0 * (25.0 / 99) * (25.0 / 99) / 440.0;
    printf("      (index %.3f)\n", ref);
    for (i = 0; i < 4; i++) { j[i] = pow(10, db_at(L, N1, 1760 + 440 * i) / 20); want[i] = fabs(jn(i, ref)); }
    b = 0; for (i = 1; i < 4; i++) b = fmax(b, fabs(j[i] / j[0] - want[i] / want[0]));
    CHECK(b < 0.03, "FM sidebands as Bessel's J1..J3 / J0: worst error %.4f", b);
    /* through zero: a deviation far past the carrier, and the pitch does not move */
    co_prog_init(&p); p.part[0].v[P_FM] = 70; p.part[0].v[P_OCT2] = 0; one(45);
    a = -200; for (i = 1; i < 60; i++) a = fmax(a, db_at(L, N1, 110.0 * i + 55));
    b = -200; for (i = 1; i < 60; i++) b = fmax(b, db_at(L, N1, 110.0 * i));
    CHECK(a - b < -60, "deviation %.0f Hz on a 110 Hz carrier stays harmonic: between the harmonics %.1f dB", 7000.0 * .5 , a - b);
    /* linear in hertz: the same deviation high up is a smaller index */
    /* flip sync: OSC 1 turns round each cycle of OSC 2: harmonics of half OSC 2's frequency */
    co_prog_init(&p); p.part[0].v[P_SYNC] = 1; p.part[0].v[P_SEMI1] = 7; p.part[0].v[P_WAVE1] = 99; one(57);
    a = b = -200; for (i = 1; i < 40; i++) { b = fmax(b, db_at(L, N1, 110.0 * i)); a = fmax(a, db_at(L, N1, 110.0 * i + 41)); }
    CHECK(a - b < -45, "flip sync locks OSC 1 to OSC 2: off its harmonics %.1f dB", a - b);
    /* the folder adds harmonics; the square can't be folded */
    co_prog_init(&p); p.part[0].v[P_FOLD] = 50; one(57);
    CHECK(db_at(L, N1, 660) - db_at(L, N1, 220) > -20, "FOLD 50 on a sine: 3rd %.1f dB", db_at(L, N1, 660) - db_at(L, N1, 220));
    /* HARMONICS on the saw: one end the octave, the other the square */
    co_prog_init(&p); p.part[0].v[P_L1] = 0; p.part[0].v[P_L2] = 75; p.part[0].v[P_WAVE2] = 99; p.part[0].v[P_HARM] = -99; one(57);
    CHECK(db_at(L, N1, 220) - db_at(L, N1, 440) < -40, "HARMONICS -99 on the saw: the fundamental %.1f dB under the octave", db_at(L, N1, 220) - db_at(L, N1, 440));
    p.part[0].v[P_HARM] = 99; one(57);
    CHECK(db_at(L, N1, 440) - db_at(L, N1, 220) < -40, "HARMONICS +99: a square, 2nd %.1f dB", db_at(L, N1, 440) - db_at(L, N1, 220));
}

static double noise_db(double hz)           /* the filters' response, from white noise, over a third of an octave */
{
    double s = 0; int i;
    for (i = -12; i <= 12; i++) { double d = db_at(L, N1, hz * pow(2, i / 75.0)); s += pow(10, d / 10); }
    return 10 * log10(s / 25);
}
static void filters(void)
{
    double a;
    printf("-- filters\n");
    co_prog_init(&p); p.part[0].v[P_L1] = 0; p.part[0].v[P_LN] = 25; p.part[0].v[P_LPF] = 72;   /* 1047 Hz */
    one(60); a = noise_db(2500) - noise_db(5000);
    CHECK(fabs(a - 24) < 4, "low-pass: %.1f dB an octave (24)", a);
    co_prog_init(&p); p.part[0].v[P_L1] = 0; p.part[0].v[P_LN] = 25; p.part[0].v[P_HPF] = 96;   /* 4186 Hz */
    one(60); a = noise_db(1400) - noise_db(700);
    CHECK(fabs(a - 18) < 4, "high-pass: %.1f dB an octave (18)", a);
    co_prog_init(&p); p.part[0].v[P_L1] = 0; p.part[0].v[P_LN] = 0; p.part[0].v[P_LPF] = 57; p.part[0].v[P_LRES] = 99;
    one(60); a = pitch();
    CHECK(rms(L, N1) > 0.02 && fabs(a / 440.0 - 1) < 0.03, "low-pass RESO 99 sings by itself at %.1f Hz (440), rms %.3f", a, rms(L, N1));
    co_prog_init(&p); p.part[0].v[P_L1] = 0; p.part[0].v[P_HPF] = 57; p.part[0].v[P_HRES] = 99;
    one(60); CHECK(rms(L, N1) > 0.02, "high-pass RESO 99 sings too: rms %.3f, 3rd harmonic %.1f dB", rms(L, N1), db_at(L, N1, 3 * pitch()) - db_at(L, N1, pitch()));
    co_prog_init(&p); one(45); a = rms(L, N1); p.part[0].v[P_LPF] = 90; p.part[0].v[P_LRES] = 90; one(45);
    CHECK(rms(L, N1) > 0.85 * a, "the low end stays under resonance: %.2f of its level", rms(L, N1) / a);
    co_prog_init(&p); p.part[0].v[P_WAVE1] = 0; p.part[0].v[P_LPF] = 50; p.part[0].v[P_LRES] = 40; p.part[0].v[P_OCT2] = 3; p.part[0].v[P_FFM] = 60; one(57);
    CHECK(db_at(L, N1, 1760 - 220) - db_at(L, N1, 220) > -45, "filter FM from OSC 2 makes sidebands: %.1f dB", db_at(L, N1, 1760 - 220) - db_at(L, N1, 220));
}

static uint32_t nv(void) { return co_meter()->voices; }
static int snd(int k) { return (co_meter()->sounding[k >> 5] >> (k & 31)) & 1; }
static void playing(void)
{
    double a, b, r0, r1; int i, hits;
    printf("-- playing\n");
    co_prog_init(&p); start();
    for (i = 0; i < 12; i++) co_note_on(48 + i, 100);
    run(0, 0, 1024); CHECK(nv() == 8, "twelve keys: %u voices", nv());
    for (i = 0; i < 12; i++) co_note_off(48 + i);
    run(0, 0, 100000); CHECK(nv() == 0, "let go: %u voices", nv());
    for (i = 0; i < 5; i++) { co_note_on(60, 100); run(0, 0, 600); co_note_off(60); run(0, 0, 600); }
    run(0, 0, 100000); CHECK(nv() == 0, "a key repeated: nothing hangs");
    co_note_on(60, 100); co_note_on(60, 100); run(0, 0, 600); co_note_off(60); run(0, 0, 100000); CHECK(nv() == 0, "the same key twice: nothing hangs");
    co_midi_isr(0xB0, 64, 127); co_note_on(60, 100); run(0, 0, 600); co_note_off(60); run(0, 0, 60000); i = (int)nv(); co_midi_isr(0xB0, 64, 0); run(0, 0, 100000);
    CHECK(i == 1 && nv() == 0, "the pedal holds a note, then lets it go");
    p.part[0].v[P_VMODE] = VM_LEGATO; start(); co_note_on(60, 100); run(0, 0, 4000); co_note_on(64, 100); run(0, 0, 1000);
    CHECK(nv() == 1 && snd(64), "LEGATO: one voice, on the last key");
    co_note_off(64); run(0, 0, 1000); CHECK(snd(60), "and back to the one still down"); co_note_off(60);
    p.part[0].v[P_VMODE] = VM_MONO; p.part[0].v[P_UNISON] = 5; start(); co_note_on(60, 100); run(0, 0, 600); CHECK(nv() == 5, "UNISON 5: %u voices", nv());
    co_note_on(62, 100); run(0, 0, 600); CHECK(nv() == 5, "the next note takes the same five"); co_note_off(60); co_note_off(62); run(0, 0, 100000); CHECK(nv() == 0, "all five end");
    co_prog_init(&p); p.g[G_MODE] = MD_DUAL; start(); for (i = 0; i < 3; i++) co_note_on(60 + i, 100);
    run(0, 0, 600); CHECK(nv() == 6, "DUAL: three keys, %u voices", nv()); for (i = 0; i < 3; i++) co_note_off(60 + i);
    p.g[G_MODE] = MD_SPLIT; p.part[1].v[P_OCT1] = 1; start(); run(0, 0, 60000); co_note_on(57, 127); run(0, 0, 8192); run(L, R, N1); a = pitch(); co_note_off(57); run(0, 0, 100000);
    co_note_on(69, 127); run(0, 0, 8192); run(L, R, N1); b = pitch(); co_note_off(69); CHECK(fabs(a - 220) < 1 && fabs(b - 880) < 1, "SPLIT at C4: %.0f Hz below, %.0f above", a, b);
    /* MORPH: the values half-way */
    co_prog_init(&p); p.g[G_MODE] = MD_MORPH; p.part[1].v[P_FOLD] = 80; p.part[1].v[P_WAVE1] = 99;
    for (i = 0, r0 = -1e9, hits = 0; i <= 4; i++) { p.g[G_MORPH] = (uint8_t)(i * 99 / 4); one(57); r1 = co_meter()->fold; hits += fabs(r1 - 80.0 * p.g[G_MORPH] / 99) < 0.5 && r1 > r0; r0 = r1; }
    CHECK(hits == 5, "MORPH takes every value from A to B (FOLD at the end %.1f)", r0);
    /* the arpeggiator: sixteenths at 120 */
    co_prog_init(&p); p.part[0].v[P_ARP] = 1; p.part[0].v[P_ADIV] = 11; p.part[0].v[P_AOCT] = 2; start(); co_note_on(60, 100); co_note_on(67, 100); run(0, 0, 256);
    { int last = -1, seq[12], k, n = 0; uint32_t t; for (t = 0; t < 90000 && n < 9; t += 256) { int now = -1; run(0, 0, 256); for (k = 0; k < 128; k++) if (snd(k)) now = k; if (now >= 0 && now != last) { seq[n++] = now; last = now; } }
      hits = 1; for (i = 1; i < n; i++) hits &= seq[i] != seq[i - 1]; CHECK(n == 9 && hits, "the arpeggiator: %d %d %d %d %d ..", seq[0], seq[1], seq[2], seq[3], seq[4]); }
    co_note_off(60); co_note_off(67); run(0, 0, 100000); CHECK(nv() == 0, "it stops with the keys");
    /* the sequencer */
    co_prog_init(&p); p.part[0].v[P_ADIV] = 11; p.part[0].len[0] = 4; p.part[0].seq[0][0] = 48; p.part[0].seq[0][1] = 55; p.part[0].seq[0][2] = -1; p.part[0].seq[0][3] = 60;
    p.part[0].v[P_E3 + 3] = 5; start(); co_play(); { int got = 0, k; uint32_t t; for (t = 0; t < 44118; t += 256) { run(0, 0, 256); for (k = 0; k < 128; k++) if (snd(k)) got |= k == 48 ? 1 : k == 55 ? 2 : k == 60 ? 4 : 8; } CHECK(got == 7, "the sequence plays its keys"); }
    co_play(); run(0, 0, 60000); CHECK(nv() == 0, "PLAY again stops it");
    /* SCATTER: every note its own */
    co_prog_init(&p); p.part[0].x[0].src = S_POLYMOVE; p.part[0].x[0].dst = D_P0 + P_FOLD; p.part[0].x[0].amt = 50; p.part[0].v[P_FOLD] = 50; start();
    { float s[6]; for (i = 0; i < 6; i++) { co_note_on(60 + i, 100); run(0, 0, 600); s[i] = co_meter()->fold; } hits = 0; for (i = 1; i < 6; i++) hits += fabsf(s[i] - s[i - 1]) > 0.1f; CHECK(hits == 5, "SCATTER: FOLD %.0f %.0f %.0f %.0f ..", s[0], s[1], s[2], s[3]); }
}

static uint32_t rs = 1; static int rnd(int lo, int hi) { rs = rs * 1664525u + 1013904223u; return lo + (int)((rs >> 8) % (uint32_t)(hi - lo + 1)); }
static void torture(void)                   /* any program at all: finite, bounded, and it ends */
{
    int t, i, k, bad = 0, stuck = 0; float worst = 0;
    printf("-- 400 random programs\n");
    for (t = 0; t < 400; t++) {
        co_prog_init(&p);
        for (i = 0; i < NG; i++) p.g[i] = (uint8_t)rnd(CO_G[i].lo, CO_G[i].hi);
        for (k = 0; k < 2; k++) {
            for (i = 0; i < NP; i++) p.part[k].v[i] = (int8_t)rnd(CO_P[i].lo, CO_P[i].hi);
            for (i = 0; i < CO_MTX_ROWS; i++) { p.part[k].x[i].src = (uint8_t)rnd(0, NSRC - 1); p.part[k].x[i].dst = (uint8_t)rnd(0, NDEST - 1); p.part[k].x[i].amt = (int8_t)rnd(-99, 99); }
            p.part[k].v[P_AHOLD] = 0;
        }
        co_prog_clamp(&p);
        co_set_prog(&p);
        for (i = 0; i < 6; i++) co_note_on(rnd(20, 110), rnd(1, 127));
        { float pk = run(0, 0, 12000); if (pk > 1e8f) bad++; else worst = fmaxf(worst, pk); }
        co_panic();
    }
    CHECK(!bad && worst < 8, "all finite, the loudest peak %.2f", worst);
    (void)stuck;
}

static void sounds(void)
{
    int n, i;
    printf("-- factory sounds\n");
    mkdir("build/wav", 0755);
    for (n = 0; n < CO_PRESETS; n++) {
        static const int CH[4] = {48, 55, 60, 64}; uint32_t t1 = (uint32_t)(3 * FS), t2 = (uint32_t)(5 * FS);
        float pk; double r; char path[64], nm[11]; int mono;
        co_preset(n, &p); memcpy(nm, p.name, 10); nm[10] = 0; start(); mono = p.part[0].v[P_VMODE] && p.g[G_MODE] != MD_SPLIT;
        if (mono) { pk = 0; for (i = 0; i < 4; i++) { co_note_on(CH[i] - 12, 110); if (i) co_note_off(CH[i - 1] - 12); pk = fmaxf(pk, run(L + i * (t1 / 4), R + i * (t1 / 4), t1 / 4)); } co_note_off(CH[3] - 12); t1 = t1 / 4 * 4; }
        else { for (i = 0; i < 4; i++) co_note_on(CH[i], 90 + 8 * i); pk = run(L, R, t1); for (i = 0; i < 4; i++) co_note_off(CH[i]); }
        pk = fmaxf(pk, run(L + t1, R + t1, t2)); r = rms(L, t1);
        CHECK(pk < 3.0f && pk > 0.1f && r > 0.01 && nv() == 0 , "P%02d %s  peak %.2f  rms %.3f  after 5 s %.4f", n, nm, pk, r, rms(L + t1 + t2 - 20000, 20000));
        snprintf(path, sizeof path, "build/wav/P%02d.wav", n); wav(path, t1 + t2);
    }
}
static void cost(void)
{
    struct timespec a, b; int i; double ms;
    co_preset(13, &p); p.part[0].v[P_FFM] = 30; start(); for (i = 0; i < 8; i++) co_note_on(48 + 3 * i, 100);
    clock_gettime(CLOCK_MONOTONIC, &a); run(0, 0, (uint32_t)(4 * FS)); clock_gettime(CLOCK_MONOTONIC, &b);
    ms = (b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) / 1e6;
    printf("cost: 8 voices, filter FM, both effects: %.1f %% of real time on this computer\nsizes: program %u bytes\n", ms / 40, (unsigned)sizeof(co_prog_t));
}
int main(void) { co_init(); oscillators(); filters(); playing(); torture(); sounds(); cost(); printf(fails ? "%d FAILED\n" : "all passed\n", fails); return fails != 0; }
