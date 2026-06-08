# =========================
# DIRECTORIES
# =========================
INC_DIR = ./kernel/inc
SRC_DIR = ./kernel/src
DRIVERS_DIR = ./kernel/drivers
NET_DIR = ./kernel/networking
BUILD_DIR = ./build
USER_DIR = ./user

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
task.o \
sync.o \
exec.o \
rtc.o \
vfs.o dev.o syscall.o \
pipe.o ramdisk.o keyboard_buffer.o \
ata.o block.o ext2.o ext2_vfs.o fat32.o \
sys_mount.o mbr.o pci.o e1000.o \
udp.o tcp.o ksocket.o dns.o \
ethernet.o arp.o ipv4.o icmp.o \
serial.o framebuffer.o console.o font8x16.o gfx.o kping.o gfx_extended.o

# =========================
# DEFAULT TARGET
# =========================
all: clean kernel boot link image disk_image copy_programs

# =========================
# CLEAN
# =========================
clean:
	rm -rf *.o kernel.iso $(BUILD_DIR) $(USER_DIR)/*.o
# 	rm -rf *.o kernel.iso $(BUILD_DIR) disk.img $(USER_DIR)/*.o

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
	$(CC) $(CFLAGS) -c $(SRC_DIR)/sync.c -o sync.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/exec.c -o exec.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/rtc.c -o rtc.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/vfs.c -o vfs.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/dev.c -o dev.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/interrupts/syscall.c -o syscall.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/pipe.c -o pipe.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/ramdisk.c -o ramdisk.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/keyboard_buffer.c -o keyboard_buffer.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/ata.c -o ata.o
# 	$(CC) $(CFLAGS) -c $(SRC_DIR)/fat16.c -o fat16.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/block.c -o block.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/ext2.c -o ext2.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/ext2_vfs.c -o ext2_vfs.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/fat32.c -o fat32.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/sys_mount.c -o sys_mount.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/mbr.c -o mbr.o
	$(CC) $(CFLAGS) -c $(DRIVERS_DIR)/pci.c -o pci.o
	$(CC) $(CFLAGS) -c $(DRIVERS_DIR)/e1000.c -o e1000.o
	$(CC) $(CFLAGS) -c $(NET_DIR)/ethernet.c -o ethernet.o
	$(CC) $(CFLAGS) -c $(NET_DIR)/arp.c -o arp.o
	$(CC) $(CFLAGS) -c $(NET_DIR)/ipv4.c -o ipv4.o
	$(CC) $(CFLAGS) -c $(NET_DIR)/icmp.c -o icmp.o
	$(CC) $(CFLAGS) -c $(NET_DIR)/udp.c -o udp.o
	$(CC) $(CFLAGS) -c $(NET_DIR)/tcp.c -o tcp.o
	$(CC) $(CFLAGS) -c $(NET_DIR)/ksocket.c -o ksocket.o
	$(CC) $(CFLAGS) -c $(NET_DIR)/dns.c -o dns.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/serial.c -o serial.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/framebuffer.c -o framebuffer.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/console.c -o console.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/font8x16.c -o font8x16.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/gfx.c -o gfx.o
	$(CC) $(CFLAGS) -c $(NET_DIR)/kping.c -o kping.o
	$(CC) $(CFLAGS) -c $(SRC_DIR)/gfx_extended.c -o gfx_extended.o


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
	rm -f *.o

# =========================
# DISK IMAGE (FAT16)
# =========================
disk_image:
	@echo "Creating 30MB raw disk image..."
# 	dd if=/dev/zero of=disk.img bs=1M count=30
# 	@echo "Formatting EXT2 filesystem..."
# 	mkfs.ext2 -F disk.img

# =========================
# COPY PROGRAMS INTO DISK
# =========================
copy_programs: disk_image
	@echo "Mounting disk image..."
# 	mkdir -p ./mnt
# 	sudo mount -o loop disk.img ./mnt

# 	@echo "Copying user programs..."
# 	sudo cp ./initrd/shell ./mnt/shell.bin
# 	sudo cp ./initrd/ls ./mnt/ls.bin
# 	sudo cp ./initrd/echo ./mnt/echo.bin
# 	sudo cp ./initrd/grep ./mnt/grep.bin
# 	sudo cp ./initrd/help ./mnt/help.bin
# 	sudo cp ./initrd/init ./mnt/init.bin

# 	@echo "Unmounting safely..."
# 	sudo umount ./mnt
# 	rm -rf ./mnt

# 	@echo "Disk ready."

# copy_programs: disk_image
# 	@echo "Copying files into FAT image (no mount)..."

# 	mcopy -i disk.img ./initrd/shell ::/shell.bin
# 	mcopy -i disk.img ./initrd/ls ::/ls.bin
# 	mcopy -i disk.img ./initrd/echo ::/echo.bin
# 	mcopy -i disk.img ./initrd/grep ::/grep.bin
# 	mcopy -i disk.img ./initrd/help ::/help.bin
# 	mcopy -i disk.img ./initrd/init ::/init.bin

# 	@echo "Done."

# =========================
# RUN
# =========================
run:
	qemu-system-i386 \
    -cdrom kernel.iso \
    -drive file=disk.img,format=raw,if=ide \
    -device e1000,netdev=net0 \
    -netdev tap,id=net0,ifname=tap0,script=no,downscript=no \
    -boot order=d -serial stdio

.PHONY: all clean boot kernel link image prepare disk_image copy_programs runge prepare disk_image copy_programs run