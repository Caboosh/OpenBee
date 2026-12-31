#!/bin/sh
# Needs gcc-arm-none-eabi. Output: openbee-vrx.hex, for the SpeedyBee updater.
set -e
cd "$(dirname "$0")"
arm-none-eabi-gcc -mcpu=cortex-m4 -mthumb -Os -Wall -Wextra -ffreestanding -fno-builtin -nostdlib -T link.ld main.c -lgcc -o openbee-vrx.elf
arm-none-eabi-size openbee-vrx.elf
arm-none-eabi-objcopy -O binary openbee-vrx.elf openbee-vrx.bin
arm-none-eabi-objcopy -O ihex openbee-vrx.elf openbee-vrx.hex
