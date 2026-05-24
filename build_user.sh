#!/bin/bash

set -e

USER_CC=i686-elf-gcc
USER_LD=i686-elf-ld
NASM=nasm

CFLAGS="-ffreestanding -nostdlib -Wall -Wextra -O0 -I./user/include -m32"

mkdir -p user/build
mkdir -p initrd/bin

echo "[USER] Building CRT..."

$NASM -f elf32 user/crt/crt0.asm -o user/build/crt0.o

echo "[USER] Building libc..."

$NASM -f elf32 user/libc/syscall.asm -o user/build/syscall.o

$USER_CC $CFLAGS -c user/libc/stdio.c -o user/build/stdio.o

echo "[USER] Building hello program..."

$USER_CC $CFLAGS -c user/programs/hello/hello.c -o user/build/hello.o

echo "[USER] Linking hello.bin..."

$USER_LD -T user/linker.ld \
    -o initrd/hello \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/hello.o

echo "[USER] Done."