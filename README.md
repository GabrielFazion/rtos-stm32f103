# RTOS lighting control on the STM32F103

C firmware for the RedPill board (a BluePill with an STM32F103) that drives 8 LEDs, a buzzer and a 16x2 LCD from buttons and a potentiometer. Every function runs in a CMSIS-RTOS (Keil RTX) thread. `main` only sets up the hardware, creates the threads and starts the kernel. GPIO, the ADC and the buzzer timer are configured directly through registers, without a HAL.

Final project of the Embedded Operating Systems course (ECOS03) at UNIFEI (Federal University of Itajubá, Brazil), 2024.2, done in a pair.

## What the system does

- **LED modes**, selected with buttons C, D, E and F. The same button turns its mode on and off.
  - C: odd and even LEDs light alternately, and the lit group grows until it has four LEDs.
  - D: counts from 0 to 255 in Gray code on the 8 LEDs.
  - E: bar graph that follows the potentiometer (ADC reading scaled down to 0-511).
  - F: the same bar, with a buzzer whose pitch rises as more LEDs light up.
- **Speed**, changed with other buttons:
  - Y doubles the speed and A halves it;
  - X goes back to 1 s per step and B takes the value from the potentiometer;
  - L, M and N select 0.5 s, 2 s and 10 s.
- **Smoothing:** every 100 ms, the step time moves 30% of the way to the requested time. The speed therefore changes gradually, even when a button is pressed several times.
- **Display:** the first line shows the active mode and the second the last button pressed.

## Threads

| Thread | Priority | What it does |
|---|---|---|
| `lcd_atualiza` | Realtime | Waits for a signal and rewrites both LCD lines |
| `leitura_funcao` | High | Reads buttons C, D, E and F, turns the mode on or off and wakes its thread with `osSignalSet` |
| `leitura_controle` | High | Reads buttons Y, A, X, B, L, M and N and changes the requested time |
| `buzzer` | AboveNormal | In mode F, asks TIM3 for a 500 Hz to 1.2 kHz tone depending on how many LEDs are lit |
| `smooth_Time` | AboveNormal | Moves the current time towards the requested time every 100 ms |
| `led_par_impar` | Normal | Mode C |
| `led_gray` | Normal | Mode D |
| `led_pot` | Normal | Modes E and F |

The threads of the modes not in use stay blocked in `osSignalWait` and take no CPU time. The reading threads and the LCD thread have a higher priority than the LED threads, so a button is served even while a mode is running.

## Hardware (RedPill board)

| Peripheral | Pins |
|---|---|
| LEDs 1 to 8 | PA0, PA1, PA2, PA15, PA8, PA6, PA5, PA11 |
| 16x2 LCD, 4-bit mode | data on PA5, PA6, PA8 and PA11; EN on PA12; RS on PA15 |
| Mode buttons C, D, E, F | PB5, PB4, PB3, PA3 |
| Speed buttons Y, A, X, B | PB12, PB13, PB14, PB15 |
| Buttons L, M, N | PC15, PC14, PC13 |
| Potentiometer | PB1 (ADC1, channel 9) |
| Buzzer | PB0 (TIM3, channel 3) |

On the board, the LCD shares five pins with the LEDs. At the start of `main`, JTAG is disabled (SWD stays on) to free PA15, PB3 and PB4 as regular I/O pins.

## Building and flashing

1. Install Keil MDK 5 (µVision) with Arm Compiler 6. The project was built with version 6.22.
2. Install the packs `Keil::STM32F1xx_DFP` 2.4.1 and `ARM::CMSIS` 5.9.0. The Keil RTX used here is CMSIS-RTOS v1, which ships in the CMSIS 5 pack. CMSIS 6 no longer includes this API.
3. Open `firmware/final.uvprojx`, build (F7) and flash with an ST-Link over SWD (F8).

The project targets the STM32F103RB, from the same family as the BluePill's STM32F103C8.

The RTX configuration is in `firmware/RTE/CMSIS/RTX_Conf_CM.c`:
- up to 20 threads, each with a 200-byte stack;
- 1 ms tick and 72 MHz clock;
- 5 ms round-robin between threads of the same priority.

The files are UTF-8. If accented characters look wrong in µVision, change the encoding in Edit > Configuration > Editor.

## Labs

Two earlier labs, in C for a PC, with the ideas that come before an RTOS. They were partly based on the course's lab material.

- `labs/lab01_pointers_and_buffer`: a circular buffer of processes. Then processes with a function pointer, where the return value decides whether the process ends, runs again a few times or keeps running forever.
- `labs/lab02_kernel`: a cooperative kernel with a circular process queue, a rescheduling limit, a limit on main-loop iterations and a queue sorted by shortest remaining time.

## What could be improved

- **Buzzer frequency.** The calculation assumes a 42 MHz clock, but TIM3 runs at 72 MHz. Also, channel 3 is in toggle mode, which halves the frequency. For 500 Hz and 600 Hz, the computed value is above 65,535 and does not fit in the 16-bit ARR register. As a result, the tone with 1 or 2 LEDs is higher than with 8. The fix is to use the prescaler (PSC = 71, counting at 1 MHz) and compute ARR = 1,000,000 / (2 × f) − 1.
- **Debounce.** After detecting a press, the function waits for the button to be released in a loop with no `osDelay`. Since the reading threads have a high priority, the LEDs stop while the button is held down. A short `osDelay` inside the loop fixes this.
- **Shared resources.** The LED threads and the LCD thread write to the same GPIOA, and the state variables are used by several threads without a mutex. The assignment suggests mutexes and semaphores, and a mutex for GPIOA and the LCD would stop one write from disturbing another.

## Structure

```
firmware/
  main.c          threads, LCD, ADC, buzzer and buttons
  final.uvprojx   Keil µVision project
  final.uvoptx    debug options (ST-Link)
  RTE/            RTX configuration and device files copied from the packs by Keil
labs/
  lab01_pointers_and_buffer/
  lab02_kernel/
```

## Authors

Gabriel Fazion dos Santos and Thiago de Oliveira Sousa Júnior, Computer Engineering, UNIFEI.

The LCD routines and the initial pin configuration started from the course's reference code and were adapted to the RTOS, with `osDelay` in place of `delay_ms`.
