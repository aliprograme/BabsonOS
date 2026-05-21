INC_DIR = ./inc
SRC_DIR   = ./src

CC = i686-elf-gcc
LD = i686-elf-ld

LINKER      = linkerScript.ld
LDFLAGS = -T $(LINKER)
CFLAGS = -g -ffreestanding -nostdlib -nostartfiles -nodefaultlibs \
         -Wall -Wextra -O0 -I$(INC_DIR) -std=gnu99

all: clean kernel boot image

clean:
	rm -rf *.o

kernel:
	$(CC) $(CFLAGS) -c src/kernel.c -o kernel.o
	$(CC) $(CFLAGS) -c src/vga.c -o vga.o
	$(CC) $(CFLAGS) -c src/gdt/gdt.c -o gdt.o
	$(CC) $(CFLAGS) -c src/util.c -o util.o
	$(CC) $(CFLAGS) -c src/interrupts/idt.c -o idt.o
	$(CC) $(CFLAGS) -c src/timer.c -o timer.o
	$(CC) $(CFLAGS) -c src/stdlib/stdio.c -o stdio.o
	$(CC) $(CFLAGS) -c src/keyboard.c -o keyboard.o
	$(CC) $(CFLAGS) -c src/keyboardinput/input.c -o input.o
	$(CC) $(CFLAGS) -c src/shell.c -o shell.o
	$(CC) $(CFLAGS) -c src/memory.c -o memory.o
	$(CC) $(CFLAGS) -c src/kmalloc.c -o kmalloc.o
	$(CC) $(CFLAGS) -c src/tarfs.c -o tarfs.o
	$(CC) $(CFLAGS) -c src/task.c -o task.o
	$(CC) $(CFLAGS) -c src/exec.c -o exec.o



boot:
	nasm -f elf32 src/boot.asm -o boot.o
	nasm -f elf32 src/gdt/gdt.asm -o gdts.o
	nasm -f elf32 src/interrupts/idt.asm -o idts.o
	nasm -f elf32 src/interrupts/switch.asm -o switch.o
	nasm -f elf32 src/stdlib/div64.asm -o div64.o

image:
	$(LD) $(LDFLAGS) -o kernel \
	boot.o kernel.o vga.o gdt.o gdts.o util.o \
	idt.o idts.o switch.o timer.o stdio.o div64.o \
	keyboard.o input.o shell.o memory.o kmalloc.o tarfs.o task.o exec.o

	mv kernel babson/boot/kernel
	grub-mkrescue -o kernel.iso babson/
	rm *.o
	