Shafi:
idt.c : 
/* idt.c - GDT setup, IDT registration, and central interrupt dispatcher */
#include "idt.h"
#include "serial.h"
#include "string.h"

extern void gdt_flush(uint32_t gdt_ptr_addr);
extern void idt_load(uint32_t idt_ptr_addr);

/* Assembly ISR stubs (CPU exceptions 0..31, IRQs 32..47, yield vector 48) */
extern void isr0(void);  extern void isr1(void);  extern void isr2(void);  extern void isr3(void);
extern void isr4(void);  extern void isr5(void);  extern void isr6(void);  extern void isr7(void);
extern void isr8(void);  extern void isr9(void);  extern void isr10(void); extern void isr11(void);
extern void isr12(void); extern void isr13(void); extern void isr14(void); extern void isr15(void);
extern void isr16(void); extern void isr17(void); extern void isr18(void); extern void isr19(void);
extern void isr20(void); extern void isr21(void); extern void isr22(void); extern void isr23(void);
extern void isr24(void); extern void isr25(void); extern void isr26(void); extern void isr27(void);
extern void isr28(void); extern void isr29(void); extern void isr30(void); extern void isr31(void);

extern void irq0(void);  extern void irq1(void);  extern void irq2(void);  extern void irq3(void);
extern void irq4(void);  extern void irq5(void);  extern void irq6(void);  extern void irq7(void);
extern void irq8(void);  extern void irq9(void);  extern void irq10(void); extern void irq11(void);
extern void irq12(void); extern void irq13(void); extern void irq14(void); extern void irq15(void);

extern void isr48(void);

static gdt_entry_t gdt[3];
static gdt_ptr_t   gp;

static idt_entry_t   idt[IDT_ENTRIES];
static idt_ptr_t     idtp;
static isr_handler_t interrupt_handlers[IDT_ENTRIES];

static void gdt_set_gate(int idx, uint32_t base, uint32_t limit, uint8_t access, uint8_t gran) {
    gdt[idx].base_low    = (uint16_t)(base & 0xFFFFU);
    gdt[idx].base_mid    = (uint8_t)((base >> 16) & 0xFFU);
    gdt[idx].base_high   = (uint8_t)((base >> 24) & 0xFFU);
    gdt[idx].limit_low   = (uint16_t)(limit & 0xFFFFU);
    gdt[idx].granularity = (uint8_t)(((limit >> 16) & 0x0FU) | (gran & 0xF0U));
    gdt[idx].access      = access;
}

static void gdt_init(void) {
    gp.limit = (uint16_t)(sizeof(gdt) - 1U);
    gp.base  = (uint32_t)&gdt;

    /* 0x00: Null descriptor */
    gdt_set_gate(0, 0U, 0U, 0x00U, 0x00U);
    /* 0x08: Flat 4 GB Ring-0 Code segment (RX) */
    gdt_set_gate(1, 0U, 0xFFFFFFFFU, 0x9AU, 0xCFU);
    /* 0x10: Flat 4 GB Ring-0 Data segment (RW) */
    gdt_set_gate(2, 0U, 0xFFFFFFFFU, 0x92U, 0xCFU);

    gdt_flush((uint32_t)&gp);
}

void idt_set_gate(uint8_t num, uint32_t base, uint16_t sel, uint8_t flags) {
    idt[num].base_low  = (uint16_t)(base & 0xFFFFU);
    idt[num].base_high = (uint16_t)((base >> 16) & 0xFFFFU);
    idt[num].selector  = sel;
    idt[num].zero      = 0U;
    idt[num].flags     = flags;
}

void register_interrupt_handler(uint8_t vector, isr_handler_t handler) {
    interrupt_handlers[vector] = handler;
}

