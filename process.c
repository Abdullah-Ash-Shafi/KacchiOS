git commit -m "Process control and cleanup — termination, blocking/unblocking, current-process accessors, terminated-process cleanup, and process-list printing"/* process.c - Process Manager (creation, interrupt frame setup, termination, cleanup) */
#include "process.h"
#include "memory.h"
#include "scheduler.h"
#include "serial.h"
#include "string.h"
#include "idt.h"
#include "io.h"

static process_t* process_list_head = NULL;
static process_t* process_list_tail = NULL;
static process_t* current_process = NULL;
static uint32_t next_pid = 1U;

/* Check whether a PCB pointer exists in our managed process list */
static int is_in_process_list(const process_t* target) {
    const process_t* curr = process_list_head;
    while (curr != NULL) {
        if (curr == target) {
            return 1;
        }
        curr = curr->next;
    }
    return 0;
}

/* Append a newly created PCB to the tail of the list to preserve insertion order */
static void append_process(process_t* proc) {
    if (proc == NULL || is_in_process_list(proc)) {
        return;
    }

    proc->next = NULL;
    if (process_list_head == NULL) {
        process_list_head = proc;
        process_list_tail = proc;
    } else {
        process_list_tail->next = proc;
        process_list_tail = proc;
    }
}

static const char* state_to_string(process_state_t state) {
    switch (state) {
        case PROCESS_READY:
            return "READY";
        case PROCESS_CURRENT:
            return "CURRENT";
        case PROCESS_BLOCKED:
            return "BLOCKED";
        case PROCESS_TERMINATED:
            return "TERMINATED";
        default:
            return "UNKNOWN";
    }
}

/*
 * First-time entry trampoline entered via iret on a newly created process's
 * synthetic interrupt stack frame (with EFLAGS.IF=1 already restored by iret).
 */
static void process_start(void) {
    process_cleanup_terminated();

    process_t* current = process_get_current();
    if (current != NULL && current->entry_point != NULL) {
        current->entry_point();
    }

    /* Entry function returned normally: atomically terminate and switch away */
    irq_disable();
    if (current != NULL) {
        process_terminate(current);
    }
    schedule();

    for (;;) {
        __asm__ volatile ("cli; hlt");
    }
}

/*
 * Prepare an initial interrupt-compatible stack frame matching interrupt.S:
 *
 *   High address (16-byte aligned stack_top)
 *     [stack_top -  4] : 0                  (ABI alignment sentinel above iret frame)
 *     [stack_top -  8] : 0x00000202         (eflags: bit 1 set + IF=1)
 *     [stack_top - 12] : KERNEL_CS (0x08)   (cs)
 *     [stack_top - 16] : process_start      (eip)
 *     [stack_top - 20] : 0                  (err_code)
 *     [stack_top - 24] : 0                  (int_no)
 *     [stack_top - 28..56] : 0              (pushal: eax, ecx, edx, ebx, esp, ebp, esi, edi)
 *     [stack_top - 60..72] : KERNEL_DS      (ds, es, fs, gs = 0x10) <-- initial ESP
 *   Low address
 */
static uint32_t prepare_initial_stack(void* stack_base, size_t stack_size) {
    uint32_t stack_top = ((uint32_t)stack_base + (uint32_t)stack_size) & ~0x0FU;
    uint32_t* sp = (uint32_t*)stack_top;

    /* Align process_start() entry %esp to 16k - 4 after iret pops 12 bytes */
    *(--sp) = 0U;

    /* CPU iret frame */
    *(--sp) = 0x00000202U;            /* EFLAGS (IF=1 enables interrupts) */
    *(--sp) = KERNEL_CS;              /* CS = 0x08 */
    *(--sp) = (uint32_t)process_start;/* EIP */

    /* Stub fields skipped by addl $8, %esp */
    *(--sp) = 0U;                     /* err_code */
    *(--sp) = 0U;                     /* int_no */

    /* General-purpose registers popped by popal */
    *(--sp) = 0U; /* eax */
    *(--sp) = 0U; /* ecx */
    *(--sp) = 0U; /* edx */
    *(--sp) = 0U; /* ebx */
    *(--sp) = 0U; /* esp_dummy */
    *(--sp) = 0U; /* ebp */
    *(--sp) = 0U; /* esi */
    *(--sp) = 0U; /* edi */

    /* Segment selectors popped by pop %ds..%gs */
    *(--sp) = KERNEL_DS; /* ds */
    *(--sp) = KERNEL_DS; /* es */
    *(--sp) = KERNEL_DS; /* fs */
    *(--sp) = KERNEL_DS; /* gs */

    return (uint32_t)sp;
}

