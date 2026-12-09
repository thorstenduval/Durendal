#!/bin/sh
# Builds ctltest.mod + ctltest.mif (class id 0x01012346) with arm-none-eabi-gcc.
set -e
cd "$(dirname "$0")"
arm-none-eabi-gcc -marm -mcpu=arm926ej-s -O1 -ffreestanding -fno-pic -nostdlib -c ctltest.c -o ctltest.o
arm-none-eabi-ld -T link.ld -e AEEMod_Load ctltest.o -o ctltest.elf
arm-none-eabi-objcopy -O binary ctltest.elf ctltest.mod
python3 -I make_mif.py ctltest.mif
mkdir -p ctltest && mv ctltest.mod ctltest/ctltest.mod
cp ctltest.mif ctltest/ctltest.bar   # applets need name.mif + name/name.mod + name/name.bar
