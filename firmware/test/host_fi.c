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
typedef struct { int a_state, a_code, b_state, b_code; long t_out, t_pwm, t_end; int relay; long t_fault, t_relay_off, t_ftot; } res_t;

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
  memset(&r, 0, sizeof r); r.t_out = r.t_pwm = -1; r.t_fault = -1; r.t_relay_off = -1;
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
    if (!relay && r.t_pwm >= 0 && r.t_relay_off < 0) r.t_relay_off = t;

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
    if (r.t_fault < 0 && (a.st == A_FAULT || b.st == B_FAULT)) r.t_fault = t;
    a.changed = b.changed = 0;
  }
  r.a_state = a.st; r.a_code = a.code; r.b_state = b.st; r.b_code = b.code; r.relay = relay; r.t_end = t;
  return r;
}

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("  XATO: " __VA_ARGS__); printf("\n"); } } while (0)



int main(void) {
  struct { const char* name; int step; unsigned f; uint32_t u; long onset; double ra; } T[] = {
    { "A halted while counting",          3, F_A_HANG,     24000,  3000, 1.0 },
    { "A halted with output on (PWM runs)",3, F_A_HANG_ON, 24000, 61000, 1.0 },
    { "A clock +30 %",                    3, F_A_FAST,     24000,     0, 1.0 },
    { "B refuses grant",                  3, F_B_DENY,     24000,     0, 1.0 },
    { "VT1 short",                        3, F_VT1_SHORT,  24000,     0, 1.0 },
    { "Relay coil open",                  3, F_COIL_OPEN,  24000,     0, 1.0 },
    { "Coil opens with output on",        3, F_COIL_LATE,  24000, 61000, 1.0 },
    { "EN_B line open",                   3, F_ENB_OPEN,   24000,     0, 1.0 },
    { "VT2 short",                        3, F_VT2_SHORT,  24000,     0, 1.0 },
    { "B input line J73 open",            3, F_B_LINE,     24000,     0, 1.0 },
    { "Supply 30 V",                      3, F_NONE,       30000,     0, 1.0 },
    { "Supply 9.5 V",                     3, F_NONE,        9500,     0, 1.0 },
    { "Step I, jumper to 73 open",        0, F_JUMPER,     24000,     0, 1.0 },
    { "B halted",                         3, F_B_HANG,     24000,  3000, 1.0 },
    { "UART cut",                         3, F_UART_CUT,   24000,  3000, 1.0 },
    { "UART bit errors 5 %",              3, F_UART_NOISE, 24000,     0, 1.0 },
    { "Current sense stuck at 45 mA",     3, F_ISENSE_STUCK, 24000,   0, 1.0 },
    { "Current sense stuck + VT1 short",  3, F_ISENSE_STUCK | F_VT1_SHORT, 24000, 0, 1.0 },
    { "Current sense stuck + VT2 short",  3, F_ISENSE_STUCK | F_VT2_SHORT, 24000, 0, 1.0 } };
  unsigned i;
  printf("# name | step | onset_ms | A code | B code | t_fault_ms | latency_ms | relay ever | t_relay_off | relay at end\n");
  for (i = 0; i < sizeof T / sizeof T[0]; i++) {
    scen_t sc = { T[i].step, T[i].u, T[i].f, 0.985, T[i].ra };
    res_t r = run(sc, T[i].step == 0 ? 9000 : 65000, 0);
    printf("%s|%d|%ld|E%02d|E%02d|%ld|%ld|%d|%ld|%d\n", T[i].name, T[i].step, T[i].onset, r.a_code, r.b_code,
           r.t_fault, r.t_fault >= 0 ? r.t_fault - T[i].onset : -1, r.t_pwm >= 0, r.t_relay_off, r.relay);
  }
  return 0;
}
