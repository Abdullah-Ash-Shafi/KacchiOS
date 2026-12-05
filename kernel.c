/* kernel.c - Main kernel with memory, process, and scheduler tests + shell */
#include "types.h"
#include "serial.h"
#include "string.h"
#include "memory.h"
#include "process.h"
#include "scheduler.h"
#include "idt.h"
#include "pic.h"
#include "timer.h"
#include "io.h"

#define MAX_INPUT 128

extern uint8_t __kernel_end[];

static void report_test(const char* label, int passed) {
    serial_puts(passed ? "[PASS] " : "[FAIL] ");
    serial_puts(label);
    serial_puts("\n");
}

static void run_memory_tests(void) {
    uint32_t init_free = 0;
    uint32_t init_used = 0;
    uint32_t free_now = 0;
    uint32_t used_now = 0;
    int all_passed = 1;
    int ok = 0;

    serial_puts("--- Memory Manager Tests (Part 1) ---\n");
    serial_puts("__kernel_end = ");
    serial_put_hex((uint32_t)__kernel_end);
    serial_puts(", sizeof(mem_block_t) = ");
    serial_put_dec(sizeof(mem_block_t));
    serial_puts(" bytes\n");

    /* Test 1: Heap initialization succeeds */
    mem_init();
    mem_stats(&init_free, &init_used);
    ok = (init_free > 0U) && (init_used == 0U);
    all_passed &= ok;
    serial_puts("Initial free=");
    serial_put_dec(init_free);
    serial_puts(" bytes, used=");
    serial_put_dec(init_used);
    serial_puts(" bytes\n");
    report_test("Test 1: Heap initialization succeeds", ok);

    /* Test 2: Allocation of 128 bytes succeeds */
    void* p1 = kmalloc(128);
    ok = (p1 != NULL) && (((uint32_t)p1 & (HEAP_ALIGNMENT - 1U)) == 0U);
    all_passed &= ok;
    serial_puts("p1 (128B) = ");
    serial_put_hex((uint32_t)p1);
    serial_puts("\n");
    report_test("Test 2: Allocate 128 bytes", ok);

    /* Test 3: Allocation of 4096 bytes succeeds */
    void* p2 = kmalloc(4096);
    ok = (p2 != NULL) && (((uint32_t)p2 & (HEAP_ALIGNMENT - 1U)) == 0U);
    all_passed &= ok;
    serial_puts("p2 (4096B) = ");
    serial_put_hex((uint32_t)p2);
    serial_puts("\n");
    report_test("Test 3: Allocate 4096 bytes", ok);

    /* Test 4: Different allocations return different non-overlapping pointers */
    ok = (p1 != NULL) && (p2 != NULL) && (p1 != p2) &&
         ((uint32_t)p2 >= (uint32_t)p1 + 128U);
    all_passed &= ok;
    report_test("Test 4: Allocations return distinct pointers", ok);

    /* Test 5: Allocated memory can be written to and read from */
    ok = 0;
    if (p1 != NULL && p2 != NULL) {
        const char* msg = "kacchiOS heap memory write/read check";
        char verify_buf[64];
        strcpy((char*)p1, msg);
        memset(p2, 0xA5, 4096);
        memcpy(verify_buf, p1, strlen(msg) + 1U);

        ok = (strcmp(verify_buf, msg) == 0);
        uint8_t* bytes = (uint8_t*)p2;
        for (uint32_t i = 0; i < 4096U; i++) {
            if (bytes[i] != 0xA5U) {
                ok = 0;
                break;
            }
        }
        if (strcmp((const char*)p1, msg) != 0) {
            ok = 0;
        }
    }
    all_passed &= ok;
    report_test("Test 5: Write and read back allocated memory", ok);

    /* Test 6: Freeing a block allows that memory to be reused */
    kfree(p1);
    void* p3 = kmalloc(64);
    ok = (p3 != NULL) && (p3 == p1);
    all_passed &= ok;
    serial_puts("After kfree(p1), p3 (64B) = ");
    serial_put_hex((uint32_t)p3);
    serial_puts("\n");
    report_test("Test 6: Freed block is reused by first-fit", ok);

    kfree(p3);
    kfree(p2);

    /* Test 7: Adjacent free blocks are properly merged (coalescing) */
    void* a = kmalloc(128);
    void* b = kmalloc(128);
    void* c = kmalloc(128);
    kfree(a);
    kfree(b);
    /* Only a merged block (>= 272B) can fit 200B at address 'a' */
    void* merged = kmalloc(200);
    ok = (a != NULL && b != NULL && c != NULL && merged == a);
    serial_puts("Coalesce reuse addr: a=");
    serial_put_hex((uint32_t)a);
    serial_puts(", merged(200B)=");
    serial_put_hex((uint32_t)merged);
    serial_puts("\n");
    kfree(merged);
    kfree(c);

    /* Also verify sandwich coalescing (free outer blocks, then middle block) */
    a = kmalloc(128);
    b = kmalloc(128);
    c = kmalloc(128);
    kfree(a);
    kfree(c);
    kfree(b);
    mem_stats(&free_now, &used_now);
    ok = ok && (used_now == 0U) && (free_now == init_free);
    all_passed &= ok;
    report_test("Test 7: Adjacent free blocks merge cleanly", ok);

    /* Test 8: kmalloc(0) returns NULL */
    void* zero_ptr = kmalloc(0);
    ok = (zero_ptr == NULL);
    all_passed &= ok;
    report_test("Test 8: kmalloc(0) returns NULL", ok);

    /* Test 9: Allocations larger than heap or overflowing size return NULL */
    void* too_big = kmalloc(32U * 1024U * 1024U);
    void* exact_over = kmalloc(init_free + 8U);
    void* overflow_req = kmalloc(0xFFFFFFFFU);
    ok = (too_big == NULL) && (exact_over == NULL) && (overflow_req == NULL);
    all_passed &= ok;
    report_test("Test 9: Oversized/overflow allocations return NULL", ok);

    /* Defensive kfree edge checks: NULL, invalid address, and double-free */
    kfree(NULL);
    kfree((void*)0x00001234U);
    void* df = kmalloc(64);
    kfree(df);
    kfree(df);

    /* Test 10: All memory freed -> used == 0 and free == initial free */
    mem_stats(&free_now, &used_now);
    ok = (used_now == 0U) && (free_now == init_free);
    all_passed &= ok;
    serial_puts("Final free=");
    serial_put_dec(free_now);
    serial_puts(" bytes (expected ");
    serial_put_dec(init_free);
    serial_puts("), used=");
    serial_put_dec(used_now);
    serial_puts(" bytes\n");
    report_test("Test 10: Full memory recovery after kfree", ok);

    mem_dump();
    serial_puts(all_passed ? "All memory tests PASSED!\n\n"
                           : "Some memory tests FAILED!\n\n");
}

