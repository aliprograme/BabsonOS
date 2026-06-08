#!/bin/bash
set -e

USER_CC=i686-elf-gcc
USER_LD=i686-elf-ld
NASM=nasm

CFLAGS="-ffreestanding -nostdlib -Wall -Wextra -O0 -I./user/include -I./user/mbedtls/include -m32"

mkdir -p user/build
mkdir -p initrd

echo "[USER] Building mbedTLS..."
MBEDTLS_SRCS="aes.c asn1parse.c asn1write.c bignum.c cipher.c cipher_wrap.c \
              constant_time.c ctr_drbg.c entropy.c entropy_poll.c error.c gcm.c \
              md.c md5.c oid.c pk.c pk_wrap.c pkparse.c platform.c platform_util.c \
              rsa.c rsa_internal.c sha256.c sha512.c \
              ecp.c ecp_curves.c ecdh.c ecdsa.c \
              ssl_cli.c ssl_ciphersuites.c ssl_msg.c ssl_tls.c \
              x509.c x509_crt.c"

for src in $MBEDTLS_SRCS; do
    echo "  Compiling mbedtls/library/$src..."
    $USER_CC $CFLAGS -c user/mbedtls/library/$src -o user/build/mbedtls_$src.o
done

echo "  Compiling user/mbedtls_glue.c..."
$USER_CC $CFLAGS -c user/mbedtls_glue.c -o user/build/mbedtls_glue.o

echo "[USER] Building CRT..."
$NASM -f elf32 user/crt/crt0.asm -o user/build/crt0.o

echo "[USER] Building libc assembler routines..."
# Note: Assembly wrapper files with basic traps are position independent by nature
$NASM -f elf32 user/libc/syscall.asm -o user/build/syscall.o

echo "[USER] Building libc static objects..."
$USER_CC $CFLAGS -c user/libc/stdio.c -o user/build/stdio.o
$USER_CC $CFLAGS -c user/libc/string.c -o user/build/string.o
$USER_CC $CFLAGS -c user/libc/malloc.c -o user/build/malloc.o
$USER_CC $CFLAGS -c user/libc/stdlib.c -o user/build/stdlib.o

echo "[USER] Building libc dynamic shared objects..."
$USER_CC $CFLAGS -fPIC -c user/libc/stdio.c -o user/build/stdio_s.o
$USER_CC $CFLAGS -fPIC -c user/libc/string.c -o user/build/string_s.o
$USER_CC $CFLAGS -fPIC -c user/libc/malloc.c -o user/build/malloc_s.o
$USER_CC $CFLAGS -fPIC -c user/libc/stdlib.c -o user/build/stdlib_s.o

echo "[USER] Linking libc.so..."
# We add syscall.o here so libc.so internal files (malloc, stdio) can resolve their system traps
$USER_LD -shared -o initrd/libc.so \
    user/build/stdio_s.o \
    user/build/string_s.o \
    user/build/malloc_s.o \
    user/build/stdlib_s.o \
    user/build/syscall.o

echo "[USER] Building ld-babson..."
$NASM -f elf32 user/libc/ld-start.asm -o user/build/ld-start.o
$USER_CC $CFLAGS -fPIC -c user/libc/ld-babson.c -o user/build/ld-babson.o

# Keeping ld-babson isolated and pure
$USER_LD -T user/ld.linker.ld --entry ld_start -o initrd/ld-babson.so \
    user/build/ld-start.o \
    user/build/ld-babson.o

# ---------------- INIT ----------------
echo "[USER] Building INIT..."
$USER_CC $CFLAGS -c user/programs/init.c -o user/build/init.o

echo "[USER] Linking INIT..."
$USER_LD -T user/linker.ld \
    -o initrd/init \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/init.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o

# ---------------- HELP ----------------
echo "[USER] Building HELP..."
$USER_CC $CFLAGS -c user/programs/help.c -o user/build/help.o

echo "[USER] Linking HELP..."
$USER_LD -T user/linker.ld \
    -o initrd/help \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/help.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o

# ---------------- SHELL ----------------
echo "[USER] Building SHELL..."
$USER_CC $CFLAGS -c user/programs/shell.c -o user/build/shell.o

echo "[USER] Linking SHELL..."
$USER_LD -T user/linker.ld \
    -o initrd/shell \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/shell.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o

