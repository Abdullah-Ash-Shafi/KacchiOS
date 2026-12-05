/* process.h - Process Control Block and process management interface */
#ifndef PROCESS_H
#define PROCESS_H

#include "types.h"

/* Fixed stack size allocated per process (in bytes) */
#define PROCESS_STACK_SIZE 4096U

/* Lifecycle states for a process */
typedef enum {
    PROCESS_READY,
    PROCESS_CURRENT,
    PROCESS_BLOCKED,
    PROCESS_TERMINATED
} process_state_t;

/* Process Control Block (PCB) stored in a singly linked list */
typedef struct process {
    uint32_t pid;               /* Unique process identifier */
    process_state_t state;      /* Current process state */
    uint32_t esp;               /* Saved stack pointer for interrupt context switch */
    void* stack;                /* Base pointer to allocated stack memory */
    size_t stack_size;          /* Size of allocated stack in bytes */
    void (*entry_point)(void);  /* Function the process will execute */
    struct process* next;       /* Next PCB in the process list */
} process_t;

void process_init(void);
process_t* process_create(void (*entry_point)(void));
void process_terminate(process_t* process);
void process_block(process_t* process);
void process_unblock(process_t* process);
process_t* process_get_current(void);
void process_set_current(process_t* process);
process_t* process_get_head(void);
void process_cleanup_terminated(void);
void process_print_all(void);

#endif
