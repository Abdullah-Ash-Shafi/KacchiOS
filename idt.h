/* idt.h - GDT, IDT descriptors, interrupt frame layout, and handler registration */
#ifndef IDT_H
#define IDT_H

#include "types.h"

/* Flat 32-bit Ring-0 segment selectors installed by idt_init() */
#define KERNEL_CS         0x08U
#define KERNEL_DS         0x10U

#define IDT_ENTRIES       256U
#define IDT_FLAG_INT32    0x8EU  /* Present=1, DPL=0, 32-bit interrupt gate */

/* Remapped hardware IRQ base (IRQ0..15 -> vectors 32..47) and yield trap */
#define IRQ_BASE_VECTOR   32U
#define INT_YIELD_VECTOR  48U

/* 8-byte GDT descriptor entry */
typedef struct gdt_entry {
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t  base_mid;
    uint8_t  access;
    uint8_t  granularity;
    uint8_t  base_high;
} __attribute__((packed)) gdt_entry_t;

typedef struct gdt_ptr {
    uint16_t limit;
    uint32_t base;
} __attribute__((packed)) gdt_ptr_t;

/* 8-byte 32-bit Interrupt Descriptor Table gate */
typedef struct idt_entry {
    uint16_t base_low;
    uint16_t selector;
    uint8_t  zero;
    uint8_t  flags;
    uint16_t base_high;
} __attribute__((packed)) idt_entry_t;

typedef struct idt_ptr {
    uint16_t limit;
    uint32_t base;
} __attribute__((packed)) idt_ptr_t;

/*
 * Exact stack layout pushed by interrupt.S + x86 CPU hardware (68 bytes).
 * Lowest address (frame / esp) is at the top of this struct.
 */
typedef struct interrupt_frame {
    /* Segment selectors pushed by irq_common_stub */
    uint32_t gs;
    uint32_t fs;
    uint32_t es;
    uint32_t ds;

    /* General-purpose registers pushed by pushal */
    uint32_t edi;
    uint32_t esi;
    uint32_t ebp;
    uint32_t esp_dummy;
    uint32_t ebx;
    uint32_t edx;
    uint32_t ecx;
    uint32_t eax;

    /* Vector number and error code pushed by ISR/IRQ stub */
    uint32_t int_no;
    uint32_t err_code;

    /* Pushed automatically by x86 CPU on interrupt */
    uint32_t eip;
    uint32_t cs;
    uint32_t eflags;
} interrupt_frame_t;

typedef uint32_t (*isr_handler_t)(interrupt_frame_t* frame, uint32_t current_esp);

void idt_init(void);
void idt_set_gate(uint8_t num, uint32_t base, uint16_t sel, uint8_t flags);
void register_interrupt_handler(uint8_t vector, isr_handler_t handler);

#endif
