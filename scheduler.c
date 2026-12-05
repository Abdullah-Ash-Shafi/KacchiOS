/* scheduler.c - Cooperative Round-Robin process scheduler */
#include "scheduler.h"
#include "process.h"
#include "serial.h"

/* Saved boot stack pointer so the kernel can return safely if all tasks exit */
static uint32_t boot_esp = 0U;
static int scheduler_running = 0;

/*
 * Find the next PROCESS_READY node after current, wrapping around the
 * singly linked list to preserve insertion order in Round-Robin fashion.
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

void scheduler_init(void) {
    boot_esp = 0U;
    scheduler_running = 0;
    process_set_current(NULL);
}

void scheduler_start(void) {
    /* Reap any previously terminated PCBs before entering the first process */
    process_cleanup_terminated();

    process_t* first = find_next_ready(NULL);
    if (first == NULL) {
        serial_puts("[sched] No READY process found.\n");
        return;
    }

    first->state = PROCESS_CURRENT;
    process_set_current(first);
    scheduler_running = 1;

    /* Switch from boot.S stack into the first prepared process stack */
    context_switch(&boot_esp, first->esp);

    /* Control resumes here only if every process eventually terminates */
    scheduler_running = 0;
    process_set_current(NULL);
    process_cleanup_terminated();
}

void schedule(void) {
    if (!scheduler_running) {
        return;
    }

    /* Safely clean up any prior terminated process not running on this stack */
    process_cleanup_terminated();

    process_t* current = process_get_current();
    process_t* next = find_next_ready(current);

    if (next == NULL) {
        /* If no other READY process exists, keep running current if runnable */
        if (current != NULL && current->state == PROCESS_CURRENT) {
            return;
        }

        /* Otherwise no runnable process remains; return to original boot stack */
        scheduler_running = 0;
        process_set_current(NULL);
        if (current != NULL) {
            context_switch(&current->esp, boot_esp);
        }
        return;
    }

    if (current != NULL && current->state == PROCESS_CURRENT) {
        current->state = PROCESS_READY;
    }

    next->state = PROCESS_CURRENT;
    process_set_current(next);

    if (current != NULL) {
        context_switch(&current->esp, next->esp);
    } else {
        uint32_t unused_esp = 0U;
        context_switch(&unused_esp, next->esp);
    }

    /*
     * Now running back on a live process stack after context_switch() returned:
     * reclaim any process that just terminated before switching to us.
     */
    process_cleanup_terminated();
}

void yield(void) {
    if (!scheduler_running) {
        return;
    }
    schedule();
}
