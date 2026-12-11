/* Simulacion propia (sim.c) frente a la transcripcion del 6502 (move.c, ship_math.c, combat.c; compilados SIN SIM_NATIVE):
   - MVEIT de una nave, de un planeta y del sol: misma posicion y orientacion salvo el redondeo (tolerancias abajo);
   - TIDY: vectores unitarios, perpendiculares, lado = techo x morro, y cerca del TIDY original;
   - estabilidad: 6000 fotogramas girando con TIDY cada 16 (la matriz sigue ortonormal);
   - TAS2 cerca del original y unitario; HITCH identico.
   Con "dump <fichero>" ejecuta los casos de tools/test_simasm.py (sim_move_c, sim_tidy_c, sim_norm16_c) y escribe el resultado. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform.h"
#include "sim.h"
#include "move.h"
#include "space.h"
#include "state.h"
#include "emath.h"
#include "ship_math.h"
#include "ships.h"
#include "ship3d.h"
#include "shipdata.h"
#include "combat.h"

static unsigned long seed = 12345;
static long rnd(long n)
{
    seed = (seed * 1103515245UL + 12345UL) & 0xFFFFFFFFUL;
    return (long)((seed >> 8) % (unsigned long)n);
}
static long labs_(long v) { return v < 0 ? -v : v; }
static long vg(const u8 *p) { long v = ((long)(p[1] & 0x7F) << 8) | p[0]; return (p[1] & 0x80) ? -v : v; }
static void vp(u8 *p, long v) { u8 s = 0; if (v < 0) { v = -v; s = 0x80; } p[0] = (u8)v; p[1] = (u8)((v >> 8) | s); }
static long pg(const u8 *p) { long v = ((long)(p[2] & 0x7F) << 16) | ((long)p[1] << 8) | p[0]; return (p[2] & 0x80) ? -v : v; }
static void pp(u8 *p, long v) { u8 s = 0; if (v < 0) { v = -v; s = 0x80; } p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)((v >> 16) | s); }
static void noscan(u8 t) { (void)t; }
static u8 sm8(long v) { return (u8)(v < 0 ? (-v) | 0x80 : v); }

static int fails;
static void check(int ok, const char *what, long a, long b)
{
    if (ok) return;
    if (fails < 20) printf("FALLO %s: %ld %ld\n", what, a, b);
    fails++;
}

/* base ortonormal al azar: la identidad girada con sim_move_c y TIDY */
static void random_basis(void)
{
    int i, n = (int)rnd(300) + 30;
    memset(inwk + 9, 0, 18);
    vp(inwk + 13, SIM_ONE); vp(inwk + 17, SIM_ONE); vp(inwk + 21, SIM_ONE);
    for (i = 0; i < n; i++) {
        alpha = sm8(rnd(63) - 31); beta = sm8(rnd(17) - 8); zDELTA = 0;
        inwk[29] = (u8)rnd(256); inwk[30] = (u8)rnd(256);
        sim_move_c(SIM_PLAN);
        if ((i & 15) == 0) sim_tidy_c();
    }
    sim_tidy_c();
}

static long len3(const u8 *p) { long x = vg(p), y = vg(p + 2), z = vg(p + 4); return (long)sim_isqrt((unsigned long)(x * x + y * y + z * z)); }
static long dot3(const u8 *a, const u8 *b) { return vg(a) * vg(b) + vg(a + 2) * vg(b + 2) + vg(a + 4) * vg(b + 4); }

/* desviacion maxima de la ortonormalidad (en milesimas) */
static long ortho_err(void)
{
    long e = 0, t;
    int k;
    for (k = 0; k < 3; k++) { t = labs_(len3(inwk + 9 + 6 * k) - SIM_ONE) * 1000 / SIM_ONE; if (t > e) e = t; }
    t = labs_(dot3(inwk + 9, inwk + 15) / SIM_ONE) * 1000 / SIM_ONE; if (t > e) e = t;
    t = labs_(dot3(inwk + 9, inwk + 21) / SIM_ONE) * 1000 / SIM_ONE; if (t > e) e = t;
    t = labs_(dot3(inwk + 15, inwk + 21) / SIM_ONE) * 1000 / SIM_ONE; if (t > e) e = t;
    return e;
}