void process_init(void) {
    uint32_t flags = irq_save();
    process_list_head = NULL;
    process_list_tail = NULL;
    current_process = NULL;
    next_pid = 1U;
    irq_restore(flags);
}

process_t* process_create(void (*entry_point)(void)) {
    if (entry_point == NULL) {
        return NULL;
    }

    process_t* proc = (process_t*)kmalloc(sizeof(process_t));
    if (proc == NULL) {
        return NULL;
    }

    void* stack = kmalloc(PROCESS_STACK_SIZE);
    if (stack == NULL) {
        /* Avoid leaking the PCB if stack allocation fails */
        kfree(proc);
        return NULL;
    }

    memset(proc, 0, sizeof(process_t));

    uint32_t flags = irq_save();
    proc->pid = next_pid++;
    proc->state = PROCESS_READY;
    proc->stack = stack;
    proc->stack_size = PROCESS_STACK_SIZE;
    proc->entry_point = entry_point;
    proc->esp = prepare_initial_stack(stack, PROCESS_STACK_SIZE);
    proc->next = NULL;

    append_process(proc);
    irq_restore(flags);
    return proc;
}

void process_terminate(process_t* process) {
    uint32_t flags = irq_save();

    if (process == NULL || !is_in_process_list(process)) {
        irq_restore(flags);
        return;
    }

    if (process->state == PROCESS_TERMINATED) {
        irq_restore(flags);
        return;
    }

    int is_active = (process == current_process) || (process->state == PROCESS_CURRENT);

    process->state = PROCESS_TERMINATED;

    if (!is_active && process->stack != NULL) {
        kfree(process->stack);
        process->stack = NULL;
        process->stack_size = 0U;
    }

    irq_restore(flags);
}

void process_block(process_t* process) {
    uint32_t flags = irq_save();
    if (process != NULL && is_in_process_list(process) &&
        process->state != PROCESS_TERMINATED) {
        process->state = PROCESS_BLOCKED;
    }
    irq_restore(flags);
}

void process_unblock(process_t* process) {
    uint32_t flags = irq_save();
    if (process != NULL && is_in_process_list(process) &&
        process->state == PROCESS_BLOCKED) {
        process->state = PROCESS_READY;
    }
    irq_restore(flags);
}

process_t* process_get_current(void) {
    return current_process;
}

void process_set_current(process_t* process) {
    current_process = process;
}

process_t* process_get_head(void) {
    return process_list_head;
}

void process_cleanup_terminated(void) {
    uint32_t flags = irq_save();
    process_t* prev = NULL;
    process_t* curr = process_list_head;

    while (curr != NULL) {
        process_t* next = curr->next;

        /* Only reclaim processes that are terminated AND not running on the CPU */
        if (curr->state == PROCESS_TERMINATED && curr != current_process) {
            if (prev == NULL) {
                process_list_head = next;
            } else {
                prev->next = next;
            }

            if (curr == process_list_tail) {
                process_list_tail = prev;
            }

            if (curr->stack != NULL) {
                kfree(curr->stack);
                curr->stack = NULL;
                curr->stack_size = 0U;
            }

            uint32_t dead_pid = curr->pid;
            kfree(curr);

            serial_puts("[proc] Reclaimed PID=");
            serial_put_dec(dead_pid);
            serial_puts("\n");

            curr = next;
            continue;
        }

        prev = curr;
        curr = next;
    }

    irq_restore(flags);
}

void process_print_all(void) {
    uint32_t flags = irq_save();
    serial_puts("[proc] Process list:\n");

    if (process_list_head == NULL) {
        serial_puts("  (empty)\n");
        irq_restore(flags);
        return;
    }

    process_t* curr = process_list_head;
    while (curr != NULL) {
        serial_puts("  PID=");
        serial_put_dec(curr->pid);
        serial_puts(" state=");
        serial_puts(state_to_string(curr->state));
        serial_puts(" esp=");
        serial_put_hex(curr->esp);
        serial_puts(" stack=");
        serial_put_hex((uint32_t)curr->stack);
        serial_puts(" size=");
        serial_put_dec(curr->stack_size);
        serial_puts(" entry=");
        serial_put_hex((uint32_t)curr->entry_point);
        serial_puts("\n");
        curr = curr->next;
    }
    irq_restore(flags);
}


git add process.c
git commit -m "Process control and cleanup" -m "Termination, blocking/unblocking, current-process accessors, terminated-process cleanup, and process-list printing."
git push -u origin process-manager
gh pr create --base main --head process-manager --title "Process control and cleanup" --body "Implements termination, blocking/unblocking, current-process accessors, terminated-process cleanup, and process-list printing."