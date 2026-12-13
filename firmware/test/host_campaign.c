/*
 * VKMQ — kompyuterdagi sinov: A va B mantiqi birga, 1 ms qadam bilan.
 * Modellashtiriladi: J liniyalar va peremichkalar, UART (38400 bod ~ 4 bayt/ms),
 * VT2/VT1/T1 chiqish zanjiri va birlamchi tok, nosozliklar.
 *   cc -std=c99 -I../lib/vkmq host_test.c ../lib/vkmq/vkmq_*.c -o host_test && ./host_test
 */
#include <stdio.h>
#include <string.h>
#include "vkmq_a.h"
#include "vkmq_b.h"

/* TNK 2-jadval guruhlari (vkmq_core.c dagi jadvalning mustaqil nusxasi) */
static const uint8_t NET[VKMQ_NSTEP][VKMQ_NTERM] = {
  {2,0,0,1,2,2,1,2,1},{2,0,0,1,1,2,0,2,0},{2,0,0,1,0,1,0,2,2},
  {2,0,0,1,0,0,2,2,1},{2,0,0,0,0,1,2,2,1},{1,0,0,0,0,0,0,1,0}};

enum { F_NONE = 0, F_A_HANG = 1, F_A_FAST = 2, F_B_DENY = 4, F_VT1_SHORT = 8, F_COIL_OPEN = 16,
       F_JUMPER = 32, F_B_LINE = 64, F_VT2_SHORT = 128, F_COIL_LATE = 256, F_ENB_OPEN = 512, F_A_HANG_ON = 1024,
       F_B_HANG = 2048, F_UART_NOISE = 4096, F_ISENSE_STUCK = 8192, F_UART_CUT = 16384 };

typedef struct { int step; uint32_t u_mv; unsigned faults; double rate_b; double rate_a; } scen_t;
typedef struct { int a_state, a_code, b_state, b_code; long t_out, t_pwm, t_end; int relay; } res_t;

static uint16_t levels(int step, int drive, unsigned faults) {
  uint16_t lv = 0x1FF; int i;
  if (drive < 0) return lv;
  lv &= (uint16_t)~(1u << drive);
  for (i = 0; i < VKMQ_NTERM; i++) {
    int g = NET[step][drive];
    int gi = NET[step][i];
    if (faults & F_JUMPER) { if (drive == 8) g = 0; if (i == 8) gi = 0; }   /* 73 klemmasiga borgan peremichka uzilgan */
    if (g && gi == g) lv &= (uint16_t)~(1u << i);
  }
  return lv;
}

static res_t run(scen_t sc, long t_max, int verbose) {
  static vkmq_a_t a; static vkmq_b_t b;
  vkmq_a_in_t ai; vkmq_b_in_t bi; res_t r;
  long t; int k, relay = 0; uint32_t i_ma = 0; double tb = 0, ta = 0; unsigned rng = 12345u;
  vkmq_a_init(&a); vkmq_b_init(&b);
  memset(&r, 0, sizeof r); r.t_out = r.t_pwm = -1;
  for (t = 0; t < t_max; t++) {
    int a_alive = !((sc.faults & F_A_HANG) && t >= 3000) && !((sc.faults & F_A_HANG_ON) && t >= 61000);
    uint16_t lv = levels(sc.step, a.out.drive, sc.faults);
    uint16_t lvb = (sc.faults & F_B_LINE) ? (uint16_t)(lv | (1u << 8)) : lv;   /* B ning PC15 kirishi uzilgan */
    int enb = (b.out.en_b || (sc.faults & F_VT2_SHORT)) && !(sc.faults & F_ENB_OPEN);
    int coil_open = (sc.faults & F_COIL_OPEN) || ((sc.faults & F_COIL_LATE) && t > 61000);
    if (enb && a.out.duty_pct) i_ma = (sc.faults & F_VT1_SHORT) ? 650 : coil_open ? 3 : 45;
    else if (enb && (sc.faults & F_VT1_SHORT)) i_ma = 650;
    else i_ma = 0;
    relay = enb && a.out.duty_pct && !(sc.faults & F_VT1_SHORT) && !coil_open;
    if (relay && r.t_pwm < 0) r.t_pwm = t;
    if (!relay && r.t_pwm >= 0 && r.relay == 0) r.relay = 0;
    if (relay) r.relay = 1;

    tb += sc.rate_b; ta += (sc.rate_a > 0 ? sc.rate_a : 1.0);
    if (sc.faults & F_ISENSE_STUCK) i_ma = 45;
    ai.t_ms = (uint32_t)((sc.faults & F_A_FAST) ? t * 1.30 : ta); ai.jlevel = lv; ai.vin_mv = sc.u_mv; ai.i_ma = i_ma; ai.selftest_ok = 1;
    bi.t_ms = (uint32_t)tb; bi.jlevel = lvb; bi.vin_mv = sc.u_mv; bi.i_ma = i_ma; bi.selftest_ok = 1;
    if (a_alive) vkmq_a_tick(&a, &ai);
    if (sc.faults & F_B_DENY) b.req = 0;
    if (!((sc.faults & F_B_HANG) && t >= 3000)) vkmq_b_tick(&b, &bi);
    for (k = 0; k < 4; k++) { int c = vkmq_txq_pop(&a.tx); if (c < 0) break;
      if ((sc.faults & F_UART_CUT) && t >= 3000) continue;
      if (sc.faults & F_UART_NOISE) { rng = rng * 1103515245u + 12345u; if ((rng >> 16) % 20 == 0) c ^= 1 << ((rng >> 8) & 7); }
      vkmq_b_rx(&b, (uint8_t)c); }
    for (k = 0; k < 4; k++) { int c = vkmq_txq_pop(&b.tx); if (c < 0) break;
      if ((sc.faults & F_UART_CUT) && t >= 3000) continue;
      if (sc.faults & F_UART_NOISE) { rng = rng * 1103515245u + 12345u; if ((rng >> 16) % 20 == 0) c ^= 1 << ((rng >> 8) & 7); }
      if (a_alive) vkmq_a_rx(&a, (uint8_t)c); }
    if (a.st == A_ON && r.t_out < 0) r.t_out = t;
    if (verbose && (a.changed || b.changed)) {
      printf("  %7ld ms  A=%-10s B=%-9s%s\n", t, VKMQ_A_STATE_NAME[a.st], VKMQ_B_STATE_NAME[b.st],
             a.st == A_FAULT ? "  <- A nosozlik" : "");
    }
    a.changed = b.changed = 0;
  }
  r.a_state = a.st; r.a_code = a.code; r.b_state = b.st; r.b_code = b.code; r.relay = relay; r.t_end = t;
  return r;
}

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("  XATO: " __VA_ARGS__); printf("\n"); } } while (0)


