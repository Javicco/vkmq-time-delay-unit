/* VKMQ — kanal B ish mantiqi */
#include "vkmq_b.h"

const char* const VKMQ_B_STATE_NAME[] = { "KUZATISH", "SANASH", "RUXSAT", "NOSOZLIK" };

static void send(vkmq_b_t* b, uint8_t type, const uint8_t* pay, uint8_t len) {
  uint8_t buf[3 + VKMQ_MAXPAY + 1];
  uint8_t n = vkmq_encode(buf, type, pay, len);
  vkmq_txq_push(&b->tx, buf, n);
}
static void go(vkmq_b_t* b, vkmq_b_state_t st) { b->st = st; b->t_enter = b->t; b->changed = 1; }

static void fault(vkmq_b_t* b, uint8_t code) {
  if (b->st == B_FAULT) return;
  b->code = code; b->out.en_b = 0;                  /* ikkinchi kalit darhol uziladi */
  go(b, B_FAULT);
  send(b, VKMQ_MSG_FAULT, &code, 1);
}

void vkmq_b_init(vkmq_b_t* b) {
  uint8_t* p = (uint8_t*)b; unsigned i;
  for (i = 0; i < sizeof(*b); i++) p[i] = 0;
  b->st = B_OBSERVE; b->step = 0xFF; b->changed = 1;
}

void vkmq_b_rx(vkmq_b_t* b, uint8_t byte) {
  vkmq_msg_t m;
  if (!vkmq_rx_byte(&b->rx, byte, &m)) return;
  switch (m.type) {
    case VKMQ_MSG_HELLO_A:
      if (m.len < 5) return;
      b->a_hello = 1; b->step_a = m.pay[0]; b->tz_a = vkmq_get32(&m.pay[1]); b->t_rx_a = b->t;
      break;
    case VKMQ_MSG_HB_A:
      if (m.len < 5) return;
      b->ta_last = vkmq_get32(&m.pay[1]); b->tb_at_ta = b->t; b->t_rx_a = b->t;
      break;
    case VKMQ_MSG_REQ_A:
      b->t_rx_a = b->t; b->req = 1;
      break;
    case VKMQ_MSG_FAULT:
      if (m.len >= 1 && m.pay[0] >= VKMQ_E01 && m.pay[0] <= VKMQ_E08) fault(b, m.pay[0]);
      break;
    default: break;
  }
}

static int a_alive(const vkmq_b_t* b) { return (b->t - b->t_rx_a) <= VKMQ_HB_TIMEOUT_MS; }

void vkmq_b_tick(vkmq_b_t* b, const vkmq_b_in_t* in) {
  b->t = in->t_ms;
  if (!b->started) {
    b->started = 1; b->t_enter = b->t;
    if (!in->selftest_ok || vkmq_table_crc() != VKMQ_TABLE_CRC_EXPECTED) { fault(b, VKMQ_E01); }
  }

  if (b->t - b->t_hb >= VKMQ_HB_PERIOD_MS) {          /* yurak urishi (nosozlikda ham) */
    uint8_t p[6]; b->t_hb = b->t;
    p[0] = (uint8_t)b->st; p[1] = b->step; vkmq_put32(&p[2], b->t);
    send(b, VKMQ_MSG_HB_B, p, 6);
    if (b->st == B_FAULT) send(b, VKMQ_MSG_FAULT, &b->code, 1);
    if (b->st == B_GRANTED) { uint8_t q[4]; vkmq_put32(q, b->t); send(b, VKMQ_MSG_GRANT_B, q, 4); }
  }

  if (b->st == B_FAULT) {
    uint32_t per = 400u * b->code + 1200u, ph = (b->t - b->t_enter) % per;
    b->out.en_b = 0;
    b->out.led = (ph < 400u * b->code) && ((ph % 400u) < 200u);
    return;
  }

  if (in->vin_mv < VKMQ_U_MIN_MV || in->vin_mv > VKMQ_U_MAX_MV) {
    if (!b->u_bad) { b->u_bad = 1; b->u_bad_since = b->t; }
    else if (b->t - b->u_bad_since >= VKMQ_U_BAD_MS) { fault(b, VKMQ_E08); return; }
  } else b->u_bad = 0;

  switch (b->st) {
    case B_OBSERVE: {
      uint16_t low = (uint16_t)(~in->jlevel) & 0x1FFu;
      uint8_t i;
      b->out.en_b = 0;
      b->out.led = ((b->t / 100u) & 1u);
      /* naqsh ikki marta ketma-ket bir xil kelsa qabul qilinadi (o'tish paytidagi shovqin chiqariladi) */
      if (low && low == b->last_low) {
        if (++b->same_cnt >= 2u) {
          for (i = 0; i < VKMQ_NTERM; i++) if (low & (1u << i)) b->adj[i] |= low;
          b->seen |= low;
        }
      } else b->same_cnt = 0;
      b->last_low = low;
      if (b->a_hello) {
        int s = vkmq_step_from_adj(b->adj);
        if (b->seen != 0x1FFu || s < 0) { fault(b, VKMQ_E02); return; }   /* B hamma liniyani ko'rmadi yoki jadvalga mos emas */
        b->step = (uint8_t)s;
        if (b->step != b->step_a || VKMQ_TZ_MS[s] != b->tz_a) { fault(b, VKMQ_E02); return; }
        go(b, B_COUNT);
      } else if (b->t > 3000u) { fault(b, VKMQ_E04); return; }        /* A skanerlamadi */
      break;
    }
    case B_COUNT: {
      uint32_t tz = VKMQ_TZ_MS[b->step];
      b->out.en_b = 0; b->out.led = 1;
      if (!a_alive(b)) { fault(b, VKMQ_E04); return; }
      if (in->i_ma > VKMQ_I_IDLE_MAX_MA) {               /* ruxsatsiz tok: VT2 qisqa tutashgan */
        if (!b->i_bad) { b->i_bad = 1; b->i_bad_since = b->t; }
        else if (b->t - b->i_bad_since >= 10u) { fault(b, VKMQ_E01); return; }
      } else b->i_bad = 0;
      if (!b->ref_set && b->ta_last > 0u) { b->ref_set = 1; b->ta0 = b->ta_last; b->tb0 = b->tb_at_ta; }
      if (b->ref_set && b->tb_at_ta - b->tb0 >= VKMQ_DISC_START_MS) {
        uint32_t da = b->ta_last - b->ta0, db = b->tb_at_ta - b->tb0;
        uint32_t d = da > db ? da - db : db - da;
        if ((uint64_t)d * 1000u > (uint64_t)VKMQ_DISC_PERMIL * db + 20000u) { fault(b, VKMQ_E03); return; }
      }
      /* 10-blok: B ruxsati faqat o'z soati bo'yicha t_B >= 0,95 t_z bo'lganda */
      if (b->req && (uint64_t)b->t * 1000u >= (uint64_t)VKMQ_B_FACTOR_PERMIL * tz) {
        uint8_t q[4];
        b->out.en_b = 1; go(b, B_GRANTED);
        vkmq_put32(q, b->t); send(b, VKMQ_MSG_GRANT_B, q, 4);
      }
      break;
    }
    case B_GRANTED:
      b->out.en_b = 1; b->out.led = 1;
      if (!a_alive(b)) { fault(b, VKMQ_E04); return; }  /* A to'xtasa VT2 ham uziladi */
      break;
    default: break;
  }
}