static void dummy_process_1(void) {
    serial_puts("dummy_process_1\n");
}

static void dummy_process_2(void) {
    serial_puts("dummy_process_2\n");
}

static void dummy_process_3(void) {
    serial_puts("dummy_process_3\n");
}

static int stacks_do_not_overlap(const void* s1, const void* s2, size_t size) {
    uint32_t a_start = (uint32_t)s1;
    uint32_t b_start = (uint32_t)s2;
    return (a_start + size <= b_start) || (b_start + size <= a_start);
}

static void run_process_tests(void) {
    uint32_t free_before = 0;
    uint32_t used_before = 0;
    uint32_t free_after = 0;
    uint32_t used_after = 0;
    int all_passed = 1;
    int ok = 0;

    serial_puts("--- Process Manager Tests (Part 2) ---\n");
    serial_puts("sizeof(process_t) = ");
    serial_put_dec(sizeof(process_t));
    serial_puts(" bytes\n");

    /* Test 1: Process manager initialization */
    process_init();
    ok = (process_get_current() == NULL);
    all_passed &= ok;
    report_test("PTest 1: Process manager init & current == NULL", ok);

    /* Test 2: Successful creation of a process */
    process_t* p1 = process_create(dummy_process_1);
    ok = (p1 != NULL);
    all_passed &= ok;
    report_test("PTest 2: Create first process succeeds", ok);

    /* Test 3: Unique PID assignment across multiple processes */
    process_t* p2 = process_create(dummy_process_2);
    process_t* p3 = process_create(dummy_process_3);
    ok = (p1 != NULL && p2 != NULL && p3 != NULL) &&
         (p1->pid != p2->pid) && (p2->pid != p3->pid) && (p1->pid != p3->pid);
    all_passed &= ok;
    report_test("PTest 3: Unique PIDs assigned", ok);

    /* Test 4: Separate 4096-byte stacks allocated for each process */
    ok = (p1 != NULL && p2 != NULL && p3 != NULL) &&
         (p1->stack != NULL && p2->stack != NULL && p3->stack != NULL) &&
         stacks_do_not_overlap(p1->stack, p2->stack, PROCESS_STACK_SIZE) &&
         stacks_do_not_overlap(p2->stack, p3->stack, PROCESS_STACK_SIZE) &&
         stacks_do_not_overlap(p1->stack, p3->stack, PROCESS_STACK_SIZE);
    all_passed &= ok;
    report_test("PTest 4: Separate non-overlapping stacks", ok);

    /* Test 5: Initial state is PROCESS_READY */
    ok = (p1 != NULL && p2 != NULL && p3 != NULL) &&
         (p1->state == PROCESS_READY) &&
         (p2->state == PROCESS_READY) &&
         (p3->state == PROCESS_READY);
    all_passed &= ok;
    report_test("PTest 5: Initial process state is PROCESS_READY", ok);

    /* Test 6: Correct stack size of 4096 bytes */
    ok = (p1 != NULL && p2 != NULL && p3 != NULL) &&
         (p1->stack_size == 4096U) &&
         (p2->stack_size == 4096U) &&
         (p3->stack_size == 4096U);
    all_passed &= ok;
    report_test("PTest 6: Stack size is 4096 bytes", ok);

    /* Test 7: Correct entry-point storage */
    ok = (p1 != NULL && p2 != NULL && p3 != NULL) &&
         (p1->entry_point == dummy_process_1) &&
         (p2->entry_point == dummy_process_2) &&
         (p3->entry_point == dummy_process_3);
    all_passed &= ok;
    report_test("PTest 7: Entry-point function pointers stored", ok);

    /* Test 8: Multiple processes linked in insertion order */
    ok = (p1 != NULL && p2 != NULL && p3 != NULL) &&
         (p1->next == p2) && (p2->next == p3) && (p3->next == NULL);
    all_passed &= ok;
    process_print_all();
    report_test("PTest 8: All processes appear in list in insertion order", ok);

    /* Test 9: Termination sets state to PROCESS_TERMINATED safely */
    process_terminate(p2);
    /* Defensive calls: NULL, bogus pointer, and duplicate terminate */
    process_terminate(NULL);
    process_terminate((process_t*)0x00001234U);
    process_terminate(p2);
    ok = (p2 != NULL) &&
         (p2->state == PROCESS_TERMINATED) &&
         (p2->stack == NULL) &&
         (p1->state == PROCESS_READY) &&
         (p3->state == PROCESS_READY);
    all_passed &= ok;
    process_print_all();
    report_test("PTest 9: Process termination updates state & frees inactive stack", ok);

    /* Test 10: process_create(NULL) fails safely */
    mem_stats(&free_before, &used_before);
    process_t* null_proc = process_create(NULL);
    mem_stats(&free_after, &used_after);
    ok = (null_proc == NULL) && (free_after == free_before) && (used_after == used_before);
    all_passed &= ok;
    report_test("PTest 10: process_create(NULL) fails safely", ok);

    /*
     * Test 11: Allocation failure cleans up partial PCB allocation (no leak).
     * 1) Reserve a 128B 'guard' followed by a 64B 'blocker' so 'guard' stays
     *    isolated from adjacent free memory.
     * 2) Drain every free chunk >= 4096B so kmalloc(4096) cannot succeed.
     * 3) Free 'guard' (128B): kmalloc(sizeof(process_t)) succeeds, kmalloc(4096)
     *    fails, and process_create() must kfree() the PCB cleanly.
     */
    mem_stats(&free_before, &used_before);
    void* fillers = NULL;
    void* guard = kmalloc(128U);
    void* blocker = kmalloc(64U);
    ok = (guard != NULL) && (blocker != NULL);
    if (blocker != NULL) {
        *(void**)blocker = fillers;
        fillers = blocker;
    }

    uint32_t chunk_sz = 8U * 1024U * 1024U;
    while (chunk_sz >= PROCESS_STACK_SIZE) {
        void* blk = kmalloc(chunk_sz);
        if (blk != NULL) {
            *(void**)blk = fillers;
            fillers = blk;
        } else {
            chunk_sz >>= 1;
        }
    }

    kfree(guard);

    uint32_t free_mid = 0;
    uint32_t used_mid = 0;
    mem_stats(&free_mid, &used_mid);

    process_t* fail_stack = process_create(dummy_process_1);
    mem_stats(&free_after, &used_after);
    ok = ok && (fail_stack == NULL) &&
         (free_after == free_mid) && (used_after == used_mid);

    /* Drain remaining chunks >= 16B so even PCB allocation fails cleanly */
    chunk_sz = 2048U;
    while (chunk_sz >= 16U) {
        void* blk = kmalloc(chunk_sz);
        if (blk != NULL) {
            *(void**)blk = fillers;
            fillers = blk;
        } else {
            chunk_sz >>= 1;
        }
    }

    process_t* fail_pcb = process_create(dummy_process_1);
    ok = ok && (fail_pcb == NULL);

    while (fillers != NULL) {
        void* next_filler = *(void**)fillers;
        kfree(fillers);
        fillers = next_filler;
    }

    mem_stats(&free_after, &used_after);
    ok = ok && (free_after == free_before) && (used_after == used_before);
    all_passed &= ok;
    report_test("PTest 11: Allocation failure leaks zero bytes", ok);

    /* Clean up remaining dummy process stacks */
    process_terminate(p1);
    process_terminate(p3);
    process_print_all();

    mem_stats(&free_after, &used_after);
    serial_puts("Heap after process tests: free=");
    serial_put_dec(free_after);
    serial_puts(" bytes, used=");
    serial_put_dec(used_after);
    serial_puts(" bytes (3 PCBs retained as TERMINATED)\n");

    serial_puts(all_passed ? "All process tests PASSED!\n\n"
                           : "Some process tests FAILED!\n\n");
}