int main(void) {
  int s, ia, ib; long worst_num = 0; double worst = 9;
  static const double RA[] = {0.9995, 1.0, 1.00005, 1.01, 1.02, 1.03, 1.04, 1.049, 1.06, 1.1, 1.3, 1.5, 2.0};
  static const double RB[] = {0.98, 0.99, 1.0, 1.01, 1.02, 1.04, 1.1, 1.3, 1.5, 2.0};
  printf("# fault-free: step rate_b t_pwm t_out err_ms\n");
  for (s = 0; s < VKMQ_NSTEP; s++) for (ib = 0; ib < 3; ib++) {
    double rb[] = {0.98, 1.0, 1.02};
    scen_t sc = { s, 24000, F_NONE, rb[ib], 1.0 };
    res_t r = run(sc, (long)VKMQ_TZ_MS[s] + 3000, 0);
    printf("ff %d %.2f %ld %ld %+ld %d\n", s, rb[ib], r.t_pwm, r.t_out, r.t_out - (long)VKMQ_TZ_MS[s], r.a_state == A_ON);
  }
  printf("# clock sweep (single and double): step ra rb relay t_pwm ratio codeA codeB\n");
  for (s = 0; s < VKMQ_NSTEP; s++) for (ia = 0; ia < 13; ia++) for (ib = 0; ib < 10; ib++) {
    scen_t sc = { s, 24000, F_NONE, RB[ib], RA[ia] };
    res_t r = run(sc, (long)VKMQ_TZ_MS[s] + 4000, 0);
    double ratio = r.t_pwm >= 0 ? (double)r.t_pwm / VKMQ_TZ_MS[s] : -1;
    int single = (RA[ia] <= 1.00005 && RA[ia] >= 0.9995) || (RB[ib] >= 0.98 && RB[ib] <= 1.02);
    printf("cs %d %.5f %.2f %d %ld %.4f %d %d %d\n", s, RA[ia], RB[ib], r.relay || r.t_pwm >= 0, r.t_pwm, ratio, r.a_code, r.b_code, single);
    if (single && r.t_pwm >= 0 && ratio < worst) { worst = ratio; worst_num = s * 1000 + ia * 10 + ib; }
  }
  printf("worst single-fault ratio %.4f (code %ld)\n", worst, worst_num);
  {
    struct { const char* name; unsigned f; uint32_t u; } T[] = {
      { "B hangs", F_B_HANG, 24000 }, { "UART cut", F_UART_CUT, 24000 }, { "UART bit errors 5%", F_UART_NOISE, 24000 },
      { "I-sense stuck normal + VT1 short", F_ISENSE_STUCK | F_VT1_SHORT, 24000 },
      { "I-sense stuck normal + VT2 short", F_ISENSE_STUCK | F_VT2_SHORT, 24000 },
      { "I-sense stuck normal", F_ISENSE_STUCK, 24000 } };
    unsigned i;
    for (i = 0; i < sizeof T / sizeof T[0]; i++) {
      scen_t sc = { 3, T[i].u, T[i].f, 0.985, 1.0 };
      res_t r = run(sc, 65000, 0);
      printf("ex %-36s A=%s E%02d B=%s E%02d relay=%d t_pwm=%ld\n", T[i].name, VKMQ_A_STATE_NAME[r.a_state], r.a_code,
             VKMQ_B_STATE_NAME[r.b_state], r.b_code, r.relay, r.t_pwm);
    }
  }
  return 0;
}
