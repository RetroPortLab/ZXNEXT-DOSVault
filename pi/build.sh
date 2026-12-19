#!/bin/bash
# Builds the Pi link test program (pilink.c) for the Next's Pi Zero, as a
# static Linux program for AlpineNext / NextPi, into
# sdcard/nextdosvault/pilink.bin.  The core's firmware types it into
# the Pi's console from there (fw/pi.c).  Needs clang, ld.lld, llvm-objcopy.
set -e
cd "$(dirname "$0")"
mkdir -p build
# (0.53: hard float, for Fade to Black's 3D maths: game/fadeblack/geo_pi.h)
CF="-mcpu=arm1176jzf-s -mfpu=vfp -mfloat-abi=hard -marm -O2 -ffreestanding -fno-builtin -nostdlib -fno-pic -Wall -Wno-unused-function"
if [ "$1" = test ]; then        # (pi/geotest.c: the 3D maths alone, for qemu-arm)
	clang --target=armv6-linux-gnueabihf $CF -c geotest.c -o build/geotest.o
	ld.lld -static -e _start --gc-sections build/geotest.o -o build/geotest
	exit 0
fi
clang --target=armv6-linux-gnueabihf $CF -c pilink.c -o build/pilink.o
ld.lld -static -e _start --gc-sections build/pilink.o -o build/pilink.elf
llvm-objcopy --strip-all build/pilink.elf ../sdcard/nextdosvault/pilink.bin
echo "pilink.bin: $(wc -c < ../sdcard/nextdosvault/pilink.bin) bytes"
