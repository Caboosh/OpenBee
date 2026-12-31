#!/bin/sh
# Needs gcc-arm-none-eabi. Output: custom-vrx.hex, for the SpeedyBee updater.
set -e
cd "$(dirname "$0")"
arm-none-eabi-gcc -mcpu=cortex-m4 -mthumb -Os -Wall -Wextra -ffreestanding -fno-builtin -nostdlib -T link.ld main.c -lgcc -o custom-vrx.elf
arm-none-eabi-size custom-vrx.elf
arm-none-eabi-objcopy -O binary custom-vrx.elf custom-vrx.bin
arm-none-eabi-objcopy -O ihex custom-vrx.elf custom-vrx.hex
