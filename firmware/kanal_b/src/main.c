/*
 * VKMQ — kanal B (nazorat), STM32G030F6P6 (TSSOP20), registrlar darajasida (CMSIS).
 * Takt — ichki HSI16 RC-generator (kanal A kvarsidan mustaqil).
 * Ish mantiqi — lib/vkmq/vkmq_b.c. Pinlar VKMQ.468332.001 E3 sxemasiga mos:
 *   PA0  VIN_B (ADC_IN0)      PA1  I_SENS (ADC_IN1)     PA2 USART2_TX -> A RX2   PA3 USART2_RX <- A TX2
 *   PA4  EN_B -> R21 -> VT3   PB6  HL4 (R31)
 *   J liniyalar (faqat kirish): 31 PA5, 32 PA6, 33 PA7, 51 PB0, 52 PA11, 53 PA12, 71 PB7, 72 PC14, 73 PC15
 *   PA13/PA14 — SWD (ST-Link)
 * Yig'ish: make      Yuklash: make flash (st-flash) yoki STM32CubeProgrammer bilan vkmq_b.hex
 */
#include "stm32g0xx.h"
#include "vkmq_b.h"

/* ---- Kalibrovka (qo'llanma, 10-bosqich) --------------------------------------- */
#define VDDA_MV      3300u     /* DD1 platasidagi 3,3 V stabilizator                   */
#define VIN_DIV_X100 1100u     /* (R17 + R18) / R18 = 11                              */
#define SHUNT_MOHM   1000u     /* R23                                                 */

static volatile uint32_t ms;
static volatile uint8_t  rxbuf[64];
static volatile uint8_t  rx_head, rx_tail;
static vkmq_b_t B;

void SysTick_Handler(void) { ms++; }

void USART2_IRQHandler(void) {
  uint32_t isr = USART2->ISR;
  if (isr & USART_ISR_ORE) USART2->ICR = USART_ICR_ORECF;
  if (isr & USART_ISR_RXNE_RXFNE) {
    uint8_t b = (uint8_t)USART2->RDR;
    uint8_t nx = (uint8_t)((rx_head + 1u) & 63u);
    if (nx != rx_tail) { rxbuf[rx_head] = b; rx_head = nx; }
  }
}

static void gpio_mode(GPIO_TypeDef* p, uint32_t pin, uint32_t mode) {   /* 0 kirish, 1 chiqish, 2 AF, 3 analog */
  p->MODER = (p->MODER & ~(3u << (pin * 2u))) | (mode << (pin * 2u));
}
static void gpio_pull(GPIO_TypeDef* p, uint32_t pin, uint32_t pull) {   /* 0 yo'q, 1 yuqoriga */
  p->PUPDR = (p->PUPDR & ~(3u << (pin * 2u))) | (pull << (pin * 2u));
}

typedef struct { GPIO_TypeDef* port; uint8_t pin; } jpin_t;
static const jpin_t JPIN[VKMQ_NTERM] = {
  { GPIOA, 5 }, { GPIOA, 6 }, { GPIOA, 7 }, { GPIOB, 0 }, { GPIOA, 11 }, { GPIOA, 12 },
  { GPIOB, 7 }, { GPIOC, 14 }, { GPIOC, 15 } };

