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
       F_JUMPER = 32, F_B_LINE = 64, F_VT2_SHORT = 128, F_COIL_LATE = 256, F_ENB_OPEN = 512, F_A_HANG_ON = 1024 };

typedef struct { int step; uint32_t u_mv; unsigned faults; double rate_b; } scen_t;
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
  long t; int k, relay = 0; uint32_t i_ma = 0; double tb = 0;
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

    tb += sc.rate_b;
    ai.t_ms = (uint32_t)((sc.faults & F_A_FAST) ? t * 1.30 : t); ai.jlevel = lv; ai.vin_mv = sc.u_mv; ai.i_ma = i_ma; ai.selftest_ok = 1;
    bi.t_ms = (uint32_t)tb; bi.jlevel = lvb; bi.vin_mv = sc.u_mv; bi.i_ma = i_ma; bi.selftest_ok = 1;
    if (a_alive) vkmq_a_tick(&a, &ai);
    if (sc.faults & F_B_DENY) b.req = 0;
    vkmq_b_tick(&b, &bi);
    for (k = 0; k < 4; k++) { int c = vkmq_txq_pop(&a.tx); if (c < 0) break; vkmq_b_rx(&b, (uint8_t)c); }
    for (k = 0; k < 4; k++) { int c = vkmq_txq_pop(&b.tx); if (c < 0) break; if (a_alive) vkmq_a_rx(&a, (uint8_t)c); }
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
  int s;
  printf("Jadvallar CRC: 0x%02X (VKMQ_TABLE_CRC_EXPECTED = 0x%02X)\n", vkmq_table_crc(), VKMQ_TABLE_CRC_EXPECTED);
  CHECK(vkmq_table_crc() == VKMQ_TABLE_CRC_EXPECTED, "CRC konstantasi yangilanmagan");

  /* peremichkalar: har pog'ona to'g'ri aniqlanadi, bo'sh rozetka — xato */
  for (s = 0; s < VKMQ_NSTEP; s++) {
    uint16_t adj[VKMQ_NTERM]; int i;
    for (i = 0; i < VKMQ_NTERM; i++) adj[i] = (uint16_t)~levels(s, i, 0) & 0x1FF;
    CHECK(vkmq_step_from_adj(adj) == s, "pog'ona %d", s);
  }
  { uint16_t adj[VKMQ_NTERM] = {0}; int i; for (i = 0; i < VKMQ_NTERM; i++) adj[i] = 1u << i;
    CHECK(vkmq_step_from_adj(adj) == -1, "peremichkasiz rozetka xato bo'lishi kerak"); }

  printf("\nMe'yoriy ish (U = 24 V, B soati -1,5 %%):\n Pog'ona  t_z, s    chiqish, s   xato, ms   TNK oralig'i, s\n");
  for (s = 0; s < VKMQ_NSTEP; s++) {
    scen_t sc = { s, 24000, F_NONE, 0.985 };
    res_t r = run(sc, (long)VKMQ_TZ_MS[s] + 3000, 0);
    long err = r.t_out - (long)VKMQ_TZ_MS[s];
    printf("  %-5s  %8.2f  %10.3f  %+8ld   %6.0f...%-6.0f\n", VKMQ_STEP_NAME[s], VKMQ_TZ_MS[s] / 1000.0, r.t_out / 1000.0, err,
           VKMQ_TNK_MIN_MS[s] / 1000.0, VKMQ_TNK_MAX_MS[s] / 1000.0);
    CHECK(r.a_state == A_ON && r.b_state == B_GRANTED && r.relay, "pog'ona %s: chiqish yoqilmadi (A=%d E%02d, B=%d E%02d)",
          VKMQ_STEP_NAME[s], r.a_state, r.a_code, r.b_state, r.b_code);
    CHECK(err >= -1 && err <= 2, "pog'ona %s: kechikish xatosi %ld ms", VKMQ_STEP_NAME[s], err);
    CHECK(r.t_out >= (long)VKMQ_TNK_MIN_MS[s] && r.t_out <= (long)VKMQ_TNK_MAX_MS[s], "TNK oralig'idan tashqari");
  }
  { scen_t sc = { 3, 12000, F_NONE, 1.015 }; res_t r = run(sc, 63000, 0);
    CHECK(r.a_state == A_ON && r.relay, "12 V, B +1,5 %%: ishlamadi"); }

  printf("\nNosozliklar (IV pog'ona):\n");
  {
    struct { const char* name; unsigned f; uint32_t u; int code; long tmax; } T[] = {
      { "A osilib qoldi (3 s da)",          F_A_HANG,    24000, VKMQ_E04, 65000 },
      { "A rele tortilgach osildi (PWM qoldi)", F_A_HANG_ON, 24000, VKMQ_E04, 65000 },
      { "A soati +30 % tez",                F_A_FAST,    24000, VKMQ_E03, 65000 },
      { "B ruxsat bermaydi",                F_B_DENY,    24000, VKMQ_E05, 65000 },
      { "VT1 qisqa tutashgan",              F_VT1_SHORT, 24000, VKMQ_E06, 65000 },
      { "Rele chulg'ami uzilgan",           F_COIL_OPEN, 24000, VKMQ_E06, 65000 },
      { "Chulg'am ishlash paytida uzildi",  F_COIL_LATE, 24000, VKMQ_E07, 65000 },
      { "EN_B zanjiri uzilgan",             F_ENB_OPEN,  24000, VKMQ_E06, 65000 },
      { "VT2 qisqa tutashgan",              F_VT2_SHORT, 24000, VKMQ_E01, 65000 },
      { "B ning J73 kirishi uzilgan",       F_B_LINE,    24000, VKMQ_E02, 65000 },
      { "Ta'minot 30 V",                    F_NONE,      30000, VKMQ_E08, 65000 },
      { "Ta'minot 9,5 V",                   F_NONE,       9500, VKMQ_E08, 65000 },
    };
    unsigned i;
    for (i = 0; i < sizeof T / sizeof T[0]; i++) {
      scen_t sc = { 3, T[i].u, T[i].f, 0.985 };
      res_t r = run(sc, T[i].tmax, 0);
      int code = r.a_state == A_FAULT ? r.a_code : r.b_code;
      printf("  %-34s A: %-9s E%02d   B: %-9s E%02d   rele: %s\n", T[i].name, VKMQ_A_STATE_NAME[r.a_state], r.a_code,
             VKMQ_B_STATE_NAME[r.b_state], r.b_code, r.relay ? "TORTILGAN" : "qo'yib yuborilgan");
      CHECK(!r.relay, "%s: rele tortilib qoldi", T[i].name);
      CHECK(code == T[i].code || r.b_code == T[i].code, "%s: kutilgan E%02d", T[i].name, T[i].code);
    }
  }
  /* I pog'onada peremichka uzilgan (31-73 yo'q) */
  { scen_t sc = { 0, 24000, F_JUMPER, 0.985 }; res_t r = run(sc, 9000, 0);
    printf("  %-34s A: %-9s E%02d   rele: %s\n", "I pog'ona, 73 ga peremichka uzilgan", VKMQ_A_STATE_NAME[r.a_state], r.a_code, r.relay ? "TORTILGAN" : "qo'yib yuborilgan");
    CHECK(!r.relay && r.a_code == VKMQ_E02, "uzilgan peremichka aniqlanmadi"); }

  printf("\nHolatlar ketma-ketligi (I pog'ona):\n");
  { scen_t sc = { 0, 24000, F_NONE, 0.985 }; run(sc, 7000, 1); }

  printf("\n%s (%d xato)\n", fails ? "SINOVLARDA XATO BOR" : "BARCHA SINOVLAR O'TDI", fails);
  return fails ? 1 : 0;
}