# ---------------- DRAW ----------------
echo "[USER] Building DRAW..."
$USER_CC $CFLAGS -c user/programs/draw.c -o user/build/draw.o

echo "[USER] Linking DRAW..."
$USER_LD -T user/linker.ld \
    -o initrd/draw \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/draw.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o

# ---------------- LS ----------------
echo "[USER] Building LS..."
$USER_CC $CFLAGS -c user/programs/ls.c -o user/build/ls.o

echo "[USER] Linking LS..."
$USER_LD -T user/linker.ld \
    -o initrd/ls \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/ls.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o

# ---------------- CAT ----------------
echo "[USER] Building CAT..."
$USER_CC $CFLAGS -c user/programs/cat.c -o user/build/cat.o

echo "[USER] Linking CAT..."
$USER_LD -T user/linker.ld \
    -o initrd/cat \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/cat.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o

# ---------------- ECHO ----------------
echo "[USER] Building echo..."
$USER_CC $CFLAGS -c user/programs/echo.c -o user/build/echo.o

echo "[USER] Linking echo..."
$USER_LD -T user/linker.ld \
    -o initrd/echo \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/echo.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o

# ---------------- GREP ----------------
echo "[USER] Building GREP..."
$USER_CC $CFLAGS -c user/programs/grep.c -o user/build/grep.o

echo "[USER] Linking GREP..."
$USER_LD -T user/linker.ld \
    -o initrd/grep \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/grep.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o

# ---------------- TEST ----------------
echo "[USER] Building TEST..."
$USER_CC $CFLAGS -c user/programs/test.c -o user/build/test.o

echo "[USER] Linking TEST..."
$USER_LD -T user/linker.ld \
    -o initrd/test \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/test.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o

# ---------------- MOUNT ----------------
echo "[USER] Building MOUNT..."
$USER_CC $CFLAGS -c user/programs/mount.c -o user/build/mount.o

echo "[USER] Linking MOUNT..."
$USER_LD -T user/linker.ld \
    -o initrd/mount \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/mount.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o

# ---------------- MKDIR ----------------
echo "[USER] Building MKDIR..."
$USER_CC $CFLAGS -c user/programs/mkdir.c -o user/build/mkdir.o

echo "[USER] Linking MKDIR..."
$USER_LD -T user/linker.ld \
    -o initrd/mkdir \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/mkdir.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o

# ---------------- TOUCH ----------------
echo "[USER] Building TOUCH..."
$USER_CC $CFLAGS -c user/programs/touch.c -o user/build/touch.o

echo "[USER] Linking TOUCH..."
$USER_LD -T user/linker.ld \
    -o initrd/touch \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/touch.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o
    
# ---------------- FDISK ----------------
echo "[USER] Building FDISK..."
$USER_CC $CFLAGS -c user/programs/fdisk.c -o user/build/fdisk.o

echo "[USER] Linking FDISK..."
$USER_LD -T user/linker.ld \
    -o initrd/fdisk \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/fdisk.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o

# ---------------- MKFS ----------------
echo "[USER] Building MKFS..."
$USER_CC $CFLAGS -c user/programs/mkfs.c -o user/build/mkfs.o

echo "[USER] Linking MKFS..."
$USER_LD -T user/linker.ld \
    -o initrd/mkfs \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/mkfs.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o

# ---------------- CP ----------------
echo "[USER] Building CP..."
$USER_CC $CFLAGS -c user/programs/cp.c -o user/build/cp.o

echo "[USER] Linking CP..."
$USER_LD -T user/linker.ld \
    -o initrd/cp \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/cp.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o

# ---------------- FETCH ----------------
echo "[USER] Building FETCH..."
$USER_CC $CFLAGS -c user/programs/fetch.c -o user/build/fetch.o

echo "[USER] Linking FETCH..."
$USER_LD -T user/linker.ld \
    -o initrd/fetch \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/fetch.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o

# ---------------- FETCH1 ----------------
echo "[USER] Building FETCH1..."
$USER_CC $CFLAGS -c user/programs/fetch1.c -o user/build/fetch1.o

echo "[USER] Linking FETCH1..."
$USER_LD -T user/linker.ld \
    -o initrd/fetch1 \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/fetch1.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o

# ---------------- GRUB-INSTALL ----------------
echo "[USER] Building GRUB-INSTALL..."
$USER_CC $CFLAGS -c user/programs/grub-install.c -o user/build/grub-install.o

