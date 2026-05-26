# =========================
# DIRECTORIES
# =========================
INC_DIR = ./kernel/inc
SRC_DIR = ./kernel/src
BUILD_DIR = ./build

# =========================
# TOOLCHAIN
# =========================
CC = i686-elf-gcc
LD = i686-elf-ld
NASM = nasm

LINKER = kernel/linkerScript.ld

# =========================
# FLAGS
# =========================
CFLAGS = -g -ffreestanding -nostdlib -nostartfiles -nodefaultlibs \
         -Wall -Wextra -O0 -I$(INC_DIR) -std=gnu99

LDFLAGS = -T $(LINKER)

# =========================
# OBJECT FILES
# =========================
OBJS = \
boot.o \
kernel.o \
vga.o \
gdt.o gdts.o \
util.o \
idt.o idts.o \
timer.o \
stdio.o div64.o \
keyboard.o input.o \
shell.o \
memory.o kmalloc.o \
tarfs.o \
task.o exec.o \
rtc.o vfs.o dev.o syscall.o \
pipe.o ramdisk.o keyboard_buffer.o

# =========================
# DEFAULT TARGET
# =========================
all: clean kernel boot link image

# =========================
# CLEAN
# =========================
clean:
	rm -rf *.o kernel.iso $(BUILD_DIR)

# =========================
# CREATE BUILD DIR
# =========================
prepare:
	mkdir -p $(BUILD_DIR)

# =========================
# KERNEL (C FILES)
# =========================
kernel:
	$(CC) $(CFLAGS) -c $(SRC_DIR)/kernel.c -o kernel.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/vga.c -o vga.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/gdt/gdt.c -o gdt.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/util.c -o util.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/interrupts/idt.c -o idt.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/timer.c -o timer.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/stdlib/stdio.c -o stdio.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/keyboard.c -o keyboard.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/keyboardinput/input.c -o input.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/shell.c -o shell.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/memory.c -o memory.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/kmalloc.c -o kmalloc.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/tarfs.c -o tarfs.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/task.c -o task.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/exec.c -o exec.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/rtc.c -o rtc.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/vfs.c -o vfs.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/dev.c -o dev.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/interrupts/syscall.c -o syscall.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/pipe.c -o pipe.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/ramdisk.c -o ramdisk.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/keyboard_buffer.c -o keyboard_buffer.o
	
# =========================
# ASM (BOOT CODE)
# =========================
boot:
	$(NASM) -f elf32 $(SRC_DIR)/boot.asm -o boot.o
	$(NASM) -f elf32 $(SRC_DIR)/gdt/gdt.asm -o gdts.o
	$(NASM) -f elf32 $(SRC_DIR)/interrupts/idt.asm -o idts.o
	$(NASM) -f elf32 $(SRC_DIR)/stdlib/div64.asm -o div64.o

# =========================
# LINK KERNEL
# =========================
link: prepare
	$(LD) $(LDFLAGS) -o $(BUILD_DIR)/kernel $(OBJS)

# =========================
# BUILD ISO IMAGE
# =========================
image:
	cp $(BUILD_DIR)/kernel babson/boot/kernel
	grub-mkrescue -o kernel.iso babson/
	rm *.o

# =========================
# PHONY
# =========================
.PHONY: all clean boot kernel link image prepare
