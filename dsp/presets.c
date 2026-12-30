/* SPDX-License-Identifier: MPL-2.0 */
/* GARDENIA — the factory sounds: each is INIT and what it changes, as a list of (value, setting). */
#include "engine.h"

enum { B_ = 200, X_, G_, S_, END_ };       /* part B from here (starting as a copy of A); a matrix row; a program value; a
                                            * sequence: slot, length, keys */
#define X(s, d, a) X_, s, d, a
#define V(d) (D_P0 + (d))
#define G(i, v) G_, i, v
#define ENV(e, a, d, s, r) (e), a, (e) + 1, d, (e) + 2, s, (e) + 3, r
#define LF(n, rate, wave, amp) P_LF1 + 8 * (n), rate, P_LF1 + 8 * (n) + 1, wave, P_LF1 + 8 * (n) + 2, amp
#define VELAMP X(S_VEL, V(P_AMP), 35), P_AMP, 48
#define CHO(t, p, w) G(G_T1, FX_CHO1), G(G_TIME1, t), G(G_PAR1, p), G(G_WET1, w)
#define DLY(t, p, w) G(G_T2, FX_DLY2), G(G_TIME2, t), G(G_PAR2, p), G(G_WET2, w)
#define P(n) static const int16_t n[] =

P(petal) {P_FM, 12, P_FMENV, 26, ENV(P_E1, 0, 62, 15, 50), ENV(P_E3, 8, 72, 60, 58), P_LPF, 88, P_ENVL, 14, ENV(P_E2, 20, 66, 40, 58),
    P_L2, 30, P_WAVE2, 20, P_SPREAD, 60, VELAMP, X(S_VEL, V(P_FM), 14), X(S_AT, V(P_FM), 18), X(S_POLYMOVE, D_PITCH, 5), CHO(32, 10, 45), DLY(72, 38, 26), END_};
P(glassbell) {G(G_POST, 99), P_OCT2, 1, P_FINE, 0, P_KT2, 50, P_FM, 8, P_FMENV, 42, ENV(P_E1, 0, 70, 0, 70), ENV(P_E3, 0, 82, 0, 80), P_LPF, 112,
    P_SPREAD, 70, VELAMP, X(S_VEL, V(P_FMENV), 25), X(S_KEY, V(P_FM), -14), DLY(80, 45, 32), END_};
P(growl) {P_OCT1, -1, P_OCT2, -1, P_WAVE1, 45, P_FM, 28, P_FMENV, 30, ENV(P_E1, 10, 58, 30, 30), P_FOLD, 18, P_L2, 45, P_WAVE2, 99, P_LPF, 58, P_LRES, 38,
    P_ENVL, 42, ENV(P_E2, 0, 55, 20, 30), ENV(P_E3, 0, 60, 90, 30), P_VMODE, VM_LEGATO, P_GLIDE, 30, VELAMP, X(S_AT, V(P_FM), 25), X(S_WHEEL, V(P_FOLD), 50), G(G_DRIVE, 35), END_};
P(foldpad) {P_WAVE1, 15, P_FOLD, 22, P_L2, 55, P_WAVE2, 82, P_FINE, 1, P_HZ, 25, P_LPF, 82, P_ENVL, 20, ENV(P_E2, 66, 74, 60, 70), ENV(P_E3, 62, 70, 85, 72),
    LF(0, 18, 0, 99), X(S_LFO1, V(P_FOLD), 22), LF(1, 28, 20, 80), X(S_LFO2, V(P_PAN), 25), P_SPREAD, 80, VELAMP, CHO(25, 0, 55), DLY(85, 40, 22), END_};
P(flipbrass) {P_SYNC, 1, P_WAVE1, 99, P_SEMI1, 7, P_WAVE2, 99, P_L2, 60, P_L1, 60, P_LPF, 58, P_ENVL, 40, ENV(P_E2, 32, 60, 55, 45), ENV(P_E3, 22, 60, 88, 42),
    X(S_ENV2, V(P_SEMI1), 25), X(S_AT, V(P_LPF), 20), VELAMP, P_SPREAD, 35, X(S_VEL, V(P_ENVL), 12), CHO(38, 0, 30), END_};
P(synclead) {P_SYNC, 1, P_WAVE1, 66, P_SEMI1, 4, P_WAVE2, 99, P_L2, 35, P_LPF, 104, P_VMODE, VM_LEGATO, P_GLIDE, 35, ENV(P_E1, 0, 72, 10, 40),
    X(S_ENV1, V(P_SEMI1), 60), X(S_WHEEL, V(P_SEMI1), 60), LF(0, 72, 20, 99), P_LDEL, 70, X(S_LFO1, D_PITCH, 9), VELAMP, G(G_DRIVE, 28), DLY(62, 35, 28), END_};
