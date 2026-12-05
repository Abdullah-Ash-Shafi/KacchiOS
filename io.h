/* io.h - Low-level I/O port operations */
#ifndef IO_H
#define IO_H

#include "types.h"

static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static inline void io_wait(void) {
    /* Writing to unused port 0x80 gives a ~1 microsecond I/O delay for legacy PIC/PIT */
    outb(0x80, 0x00);
}

static inline void irq_enable(void) {
    __asm__ volatile ("sti" : : : "memory");
}

static inline void irq_disable(void) {
    __asm__ volatile ("cli" : : : "memory");
}

static inline uint32_t irq_save(void) {
    uint32_t flags;
    __asm__ volatile ("pushfl; popl %0; cli" : "=r"(flags) : : "memory");
    return flags;
}

static inline void irq_restore(uint32_t flags) {
    __asm__ volatile ("pushl %0; popfl" : : "r"(flags) : "memory", "cc");
}

#endif