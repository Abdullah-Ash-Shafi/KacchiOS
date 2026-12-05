# Makefile for kacchiOS
UNAME_S := $(shell uname -s)

ifeq ($(UNAME_S),Darwin)
    CC = i686-elf-gcc
    LD = i686-elf-ld
    AS = i686-elf-as
    CFLAGS = -ffreestanding -O2 -Wall -Wextra -nostdinc \
             -fno-builtin -fno-stack-protector -I.
    ASFLAGS =
    LDFLAGS =
else
    CC = gcc
    LD = ld
    AS = as
    CFLAGS = -m32 -ffreestanding -O2 -Wall -Wextra -nostdinc \
             -fno-builtin -fno-stack-protector -I.
    ASFLAGS = --32
    LDFLAGS = -m elf_i386
endif

QEMU = qemu-system-i386

OBJS = boot.o kernel.o serial.o string.o memory.o process.o \
       scheduler.o switch.o idt.o interrupt.o pic.o timer.o

all: kernel.elf

kernel.elf: $(OBJS)
	$(LD) $(LDFLAGS) -T link.ld -o $@ $^

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

%.o: %.S
	$(AS) $(ASFLAGS) $< -o $@

run: kernel.elf
	$(QEMU) -kernel kernel.elf -m 64M -serial stdio -display none

run-vga: kernel.elf
	$(QEMU) -kernel kernel.elf -m 64M -serial mon:stdio

debug: kernel.elf
	$(QEMU) -kernel kernel.elf -m 64M -serial stdio -display none -s -S &
	@echo "Waiting for GDB connection on port 1234..."
	@echo "In another terminal run: gdb -ex 'target remote localhost:1234' -ex 'symbol-file kernel.elf'"

clean:
	rm -f *.o kernel.elf

.PHONY: all run run-vga debug clean