P(polybrass) {P_WAVE1, 99, P_WAVE2, 99, P_L2, 72, P_L1, 68, P_FINE, 1, P_HZ, 18, P_LPF, 52, P_LRES, 14, P_ENVL, 46, ENV(P_E2, 36, 66, 45, 48), ENV(P_E3, 26, 60, 90, 46),
    P_SPREAD, 55, VELAMP, X(S_VEL, V(P_ENVL), 15), X(S_POLYMOVE, D_PITCH, 7), X(S_POLYMOVE, V(P_LPF), 4), CHO(30, 0, 50), END_};
P(strings) {P_WAVE1, 99, P_WAVE2, 88, P_L2, 75, P_L1, 65, P_HZ, 34, P_HARM, 30, P_HPF, 34, P_LPF, 86, ENV(P_E3, 58, 60, 95, 66), LF(0, 45, 40, 60), X(S_LFO1, V(P_HARM), 25),
    P_SPREAD, 90, VELAMP, X(S_POLYMOVE, D_PITCH, 9), CHO(42, 20, 70), DLY(70, 25, 15), END_};
P(kalimba) {G(G_POST, 99), P_FM, 4, P_FMENV, 38, ENV(P_E1, 0, 42, 0, 40), P_OCT2, 2, P_FINE, 28, ENV(P_E3, 0, 66, 0, 62), P_LN, 0, P_LPF, 100, X(S_VEL, V(P_FMENV), 20),
    X(S_POLYMOVE, V(P_FINE), 6), P_SPREAD, 60, VELAMP, DLY(58, 42, 30), END_};
P(epiano) {P_FM, 9, P_FMENV, 20, ENV(P_E1, 0, 66, 10, 46), P_OCT2, 0, P_L2, 22, P_WAVE2, 0, ENV(P_E3, 0, 80, 20, 48), P_LPF, 104, X(S_VEL, V(P_FMENV), 24),
    LF(0, 78, 20, 99), P_LUNI, 0, X(S_LFO1, V(P_PAN), 35), VELAMP, G(G_DRIVE, 12), CHO(26, 0, 30), END_};
P(tubebass) {P_OCT1, -1, P_OCT2, -1, P_WAVE1, 33, P_FM, 14, P_FMENV, 22, ENV(P_E1, 0, 46, 0, 30), P_L2, 60, P_WAVE2, 0, P_LPF, 70, P_ENVL, 25, ENV(P_E2, 0, 48, 0, 30),
    ENV(P_E3, 0, 66, 70, 26), P_VMODE, VM_MONO, VELAMP, X(S_VEL, V(P_FMENV), 18), G(G_DRIVE, 30), END_};
P(acid) {P_WAVE1, 99, P_OCT1, -1, P_LPF, 34, P_LRES, 82, P_ENVL, 50, ENV(P_E2, 0, 50, 0, 40), ENV(P_E3, 0, 70, 80, 20), P_VMODE, VM_LEGATO, P_GLIDE, 34, VELAMP,
    X(S_VEL, V(P_ENVL), 25), X(S_WHEEL, V(P_LPF), 45), G(G_DRIVE, 55), S_, 0, 16, 36, 36, 48, 36, -1, 39, 36, 46, 36, -1, 36, 48, 34, 36, 43, -1, P_ADIV, 11, P_AGATE, 60, END_};
P(reedy) {P_WAVE1, 60, P_WAVE2, 70, P_HARM, 60, P_L1, 45, P_L2, 72, P_HPF, 50, P_HRES, 25, P_LPF, 84, P_FM, 6, X(S_AT, V(P_FM), 20), ENV(P_E3, 34, 50, 90, 36), LF(0, 74, 20, 99),
    P_LDEL, 74, X(S_LFO1, D_PITCH, 8), P_LN, 14, VELAMP, DLY(66, 28, 18), END_};
P(loopbloom) {P_FM, 10, P_FMENV, 45, ENV(P_E1, 66, 74, 70, 60), P_E1LOOP, 1, P_FOLD, 10, P_L2, 40, P_WAVE2, 33, P_HZ, 12, ENV(P_E2, 74, 78, 60, 66), P_E2 + 6, 1, P_LPF, 70, P_ENVL, 35,
    ENV(P_E3, 60, 60, 95, 76), P_SPREAD, 85, VELAMP, X(S_POLYMOVE, V(P_E1A), 12), X(S_POLYMOVE, V(P_E2), 12), CHO(22, 10, 50), DLY(88, 50, 34), END_};
