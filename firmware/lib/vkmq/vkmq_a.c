/* VKMQ — kanal A ish mantiqi (blok raqamlari vkmq_algoritm.svg ga mos) */
#include "vkmq_a.h"

const char* const VKMQ_A_STATE_NAME[] = { "SKANER", "B_KUTISH", "SANASH", "SO'ROV", "TEKSHIRUV", "CHIQISH", "NOSOZLIK" };

static void send(vkmq_a_t* a, uint8_t type, const uint8_t* pay, uint8_t len) {
  uint8_t buf[3 + VKMQ_MAXPAY + 1];
  uint8_t n = vkmq_encode(buf, type, pay, len);
  vkmq_txq_push(&a->tx, buf, n);
}

static void go(vkmq_a_t* a, vkmq_a_state_t st) { a->st = st; a->t_enter = a->t; a->changed = 1; }

/* 15-blok: xavfsiz holat. Chiqish o'chiriladi, holat faqat ta'minot uzilganda tiklanadi. */
static void fault(vkmq_a_t* a, uint8_t code) {
  if (a->st == A_FAULT) return;
  a->code = code;
  a->out.duty_pct = 0; a->out.drive = -1; a->out.led_y = 0; a->out.led_g = 0;
  go(a, A_FAULT);
  send(a, VKMQ_MSG_FAULT, &code, 1);
}

uint8_t vkmq_duty_for(uint32_t vin_mv) {
  uint32_t d;
  if (vin_mv < 1000u) return VKMQ_DUTY_MAX_PCT;
  d = (50u * 12000u) / vin_mv;                 /* D = 0,5 * 12 V / U_KIR */
  if (d < VKMQ_DUTY_MIN_PCT) d = VKMQ_DUTY_MIN_PCT;
  if (d > VKMQ_DUTY_MAX_PCT) d = VKMQ_DUTY_MAX_PCT;
  return (uint8_t)d;
}

void vkmq_a_init(vkmq_a_t* a) {
  uint8_t* p = (uint8_t*)a; unsigned i;
  for (i = 0; i < sizeof(*a); i++) p[i] = 0;
  a->st = A_SCAN; a->step = -1; a->step_b = 0xFF; a->out.drive = -1; a->changed = 1;
}

void vkmq_a_rx(vkmq_a_t* a, uint8_t byte) {
  vkmq_msg_t m;
  if (!vkmq_rx_byte(&a->rx, byte, &m)) return;
  switch (m.type) {
    case VKMQ_MSG_HB_B:
      if (m.len < 6) return;
      a->state_b = m.pay[0]; a->step_b = m.pay[1];
      a->tb_last = vkmq_get32(&m.pay[2]); a->ta_at_tb = a->t; a->t_rx_b = a->t;
      break;
    case VKMQ_MSG_GRANT_B:
      a->t_rx_b = a->t;
      if (a->st == A_REQ) a->granted = 1;
      break;
    case VKMQ_MSG_FAULT:
      if (m.len >= 1 && m.pay[0] >= VKMQ_E01 && m.pay[0] <= VKMQ_E08) fault(a, m.pay[0]);
      break;
    default: break;
  }
}

static int b_alive(const vkmq_a_t* a) { return (a->t - a->t_rx_b) <= VKMQ_HB_TIMEOUT_MS; }

