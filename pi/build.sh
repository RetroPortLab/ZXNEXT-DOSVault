#!/bin/bash
# Builds the Pi link test program (pilink.c) for the Next's Pi Zero, as a
# static Linux program for AlpineNext / NextPi, into
# sdcard/machines/nextdosvault/pilink.bin.  The core's firmware types it into
# the Pi's console from there (fw/pi.c).  Needs clang, ld.lld, llvm-objcopy.
set -e
cd "$(dirname "$0")"
mkdir -p build
CF="-mcpu=arm1176jzf-s -mfloat-abi=soft -marm -O2 -ffreestanding -fno-builtin -nostdlib -fno-pic -Wall"
clang --target=armv6-linux-gnueabi $CF -c pilink.c -o build/pilink.o
ld.lld -static -e _start --gc-sections build/pilink.o -o build/pilink.elf
llvm-objcopy --strip-all build/pilink.elf ../sdcard/machines/nextdosvault/pilink.bin
echo "pilink.bin: $(wc -c < ../sdcard/machines/nextdosvault/pilink.bin) bytes"
