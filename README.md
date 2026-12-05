# kacchiOS

A minimal, freestanding 32-bit x86 (`elf32-i386`) educational operating system designed to run baremetal inside QEMU. Starting from a Multiboot COM1 serial echo kernel, **kacchiOS** implements dynamic heap allocation, Process Control Block (PCB) lifecycle management, GDT/IDT interrupt handling, dual 8259A PIC remapping, a 100 Hz Programmable Interval Timer (PIT), and preemptive Round-Robin multitasking with `iret` context switching.

[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![Architecture](https://img.shields.io/badge/arch-i386%20(32--bit)-lightgrey.svg)](#architecture--subsystems)
[![Emulator](https://img.shields.io/badge/emulator-QEMU%20i386-teal.svg)](#quick-start)

---

## Features & Subsystems

### 1. Multiboot Bootstrap & Memory Layout (`boot.S`, `link.ld`)
- Multiboot header (`0x1BADB002`) loaded by QEMU at physical address `1M` (`0x00100000`).
- 16 KB static boot stack (`stack_bottom`..`stack_top`), zeroed `.bss` section (`__bss_start`..`__bss_end`), and 4 KB-aligned `__kernel_end` linker symbol marking the start of free physical RAM.

### 2. Dynamic Heap Memory Manager (`memory.h`, `memory.c`)
- Manages a contiguous **16 MB kernel heap** (`DEFAULT_HEAP_SIZE`) starting dynamically at `__kernel_end` inside QEMU's 64 MB RAM ceiling (`PHYS_RAM_END = 0x04000000`).
- **First-Fit** singly linked list allocator with `mem_block_t` inline headers (`16` bytes, magic `MEM_BLOCK_MAGIC = 0x4B4D454D`), **8-byte alignment**, block splitting, and two-way forward/backward coalescing.
- Defensive validation against `size == 0`, integer overflow, double-free, and out-of-bounds pointers (`kmalloc`, `kfree`, `mem_stats`, `mem_dump`).
- All heap operations are interrupt-safe via `irq_save()` / `irq_restore()`.

### 3. Process Manager (`process.h`, `process.c`)
- Doubly-safe singly linked PCB list (`process_t`, `28` bytes per PCB) paired with dynamically allocated **4096-byte** kernel stacks (`PROCESS_STACK_SIZE`).
- Supports four lifecycle states: `PROCESS_READY`, `PROCESS_CURRENT`, `PROCESS_BLOCKED`, and `PROCESS_TERMINATED`, plus `process_block()` and `process_unblock()`.
- Constructs 72-byte `iret`-compatible initial frames (`prepare_initial_stack()` with `EFLAGS = 0x00000202`, enabling `IF=1` on first launch) and defers stack/PCB reclamation (`process_cleanup_terminated()`) until after switching away from an exited task's stack.
- Critical list mutations and printing are guarded with `irq_save()` / `irq_restore()`.

### 4. Interrupt Infrastructure, PIC & 100 Hz PIT (`idt.h/.c`, `interrupt.S`, `pic.h/.c`, `timer.h/.c`, `io.h`)
- Installs a flat 3-entry Ring-0 GDT (`0x00` Null, `KERNEL_CS = 0x08`, `KERNEL_DS = 0x10`) via `gdt_flush()` (`lgdt` + far jump `ljmp`).
- Installs a 256-entry 32-bit IDT (`IDT_FLAG_INT32 = 0x8EU`) covering CPU exceptions (`0..31`), remapped hardware IRQs (`32..47`), and software yield vector `48` (`INT_YIELD_VECTOR`, `int $0x30`).
- Remaps the cascaded Master/Slave 8259A PICs (`0x20`/`0x21`, `0xA0`/`0xA1`) to vectors `32..47` (`pic_remap(32, 40)`) with explicit `pic_send_eoi()` signaling.
- Configures PIT Channel 0 (`0x40`/`0x43`) in Mode 3 square-wave mode (`0x36`) at **`100 Hz`** (`PIT_BASE_FREQ_HZ / TIMER_FREQ_HZ = 1193182 / 100 = 11931`) to fire `IRQ0` every `10 ms`.

### 5. Preemptive Round-Robin Scheduler & Unified `iret` Switch (`scheduler.h/.c`, `interrupt.S`, `switch.S`)
- Routes both hardware timer ticks (`IRQ0` -> vector `32`) and voluntary cooperative `yield()` calls (`int $0x30` -> vector `48`) through `irq_common_stub`, normalizing every context into a 68-byte `interrupt_frame_t`.
- `scheduler_schedule_from_isr()` saves the outgoing task's stack pointer, rotates circularly across `PROCESS_READY` tasks (skipping `PROCESS_BLOCKED` and `PROCESS_TERMINATED`), restores `boot_esp` if no runnable tasks remain, and resumes the selected frame via `iret`.
- `scheduler_post_switch()` reclaims terminated stacks/PCBs immediately after switching onto the incoming stack. (`switch.S` containing `context_switch()` is retained as the Part 3 cooperative reference.)

### 6. COM1 Serial Driver & Interactive Shell (`serial.h/.c`, `kernel.c`)
- Interrupt-safe COM1 UART (`0x3F8`, 38400 baud, 8N1) output and non-blocking `serial_try_getc()` input polling.
- Interactive `shell_process` running alongside background workers (`workerA`, `workerB`) supporting:
  - `ps` — print all tracked PCBs (`PID`, `state`, `esp`, `stack`, `size`, `entry`)
  - `mem` — print heap statistics (`free` and `used` bytes)
  - `ticks` — print elapsed PIT ticks (`timer_get_ticks()`) at `100 Hz`
  - `<any text>` — echo input back over serial

---

## Boot Sequence & Self-Tests (`kernel.c`)

On boot, `kmain()` executes the built-in verification pipeline before launching the interactive demo:

1. `serial_init()` — Initialize COM1 serial console (`0x3F8`).
2. `run_memory_tests()` — Runs **10 heap tests** (`Test 1–10`: initialization, alignment, isolation, First-Fit reuse, forward/backward/sandwich coalescing, overflow checks, and zero-leak recovery).
3. `run_process_tests()` — Runs **11 process tests** (`PTest 1–11`: PCB creation, unique PIDs, disjoint 4 KB stacks, linked-list ordering, inactive termination, `NULL` rejection, and simulated OOM leak resistance).
4. `run_interrupt_timer_tests()` — Initializes GDT/IDT, remaps PIC, starts 100 Hz PIT, enables interrupts (`irq_enable()`), and verifies tick progression (`ITest 1`).
5. `run_preemptive_tests()` — Runs **3 preemptive tests** (`Preempt Test 1–3`: verifies tight compute loops advance without `yield()`, verifies a `PROCESS_BLOCKED` task receives zero turns, and verifies zero heap leaks after task exit/cleanup).
6. Worker + shell demo — Spawns `workerA`, `workerB`, and `shell_process`, interleaves output via `scheduler_start()`, automatically reclaims exited workers, and opens the `kacchiOS>` prompt.

---

## Quick Start

### Prerequisites (Ubuntu / Debian)

```bash
sudo apt-get update
sudo apt-get install build-essential qemu-system-x86 gcc-multilib
```

### Build & Run

```bash
# Clean build (recommended whenever modifying header files)
make clean && make

# Run headless with COM1 serial on stdio (exit QEMU with Ctrl-A then X)
make run
```

### Makefile Targets

| Command | Description |
|---------|-------------|
| `make` or `make all` | Compile all 12 C/Assembly modules (`-m32 -ffreestanding -O2 -Wall -Wextra -nostdinc -fno-builtin -fno-stack-protector`) and link `kernel.elf` via `link.ld`. |
| `make run` | Boot `kernel.elf` in `qemu-system-i386` with `64M` RAM and COM1 serial attached to stdio (`-display none`). |
| `make run-vga` | Boot `kernel.elf` in QEMU with a VGA window and `mon:stdio`. |
| `make debug` | Start QEMU paused with a GDB stub on `localhost:1234` (`gdb -ex 'target remote localhost:1234' -ex 'symbol-file kernel.elf'`). |
| `make clean` | Remove compiled `*.o` objects and `kernel.elf`. |

> **Note:** Because `Makefile` compiles `%.S` directly with `as --32` and does not track header dependencies automatically, run `make clean && make` after changing any `.h` file.

---

## Interactive Shell Usage

Once self-tests finish and `workerA`/`workerB` complete, the shell prompt becomes active:

```text
kacchiOS> ps
[proc] Process list:
  PID=3 state=CURRENT esp=0x0010CF78 stack=0x0010C0C0 size=4096 entry=0x00100250
kacchiOS> mem
[mem] free=16773024 bytes, used=4128 bytes
kacchiOS> ticks
[timer] ticks=1973 (100 Hz)
kacchiOS> hello
You typed: hello
kacchiOS>
```

---

## Project Structure

```text
kacchiOS/
├── boot.S              # Multiboot header, 16 KB boot stack, .bss clear, kmain() entry
├── link.ld             # Linker script placing kernel at 1 MB and exporting __kernel_end
├── Makefile            # 32-bit freestanding GCC/AS/LD build and QEMU run/debug rules
├── types.h             # Fixed-width integers, size_t, and NULL
├── io.h                # Port inb/outb, io_wait, irq_enable/disable, irq_save/restore
├── string.h / .c       # Baremetal strlen, strcmp, strcpy, memset, memcpy
├── serial.h / .c       # COM1 (0x3F8) UART driver, non-blocking try_getc, hex/dec output
├── memory.h / .c       # First-Fit 16 MB heap allocator (kmalloc, kfree, splitting, coalescing)
├── process.h / .c      # PCB (process_t), 4 KB stacks, block/unblock, initial iret stack prep
├── idt.h / .c          # Flat GDT (0x08/0x10), 256-entry IDT, C interrupt_dispatch()
├── interrupt.S         # gdt_flush, idt_load, ISR/IRQ macros, irq_common_stub, irq_switch_from_boot
├── pic.h / .c          # Dual 8259A PIC ICW1..ICW4 remapping (32..47), masking, EOI
├── timer.h / .c        # PIT Channel 0 Mode 3 driver at 100 Hz and IRQ0 preemption hook
├── scheduler.h / .c    # Preemptive & int $0x30 Round-Robin scheduler and post-switch cleanup
├── switch.S            # Legacy Part 3 callee-saved context_switch() routine
├── kernel.c            # Self-test suites (memory, process, PIT/IRQ, preempt) + workers + shell
├── docs/               # Subsystem walkthrough guides in Markdown
├── project-report/     # Overleaf-ready LaTeX technical report and compiled main.pdf
├── LICENSE             # MIT License
└── README.md           # Project overview (this file)
```

---

## Documentation

Detailed explanations, architecture diagrams, and walkthroughs are included in the repository:

- [Memory Manager Guide](docs/01-memory-manager.md)
- [Process Manager Guide](docs/02-process-manager.md)
- [Scheduler & Context Switching Guide](docs/03-scheduler-context-switching.md)
- [PIT Timer & Preemptive Scheduling Guide](docs/04-pit-and-preemptive-scheduling.md)
- [Project Overview](docs/04-project-overview.md)
- [Full LaTeX Technical Report PDF](project-report/main.pdf) ([source](project-report/main.tex))

---

## Current Limitations

- **Equal Time Slices:** Fixed 10 ms (`100 Hz`) Round-Robin slices with no priority queues or aging.
- **Polling Shell:** `shell_process` yields in a loop on `serial_try_getc()` rather than sleeping on `IRQ4` (`COM1`) or running a `hlt` idle task.
- **Flat Ring-0 Physical Memory:** No x86 paging, Ring 3 user-mode separation, stack guard pages, or dynamic Multiboot memory-map parsing (`PHYS_RAM_END` assumes 64 MB).
- **Synchronization Scope:** Uniprocessor interrupt-masking critical sections (`irq_save`/`irq_restore`); no `sleep(ms)` timers, semaphores, or IPC primitives yet.

---

## License

This project is licensed under the MIT License — see [LICENSE](LICENSE) for details (`Copyright (c) 2025 Md Farhan Shakib`).
