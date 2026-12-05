/* scheduler.h - Cooperative Round-Robin scheduler interface */
#ifndef SCHEDULER_H
#define SCHEDULER_H

#include "types.h"

void scheduler_init(void);
void scheduler_start(void);
void schedule(void);
void yield(void);

extern void context_switch(uint32_t* old_esp, uint32_t new_esp);

#endif
