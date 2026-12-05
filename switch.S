/*
 * switch.S - 32-bit x86 cooperative context switch (cdecl ABI)
 *
 * Signature:
 *   void context_switch(uint32_t* old_esp, uint32_t new_esp);
 *
 * Stack layout on entry to context_switch:
 *   8(%esp) -> new_esp (saved stack pointer of the next process)
 *   4(%esp) -> old_esp (address where current %esp will be stored)
 *   0(%esp) -> return address in caller (saved %eip)
 *
 * Stack layout after pushing callee-saved registers:
 *  +16(%esp) -> return address (saved %eip)
 *  +12(%esp) -> saved %ebp
 *   +8(%esp) -> saved %ebx
 *   +4(%esp) -> saved %esi
 *    0(%esp) -> saved %edi   <-- saved into *old_esp
 */
.section .text
.global context_switch

context_switch:
    movl 4(%esp), %eax      /* %eax = old_esp */
    movl 8(%esp), %edx      /* %edx = new_esp */

    pushl %ebp              /* save callee-saved registers on current stack */
    pushl %ebx
    pushl %esi
    pushl %edi

    movl %esp, (%eax)       /* *old_esp = current stack pointer */
    movl %edx, %esp         /* switch stack to next process */

    popl %edi               /* restore callee-saved registers from new stack */
    popl %esi
    popl %ebx
    popl %ebp

    ret                     /* pop saved %eip and resume target process */
