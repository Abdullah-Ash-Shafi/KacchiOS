/* scheduler.h - Preemptive & Cooperative Round-Robin scheduler interface */
#ifndef SCHEDULER_H
#define SCHEDULER_H

#include "types.h"

void scheduler_init(void);
void scheduler_start(void);
void schedule(void);
void yield(void);

uint32_t scheduler_schedule_from_isr(uint32_t current_esp);
void scheduler_post_switch(void);

extern void context_switch(uint32_t* old_esp, uint32_t new_esp);
extern void irq_switch_from_boot(uint32_t* boot_esp_ptr, uint32_t first_esp);

#endif