void vkmq_a_tick(vkmq_a_t* a, const vkmq_a_in_t* in) {
  a->t = in->t_ms;
  if (!a->started) {                                   /* 1–2-bloklar: ishga tushish, o'z-o'zini tekshirish */
    a->started = 1; a->t_enter = a->t; a->t_line = a->t; a->t_rx_b = a->t;
    if (!in->selftest_ok || vkmq_table_crc() != VKMQ_TABLE_CRC_EXPECTED) { fault(a, VKMQ_E01); return; }
  }

  if (a->st == A_FAULT) {                              /* HL3: kod soni bo'yicha miltillaydi */
    uint32_t per = 400u * a->code + 1200u, ph = (a->t - a->t_enter) % per;
    a->out.led_r = (ph < 400u * a->code) && ((ph % 400u) < 200u);
    a->out.duty_pct = 0; a->out.drive = -1;
    if (a->t - a->t_hb >= VKMQ_HB_PERIOD_MS * 5u) { a->t_hb = a->t; send(a, VKMQ_MSG_FAULT, &a->code, 1); }
    return;
  }

  /* 14-blok: ta'minot nazorati (barcha holatlarda) */
  if (in->vin_mv < VKMQ_U_MIN_MV || in->vin_mv > VKMQ_U_MAX_MV) {
    if (!a->u_bad) { a->u_bad = 1; a->u_bad_since = a->t; }
    else if (a->t - a->u_bad_since >= VKMQ_U_BAD_MS) { fault(a, VKMQ_E08); return; }
  } else a->u_bad = 0;

  /* ruxsat berilmagan holatda birlamchi tok bo'lmasligi kerak (VT2 qisqa tutashuvi) */
  if (a->st < A_CHECK) {
    if (in->i_ma > VKMQ_I_IDLE_MAX_MA) {
      if (!a->i_bad) { a->i_bad = 1; a->i_bad_since = a->t; }
      else if (a->t - a->i_bad_since >= 10u) { fault(a, VKMQ_E01); return; }
    } else a->i_bad = 0;
  }

  /* yurak urishi */
  if (a->t - a->t_hb >= VKMQ_HB_PERIOD_MS) {
    uint8_t p[5]; a->t_hb = a->t;
    p[0] = (uint8_t)a->st; vkmq_put32(&p[1], a->t);
    send(a, VKMQ_MSG_HB_A, p, 5);
  }

  a->out.led_r = 0;
  switch (a->st) {
    case A_SCAN: {                                     /* 4-blok: peremichkalarni skanerlash */
      uint8_t i;
      a->out.led_g = ((a->t / 100u) & 1u);
      if (a->gap) {                                    /* liniyalar orasida 1 ms bo'shliq: B noto'g'ri naqsh ko'rmasin */
        a->gap = 0; a->out.drive = (int8_t)a->line; a->t_line = a->t; break;
      }
      a->out.drive = (int8_t)a->line;
      if (a->t - a->t_line < VKMQ_SCAN_HOLD_MS) break;
      {
        uint16_t low = (uint16_t)(~in->jlevel) & 0x1FFu;
        if (!(low & (1u << a->line))) { fault(a, VKMQ_E01); return; }   /* liniya "0" ga tushmadi: chiqish nosoz */
        a->adj[a->line] = low;
      }
      a->line++; a->out.drive = -1; a->gap = 1;
      if (a->line < VKMQ_NTERM) break;
      a->line = 0; a->pass++;
      if (a->pass > 1)
        for (i = 0; i < VKMQ_NTERM; i++) if (a->adj[i] != a->adj_prev[i]) { fault(a, VKMQ_E02); return; }
      for (i = 0; i < VKMQ_NTERM; i++) { a->adj_prev[i] = a->adj[i]; a->adj[i] = 0; }
      if (a->pass < VKMQ_SCAN_PASSES) break;
      a->gap = 0; a->out.drive = -1;
      a->step = (int8_t)vkmq_step_from_adj(a->adj_prev);
      if (a->step < 0) { fault(a, VKMQ_E02); return; }   /* 5-blok */
      go(a, A_HELLO); a->t_req_tx = a->t - 1000u;
      break;
    }
    case A_HELLO:                                      /* A va B pog'onasi bir xilmi */
      a->out.drive = -1;
      if (a->t - a->t_req_tx >= 50u) {
        uint8_t p[5]; a->t_req_tx = a->t;
        p[0] = (uint8_t)a->step; vkmq_put32(&p[1], VKMQ_TZ_MS[a->step]);
        send(a, VKMQ_MSG_HELLO_A, p, 5);
      }
      if (a->step_b != 0xFF) {
        if (a->step_b != (uint8_t)a->step) { fault(a, VKMQ_E02); return; }
        go(a, A_COUNT); break;
      }
      if (a->t - a->t_enter > VKMQ_HELLO_WAIT_MS) { fault(a, VKMQ_E04); return; }
      break;
    case A_COUNT: {                                    /* 6–8-bloklar: sanash va kuzatish */
      uint32_t tz = VKMQ_TZ_MS[a->step];
      if (!a->t_test) a->t_test = a->t;
      a->out.led_g = ((a->t / 250u) & 1u);
      if (!b_alive(a)) { fault(a, VKMQ_E04); return; }
      /* E03: soatlar tezligi solishtiriladi (yuklanish vaqtidagi doimiy farq ta'sir qilmaydi) */
      if (!a->ref_set && a->tb_last > 0u) { a->ref_set = 1; a->ta0 = a->ta_at_tb; a->tb0 = a->tb_last; }
      if (a->ref_set && a->tb_last - a->tb0 >= VKMQ_DISC_START_MS) {
        uint32_t da = a->ta_at_tb - a->ta0, db = a->tb_last - a->tb0;
        uint32_t d = da > db ? da - db : db - da;
        if ((uint64_t)d * 1000u > (uint64_t)VKMQ_DISC_PERMIL * db + 20000u) { fault(a, VKMQ_E03); return; }
      }
      /* VT2 nazorati: B ruxsat bermagan paytda qisqa PWM impulsi tok hosil qilmasligi kerak */
      if (a->pulse) {
        a->out.duty_pct = vkmq_duty_for(in->vin_mv);
        if (a->t - a->t_test >= VKMQ_TEST_PULSE_MS) {
          a->pulse = 0; a->out.duty_pct = 0;
          if (in->i_ma > VKMQ_I_IDLE_MAX_MA) { fault(a, VKMQ_E01); return; }
        }
        break;
      }
      if (a->t - a->t_test >= VKMQ_TEST_PERIOD_MS && a->t + VKMQ_T_CHECK_MS + VKMQ_T_LINK_MS + 200u < tz) {
        a->pulse = 1; a->t_test = a->t; a->out.duty_pct = vkmq_duty_for(in->vin_mv); break;
      }
      if (a->t + VKMQ_T_CHECK_MS + VKMQ_T_LINK_MS >= tz) { a->granted = 0; a->t_req_tx = a->t - 1000u; go(a, A_REQ); }
      break;
    }
    case A_REQ:                                        /* 9–10-bloklar: B dan ruxsat */
      a->out.led_g = 1;
      if (a->t - a->t_req_tx >= VKMQ_HB_PERIOD_MS) {
        uint8_t p[4]; a->t_req_tx = a->t; vkmq_put32(p, a->t);
        send(a, VKMQ_MSG_REQ_A, p, 4);
      }
      /* 11-blok: ruxsat kelgan va t_A >= t_z - T_CHECK bo'lganda PWM yoqiladi */
      if (a->granted && a->t + VKMQ_T_CHECK_MS >= VKMQ_TZ_MS[a->step]) { a->out.duty_pct = vkmq_duty_for(in->vin_mv); go(a, A_CHECK); break; }
      if (a->t - a->t_enter > VKMQ_B_WAIT_MS) { fault(a, VKMQ_E05); return; }
      break;
    case A_CHECK:                                      /* 12-blok: birlamchi tok normadami */
      a->out.duty_pct = vkmq_duty_for(in->vin_mv);
      if (a->t - a->t_enter >= VKMQ_T_CHECK_MS) {
        if (in->i_ma < VKMQ_I_ON_MIN_MA || in->i_ma > VKMQ_I_ON_MAX_MA) { fault(a, VKMQ_E06); return; }
        a->t_out = a->t; a->i_bad = 0; go(a, A_ON);    /* 13-blok: rele tortildi */
      }
      break;
    case A_ON:                                         /* 14-blok: chiqishni ushlab turish va nazorat */
      a->out.led_g = 1; a->out.led_y = 1;
      a->out.duty_pct = vkmq_duty_for(in->vin_mv);
      if (!b_alive(a)) { fault(a, VKMQ_E04); return; }
      if (in->i_ma < VKMQ_I_ON_MIN_MA || in->i_ma > VKMQ_I_ON_MAX_MA) {
        if (!a->i_bad) { a->i_bad = 1; a->i_bad_since = a->t; }
        else if (a->t - a->i_bad_since >= VKMQ_I_LOST_MS) { fault(a, VKMQ_E07); return; }
      } else a->i_bad = 0;
      break;
    default: break;
  }
}
