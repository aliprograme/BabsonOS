#!/bin/bash

export PREFIX="$HOME/osdev/cross"
export TARGET=i686-elf
export PATH="$PREFIX/bin:$PATH"

set -e

echo "[1] Building userspace..."
./build_user.sh

echo "[2] Rebuilding initrd..."

cd initrd
tar --format=ustar -cvf ../babson/boot/initrd.tar *
cd ..

echo "[3] Building kernel..."
make all

echo "[4] Done."