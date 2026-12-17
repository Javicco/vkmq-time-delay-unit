# VKMQ: diverse two-channel embedded time-delay unit for railway relay interlocking

Supplementary code for the paper

> A. Azizov, E. Ametova, J. Kudratov, and R. Iusupov, "Design and Simulation-Based Evaluation of a Diverse
> Two-Channel Embedded Time-Delay Unit for Railway Relay Interlocking," Proceedings of the International Conference on
> Applied Innovations in IT (ICAIIT), vol. 15, no. 2, 2027 (submitted).

The unit is a microcontroller replacement for the BVMSh time block used for route cancellation and artificial
release in relay interlocking. Channel A (ESP32, 40 MHz crystal) times the delay; channel B (STM32G030, internal
RC oscillator) grants the output only after its own count reaches 95 % of the setting.

## Contents

| Folder | What it holds |
|---|---|
| `firmware/lib/vkmq` | Shared core (step table, CRC-8 polynomial 0x07, frame coding) and the separate state machines of channel A (`vkmq_a.c`) and channel B (`vkmq_b.c`), C99 |
| `firmware/kanal_a` | ESP32 application (PlatformIO, Arduino core 2.0.17, xtensa-esp32-elf-gcc 8.4) |
| `firmware/kanal_b` | STM32G030F6P6 application (CMSIS, arm-none-eabi-gcc 13.2, `make`) |
| `firmware/test` | Host tests: plant model with 1 ms step, fault emulation (`host_fi`, 19 faults with detection times), clock-fault campaign (`host_campaign`, 780 runs), slow-clock runs (`host_slow`, 180 runs), firmware Monte Carlo |
| `sim` | BVMSh baseline model calibrated to passport limits and its Monte Carlo analysis (Node.js) |
| `results` | Outputs used in the paper and `summarize.py`, which recomputes the reported figures |
| `figures` | Scripts for Figures 1 and 2 |

Source comments are in Uzbek; identifiers and this README are in English.

## Reproducing the results

```bash
cd firmware/test && make          # host_test: 6 steps + 13 faults; writes results/clock_campaign.txt and firmware_monte_carlo.txt
cd ../../sim && node bvmsh_monte_carlo.js > ../results/bvmsh_summary.json
cd ../results && python3 summarize.py
cd ../figures && python3 fig2.py   # needs mc_5.json: {"bv": BVMSh step VI samples, "vk": firmware step VI output times, s}
```

All random draws use fixed seeds, so the numbers in the paper are reproduced exactly.

## Fault emulation

Faults are injected at the boundary between the unchanged firmware and the plant model (`host_test.c`,
`host_campaign.c`): a halted channel is no longer called; a clock fault scales the millisecond count; a shorted
VT1 returns 650 mA, an open coil 3 mA; a shorted VT2 holds the enable line high; line and UART faults force or
corrupt the corresponding bits. The electronics themselves are not simulated at circuit level.

## Limitations

All results are model-based. The BVMSh model is calibrated to passport limits, not to measured blocks. Bench
measurements on a hardware prototype are in preparation. The microcontrollers used are not safety-qualified.

## Changes

- v1.0.1: BVMSh model uses the nominal capacitance C = 25 µF (was 24 µF); this changes only the reported
  equivalent resistance R_eq = RC/C, not any delay. Added `host_fi.c` (fault-injection summary with detection
  times) and `host_slow.c` (slow-clock runs). A halted channel keeps its last PWM setting, as the ESP32 LEDC
  peripheral would.

## License

MIT, see `LICENSE`. CMSIS headers in `firmware/kanal_b/cmsis` keep their own Apache-2.0 licence files.