static void random_ship_state(u8 type)
{
    int i;
    random_basis();
    for (i = 0; i < 9; i += 3) pp(inwk + i, type & 0x80 ? rnd(8000000L) - 4000000L : rnd(100000L) - 50000L);
    inwk[27] = (u8)rnd(41); inwk[28] = (u8)(rnd(5) - 2);
    inwk[29] = (u8)(rnd(3) ? rnd(256) : (rnd(2) ? 0x7F : 0xFF)); inwk[30] = (u8)rnd(256);
    inwk[31] = 0; inwk[32] = 0;
    alpha = sm8(rnd(63) - 31); beta = sm8(rnd(17) - 8); zDELTA = (u8)rnd(41);
    alp1 = (u8)(alpha & 0x7F); alp2[0] = (u8)(alpha & 0x80); alp2[1] = (u8)(alp2[0] ^ 0x80);
    bet1 = (u8)(beta & 0x7F); bet2[0] = (u8)(beta & 0x80); bet2[1] = (u8)(bet2[0] ^ 0x80);
    ztype = type; zxx0 = ship_bp_for(type & 0x80 ? SHIPT_COBRA_MK_3 : type);
    mcnt = 1; move_xsav = 0;                                 /* sin TIDY ni TACTICS en este fotograma */
}

static int dbg_first = 1;
static void test_mveit(u8 type, int n, const char *name)
{
    u8 in[NI], orig[NI];
    long maxp = 0, maxv = 0, d;
    int c, i;
    for (c = 0; c < n; c++) {
        random_ship_state(type);
        memcpy(in, inwk, NI);
        mveit(); memcpy(orig, inwk, NI);
        memcpy(inwk, in, NI); sim_mveit();
        for (i = 0; i < 9; i += 3) {                             /* posicion: el avance del original usa logaritmos (FMLTU) */
            long ref = labs_(vg(in + 9 + 2 * (i / 3))) * in[27] / 16384;
            d = labs_(pg(inwk + i) - pg(orig + i));
            if (d > maxp) maxp = d;
            if (!(d <= 3 + ref / 8 + labs_(pg(orig + i)) / 4096) && dbg_first && getenv("DBG")) { int j; dbg_first = 0;
                printf("in  "); for (j = 0; j < 9; j++) printf("%02x", in[j]); printf(" a=%02x b=%02x d=%d\nsim ", alpha, beta, zDELTA); for (j = 0; j < 9; j++) printf("%02x", inwk[j]);
                printf("\norg "); for (j = 0; j < 9; j++) printf("%02x", orig[j]); printf("\n"); }
            check(d <= 3 + ref / 8 + labs_(pg(orig + i)) / 4096, name, pg(inwk + i), pg(orig + i));
        }
        for (i = 9; i < 27; i += 2) {                            /* orientacion: el original solo usa el byte alto en MVS4 */
            d = labs_(vg(inwk + i) - vg(orig + i));
            if (d > maxv) maxv = d;
            check(d <= 64, name, vg(inwk + i), vg(orig + i));
        }
        check(inwk[27] == orig[27] && inwk[28] == orig[28] && inwk[29] == orig[29] && inwk[30] == orig[30] && inwk[31] == orig[31],
              name, inwk[27], orig[27]);
    }
    printf("MVEIT %s: %d casos, diferencia maxima posicion %ld, vectores %ld (1.0 = %d)\n", name, n, maxp, maxv, SIM_ONE);
}

