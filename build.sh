#/bin/bash
export PREFIX="$HOME/osdev/cross"
export TARGET=i686-elf
export PATH="$PREFIX/bin:$PATH"


make all
