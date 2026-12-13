/*
 * VKMQ — kanal B (nazorat) ish mantiqi. Apparatga bog'liq emas.
 * B J liniyalarni faqat o'qiydi: A skanerlayotganda qaysi liniyalar birga "0" ga
 * tushganini kuzatib, pog'onani mustaqil aniqlaydi. Vaqtni o'z soati bilan sanaydi va
 * EN_B (VT2) orqali chiqish zanjirining ikkinchi kalitini boshqaradi.
 */
#ifndef VKMQ_B_H
#define VKMQ_B_H
#include "vkmq_core.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef enum { B_OBSERVE = 0, B_COUNT, B_GRANTED, B_FAULT } vkmq_b_state_t;
extern const char* const VKMQ_B_STATE_NAME[];

typedef struct {
  uint32_t t_ms;          /* t_B: ta'minot berilgandan beri, ms */
  uint16_t jlevel;        /* J liniyalar darajasi, bit 0..8 = 31..73 */
  uint32_t vin_mv, i_ma;
  uint8_t  selftest_ok;
} vkmq_b_in_t;

typedef struct { uint8_t en_b, led; } vkmq_b_out_t;   /* EN_B (PA4), HL4 (PB6) */

typedef struct {
  vkmq_b_state_t st; uint8_t code; uint8_t step;     /* step: 0xFF — hali aniqlanmagan */
  uint32_t t, t_enter, t_hb, t_rx_a, ta_last, tb_at_ta, ta0, tb0;
  uint8_t started, ref_set, req, a_hello;
  uint16_t adj[VKMQ_NTERM], seen, last_low; uint8_t same_cnt;
  uint32_t u_bad_since, i_bad_since; uint8_t u_bad, i_bad;
  vkmq_rx_t rx; vkmq_txq_t tx; vkmq_b_out_t out;
  uint8_t changed;
  /* HELLO dagi A ma'lumoti */
  uint8_t step_a; uint32_t tz_a;
} vkmq_b_t;

void vkmq_b_init(vkmq_b_t* b);
void vkmq_b_rx(vkmq_b_t* b, uint8_t byte);
void vkmq_b_tick(vkmq_b_t* b, const vkmq_b_in_t* in);

#ifdef __cplusplus
}
#endif
#endif