static void test_tidy(int n)
{
    int c, i;
    long e, maxe = 0, maxd = 0, d;
    u8 in[NI], orig[NI];
    for (c = 0; c < n; c++) {
        random_basis();
        for (i = 9; i < 27; i += 2) vp(inwk + i, vg(inwk + i) + rnd(601) - 300);   /* ruido: hasta ~1,2 % */
        memcpy(in, inwk, NI);
        sm_tidy(); memcpy(orig, inwk, NI);
        memcpy(inwk, in, NI); sim_tidy_c();
        e = ortho_err(); if (e > maxe) maxe = e;
        check(e <= 2, "TIDY ortonormal", e, c);
        for (i = 9; i < 27; i += 2) {                            /* el original deja solo el byte alto (1.0 = 96) */
            d = labs_(vg(inwk + i) / 256 - vg(orig + i) / 256);
            if (d > maxd) maxd = d;
            if (d > 4 && getenv("DBG")) { int j; printf("tidy in "); for (j = 9; j < 27; j += 2) printf("%6ld", vg(in + j)); printf("\n sim    "); for (j = 9; j < 27; j += 2) printf("%6ld", vg(inwk + j) / 256); printf("\n org    "); for (j = 9; j < 27; j += 2) printf("%6ld", vg(orig + j) / 256); printf("\n"); }
            check(d <= 10, "TIDY frente al original", vg(inwk + i), vg(orig + i));
        }
        {                                                        /* lado = techo x morro */
            long sx = (vg(inwk + 17) * vg(inwk + 13) - vg(inwk + 19) * vg(inwk + 11)) / SIM_ONE;
            check(labs_(sx - vg(inwk + 21)) <= 2, "TIDY lado", sx, vg(inwk + 21));
        }
    }
    printf("TIDY: %d casos, error de ortonormalidad maximo %ld/1000, diferencia con el original %ld (byte alto, 1.0 = 96)\n", n, maxe, maxd);
}

/* 6000 fotogramas girando (nuestro alabeo y cabeceo al azar y los giros propios) con TIDY cada 16: error justo despues de cada
   TIDY y maximo entre dos TIDY, del propio y del original */
static void test_stability(void)
{
    u8 start[NI];
    long e, e_max[2] = { 0, 0 }, e_tidy[2] = { 0, 0 };
    int pass, i;
    random_ship_state(130);
    memcpy(start, inwk, NI);
    for (pass = 0; pass < 2; pass++) {
        memcpy(inwk, start, NI);
        seed = 777;
        for (i = 0; i < 6000; i++) {
            alpha = sm8(rnd(63) - 31); beta = sm8(rnd(17) - 8); zDELTA = 0;
            if (rnd(50) == 0) { inwk[29] = (u8)rnd(256); inwk[30] = (u8)rnd(256); }
            mcnt = (u8)i; move_xsav = 0;
            if (pass) { if ((i & 15) == 0) sm_tidy(); mv40(); } else sim_mveit();
            e = ortho_err();
            if (e > e_max[pass]) e_max[pass] = e;
            if ((i & 15) == 0 && e > e_tidy[pass]) e_tidy[pass] = e;
        }
    }
    printf("Estabilidad (6000 fotogramas girando, error en milesimas): tras TIDY propio %ld, original %ld; maximo entre TIDY propio %ld, original %ld\n",
           e_tidy[0], e_tidy[1], e_max[0], e_max[1]);
    check(e_tidy[0] <= e_tidy[1] && e_max[0] <= e_max[1] + 5, "estabilidad", e_tidy[0], e_max[0]);
}