static void workerA(void) {
    serial_puts("A1\n");
    yield();

    serial_puts("A2\n");
    yield();

    serial_puts("A3\n");
}

static void workerB(void) {
    serial_puts("B1\n");
    yield();

    serial_puts("B2\n");
}

static void shell_process(void) {
    char input[MAX_INPUT];
    int pos = 0;

    serial_puts("[shell] Interactive shell active (type 'ps', 'mem', 'ticks', or text)\n");
    serial_puts("kacchiOS> ");

    while (1) {
        int ch = serial_try_getc();
        if (ch < 0) {
            yield();
            continue;
        }

        char c = (char)ch;

        /* Handle Enter key */
        if (c == '\r' || c == '\n') {
            input[pos] = '\0';
            serial_puts("\n");

            if (pos > 0) {
                if (strcmp(input, "ps") == 0) {
                    process_print_all();
                } else if (strcmp(input, "mem") == 0) {
                    uint32_t free_bytes = 0;
                    uint32_t used_bytes = 0;
                    mem_stats(&free_bytes, &used_bytes);
                    serial_puts("[mem] free=");
                    serial_put_dec(free_bytes);
                    serial_puts(" bytes, used=");
                    serial_put_dec(used_bytes);
                    serial_puts(" bytes\n");
                } else if (strcmp(input, "ticks") == 0) {
                    serial_puts("[timer] ticks=");
                    serial_put_dec(timer_get_ticks());
                    serial_puts(" (");
                    serial_put_dec(TIMER_FREQ_HZ);
                    serial_puts(" Hz)\n");
                } else {
                    serial_puts("You typed: ");
                    serial_puts(input);
                    serial_puts("\n");
                }
            }

            pos = 0;
            serial_puts("kacchiOS> ");
        }
        /* Handle Backspace */
        else if ((c == '\b' || c == 0x7F) && pos > 0) {
            pos--;
            serial_puts("\b \b");  /* Erase character on screen */
        }
        /* Handle normal characters */
        else if (c >= 32 && c < 127 && pos < MAX_INPUT - 1) {
            input[pos++] = c;
            serial_putc(c);  /* Echo character */
        }
    }
}

