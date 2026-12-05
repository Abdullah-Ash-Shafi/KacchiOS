/* timer.h - Programmable Interval Timer (PIT) Channel 0 interface */
#ifndef TIMER_H
#define TIMER_H

#include "types.h"

/* x86 PIT input oscillator frequency in Hz (~1.193182 MHz) */
#define PIT_BASE_FREQ_HZ  1193182U

/* Configurable system timer interrupt rate in Hz (100 Hz = 10 ms per tick) */
#define TIMER_FREQ_HZ     100U

#define PIT_DIVISOR       (PIT_BASE_FREQ_HZ / TIMER_FREQ_HZ)

void timer_init(void);
uint32_t timer_get_ticks(void);

#endif
