/*
 * interrupt.S - 32-bit x86 GDT/IDT loaders, ISR/IRQ stubs, and interrupt context switch
 *
 * Pure GNU Assembly (no C preprocessor macros; compiled directly with `as --32`).
 */
.section .text

.global gdt_flush
.global idt_load
.global irq_switch_from_boot

.extern interrupt_dispatch
.extern scheduler_post_switch

/* void gdt_flush(uint32_t gdt_ptr_addr) */
gdt_flush:
    movl 4(%esp), %eax
    lgdt (%eax)
    movw $0x10, %ax         /* KERNEL_DS = 0x10 */
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %fs
    movw %ax, %gs
    movw %ax, %ss
    ljmp $0x08, $.flush_cs  /* Far jump reloads %cs = KERNEL_CS (0x08) */
.flush_cs:
    ret

/* void idt_load(uint32_t idt_ptr_addr) */
idt_load:
    movl 4(%esp), %eax
    lidt (%eax)
    ret

/* Macro for exceptions/IRQs where CPU does NOT push an error code */
.macro ISR_NOERR num
.global isr\num
isr\num:
    pushl $0
    pushl $\num
    jmp irq_common_stub
.endm

/* Macro for exceptions where CPU ALREADY pushed an error code */
.macro ISR_ERR num
.global isr\num
isr\num:
    pushl $\num
    jmp irq_common_stub
.endm

/* Macro for hardware IRQs (irq0..irq15 mapped to IDT vectors 32..47) */
.macro IRQ_ENTRY irq_num, vec_num
.global irq\irq_num
irq\irq_num:
    pushl $0
    pushl $\vec_num
    jmp irq_common_stub
.endm

/* CPU Exceptions 0..31 */
ISR_NOERR 0
ISR_NOERR 1
ISR_NOERR 2
ISR_NOERR 3
ISR_NOERR 4
ISR_NOERR 5
ISR_NOERR 6
ISR_NOERR 7
ISR_ERR   8
ISR_NOERR 9
ISR_ERR   10
ISR_ERR   11
ISR_ERR   12
ISR_ERR   13
ISR_ERR   14
ISR_NOERR 15
ISR_NOERR 16
ISR_ERR   17
ISR_NOERR 18
ISR_NOERR 19
ISR_NOERR 20
ISR_ERR   21
ISR_NOERR 22
ISR_NOERR 23
ISR_NOERR 24
ISR_NOERR 25
ISR_NOERR 26
ISR_NOERR 27
ISR_NOERR 28
ISR_NOERR 29
ISR_NOERR 30
ISR_NOERR 31

/* Remapped PIC Hardware IRQs (32..47) */
IRQ_ENTRY 0,  32
IRQ_ENTRY 1,  33
IRQ_ENTRY 2,  34
IRQ_ENTRY 3,  35
IRQ_ENTRY 4,  36
IRQ_ENTRY 5,  37
IRQ_ENTRY 6,  38
IRQ_ENTRY 7,  39
IRQ_ENTRY 8,  40
IRQ_ENTRY 9,  41
IRQ_ENTRY 10, 42
IRQ_ENTRY 11, 43
IRQ_ENTRY 12, 44
IRQ_ENTRY 13, 45
IRQ_ENTRY 14, 46
IRQ_ENTRY 15, 47

/* Software trap vector 48 (0x30) for cooperative yield() */
ISR_NOERR 48

/*
 * Common interrupt entry/exit stub.
 * Saves all general-purpose and segment registers (forming interrupt_frame_t),
 * calls C interrupt_dispatch(current_esp) which returns next_esp in %eax,
 * switches %esp = %eax, restores the target frame, and returns via iret.
 */
irq_common_stub:
    pushal
    push %ds
    push %es
    push %fs
    push %gs

    movw $0x10, %ax         /* Ensure kernel data segments while in C handler */
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %fs
    movw %ax, %gs

    pushl %esp              /* Argument: current_esp */
    call interrupt_dispatch /* Returns next_esp in %eax */
    movl %eax, %esp         /* Switch stack to selected process (or stay) */
    call scheduler_post_switch /* Reclaim terminated PCBs/stacks safely off their stack */

    pop %gs
    pop %fs
    pop %es
    pop %ds
    popal
    addl $8, %esp           /* Discard int_no and err_code */
    iret                    /* Atomically restores EIP, CS, EFLAGS (incl. IF) */

/*
 * void irq_switch_from_boot(uint32_t* boot_esp_ptr, uint32_t first_esp)
 * Saves boot.S's context in interrupt_frame_t layout at *boot_esp_ptr, then
 * switches directly to first_esp via iret.
 */
irq_switch_from_boot:
    movl 4(%esp), %ecx      /* %ecx = boot_esp_ptr */
    movl 8(%esp), %edx      /* %edx = first_esp */
    popl %eax               /* %eax = return EIP back to scheduler_start() */

    pushfl
    push %cs
    pushl %eax
    pushl $0                /* err_code */
    pushl $0                /* int_no */
    pushal
    push %ds
    push %es
    push %fs
    push %gs

    movl %esp, (%ecx)       /* *boot_esp_ptr = saved boot interrupt frame */
    movl %edx, %esp         /* Switch to first process stack */

    pop %gs
    pop %fs
    pop %es
    pop %ds
    popal
    addl $8, %esp
    iret