echo "[USER] Linking GRUB-INSTALL..."
$USER_LD -T user/linker.ld \
    -o initrd/grub-install \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/grub-install.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o

# ---------------- PING ----------------
echo "[USER] Building PING..."
$USER_CC $CFLAGS -c user/programs/ping.c -o user/build/ping.o

echo "[USER] Linking PING..."
$USER_LD -T user/linker.ld \
    -o initrd/ping \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/ping.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o

# ---------------- TEST_PRINTF ----------------
echo "[USER] Building TESTP..."
$USER_CC $CFLAGS -c user/programs/test_printf.c -o user/build/test_printf.o

echo "[USER] Linking TESTP..."
$USER_LD -T user/linker.ld \
    -o initrd/tpf \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/test_printf.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o

# ---------------- DESKTOP ----------------
echo "[USER] Building DESKTOP..."
$USER_CC $CFLAGS -c user/programs/desktop.c -o user/build/desktop.o

echo "[USER] Linking DESKTOP..."
$USER_LD -T user/linker.ld \
    -o initrd/desktop \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/desktop.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o

# ---------------- BROWSER ----------------
echo "[USER] Building BROWSER..."
$USER_CC $CFLAGS -c user/programs/browser.c -o user/build/browser.o

echo "[USER] Linking BROWSER..."
MBEDTLS_OBJS="user/build/mbedtls_glue.o"
for src in $MBEDTLS_SRCS; do
    MBEDTLS_OBJS="$MBEDTLS_OBJS user/build/mbedtls_$src.o"
done

LIBGCC=$($USER_CC -print-libgcc-file-name)

$USER_LD -T user/linker.ld \
    -o initrd/browser \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/browser.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o \
    $MBEDTLS_OBJS \
    $LIBGCC

# ---------------- CURL ----------------
echo "[USER] Building CURL..."
$USER_CC $CFLAGS -c user/programs/curl.c -o user/build/curl.o

echo "[USER] Linking CURL..."
MBEDTLS_OBJS="user/build/mbedtls_glue.o"
for src in $MBEDTLS_SRCS; do
    MBEDTLS_OBJS="$MBEDTLS_OBJS user/build/mbedtls_$src.o"
done

LIBGCC=$($USER_CC -print-libgcc-file-name)

$USER_LD -T user/linker.ld \
    -o initrd/curl \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/curl.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o \
    $MBEDTLS_OBJS \
    $LIBGCC

# ---------------- BPM ----------------
echo "[USER] Building BPM..."
$USER_CC $CFLAGS -c user/programs/bpm.c -o user/build/bpm.o

echo "[USER] Linking BPM..."
$USER_LD -T user/linker.ld \
    -o initrd/bpm \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/bpm.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o

# ---------------- TEST_MALLOC ----------------
echo "[USER] Building TEST_MALLOC..."
$USER_CC $CFLAGS -c user/programs/test_malloc.c -o user/build/test_malloc.o

echo "[USER] Linking TEST_MALLOC..."
$USER_LD -T user/linker.ld \
    -o initrd/test_malloc \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/test_malloc.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o

# ---------------- TEST_DYNAMIC ----------------
echo "[USER] Building TEST_DYNAMIC..."
$USER_CC $CFLAGS -c user/programs/test_dynamic.c -o user/build/test_dynamic.o

echo "[USER] Linking TEST_DYNAMIC..."
# We explicitly include user/build/syscall.o here so that crt0.o's direct
# reference to sys_exit is satisfied at static-link time.
$USER_LD -dynamic-linker /tarfs/ld-babson.so \
    -o initrd/test_dyn \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/test_dynamic.o \
    -Linitrd -lc
    
# ---------------- TEST_THREAD ----------------
echo "[USER] Building TEST_THREAD..."
$USER_CC $CFLAGS -c user/programs/test_thread.c -o user/build/test_thread.o

echo "[USER] Linking TEST_THREAD..."
$USER_LD -T user/linker.ld \
    -o initrd/test_thread \
    user/build/crt0.o \
    user/build/syscall.o \
    user/build/stdio.o \
    user/build/test_thread.o \
    user/build/string.o \
    user/build/malloc.o \
    user/build/stdlib.o

echo "[USER] Done."