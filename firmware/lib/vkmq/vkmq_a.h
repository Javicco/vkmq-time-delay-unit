/*
 * VKMQ — kanal A (asosiy) ish mantiqi. Apparatga bog'liq emas:
 * apparat qatlami har 1 ms da vkmq_a_tick() ni chaqiradi, kelgan baytlarni vkmq_a_rx() ga beradi,
 * natijani (out) chiqishlarga yozadi va tx navbatidagi baytlarni UART ga uzatadi.
 * Holatlar vkmq_algoritm (GOST 19.701) bloklariga mos.
 */
#ifndef VKMQ_A_H
#define VKMQ_A_H
#include "vkmq_core.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef enum { A_SCAN = 0, A_HELLO, A_COUNT, A_REQ, A_CHECK, A_ON, A_FAULT } vkmq_a_state_t;
extern const char* const VKMQ_A_STATE_NAME[];

typedef struct {
  uint32_t t_ms;         /* t_A: XS1 ga ta'minot berilgandan beri, ms (yuklanish vaqti qo'shilgan) */
  uint16_t jlevel;       /* J liniyalar darajasi, bit 0..8 = 31..73, 1 — yuqori */
  uint32_t vin_mv;       /* U_KIR, mV */
  uint32_t i_ma;         /* birlamchi tok, mA */
  uint8_t  selftest_ok;  /* apparat qatlamidagi testlar (RAM, ADC) natijasi */
} vkmq_a_in_t;

typedef struct {
  int8_t  drive;         /* -1 — hech biri; 0..8 — shu J liniya "0" ga tortiladi */
  uint8_t duty_pct;      /* PWM_A to'ldirish koeffitsienti, 0 — o'chiq */
  uint8_t led_g, led_y, led_r;   /* HL1 ISH, HL2 CHIQISH, HL3 NOSOZLIK */
} vkmq_a_out_t;

typedef struct {
  vkmq_a_state_t st; uint8_t code; int8_t step; uint8_t step_b; uint8_t state_b;
  uint32_t t, t_enter, t_hb, t_req_tx, t_rx_b, tb_last, ta_at_tb, t_out;
  uint32_t ta0, tb0; uint8_t ref_set;   /* soatlar tezligini solishtirish uchun boshlang'ich nuqta */
  uint8_t started, granted, line, gap, pass, pulse;
  uint32_t t_test;
  uint32_t t_line;
  uint16_t adj[VKMQ_NTERM], adj_prev[VKMQ_NTERM];
  uint32_t u_bad_since, i_bad_since; uint8_t u_bad, i_bad;
  vkmq_rx_t rx; vkmq_txq_t tx; vkmq_a_out_t out;
  uint8_t changed;       /* holat o'zgardi — apparat qatlami jurnalga yozadi */
} vkmq_a_t;

void vkmq_a_init(vkmq_a_t* a);
void vkmq_a_rx(vkmq_a_t* a, uint8_t byte);
void vkmq_a_tick(vkmq_a_t* a, const vkmq_a_in_t* in);
uint8_t vkmq_duty_for(uint32_t vin_mv);

#ifdef __cplusplus
}
#endif
#endif