P(ratfilter) {P_WAVE1, 66, P_L2, 50, P_WAVE2, 99, P_OCT2, 1, P_FFM, 52, P_FFSRC, 1, P_FFDST, 1, P_LPF, 62, P_LRES, 60, P_ENVL, 36, ENV(P_E2, 0, 62, 20, 44), ENV(P_E3, 0, 64, 75, 40),
    VELAMP, X(S_AT, V(P_FFM), 30), P_SPREAD, 40, G(G_DRIVE, 22), DLY(60, 32, 20), END_};
P(windchoir) {G(G_POST, 99), P_L1, 50, P_WAVE1, 20, P_LN, 62, P_HPF, 66, P_HRES, 72, P_LPF, 78, P_LRES, 60, P_TRKH, 50, P_TRKL, 50, ENV(P_E3, 66, 60, 90, 74), LF(0, 26, 0, 99), X(S_LFO1, D_CUTS, 7), P_SPREAD, 90,
    VELAMP, CHO(20, 0, 60), DLY(90, 48, 30), END_};
P(drops) {G(G_POST, 99), P_L1, 0, P_LN, 85, P_LPF, 60, P_LRES, 97, P_TRKL, 50, P_ENVL, 18, ENV(P_E2, 0, 30, 0, 30), ENV(P_E3, 0, 52, 0, 50), P_SPREAD, 90, X(S_POLYMOVE, V(P_ENVL), 25), VELAMP,
    P_ARP, 1, P_AMODE, AM_RND, P_AOCT, 3, P_ADIV, 11, DLY(60, 55, 40), END_};
P(clang) {G(G_POST, 99), P_FM, 55, P_FINE, 82, P_FMENV, 20, ENV(P_E1, 0, 60, 0, 60), P_WAVE1, 10, P_KT2, 40, ENV(P_E3, 0, 78, 0, 76), P_HPF, 40, P_LPF, 104, VELAMP, X(S_VEL, V(P_FM), 20),
    X(S_POLYMOVE, V(P_FINE), 20), P_SPREAD, 80, DLY(76, 52, 34), END_};
P(smoothsaw) {P_WAVE1, 99, P_SMOOTH, 1, P_FM, 40, P_OCT2, 1, P_LPF, 90, P_FMENV, -30, ENV(P_E1, 60, 60, 80, 60), ENV(P_E3, 30, 60, 90, 60), P_SPREAD, 60, VELAMP, X(S_AT, V(P_FM), -30), CHO(34, 0, 45), END_};
P(unilead) {P_WAVE1, 99, P_WAVE2, 99, P_L2, 60, P_HZ, 40, P_VMODE, VM_MONO, P_UNISON, 6, P_UDET, 32, P_SPREAD, 80, P_GLIDE, 28, P_LPF, 84, P_LRES, 18, P_ENVL, 24, ENV(P_E2, 0, 66, 30, 40),
    ENV(P_E3, 0, 60, 95, 34), VELAMP, G(G_DRIVE, 18), DLY(68, 34, 24), END_};
P(morphing) {G(G_MODE, MD_MORPH), P_FM, 0, P_WAVE1, 99, P_L2, 70, P_WAVE2, 99, P_HZ, 22, P_LPF, 62, P_LRES, 20, ENV(P_E3, 40, 60, 90, 62), P_SPREAD, 60, X(S_AT, D_MORPH, 70), X(S_MACRO, D_MORPH, 99),
    X(S_VEL, V(P_AMP), 30), P_AMP, 50, B_, P_WAVE1, 0, P_FM, 30, P_FINE, 85, P_L2, 0, P_LPF, 118, P_FOLD, 20, ENV(P_E3, 4, 74, 40, 74), CHO(28, 0, 45), DLY(76, 44, 28), END_};
P(scattered) {G(G_POST, 99), G(G_MODE, MD_MORPH), G(G_MORPH, 50), X(S_POLYMOVE, D_MORPH, 60), P_WAVE1, 33, P_FOLD, 30, P_LPF, 74, ENV(P_E3, 0, 70, 30, 66), P_SPREAD, 95, X(S_VEL, V(P_AMP), 30), P_AMP, 50,
    B_, P_WAVE1, 0, P_FOLD, 0, P_FM, 34, P_OCT2, 1, P_FINE, 40, P_LPF, 110, P_ARP, 0, DLY(70, 48, 32), END_};