static void test_tas2(int n)
{
    int c, i;
    long d, maxd = 0, l;
    u8 k3[10], orig[3];
    for (c = 0; c < n; c++) {
        int sc = (int)rnd(17);
        for (i = 0; i < 9; i += 3) {
            long m = rnd(65536) >> sc;
            k3[i] = (u8)m; k3[i + 1] = (u8)(m >> 8); k3[i + 2] = (u8)(rnd(2) << 7);
        }
        if ((k3[0] | k3[1] | k3[3] | k3[4] | k3[6] | k3[7]) == 0) k3[0] = 1;
        memcpy(zk3, k3, 9); sm_tas2(); memcpy(orig, zx15, 3);
        memcpy(zk3, k3, 9); sim_tas2();
        l = 0;
        for (i = 0; i < 3; i++) {
            long a = zx15[i] & 0x7F;
            l += a * a;
            d = labs_((long)(zx15[i] & 0x7F) - (orig[i] & 0x7F));
            if (d > maxd) maxd = d;
            if (d > 30 && getenv("DBG")) printf("tas2 k3 %02x%02x%02x %02x%02x%02x %02x%02x%02x -> sim %02x %02x %02x org %02x %02x %02x\n", k3[0],k3[1],k3[2],k3[3],k3[4],k3[5],k3[6],k3[7],k3[8], zx15[0],zx15[1],zx15[2],orig[0],orig[1],orig[2]);
            check(((zx15[i] ^ k3[3 * i + 2]) & 0x80) == 0, "TAS2 signo", zx15[i], orig[i]);
        }
        check(l >= 94L * 94 && l <= 98L * 98, "TAS2 unitario", l, c);
    }
    printf("TAS2 (brujula): %d casos, unitario +-2; diferencia maxima con el original %ld (el original se queda corto: TIS2 pierde el acarreo)\n", n, maxd);
}

static void test_hitch(int n)
{
    static u8 bp[20];
    int c, i, hits = 0;
    for (c = 0; c < n; c++) {
        for (i = 0; i < 9; i++) inwk[i] = (u8)(rnd(4) ? 0 : rnd(256));
        inwk[0] = (u8)rnd(256); inwk[3] = (u8)rnd(256);
        inwk[31] = (u8)(rnd(4) ? 0 : 0x20);
        ztype = (u8)(rnd(8) ? 5 : 129);
        bp[1] = (u8)rnd(256); bp[2] = (u8)rnd(256);
        zxx0 = bp;
        i = sim_hitch();
        hits += i;
        check(i == hitch(), "HITCH", i, c);
    }
    printf("HITCH: %d casos (%d impactos), identico al original\n", n, hits);
}

static int hexb(const char *s) { unsigned v; sscanf(s, "%2x", &v); return (int)v; }

static int dump(const char *fn)
{
    char line[400], op;
    FILE *f = fopen(fn, "r");
    int i, k, a, b, dl;
    if (!f) return 2;
    while (fgets(line, sizeof line, f)) {
        op = line[0];
        if (op == 'm' || op == 't') {
            char hx[200];
            if (op == 'm') sscanf(line + 2, "%d %d %d %d %199s", &k, &a, &b, &dl, hx);
            else { sscanf(line + 2, "%199s", hx); k = a = b = dl = 0; }
            for (i = 0; i < NI; i++) inwk[i] = (u8)hexb(hx + 2 * i);
            alpha = (u8)a; beta = (u8)b; zDELTA = (u8)dl;
            if (op == 'm') sim_move_c(k); else sim_tidy_c();
            for (i = 0; i < NI; i++) printf("%02x", inwk[i]);
            printf("\n");
        } else if (op == 'n') {
            int v0, v1, v2;
            short v[3];
            sscanf(line + 2, "%d %d %d", &v0, &v1, &v2);
            v[0] = (short)v0; v[1] = (short)v1; v[2] = (short)v2;
            sim_norm16_c(v);
            printf("%d %d %d\n", v[0], v[1], v[2]);
        }
    }
    fclose(f);
    return 0;
}

int main(int argc, char **argv)
{
    plat_init();
    space_scan_hook = noscan;
    move_tactics_hook = 0;
    if (argc > 2 && !strcmp(argv[1], "dump")) return dump(argv[2]);
    test_mveit(SHIPT_COBRA_MK_3, 3000, "nave");
    test_mveit(SHIPT_MISSILE, 1000, "misil");
    test_mveit(128, 2000, "planeta");
    test_mveit(129, 500, "sol");
    test_tidy(3000);
    test_stability();
    test_tas2(5000);
    test_hitch(20000);
    printf("%s (%d fallos)\n", fails ? "FALLOS" : "OK", fails);
    return fails ? 1 : 0;
}