static void hw_init(void) {
  uint32_t i;
  RCC->IOPENR |= RCC_IOPENR_GPIOAEN | RCC_IOPENR_GPIOBEN | RCC_IOPENR_GPIOCEN;
  RCC->APBENR1 |= RCC_APBENR1_USART2EN;
  RCC->APBENR2 |= RCC_APBENR2_ADCEN;

  /* EN_B va HL4: chiqish, boshlang'ich holat 0 (VT2 yopiq) */
  GPIOA->BRR = 1u << 4; gpio_mode(GPIOA, 4, 1);
  GPIOB->BRR = 1u << 6; gpio_mode(GPIOB, 6, 1);

  /* J liniyalar: kirish, kuchsiz pull-up (A yuklanguncha liniyalar suzib qolmasin) */
  for (i = 0; i < VKMQ_NTERM; i++) { gpio_mode(JPIN[i].port, JPIN[i].pin, 0); gpio_pull(JPIN[i].port, JPIN[i].pin, 1); }

  /* PA0, PA1 — analog */
  gpio_mode(GPIOA, 0, 3); gpio_mode(GPIOA, 1, 3);

  /* USART2: PA2 TX, PA3 RX, AF1, 38400 8N1 */
  GPIOA->AFR[0] = (GPIOA->AFR[0] & ~((0xFu << 8) | (0xFu << 12))) | (1u << 8) | (1u << 12);
  gpio_mode(GPIOA, 2, 2); gpio_mode(GPIOA, 3, 2); gpio_pull(GPIOA, 3, 1);
  USART2->BRR = (SystemCoreClock + 19200u) / 38400u;
  USART2->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE_RXFNEIE | USART_CR1_UE;
  NVIC_SetPriority(USART2_IRQn, 1); NVIC_EnableIRQ(USART2_IRQn);

  /* ADC: regulyator, kalibrovka, yoqish */
  ADC1->CFGR2 = ADC_CFGR2_CKMODE_0;                  /* PCLK/2 */
  ADC1->CR |= ADC_CR_ADVREGEN;
  for (i = 0; i < 2000u; i++) __NOP();               /* >= 20 mks */
  ADC1->CR |= ADC_CR_ADCAL; while (ADC1->CR & ADC_CR_ADCAL) { }
  ADC1->SMPR = 6u;                                   /* 79,5 takt: shunt filtri uchun yetarli */
  ADC1->ISR = ADC_ISR_ADRDY; ADC1->CR |= ADC_CR_ADEN; while (!(ADC1->ISR & ADC_ISR_ADRDY)) { }

  SysTick_Config(SystemCoreClock / 1000u);           /* 1 ms */

  /* Mustaqil watchdog: LSI 32 kHz / 8, 100 ms */
  IWDG->KR = 0xCCCCu; IWDG->KR = 0x5555u; IWDG->PR = 1u; IWDG->RLR = 400u;
  while (IWDG->SR) { }
  IWDG->KR = 0xAAAAu;
}

static uint32_t adc_mv(uint32_t ch) {
  ADC1->CHSELR = 1u << ch;
  while (!(ADC1->ISR & ADC_ISR_CCRDY)) { }
  ADC1->ISR = ADC_ISR_CCRDY | ADC_ISR_EOC;
  ADC1->CR |= ADC_CR_ADSTART;
  while (!(ADC1->ISR & ADC_ISR_EOC)) { }
  return (ADC1->DR & 0xFFFu) * VDDA_MV / 4095u;
}

static uint16_t read_j(void) {
  uint16_t v = 0; uint32_t i;
  for (i = 0; i < VKMQ_NTERM; i++) if (JPIN[i].port->IDR & (1u << JPIN[i].pin)) v |= (uint16_t)(1u << i);
  return v;
}

static int selftest(void) {
  static volatile uint32_t buf[64];
  uint32_t i, raw;
  for (i = 0; i < 64u; i++) buf[i] = 0x55AA55AAu ^ i;
  for (i = 0; i < 64u; i++) if (buf[i] != (0x55AA55AAu ^ i)) return 0;
  for (i = 0; i < 64u; i++) buf[i] = ~(0x55AA55AAu ^ i);
  for (i = 0; i < 64u; i++) if (buf[i] != ~(0x55AA55AAu ^ i)) return 0;
  raw = adc_mv(0);
  return raw > 50u && raw < VDDA_MV - 20u;
}

int main(void) {
  uint32_t last = 0; int st_ok;
  hw_init();
  st_ok = selftest();
  vkmq_b_init(&B);
  for (;;) {
    vkmq_b_in_t in;
    int c;
    while (ms == last) { }                           /* 1 ms qadam */
    last = ms;
    while (rx_tail != rx_head) { vkmq_b_rx(&B, rxbuf[rx_tail]); rx_tail = (uint8_t)((rx_tail + 1u) & 63u); }

    in.t_ms = last + VKMQ_T_BOOT_B_MS;
    in.jlevel = read_j();
    in.vin_mv = adc_mv(0) * VIN_DIV_X100 / 100u;
    in.i_ma = adc_mv(1) * 1000u / SHUNT_MOHM;
    in.selftest_ok = (uint8_t)st_ok;
    vkmq_b_tick(&B, &in);

    if (B.out.en_b) GPIOA->BSRR = 1u << 4; else GPIOA->BRR = 1u << 4;
    if (B.out.led)  GPIOB->BSRR = 1u << 6; else GPIOB->BRR = 1u << 6;

    while ((USART2->ISR & USART_ISR_TXE_TXFNF) && (c = vkmq_txq_pop(&B.tx)) >= 0) USART2->TDR = (uint8_t)c;
    IWDG->KR = 0xAAAAu;
  }
}