P(layered) {G(G_MODE, MD_DUAL), P_FMENV, 44, ENV(P_E1, 0, 58, 0, 50), P_OCT2, 1, P_L1, 66, ENV(P_E3, 0, 76, 0, 74), P_PAN, -30, X(S_VEL, V(P_AMP), 35), P_AMP, 45,
    B_, P_FMENV, 0, P_OCT1, 0, P_OCT2, 0, P_WAVE1, 88, P_WAVE2, 99, P_L2, 62, P_HZ, 28, P_LPF, 60, P_ENVL, 20, ENV(P_E2, 66, 60, 70, 66), ENV(P_E3, 62, 60, 90, 72), P_PAN, 30, CHO(24, 0, 50), DLY(82, 42, 26), END_};
P(splitduo) {G(G_MODE, MD_SPLIT), G(G_SPLIT, 60), G(G_VOICESA, 2), P_OCT1, -1, P_OCT2, -1, P_WAVE1, 60, P_L2, 60, P_WAVE2, 0, P_LPF, 56, P_ENVL, 30, ENV(P_E2, 0, 52, 0, 30), ENV(P_E3, 0, 60, 80, 28), P_VMODE, VM_MONO,
    X(S_VEL, V(P_AMP), 30), P_AMP, 50, B_, P_VMODE, VM_POLY, P_OCT1, 0, P_OCT2, 0, P_WAVE1, 0, P_L2, 25, P_FM, 8, P_FMENV, 25, ENV(P_E1, 0, 66, 10, 50), ENV(P_E3, 0, 78, 25, 56), P_LPF, 104, P_ENVL, 0, P_SPREAD, 60, CHO(28, 0, 35), DLY(66, 32, 20), END_};
P(arpvine) {G(G_POST, 99), P_WAVE1, 50, P_FOLD, 14, P_FMENV, 30, ENV(P_E1, 0, 46, 0, 40), P_L2, 40, P_WAVE2, 66, P_OCT2, -1, P_LPF, 72, P_LRES, 30, P_ENVL, 30, ENV(P_E2, 0, 52, 0, 44), ENV(P_E3, 0, 60, 20, 48), P_ARP, 1, P_AMODE, AM_UPDN,
    P_AOCT, 2, P_ADIV, 11, P_ASWING, 12, P_AGATE, 45, LF(0, 14, 40, 99), P_LMODE, LM_FREE, X(S_LFO1, V(P_FOLD), 25), X(S_POLYMOVE, V(P_PAN), 50), X(S_VEL, V(P_AMP), 30), P_AMP, 50, G(G_BPM2, 58), DLY(62, 46, 30), END_};
P(pulsegate) {P_WAVE2, 66, P_L1, 40, P_WAVE1, 99, P_L2, 72, P_HZ, 16, P_LPF, 66, P_LRES, 34, LF(0, 66, 80, 99), P_LMODE, LM_SYNC, P_LUNI, 1, X(S_LFO1, V(P_AMP), 60), P_AMP, 8, LF(1, 24, 40, 80), X(S_LFO2, V(P_HARM), 50),
    LF(2, 50, 100, 99), P_LF3 + 6, LM_SYNC, X(S_LFO3, V(P_LPF), 16), ENV(P_E3, 20, 60, 95, 50), P_SPREAD, 70, CHO(30, 0, 40), DLY(64, 40, 24), END_};
