/* VKMQ — umumiy funksiyalar (C99, platformaga bog'liq emas) */
#include "vkmq_core.h"

const char* const VKMQ_TERM_NAME[VKMQ_NTERM] = { "31", "32", "33", "51", "52", "53", "71", "72", "73" };
const char* const VKMQ_STEP_NAME[VKMQ_NSTEP] = { "I", "II", "III", "IV", "V", "VI" };
const uint32_t VKMQ_TZ_MS[VKMQ_NSTEP]      = VKMQ_TZ_MS_INIT;
const uint32_t VKMQ_TNK_MIN_MS[VKMQ_NSTEP] = VKMQ_TNK_MIN_MS_INIT;
const uint32_t VKMQ_TNK_MAX_MS[VKMQ_NSTEP] = VKMQ_TNK_MAX_MS_INIT;

/* TNK TsSh 0628-2023, 2-jadval. Har bir klemmaga guruh raqami, 0 — hech narsaga ulanmagan.
 *                                               31 32 33 51 52 53 71 72 73          */
static const uint8_t STEP_NET[VKMQ_NSTEP][VKMQ_NTERM] = {
  { 2, 0, 0, 1, 2, 2, 1, 2, 1 },   /* I  : 51-71-73, 31-52-53-72 */
  { 2, 0, 0, 1, 1, 2, 0, 2, 0 },   /* II : 51-52,    31-53-72    */
  { 2, 0, 0, 1, 0, 1, 0, 2, 2 },   /* III: 51-53,    31-72-73    */
  { 2, 0, 0, 1, 0, 0, 2, 2, 1 },   /* IV : 51-73,    31-71-72    */
  { 2, 0, 0, 0, 0, 1, 2, 2, 1 },   /* V  : 53-73,    31-71-72    */
  { 1, 0, 0, 0, 0, 0, 0, 1, 0 },   /* VI : 31-72                 */
};

int vkmq_step_from_adj(const uint16_t adj[VKMQ_NTERM]) {
  uint8_t root[VKMQ_NTERM];
  int i, j, s;
  for (i = 0; i < VKMQ_NTERM; i++) root[i] = (uint8_t)i;
  for (i = 0; i < VKMQ_NTERM; i++)
    for (j = 0; j < VKMQ_NTERM; j++) {
      if (i == j || !(adj[i] & (1u << j))) continue;
      uint8_t ra = root[i], rb = root[j], k;
      if (ra == rb) continue;
      for (k = 0; k < VKMQ_NTERM; k++) if (root[k] == rb) root[k] = ra;
    }
  for (s = 0; s < VKMQ_NSTEP; s++) {
    int ok = 1;
    for (i = 0; i < VKMQ_NTERM && ok; i++)
      for (j = i + 1; j < VKMQ_NTERM; j++) {
        int a = root[i] == root[j];
        int b = STEP_NET[s][i] != 0 && STEP_NET[s][i] == STEP_NET[s][j];
        if (a != b) { ok = 0; break; }
      }
    if (ok) return s;
  }
  return -1;
}

uint8_t vkmq_crc8(uint8_t crc, uint8_t b) {
  int i;
  crc ^= b;
  for (i = 0; i < 8; i++) crc = (uint8_t)((crc & 0x80u) ? (unsigned)(crc << 1) ^ 0x07u : (unsigned)(crc << 1));
  return crc;
}

uint8_t vkmq_table_crc(void) {
  uint8_t c = 0; int s, i, k;
  for (s = 0; s < VKMQ_NSTEP; s++) {
    for (k = 0; k < 4; k++) c = vkmq_crc8(c, (uint8_t)(VKMQ_TZ_MS[s] >> (8 * k)));
    for (k = 0; k < 4; k++) c = vkmq_crc8(c, (uint8_t)(VKMQ_TNK_MIN_MS[s] >> (8 * k)));
    for (k = 0; k < 4; k++) c = vkmq_crc8(c, (uint8_t)(VKMQ_TNK_MAX_MS[s] >> (8 * k)));
    for (i = 0; i < VKMQ_NTERM; i++) c = vkmq_crc8(c, STEP_NET[s][i]);
  }
  return c;
}

void vkmq_put32(uint8_t* p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
uint32_t vkmq_get32(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

uint8_t vkmq_encode(uint8_t* buf, uint8_t type, const uint8_t* pay, uint8_t len) {
  uint8_t i, crc = 0, n = 0;
  if (len > VKMQ_MAXPAY) len = VKMQ_MAXPAY;
  buf[n++] = VKMQ_SOF;
  buf[n++] = type; crc = vkmq_crc8(crc, type);
  buf[n++] = len;  crc = vkmq_crc8(crc, len);
  for (i = 0; i < len; i++) { buf[n++] = pay[i]; crc = vkmq_crc8(crc, pay[i]); }
  buf[n++] = crc;
  return n;
}

int vkmq_rx_byte(vkmq_rx_t* rx, uint8_t b, vkmq_msg_t* out) {
  switch (rx->st) {
    case 0: if (b == VKMQ_SOF) rx->st = 1; return 0;
    case 1: rx->type = b; rx->crc = vkmq_crc8(0, b); rx->st = 2; return 0;
    case 2:
      if (b > VKMQ_MAXPAY) { rx->st = 0; rx->bad++; return 0; }
      rx->len = b; rx->idx = 0; rx->crc = vkmq_crc8(rx->crc, b); rx->st = b ? 3 : 4; return 0;
    case 3:
      rx->pay[rx->idx++] = b; rx->crc = vkmq_crc8(rx->crc, b);
      if (rx->idx >= rx->len) rx->st = 4;
      return 0;
    default: {
      uint8_t i;
      rx->st = 0;
      if (b != rx->crc) { rx->bad++; return 0; }
      out->type = rx->type; out->len = rx->len;
      for (i = 0; i < rx->len; i++) out->pay[i] = rx->pay[i];
      return 1;
    }
  }
}

void vkmq_txq_push(vkmq_txq_t* q, const uint8_t* d, uint8_t n) {
  uint8_t i, used = (uint8_t)((q->head + VKMQ_TXQ - q->tail) % VKMQ_TXQ);
  if ((uint8_t)(VKMQ_TXQ - 1u - used) < n) return;   /* joy yo'q: kadr butunlay tashlanadi */
  for (i = 0; i < n; i++) { q->buf[q->head] = d[i]; q->head = (uint8_t)((q->head + 1u) % VKMQ_TXQ); }
}
int vkmq_txq_pop(vkmq_txq_t* q) {
  uint8_t b;
  if (q->tail == q->head) return -1;
  b = q->buf[q->tail]; q->tail = (uint8_t)((q->tail + 1u) % VKMQ_TXQ);
  return b;
}
