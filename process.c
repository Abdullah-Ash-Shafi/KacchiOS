/* process.c - Basic Process Manager (creation, list tracking, termination) */
#include "process.h"
#include "memory.h"
#include "serial.h"
#include "string.h"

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
        case PROCESS_TERMINATED:
            return "TERMINATED";
        default:
            return "UNKNOWN";
    }
}

void process_init(void) {
    process_list_head = NULL;
    process_list_tail = NULL;
    current_process = NULL;
    next_pid = 1U;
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
    proc->pid = next_pid++;
    proc->state = PROCESS_READY;
    proc->stack = stack;
    proc->stack_size = PROCESS_STACK_SIZE;
    proc->entry_point = entry_point;
    proc->next = NULL;

    append_process(proc);
    return proc;
}

void process_terminate(process_t* process) {
    if (process == NULL || !is_in_process_list(process)) {
        return;
    }

    if (process->state == PROCESS_TERMINATED) {
        return;
    }

    /*
     * Never free a stack while the CPU could still be running on it.
     * When a process terminates itself later (after scheduling is added),
     * freeing its stack and PCB must be deferred until after a context switch
     * moves the CPU onto a different stack.
     */
    int is_active = (process == current_process) || (process->state == PROCESS_CURRENT);

    process->state = PROCESS_TERMINATED;

    /*
     * When it is certain the process is not active on its stack, we can
     * immediately reclaim its 4096-byte stack. The PCB itself remains in the
     * list in PROCESS_TERMINATED state so diagnostics and state checks stay
     * valid until a future scheduler/reaper unlinks and frees dead PCBs.
     */
    if (!is_active && process->stack != NULL) {
        kfree(process->stack);
        process->stack = NULL;
        process->stack_size = 0U;
    }
}

process_t* process_get_current(void) {
    /* Returns NULL until a scheduler selects and assigns an active process */
    return current_process;
}

void process_print_all(void) {
    serial_puts("[proc] Process list:\n");

    if (process_list_head == NULL) {
        serial_puts("  (empty)\n");
        return;
    }

    process_t* curr = process_list_head;
    while (curr != NULL) {
        serial_puts("  PID=");
        serial_put_dec(curr->pid);
        serial_puts(" state=");
        serial_puts(state_to_string(curr->state));
        serial_puts(" stack=");
        serial_put_hex((uint32_t)curr->stack);
        serial_puts(" size=");
        serial_put_dec(curr->stack_size);
        serial_puts(" entry=");
        serial_put_hex((uint32_t)curr->entry_point);
        serial_puts("\n");
        curr = curr->next;
    }
}