void idt_init(void) {
    gdt_init();

    memset(idt, 0, sizeof(idt));
    memset(interrupt_handlers, 0, sizeof(interrupt_handlers));

    idtp.limit = (uint16_t)(sizeof(idt) - 1U);
    idtp.base  = (uint32_t)&idt;

Shafi:
/* CPU exceptions (vectors 0..31) */
    idt_set_gate(0,  (uint32_t)isr0,  KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(1,  (uint32_t)isr1,  KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(2,  (uint32_t)isr2,  KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(3,  (uint32_t)isr3,  KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(4,  (uint32_t)isr4,  KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(5,  (uint32_t)isr5,  KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(6,  (uint32_t)isr6,  KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(7,  (uint32_t)isr7,  KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(8,  (uint32_t)isr8,  KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(9,  (uint32_t)isr9,  KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(10, (uint32_t)isr10, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(11, (uint32_t)isr11, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(12, (uint32_t)isr12, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(13, (uint32_t)isr13, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(14, (uint32_t)isr14, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(15, (uint32_t)isr15, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(16, (uint32_t)isr16, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(17, (uint32_t)isr17, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(18, (uint32_t)isr18, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(19, (uint32_t)isr19, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(20, (uint32_t)isr20, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(21, (uint32_t)isr21, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(22, (uint32_t)isr22, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(23, (uint32_t)isr23, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(24, (uint32_t)isr24, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(25, (uint32_t)isr25, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(26, (uint32_t)isr26, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(27, (uint32_t)isr27, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(28, (uint32_t)isr28, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(29, (uint32_t)isr29, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(30, (uint32_t)isr30, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(31, (uint32_t)isr31, KERNEL_CS, IDT_FLAG_INT32);

    /* Remapped hardware IRQs (vectors 32..47) */
    idt_set_gate(32, (uint32_t)irq0,  KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(33, (uint32_t)irq1,  KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(34, (uint32_t)irq2,  KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(35, (uint32_t)irq3,  KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(36, (uint32_t)irq4,  KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(37, (uint32_t)irq5,  KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(38, (uint32_t)irq6,  KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(39, (uint32_t)irq7,  KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(40, (uint32_t)irq8,  KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(41, (uint32_t)irq9,  KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(42, (uint32_t)irq10, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(43, (uint32_t)irq11, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(44, (uint32_t)irq12, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(45, (uint32_t)irq13, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(46, (uint32_t)irq14, KERNEL_CS, IDT_FLAG_INT32);
    idt_set_gate(47, (uint32_t)irq15, KERNEL_CS, IDT_FLAG_INT32);

    /* Cooperative yield software interrupt gate (vector 48 / 0x30) */
    idt_set_gate(INT_YIELD_VECTOR, (uint32_t)isr48, KERNEL_CS, IDT_FLAG_INT32);

    idt_load((uint32_t)&idtp);
}

/* Central C entry called by irq_common_stub in interrupt.S; returns next ESP */
uint32_t interrupt_dispatch(uint32_t current_esp) {
    interrupt_frame_t* frame = (interrupt_frame_t*)current_esp;
    uint32_t vec = frame->int_no & 0xFFU;

    if (interrupt_handlers[vec] != NULL) {
        return interrupt_handlers[vec](frame, current_esp);
    }

Shafi:
/* Unhandled CPU exceptions (< 32) halt loudly instead of triple-faulting */
    if (vec < IRQ_BASE_VECTOR) {
        serial_puts("\n[PANIC] Unhandled CPU exception #");
        serial_put_dec(vec);
        serial_puts(" err=");
        serial_put_hex(frame->err_code);
        serial_puts(" eip=");
        serial_put_hex(frame->eip);
        serial_puts("\n");
        for (;;) {
            asm volatile ("cli; hlt");
        }
    }

    return current_esp;
}

idt.h : 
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
} attribute((packed)) gdt_entry_t;

typedef struct gdt_ptr {
    uint16_t limit;
    uint32_t base;
} attribute((packed)) gdt_ptr_t;

/* 8-byte 32-bit Interrupt Descriptor Table gate */
typedef struct idt_entry {
    uint16_t base_low;
    uint16_t selector;
    uint8_t  zero;
    uint8_t  flags;
    uint16_t base_high;
} attribute((packed)) idt_entry_t;

typedef struct idt_ptr {
    uint16_t limit;
    uint32_t base;
} attribute((packed)) idt_ptr_t;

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