P(harp) {G(G_POST, 99), P_FOLD, 8, P_WAVE1, 26, X(S_ENV2, V(P_FOLD), 40), ENV(P_E2, 0, 44, 0, 40), ENV(P_E3, 0, 72, 0, 70), P_L2, 30, P_OCT2, 1, P_LPF, 92, P_TRKL, 25, X(S_VEL, V(P_FOLD), 14), P_SPREAD, 65, VELAMP, CHO(20, 0, 25), DLY(64, 36, 26), END_};
P(organic) {P_FM, 16, P_FINE, 0, P_OCT2, 1, P_L2, 40, P_WAVE2, 0, P_FOLD, 12, ENV(P_E3, 6, 40, 95, 20), LF(0, 80, 20, 99), X(S_WHEEL, V(P_FM), 40), X(S_LFO1, V(P_AMP), 6), P_AMP, 66, CHO(74, 0, 50), G(G_DRIVE, 20), END_};
P(tremor) {P_WAVE1, 40, P_FM, 20, P_OCT2, -1, P_KT2, 0, P_L2, 0, LF(0, 60, 0, 99), X(S_LFO1, D_PITCH2, 60), X(S_LFO1, V(P_FM), 12), P_HPF, 30, P_LPF, 80, P_LRES, 40, ENV(P_E3, 70, 60, 95, 80), P_SPREAD, 90, VELAMP, G(G_DRIVE, 24), DLY(92, 58, 40), END_};
P(sub) {P_OCT1, -1, P_WAVE1, 20, P_FOLD, 6, P_VMODE, VM_LEGATO, P_GLIDE, 22, P_LPF, 60, P_ENVL, 14, ENV(P_E2, 0, 40, 0, 30), ENV(P_E3, 0, 60, 95, 28), X(S_WHEEL, V(P_FOLD), 45), VELAMP, G(G_DRIVE, 25), END_};
P(noisedrum) {G(G_POST, 99), P_L1, 62, P_LN, 40, P_OCT1, -1, X(S_ENV1, D_PITCH1, 85), ENV(P_E1, 0, 28, 0, 20), P_LPF, 70, P_ENVL, 44, ENV(P_E2, 0, 26, 0, 24), ENV(P_E3, 0, 48, 0, 44), X(S_POLYMOVE, V(P_LN), 30), VELAMP, G(G_DRIVE, 40), END_};
P(drone) {P_WAVE1, 50, P_FOLD, 28, P_FM, 12, P_HZ, 6, P_L2, 60, P_WAVE2, 90, LF(0, 8, 0, 99), LF(1, 12, 0, 99), LF(2, 5, 0, 99), X(S_LFO1, V(P_FOLD), 30), X(S_LFO2, V(P_FM), 16), X(S_LFO3, D_CUTS, 14), P_LPF, 70, P_LRES, 34,
    ENV(P_E3, 80, 60, 99, 86), P_SPREAD, 99, P_AMP, 66, CHO(12, 20, 55), DLY(96, 62, 44), END_};
#undef P

static const struct { const char *name; const int16_t *d; } L[] = {
    {"FIRST BUD", petal}, {"GLASS BELL", glassbell}, {"UNDERGROWL", growl}, {"FOLD PAD", foldpad}, {"FLIP BRASS", flipbrass}, {"TEAR LEAD", synclead},
    {"WARM HORNS", polybrass}, {"SILK ROW", strings}, {"THUMB KEYS", kalimba}, {"FELT TINE", epiano}, {"ROOT BASS", tubebass}, {"SOUR LINE", acid},
    {"REED BED", reedy}, {"SLOW BLOOM", loopbloom}, {"RASP", ratfilter}, {"WIND CHOIR", windchoir}, {"RAINFALL", drops}, {"IRON GATE", clang},
    {"SOFT EDGE", smoothsaw}, {"SIX STEMS", unilead}, {"TWO FACES", morphing}, {"SEED MIX", scattered}, {"BELL MOSS", layered}, {"BASS+KEYS", splitduo},
    {"VINE RUN", arpvine}, {"PULSE HEDG", pulsegate}, {"FOLD HARP", harp}, {"TONEWHEEL", organic}, {"TREMOR", tremor}, {"DEEP SOIL", sub},
    {"POD DRUM", noisedrum}, {"NIGHTFALL", drone},
};
const int CO_PRESETS = (int)(sizeof L / sizeof L[0]);

void co_preset(int n, co_prog_t *p)
{
    const int16_t *d;
    int k = 0, i, row[2] = {0, 0};
    co_prog_init(p);
    if (n < 0 || n >= CO_PRESETS) return;
    for (i = 0; i < 10; i++) p->name[i] = ' ';
    for (i = 0; i < 10 && L[n].name[i]; i++) p->name[i] = L[n].name[i];
    for (d = L[n].d; *d != END_;) {
        int op = *d++;
        if (op == B_) {
            p->part[1] = p->part[0];
            memset(p->part[1].x, 0, sizeof p->part[1].x);
            for (i = 0; i < CO_MTX_ROWS; i++)              /* B keeps the rows of its own values, not the morph's */
                if (p->part[0].x[i].dst != D_MORPH) p->part[1].x[row[1]++] = p->part[0].x[i];
            k = 1;
        } else if (op == X_) {
            i = row[k]++;
            for (; i < CO_MTX_ROWS && p->part[k].x[i].src; i++) {}
            if (i < CO_MTX_ROWS) { p->part[k].x[i].src = (uint8_t)d[0]; p->part[k].x[i].dst = (uint8_t)d[1]; p->part[k].x[i].amt = (int8_t)d[2]; }
            d += 3;
        } else if (op == G_) {
            p->g[d[0]] = (uint8_t)d[1];
            d += 2;
        } else if (op == S_) {
            int s = *d++, m = *d++;
            p->part[k].len[s] = (uint8_t)m;
            for (i = 0; i < m; i++) p->part[k].seq[s][i] = (int8_t)*d++;
        } else {
            p->part[k].v[op] = (int8_t)*d++;
        }
    }
    co_prog_clamp(p);
}
