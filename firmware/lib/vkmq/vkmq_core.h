/*
 * VKMQ — umumiy funksiyalar: peremichkalar, jadvallar, A–B protokoli.
 */
#ifndef VKMQ_CORE_H
#define VKMQ_CORE_H
#include <stdint.h>
#include "vkmq_cfg.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Klemmalar tartibi (bit raqami): 0:31 1:32 2:33 3:51 4:52 5:53 6:71 7:72 8:73 */
extern const char* const VKMQ_TERM_NAME[VKMQ_NTERM];
extern const uint32_t VKMQ_TZ_MS[VKMQ_NSTEP];
extern const uint32_t VKMQ_TNK_MIN_MS[VKMQ_NSTEP];
extern const uint32_t VKMQ_TNK_MAX_MS[VKMQ_NSTEP];
extern const char* const VKMQ_STEP_NAME[VKMQ_NSTEP];

/* adj[i] — i-klemma bilan bir vaqtda "0" bo'lgan klemmalar to'plami (bit maska).
 * Pog'ona: 0..5, -1 — TNK 2-jadvaliga mos emas. */
int vkmq_step_from_adj(const uint16_t adj[VKMQ_NTERM]);

/* Jadvallarning nazorat summasi (o'z-o'zini tekshirish, E01) */
uint8_t vkmq_table_crc(void);
#define VKMQ_TABLE_CRC_EXPECTED 0xB4u   /* jadvallar o'zgarsa host_test chiqargan qiymat yoziladi */

/* ---- A–B protokoli (UART 38400 8N1) -----------------------------------------
 * Kadr: 0xA5 | TYPE | LEN | PAYLOAD[LEN] | CRC8(TYPE, LEN, PAYLOAD)
 * CRC-8, polinom 0x07, boshlang'ich 0x00.                                     */
#define VKMQ_SOF          0xA5u
#define VKMQ_MAXPAY       8u
enum {
  VKMQ_MSG_HELLO_A = 0x01,  /* A: skaner tugadi  {step, tz_ms[4]}          */
  VKMQ_MSG_HB_A    = 0x02,  /* A: yurak urishi   {state, t_ms[4]}          */
  VKMQ_MSG_REQ_A   = 0x03,  /* A: ruxsat so'rovi {t_ms[4]}                 */
  VKMQ_MSG_HB_B    = 0x11,  /* B: yurak urishi   {state, step, t_ms[4]}    */
  VKMQ_MSG_GRANT_B = 0x12,  /* B: ruxsat         {t_ms[4]}                 */
  VKMQ_MSG_FAULT   = 0x7F   /* ikkalasi: nosozlik {code}                    */
};
typedef struct { uint8_t type, len, pay[VKMQ_MAXPAY]; } vkmq_msg_t;
typedef struct { uint8_t st, type, len, idx, crc; uint8_t pay[VKMQ_MAXPAY]; uint16_t bad; } vkmq_rx_t;

uint8_t vkmq_crc8(uint8_t crc, uint8_t b);
/* kadrni buf ga yozadi, uzunligini qaytaradi (<= 3 + 8 + 1) */
uint8_t vkmq_encode(uint8_t* buf, uint8_t type, const uint8_t* pay, uint8_t len);
/* bitta bayt; to'liq va to'g'ri kadr kelganda 1 qaytaradi va out ni to'ldiradi */
int vkmq_rx_byte(vkmq_rx_t* rx, uint8_t b, vkmq_msg_t* out);
void vkmq_put32(uint8_t* p, uint32_t v);
uint32_t vkmq_get32(const uint8_t* p);

/* chiqish byte navbati (A va B mantiqi yozadi, apparat qatlami UART ga uzatadi) */
#define VKMQ_TXQ 64u
typedef struct { uint8_t buf[VKMQ_TXQ]; uint8_t head, tail; } vkmq_txq_t;
void vkmq_txq_push(vkmq_txq_t* q, const uint8_t* d, uint8_t n);
int  vkmq_txq_pop(vkmq_txq_t* q);   /* -1 — bo'sh */

#ifdef __cplusplus
}
#endif
#endif
