/*
 * VKMQ — vaqt kechikishini ta'minlovchi mikroelektron qurilma (maket)
 * Umumiy parametrlar. Kanal A (ESP32) va kanal B (STM32G030) shu faylni bir xil ishlatadi.
 *
 * Manbalar:
 *   - BVMSh pasporti, 299-jadval (9.1): nominal kechikish oralig'i;
 *   - TNK TsSh 0628-2023 (OAO RZhD), 7.2.5-band va 2-jadval: peremichkalar,
 *     RTU dagi qabul oralig'i, ta'minot (12 +-1,2) V va (24 +-2,4) V.
 * Belgisi "KALIBROVKA" bo'lgan qiymatlar maketda o'lchab aniqlanadi (qo'llanma, 10-bosqich).
 */
#ifndef VKMQ_CFG_H
#define VKMQ_CFG_H
#include <stdint.h>

#define VKMQ_FW_VERSION      "1.0.0"

/* ---- Pog'onalar ---------------------------------------------------------- */
#define VKMQ_NSTEP           6
#define VKMQ_NTERM           9      /* 31 32 33 51 52 53 71 72 73 */

/* Ustanovka t_z, ms: 299-jadval oralig'ining o'rtasi; TNK 2-jadval oralig'ida. */
#define VKMQ_TZ_MS_INIT      { 5650u, 15400u, 30750u, 60000u, 82000u, 226000u }
/* TNK 2-jadval: RTU dagi qabul oralig'i, ms (o'z-o'zini nazorat uchun) */
#define VKMQ_TNK_MIN_MS_INIT { 4000u, 11000u, 22000u, 48000u, 60000u, 175000u }
#define VKMQ_TNK_MAX_MS_INIT { 8000u, 24000u, 47000u, 76000u, 115000u, 310000u }

/* ---- 2oo2 mantiqi -------------------------------------------------------- */
#define VKMQ_B_FACTOR_PERMIL 950u   /* B ruxsati: t_B >= 0,95 * t_z                 */
#define VKMQ_B_WAIT_MS       2000u  /* A so'rovidan keyin B ruxsatini kutish (E05)  */
#define VKMQ_DISC_PERMIL     50u    /* A va B soatlari farqi chegarasi, 5 % (E03)   */
#define VKMQ_DISC_START_MS   1000u  /* farq shu vaqtdan keyin tekshiriladi           */
#define VKMQ_T_CHECK_MS      50u    /* chiqish tokini tekshirish; oldindan hisobga olinadi */
#define VKMQ_T_LINK_MS       10u    /* so'rov -> ruxsat aloqa kechikishi uchun zaxira */
#define VKMQ_TEST_PERIOD_MS  1000u  /* sanash paytida sinov impulsi davri (VT2 nazorati) */
#define VKMQ_TEST_PULSE_MS   2u     /* sinov impulsi davomiyligi: rele tortilmaydi       */
#define VKMQ_HB_PERIOD_MS    20u    /* yurak urishi davri                           */
#define VKMQ_HB_TIMEOUT_MS   100u   /* sherik javobsiz qolishi chegarasi (E04)      */
#define VKMQ_HELLO_WAIT_MS   500u   /* A skanerdan keyin B javobini kutadi           */

/* ---- Peremichka skaneri -------------------------------------------------- */
#define VKMQ_SCAN_HOLD_MS    5u     /* har bir liniya shuncha vaqt "0" da ushlanadi  */
#define VKMQ_SCAN_PASSES     3u     /* skanerlash necha marta takrorlanadi           */

/* ---- Ta'minot, mV (XS1: 12 V -> 11-12, 24 V -> 11-13) ----------------------- */
#define VKMQ_U_ON_MV         9000u  /* bundan past — ishlamaydi (seriyada LMR16006 EN) */
#define VKMQ_U_MIN_MV        10800u /* 12 V - 10 %                                   */
#define VKMQ_U_MAX_MV        26400u /* 24 V + 10 %                                   */
#define VKMQ_U_BAD_MS        50u    /* shuncha davom etgan og'ish — E08               */

/* ---- Birlamchi tok (R23 = 1 Om shunt, 1 mV = 1 mA), mA — KALIBROVKA ------- */
#define VKMQ_I_IDLE_MAX_MA   8u     /* ruxsatsiz holatda tok bo'lmasligi kerak (E01) */
#define VKMQ_I_ON_MIN_MA     15u    /* rele chulg'ami ulanganda kamida (E06/E07)     */
#define VKMQ_I_ON_MAX_MA     400u   /* bundan ko'p — VT1 qisqa tutashgan (E06/E07)   */
#define VKMQ_I_LOST_MS       20u    /* ON holatda tok shuncha yo'qolsa — E07          */

/* ---- PWM ----------------------------------------------------------------- */
#define VKMQ_PWM_HZ          20000u
/* to'ldirish: D = 0,5 * 12 V / U_KIR, 10...50 % (T1 o'zagining V*s doimiy) */
#define VKMQ_DUTY_MIN_PCT    10u
#define VKMQ_DUTY_MAX_PCT    50u

/* ---- Yuklanish vaqtini kompensatsiya qilish — KALIBROVKA ------------------ */
/* t = 0 — XS1 ga ta'minot berilgan payt. Mikrokontroller dasturi ishga tushguncha
 * o'tgan vaqt shu konstantalar bilan qo'shiladi (ossillografda o'lchanadi). */
#define VKMQ_T_BOOT_A_MS     300u   /* ESP32: ROM + bootloader + ilova start          */
#define VKMQ_T_BOOT_B_MS     4u     /* STM32G030: reset + startup                     */

/* ---- Nosozlik kodlari ---------------------------------------------------- */
enum {
  VKMQ_OK  = 0,
  VKMQ_E01 = 1,  /* o'z-o'zini tekshirish o'tmadi                  */
  VKMQ_E02 = 2,  /* peremichka xato yoki A va B pog'onasi farq qiladi */
  VKMQ_E03 = 3,  /* A va B soatlari 5 % dan ko'p farq qiladi        */
  VKMQ_E04 = 4,  /* sherik kanal yurak urishi yo'q                  */
  VKMQ_E05 = 5,  /* B 2 s ichida ruxsat bermadi                     */
  VKMQ_E06 = 6,  /* birlamchi tok normaga kirmadi                   */
  VKMQ_E07 = 7,  /* chiqish toki yo'qoldi / oshdi                   */
  VKMQ_E08 = 8   /* ta'minot normadan tashqari                     */
};

#endif