static volatile uint32_t preempt_counter_a = 0U;
static volatile uint32_t preempt_counter_b = 0U;
static volatile uint32_t preempt_counter_blocked = 0U;
static volatile int preempt_stop = 0;
static volatile uint32_t preempt_start_tick = 0U;

/* Tight CPU loops without yield() or serial output to verify true IRQ0 preemption */
static void preempt_worker_a(void) {
    while (!preempt_stop) {
        preempt_counter_a++;
    }
}

static void preempt_worker_b(void) {
    while (!preempt_stop) {
        preempt_counter_b++;
    }
}

static void preempt_worker_blocked(void) {
    preempt_counter_blocked++;
}

static void preempt_monitor(void) {
    while ((timer_get_ticks() - preempt_start_tick) < 30U) {
        /* Also loops without yield(), relying on PIT Round-Robin */
    }
    preempt_stop = 1;
}

static void run_interrupt_timer_tests(void) {
    uint32_t t0 = 0U;
    uint32_t t1 = 0U;
    int ok = 0;

    serial_puts("--- Interrupt, PIC & PIT Timer Tests ---\n");
    idt_init();
    pic_init();
    timer_init();

    serial_puts("IDT loaded (KERNEL_CS=0x08), PIC remapped (IRQ0->32), PIT=");
    serial_put_dec(TIMER_FREQ_HZ);
    serial_puts("Hz (divisor=");
    serial_put_dec(PIT_DIVISOR);
    serial_puts(")\n");

    t0 = timer_get_ticks();
    irq_enable();

    while (timer_get_ticks() - t0 < 10U) {
        __asm__ volatile ("hlt");
    }
    t1 = timer_get_ticks();

    ok = (t1 >= t0 + 10U);
    serial_puts("Ticks observed: start=");
    serial_put_dec(t0);
    serial_puts(", end=");
    serial_put_dec(t1);
    serial_puts("\n");
    report_test("ITest 1: IDT, PIC IRQ0 & PIT tick counter advancing", ok);
    serial_puts("\n");
}

