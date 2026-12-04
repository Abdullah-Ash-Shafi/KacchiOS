/* kernel.c - Main kernel with null process and memory manager tests */
#include "types.h"
#include "serial.h"
#include "string.h"
#include "memory.h"

#define MAX_INPUT 128

extern uint8_t __kernel_end[];

static void report_test(const char *label, int passed)
{
    serial_puts(passed ? "[PASS] " : "[FAIL] ");
    serial_puts(label);
    serial_puts("\n");
}

static void run_memory_tests(void)
{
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
    void *p1 = kmalloc(128);
    ok = (p1 != NULL) && (((uint32_t)p1 & (HEAP_ALIGNMENT - 1U)) == 0U);
    all_passed &= ok;
    serial_puts("p1 (128B) = ");
    serial_put_hex((uint32_t)p1);
    serial_puts("\n");
    report_test("Test 2: Allocate 128 bytes", ok);

    /* Test 3: Allocation of 4096 bytes succeeds */
    void *p2 = kmalloc(4096);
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
    if (p1 != NULL && p2 != NULL)
    {
        const char *msg = "kacchiOS heap memory write/read check";
        char verify_buf[64];
        strcpy((char *)p1, msg);
        memset(p2, 0xA5, 4096);
        memcpy(verify_buf, p1, strlen(msg) + 1U);

        ok = (strcmp(verify_buf, msg) == 0);
        uint8_t *bytes = (uint8_t *)p2;
        for (uint32_t i = 0; i < 4096U; i++)
        {
            if (bytes[i] != 0xA5U)
            {
                ok = 0;
                break;
            }
        }
        if (strcmp((const char *)p1, msg) != 0)
        {
            ok = 0;
        }
    }
    all_passed &= ok;
    report_test("Test 5: Write and read back allocated memory", ok);

    /* Test 6: Freeing a block allows that memory to be reused */
    kfree(p1);
    void *p3 = kmalloc(64);
    ok = (p3 != NULL) && (p3 == p1);
    all_passed &= ok;
    serial_puts("After kfree(p1), p3 (64B) = ");
    serial_put_hex((uint32_t)p3);
    serial_puts("\n");
    report_test("Test 6: Freed block is reused by first-fit", ok);

    kfree(p3);
    kfree(p2);

    /* Test 7: Adjacent free blocks are properly merged (coalescing) */
    void *a = kmalloc(128);
    void *b = kmalloc(128);
    void *c = kmalloc(128);
    kfree(a);
    kfree(b);
    /* Only a merged block (>= 272B) can fit 200B at address 'a' */
    void *merged = kmalloc(200);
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
    void *zero_ptr = kmalloc(0);
    ok = (zero_ptr == NULL);
    all_passed &= ok;
    report_test("Test 8: kmalloc(0) returns NULL", ok);

    /* Test 9: Allocations larger than heap or overflowing size return NULL */
    void *too_big = kmalloc(32U * 1024U * 1024U);
    void *exact_over = kmalloc(init_free + 8U);
    void *overflow_req = kmalloc(0xFFFFFFFFU);
    ok = (too_big == NULL) && (exact_over == NULL) && (overflow_req == NULL);
    all_passed &= ok;
    report_test("Test 9: Oversized/overflow allocations return NULL", ok);

    /* Defensive kfree edge checks: NULL, invalid address, and double-free */
    kfree(NULL);
    kfree((void *)0x00001234U);
    void *df = kmalloc(64);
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

void kmain(void)
{
    char input[MAX_INPUT];
    int pos = 0;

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

    serial_puts("Running null process...\n\n");

    /* Main loop - the "null process" */
    while (1)
    {
        serial_puts("kacchiOS> ");
        pos = 0;

        /* Read input line */
        while (1)
        {
            char c = serial_getc();

            /* Handle Enter key */
            if (c == '\r' || c == '\n')
            {
                input[pos] = '\0';
                serial_puts("\n");
                break;
            }
            /* Handle Backspace */
            else if ((c == '\b' || c == 0x7F) && pos > 0)
            {
                pos--;
                serial_puts("\b \b"); /* Erase character on screen */
            }
            /* Handle normal characters */
            else if (c >= 32 && c < 127 && pos < MAX_INPUT - 1)
            {
                input[pos++] = c;
                serial_putc(c); /* Echo character */
            }
        }

        /* Echo back the input */
        if (pos > 0)
        {
            serial_puts("You typed: ");
            serial_puts(input);
            serial_puts("\n");
        }
    }

    /* Should never reach here */
    for (;;)
    {
        __asm volatile("hlt");
    }
}