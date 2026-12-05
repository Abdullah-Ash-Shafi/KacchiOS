/* pic.c - 8259 PIC initialization, remapping, masking, and EOI signaling */
#include "pic.h"
#include "io.h"
#include "idt.h"

#define ICW1_ICW4       0x01U
#define ICW1_INIT       0x10U
#define ICW4_8086       0x01U

void pic_remap(uint8_t offset1, uint8_t offset2) {
    /* Start initialization sequence in cascade mode (ICW1) */
    outb(PIC1_CMD, (uint8_t)(ICW1_INIT | ICW1_ICW4));
    io_wait();
    outb(PIC2_CMD, (uint8_t)(ICW1_INIT | ICW1_ICW4));
    io_wait();

    /* ICW2: Set vector base offsets (avoid CPU exceptions 0..31) */
    outb(PIC1_DATA, offset1);
    io_wait();
    outb(PIC2_DATA, offset2);
    io_wait();

    /* ICW3: Inform master that slave is wired to IRQ2 (bit 2 = 4), slave ID = 2 */
    outb(PIC1_DATA, 0x04U);
    io_wait();
    outb(PIC2_DATA, 0x02U);
    io_wait();

    /* ICW4: Select 8086/88 mode */
    outb(PIC1_DATA, ICW4_8086);
    io_wait();
    outb(PIC2_DATA, ICW4_8086);
    io_wait();

    /* Mask all IRQs until specific drivers unmask their lines */
    outb(PIC1_DATA, 0xFFU);
    outb(PIC2_DATA, 0xFFU);
}

void pic_init(void) {
    pic_remap((uint8_t)IRQ_BASE_VECTOR, (uint8_t)(IRQ_BASE_VECTOR + 8U));
}

void pic_send_eoi(uint8_t irq) {
    if (irq >= 8U) {
        outb(PIC2_CMD, PIC_EOI);
    }
    outb(PIC1_CMD, PIC_EOI);
}

void pic_set_mask(uint8_t irq) {
    uint16_t port = (irq < 8U) ? PIC1_DATA : PIC2_DATA;
    uint8_t line  = (uint8_t)(irq & 0x07U);
    uint8_t mask  = (uint8_t)(inb(port) | (1U << line));
    outb(port, mask);
}

void pic_clear_mask(uint8_t irq) {
    uint16_t port = (irq < 8U) ? PIC1_DATA : PIC2_DATA;
    uint8_t line  = (uint8_t)(irq & 0x07U);
    uint8_t mask  = (uint8_t)(inb(port) & ~(1U << line));
    outb(port, mask);
}