static void run_preemptive_tests(void) {
    uint32_t free_before = 0U;
    uint32_t used_before = 0U;
    uint32_t free_after = 0U;
    uint32_t used_after = 0U;
    int all_passed = 1;
    int ok = 0;

    serial_puts("--- Preemptive Round-Robin Scheduler Tests ---\n");

    process_cleanup_terminated();
    process_init();
    scheduler_init();
    mem_stats(&free_before, &used_before);

    preempt_counter_a = 0U;
    preempt_counter_b = 0U;
    preempt_counter_blocked = 0U;
    preempt_stop = 0;
    preempt_start_tick = timer_get_ticks();

    process_t* pa = process_create(preempt_worker_a);
    process_t* pb = process_create(preempt_worker_b);
    process_t* pblk = process_create(preempt_worker_blocked);
    process_t* pmon = process_create(preempt_monitor);

    if (pblk != NULL) {
        process_block(pblk);
    }

    ok = (pa != NULL && pb != NULL && pblk != NULL && pmon != NULL);
    if (ok) {
        scheduler_start();
    }

    /* Reap the blocked process cleanly now that scheduler returned to boot stack */
    process_terminate(pblk);
    process_cleanup_terminated();

    mem_stats(&free_after, &used_after);

    serial_puts("Preemption counters (no yield): A=");
    serial_put_dec(preempt_counter_a);
    serial_puts(", B=");
    serial_put_dec(preempt_counter_b);
    serial_puts(", blocked=");
    serial_put_dec(preempt_counter_blocked);
    serial_puts("\n");

    int preempt_ok = ok && (preempt_counter_a > 0U) && (preempt_counter_b > 0U);
    all_passed &= preempt_ok;
    report_test("Preempt Test 1: Workers A & B advance without yield()", preempt_ok);

    int blocked_ok = ok && (preempt_counter_blocked == 0U);
    all_passed &= blocked_ok;
    report_test("Preempt Test 2: PROCESS_BLOCKED task never scheduled", blocked_ok);

    int cleanup_ok = ok && (used_after == used_before) && (free_after == free_before);
    all_passed &= cleanup_ok;
    serial_puts("Heap after preemptive tests: free=");
    serial_put_dec(free_after);
    serial_puts(", used=");
    serial_put_dec(used_after);
    serial_puts("\n");
    report_test("Preempt Test 3: All terminated tasks reclaimed (0 leaks)", cleanup_ok);

    serial_puts(all_passed ? "All preemptive scheduler tests PASSED!\n\n"
                           : "Some preemptive scheduler tests FAILED!\n\n");
}

