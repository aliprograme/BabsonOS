#!/bin/bash

export PREFIX="$HOME/osdev/cross"
export TARGET=i686-elf
export PATH="$PREFIX/bin:$PATH"

set -e

echo "[1] Building userspace..."
./build_user.sh

echo "[2] Rebuilding initrd..."

# 1. Clean up any leftover assets in the source directory
rm -rf initrd/boot
rm -f initrd/kernel_install initrd/initrd_install.tar initrd/boot.img initrd/core.img initrd/grub.cfg

# 2. Build the main initrd.tar from current programs
cd initrd
tar --format=ustar -cvf ../babson/boot/initrd.tar *
cd ..

# 3. Create a temporary folder to bundle installation assets WITH the initrd
mkdir -p temp_initrd
cp babson/boot/initrd.tar temp_initrd/initrd_install.tar
cp core.img temp_initrd/core.img
cp /usr/lib/grub/i386-pc/boot.img temp_initrd/boot.img
cp babson/boot/kernel temp_initrd/kernel_install
cp babson/boot/grub/grub.cfg temp_initrd/grub.cfg

# 4. Append assets to the tarball
cd temp_initrd
tar --format=ustar -rvf ../babson/boot/initrd.tar *
cd ..
rm -rf temp_initrd

echo "[3] Building kernel..."
make all

echo "[4] Done."