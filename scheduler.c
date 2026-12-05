/* scheduler.c - Preemptive & Cooperative Round-Robin process scheduler */
#include "scheduler.h"
#include "process.h"
#include "serial.h"
#include "idt.h"
#include "io.h"

/* Saved boot stack pointer (interrupt frame) so kernel can return if all tasks exit */
static uint32_t boot_esp = 0U;
static volatile int scheduler_running = 0;

/*
 * Find the next PROCESS_READY node after `current`, wrapping around the
 * singly linked list in Round-Robin order while skipping BLOCKED/TERMINATED.
 */
static process_t* find_next_ready(process_t* current) {
    process_t* head = process_get_head();
    if (head == NULL) {
        return NULL;
    }

    if (current != NULL) {
        for (process_t* p = current->next; p != NULL; p = p->next) {
            if (p->state == PROCESS_READY) {
                return p;
            }
        }
    }

    for (process_t* p = head; p != NULL && p != current; p = p->next) {
        if (p->state == PROCESS_READY) {
            return p;
        }
    }

    return NULL;
}

/* Software interrupt handler for cooperative yield() / schedule() (vector 48) */
static uint32_t scheduler_yield_handler(interrupt_frame_t* frame, uint32_t current_esp) {
    (void)frame;
    return scheduler_schedule_from_isr(current_esp);
}

void scheduler_init(void) {
    uint32_t flags = irq_save();
    boot_esp = 0U;
    scheduler_running = 0;
    process_set_current(NULL);
    register_interrupt_handler((uint8_t)INT_YIELD_VECTOR, scheduler_yield_handler);
    irq_restore(flags);
}

void scheduler_start(void) {
    uint32_t flags = irq_save();

    /* Reap stale terminated PCBs and ensure yield trap vector 48 is registered */
    process_cleanup_terminated();
    register_interrupt_handler((uint8_t)INT_YIELD_VECTOR, scheduler_yield_handler);

    process_t* first = find_next_ready(NULL);
    if (first == NULL) {
        serial_puts("[sched] No READY process found.\n");
        irq_restore(flags);
        return;
    }

    first->state = PROCESS_CURRENT;
    process_set_current(first);
    scheduler_running = 1;

    /*
     * Switch from boot.S stack into the first prepared interrupt-compatible
     * stack frame. iret restores first's EFLAGS (with IF=1), enabling ticks.
     */
    irq_switch_from_boot(&boot_esp, first->esp);

    /* Control returns here with interrupts masked if no runnable tasks remain */
    scheduler_running = 0;
    process_set_current(NULL);
    process_cleanup_terminated();
    irq_restore(flags);
}

uint32_t scheduler_schedule_from_isr(uint32_t current_esp) {
    if (!scheduler_running) {
        return current_esp;
    }

    process_t* current = process_get_current();
    if (current != NULL) {
        current->esp = current_esp;
    }

    process_t* next = find_next_ready(current);
    if (next == NULL) {
        /* If no other READY task exists, continue current if still runnable */
        if (current != NULL && current->state == PROCESS_CURRENT) {
            return current_esp;
        }

        /* No runnable processes left (all terminated or blocked); return to boot stack */
        scheduler_running = 0;
        process_set_current(NULL);
        return boot_esp;
    }

    if (current != NULL && current->state == PROCESS_CURRENT) {
        current->state = PROCESS_READY;
    }

    next->state = PROCESS_CURRENT;
    process_set_current(next);
    return next->esp;
}

void scheduler_post_switch(void) {
    /* Only reclaim terminated tasks when actively running inside the scheduler */
    if (scheduler_running) {
        process_cleanup_terminated();
    }
}

void yield(void) {
    if (!scheduler_running) {
        return;
    }
    /* Trap via IDT vector 48 (0x30) so yield shares the unified iret frame */
    __asm__ volatile ("int $0x30" : : : "memory");
}

void schedule(void) {
    yield();
}
