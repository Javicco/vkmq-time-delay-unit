/*
 * VKMQ — kanal A (asosiy), ESP32 DevKit V1 / ESP32-WROOM-32E.
 * Apparat qatlami: pinlar, ADC, PWM, UART, watchdog. Ish mantiqi — lib/vkmq/vkmq_a.c.
 * Ulanishlar VKMQ.468332.001 E3 prinsipial sxemasi va vkmq_montaj chizmasiga mos.
 *
 * Yig'ish: PlatformIO (platformio.ini) yoki Arduino IDE (ESP32 core 2.x yoki 3.x).
 */
#include <Arduino.h>
#include <esp_task_wdt.h>
#include <esp_timer.h>
extern "C" {
#include "vkmq_a.h"
}

// ---- Pinlar (E3 sxema) --------------------------------------------------------
static const uint8_t PIN_VIN    = 34;   // VIN_A: U_KIR / 11 (R15/R16)
static const uint8_t PIN_ISENS  = 35;   // I_SENS: R23 shunt, R26/C7 filtr
static const uint8_t PIN_PWM    = 25;   // PWM_A -> R24 -> VT1
static const uint8_t PIN_LED_G  = 32;   // HL1 ISH
static const uint8_t PIN_LED_Y  = 26;   // HL2 CHIQISH
static const uint8_t PIN_LED_R  = 27;   // HL3 NOSOZLIK
static const uint8_t PIN_B_RX   = 16;   // RX2 <- DD1 PA2
static const uint8_t PIN_B_TX   = 17;   // TX2 -> DD1 PA3
// J liniyalar tartibi: 31 32 33 51 52 53 71 72 73 (R6...R14 orqali XS1 ga)
static const uint8_t PIN_J[VKMQ_NTERM] = { 4, 5, 13, 18, 19, 21, 22, 23, 33 };

// ---- Kalibrovka (qo'llanma, 10-bosqich) ---------------------------------------
static const float    VIN_DIV    = 11.0f;   // (R15 + R16) / R16
static const float    VIN_GAIN   = 1.000f;  // multimetr bilan solishtirib tuzatiladi
static const uint32_t SHUNT_MOHM = 1000;    // R23, mOm (1 Om)

static vkmq_a_t A;
static int8_t   drive_prev = -2;
static uint8_t  duty_prev = 255;
static uint64_t next_us;

// ---- PWM (ESP32 Arduino core 2.x va 3.x) ---------------------------------------
static void pwm_init() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(PIN_PWM, VKMQ_PWM_HZ, 8);
#else
  ledcSetup(0, VKMQ_PWM_HZ, 8);
  ledcAttachPin(PIN_PWM, 0);
#endif
}
static void pwm_set(uint8_t pct) {
  uint32_t d = (uint32_t)pct * 255u / 100u;
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(PIN_PWM, d);
#else
  ledcWrite(0, d);
#endif
}

static void wdt_init() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  esp_task_wdt_config_t c = { .timeout_ms = 300, .idle_core_mask = 0, .trigger_panic = true };
  esp_task_wdt_reconfigure(&c);
#else
  esp_task_wdt_init(1, true);          // 2.x: eng kichik qadam 1 s
#endif
  esp_task_wdt_add(NULL);
}

// O'z-o'zini tekshirish (2-blok): RAM "march" testi va ADC ishlashi
static bool selftest() {
  static volatile uint32_t buf[256];
  for (int i = 0; i < 256; i++) buf[i] = 0x55AA55AAu ^ (uint32_t)i;
  for (int i = 0; i < 256; i++) if (buf[i] != (0x55AA55AAu ^ (uint32_t)i)) return false;
  for (int i = 0; i < 256; i++) buf[i] = ~(0x55AA55AAu ^ (uint32_t)i);
  for (int i = 0; i < 256; i++) if (buf[i] != ~(0x55AA55AAu ^ (uint32_t)i)) return false;
  uint32_t raw = analogRead(PIN_VIN);
  return raw > 50 && raw < 4090;       // bo'lgich uzilmagan va kirish to'yinmagan
}