void kmain(void) {
    /* Initialize hardware */
    serial_init();

    /* Print welcome message */
    serial_puts("\n");
    serial_puts("========================================\n");
    serial_puts("    kacchiOS - Minimal Baremetal OS\n");
    serial_puts("========================================\n");
    serial_puts("Hello from kacchiOS!\n\n");

    /* Initialize and verify Part 1: Memory Manager */
    run_memory_tests();

    /* Initialize and verify Part 2: Process Manager */
    run_process_tests();

    /* Phase 1-3 verification: IDT, PIC, PIT Channel 0 ticks */
    run_interrupt_timer_tests();

    /* Phase 4-5 verification: Preemptive Round-Robin without yield() */
    run_preemptive_tests();

    /* Reclaim any retained PCBs and reset PID counter for worker + shell demo */
    process_cleanup_terminated();
    process_init();
    scheduler_init();

    serial_puts("--- Scheduler, Context Switch & Shell (Part 3 + Preemptive) ---\n");
    process_t* p_a = process_create(workerA);
    process_t* p_b = process_create(workerB);
    process_t* p_shell = process_create(shell_process);

    if (p_a == NULL || p_b == NULL || p_shell == NULL) {
        serial_puts("[FAIL] Failed to create Part 3 test processes!\n");
    } else {
        uint32_t free_before = 0;
        uint32_t used_before = 0;
        mem_stats(&free_before, &used_before);
        serial_puts("Created workerA (PID=");
        serial_put_dec(p_a->pid);
        serial_puts("), workerB (PID=");
        serial_put_dec(p_b->pid);
        serial_puts("), shell (PID=");
        serial_put_dec(p_shell->pid);
        serial_puts(")\n");
        serial_puts("Heap before scheduler_start: free=");
        serial_put_dec(free_before);
        serial_puts(" used=");
        serial_put_dec(used_before);
        serial_puts("\n");
        process_print_all();
        serial_puts("Starting cooperative Round-Robin scheduler...\n");
        scheduler_start();
    }

    serial_puts("Scheduler returned to boot stack.\n");

    /* Should never reach here while shell_process runs */
    for (;;) {
        __asm__ volatile ("hlt");
    }
}