// Kanal A apparat qatlami (kanal_a/src/main.cpp) + kanal B mantiqi: kompyuterdagi birgalikdagi sinov.
#include <Arduino.h>
#include <deque>
extern "C" {
#include "vkmq_b.h"
}
void setup(); void loop();
HwSerial Serial{true}, Serial2{false};
namespace sim {
  int mode[40], out[40]; uint32_t duty; int pwm_pin = -1; int64_t us = 0;
  static const int JP[9] = { 4, 5, 13, 18, 19, 21, 22, 23, 33 };
  static const uint8_t NET4[9] = { 2, 0, 0, 1, 0, 0, 2, 2, 1 };   // IV pog'ona: 51-73, 31-71-72
  std::deque<uint8_t> qa2b, qb2a; uint32_t vin = 24000, i_ma = 0;
  static int jidx(int p) { for (int i = 0; i < 9; i++) if (JP[i] == p) return i; return -1; }
  int read_pin(int p) {
    int k = jidx(p); if (k < 0) return 1;
    for (int i = 0; i < 9; i++) {
      int pi = JP[i];
      if (mode[pi] == 1 && out[pi] == 0 && (i == k || (NET4[i] && NET4[i] == NET4[k]))) return 0;
    }
    return 1;
  }
  uint32_t adc_mv(int p) { return p == 34 ? vin / 11 : p == 35 ? i_ma : 0; }
  void a2b(uint8_t b) { qa2b.push_back(b); }
  int b2a_avail() { return (int)qb2a.size(); }
  uint8_t b2a_read() { uint8_t b = qb2a.front(); qb2a.pop_front(); return b; }
}
int main() {
  static vkmq_b_t B; vkmq_b_init(&B);
  setup();
  long t_on = -1;
  for (long t = 0; t < 63000; t++) {
    sim::us = (int64_t)t * 1000 + 1;
    int enb = B.out.en_b, pwm = sim::duty > 0;
    sim::i_ma = (enb && pwm) ? 45 : 0;
    loop();
    uint16_t lv = 0; for (int i = 0; i < 9; i++) if (sim::read_pin(sim::JP[i])) lv |= 1u << i;
    vkmq_b_in_t in = { (uint32_t)t + 4, lv, sim::vin, sim::i_ma, 1 };
    vkmq_b_tick(&B, &in);
    for (int k = 0; k < 4 && !sim::qa2b.empty(); k++) { vkmq_b_rx(&B, sim::qa2b.front()); sim::qa2b.pop_front(); }
    int c; while ((c = vkmq_txq_pop(&B.tx)) >= 0) sim::qb2a.push_back((uint8_t)c);
    if (enb && pwm && t_on < 0) t_on = t;
  }
  printf("\nPWM va EN_B birga yoqilgan payt: %ld ms (t_z = 60000 ms, yuklanish kompensatsiyasi %u ms)\n", t_on, VKMQ_T_BOOT_A_MS);
  printf("B holati: %s, kod E%02u\n", VKMQ_B_STATE_NAME[B.st], B.code);
  return (B.st == B_GRANTED && t_on > 0) ? 0 : 1;
}
