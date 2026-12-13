// ESP32 Arduino funksiyalarining kompyuterdagi modeli (faqat kanal A ni tekshirish uchun)
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <stddef.h>
#define ESP_ARDUINO_VERSION_MAJOR 3
#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define SERIAL_8N1 0
enum { ADC_0db = 0, ADC_11db = 3 };
namespace sim {
  extern int mode[40], out[40]; extern uint32_t duty; extern int pwm_pin;
  int  read_pin(int pin); uint32_t adc_mv(int pin);
  void a2b(uint8_t b); int b2a_avail(); uint8_t b2a_read();
}
inline void pinMode(int p, int m) { sim::mode[p] = m; }
inline void digitalWrite(int p, int v) { sim::out[p] = v; }
inline int  digitalRead(int p) { return sim::read_pin(p); }
inline void analogReadResolution(int) {}
inline void analogSetPinAttenuation(int, int) {}
inline uint32_t analogReadMilliVolts(int p) { return sim::adc_mv(p); }
inline int analogRead(int p) { return (int)(sim::adc_mv(p) * 4095u / 3300u); }
inline void ledcAttach(int p, uint32_t, int) { sim::pwm_pin = p; }
inline void ledcWrite(int, uint32_t d) { sim::duty = d; }
struct HwSerial {
  bool usb;
  void begin(int) {} void begin(int, int, int, int) {}
  int available() { return usb ? 0 : sim::b2a_avail(); }
  int read() { return usb ? -1 : sim::b2a_read(); }
  size_t write(const uint8_t* b, size_t n) { if (!usb) for (size_t i = 0; i < n; i++) sim::a2b(b[i]); return n; }
  int printf(const char* f, ...) { va_list a; va_start(a, f); int r = usb ? vprintf(f, a) : 0; va_end(a); return r; }
};
extern HwSerial Serial, Serial2;