static uint32_t read_vin_mv() { return (uint32_t)(analogReadMilliVolts(PIN_VIN) * VIN_DIV * VIN_GAIN); }
static uint32_t read_i_ma() {
  uint32_t s = 0;                      // 8 ta o'lchov o'rtachasi (PWM pulsatsiyasini tekislash)
  for (int i = 0; i < 8; i++) s += analogReadMilliVolts(PIN_ISENS);
  return (s / 8u) * 1000u / SHUNT_MOHM;
}
static uint16_t read_j() {
  uint16_t v = 0;
  for (int i = 0; i < VKMQ_NTERM; i++) if (digitalRead(PIN_J[i])) v |= (uint16_t)(1u << i);
  return v;
}
static void apply_drive(int8_t d) {
  if (d == drive_prev) return;
  for (int i = 0; i < VKMQ_NTERM; i++) {
    if (i == d) { digitalWrite(PIN_J[i], LOW); pinMode(PIN_J[i], OUTPUT); }
    else pinMode(PIN_J[i], INPUT_PULLUP);
  }
  drive_prev = d;
}

static bool st_ok;

void setup() {
  // birinchi navbatda chiqishlar xavfsiz holatga
  pinMode(PIN_PWM, OUTPUT); digitalWrite(PIN_PWM, LOW);
  pinMode(PIN_LED_G, OUTPUT); pinMode(PIN_LED_Y, OUTPUT); pinMode(PIN_LED_R, OUTPUT);
  for (int i = 0; i < VKMQ_NTERM; i++) pinMode(PIN_J[i], INPUT_PULLUP);
  pwm_init(); pwm_set(0);

  Serial.begin(115200);                                     // xizmat jurnali (USB)
  Serial2.begin(38400, SERIAL_8N1, PIN_B_RX, PIN_B_TX);     // kanal B bilan aloqa
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_VIN, ADC_11db);
  analogSetPinAttenuation(PIN_ISENS, ADC_0db);              // 0...~950 mV
  wdt_init();

  st_ok = selftest();
  vkmq_a_init(&A);
  next_us = esp_timer_get_time();
  Serial.printf("\nVKMQ kanal A, dastur %s, jadval CRC 0x%02X, o'z-o'zini tekshirish: %s\n",
                VKMQ_FW_VERSION, vkmq_table_crc(), st_ok ? "OK" : "XATO");
}

void loop() {
  uint64_t now = esp_timer_get_time();
  if (now < next_us) return;
  next_us += 1000;                                          // 1 ms qadam (kvars aniqligida)
  if (now > next_us + 20000) next_us = now + 1000;          // uzoq to'xtashdan keyin quvib yetmaydi

  while (Serial2.available()) vkmq_a_rx(&A, (uint8_t)Serial2.read());

  vkmq_a_in_t in;
  in.t_ms = (uint32_t)(now / 1000u) + VKMQ_T_BOOT_A_MS;
  in.jlevel = read_j();
  in.vin_mv = read_vin_mv();
  in.i_ma = read_i_ma();
  in.selftest_ok = st_ok;
  vkmq_a_tick(&A, &in);

  apply_drive(A.out.drive);
  if (A.out.duty_pct != duty_prev) { pwm_set(A.out.duty_pct); duty_prev = A.out.duty_pct; }
  digitalWrite(PIN_LED_G, A.out.led_g);
  digitalWrite(PIN_LED_Y, A.out.led_y);
  digitalWrite(PIN_LED_R, A.out.led_r);

  int c; uint8_t buf[VKMQ_TXQ]; size_t n = 0;
  while ((c = vkmq_txq_pop(&A.tx)) >= 0) buf[n++] = (uint8_t)c;
  if (n) Serial2.write(buf, n);

  if (A.changed) {
    A.changed = 0;
    Serial.printf("[%9lu ms] %-10s", (unsigned long)A.t, VKMQ_A_STATE_NAME[A.st]);
    if (A.step >= 0) Serial.printf(" pog'ona %s, t_z = %lu ms", VKMQ_STEP_NAME[A.step], (unsigned long)VKMQ_TZ_MS[A.step]);
    if (A.st == A_FAULT) Serial.printf("  E%02u", A.code);
    Serial.printf("  U = %lu mV, I = %lu mA\n", (unsigned long)in.vin_mv, (unsigned long)in.i_ma);
  }
  if (Serial.available() && Serial.read() == '?')
    Serial.printf("holat %s, t = %lu ms, U = %lu mV, I = %lu mA, B: qadam %u, t_B = %lu ms, CRC xato %u\n",
                  VKMQ_A_STATE_NAME[A.st], (unsigned long)A.t, (unsigned long)in.vin_mv, (unsigned long)in.i_ma,
                  A.step_b, (unsigned long)A.tb_last, A.rx.bad);
  esp_task_wdt_reset();
}
