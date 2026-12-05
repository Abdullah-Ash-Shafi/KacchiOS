/* timer.c - PIT Channel 0 configuration, IRQ0 handler, and tick counter */
#include "timer.h"
#include "idt.h"
#include "pic.h"
#include "io.h"
#include "scheduler.h"

#define PIT_CH0_DATA  0x40U
#define PIT_CMD       0x43U

/* Channel 0 (00) | Lobyte/Hibyte (11) | Mode 3 Square Wave (011) | Binary (0) */
#define PIT_CMD_CH0_MODE3  0x36U

static volatile uint32_t timer_ticks = 0U;

static uint32_t timer_irq_handler(interrupt_frame_t* frame, uint32_t current_esp) {
    (void)frame;

    timer_ticks++;

    /* Send End-of-Interrupt before any context switch so IRQ0 can fire again */
    pic_send_eoi(0U);

    /* Attempt preemptive Round-Robin switch if scheduler is running */
    return scheduler_schedule_from_isr(current_esp);
}

void timer_init(void) {
    uint32_t divisor = PIT_DIVISOR;
    if (divisor == 0U || divisor > 65535U) {
        divisor = 65535U;
    }

    timer_ticks = 0U;

    /* Register IRQ0 handler at remapped vector 32 before unmasking IRQ0 */
    register_interrupt_handler((uint8_t)IRQ_BASE_VECTOR, timer_irq_handler);

    outb(PIT_CMD, PIT_CMD_CH0_MODE3);
    outb(PIT_CH0_DATA, (uint8_t)(divisor & 0xFFU));
    outb(PIT_CH0_DATA, (uint8_t)((divisor >> 8) & 0xFFU));

    pic_clear_mask(0U);
}

uint32_t timer_get_ticks(void) {
    return timer_ticks;
}
