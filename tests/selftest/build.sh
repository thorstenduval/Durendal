#!/bin/sh
# Builds selftest.mod + selftest.mif (class id 0x01012345) with arm-none-eabi-gcc.
set -e
cd "$(dirname "$0")"
arm-none-eabi-gcc -marm -mcpu=arm926ej-s -O1 -ffreestanding -fno-pic -nostdlib -c selftest.c -o selftest.o
arm-none-eabi-ld -T link.ld -e AEEMod_Load selftest.o -o selftest.elf
arm-none-eabi-objcopy -O binary selftest.elf selftest.mod
python3 -I make_mif.py selftest.mif
