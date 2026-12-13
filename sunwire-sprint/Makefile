ARM_CC ?= clang
ARM_LD ?= arm-none-eabi-ld
ARM_OBJCOPY ?= arm-none-eabi-objcopy
PYTHON ?= python3
CFLAGS = --target=arm-none-eabi -mcpu=arm7tdmi -marm -O2 -ffreestanding -fno-builtin -fno-unwind-tables -Wall -Wextra

SunwireSprint.gba: build/game.o build/boot.o build/assets.o cart.ld header.py
	$(ARM_LD) -T cart.ld -o build/cart.elf build/boot.o build/game.o build/assets.o
	$(ARM_OBJCOPY) -O binary build/cart.elf build/cart.bin
	$(PYTHON) header.py build/cart.bin $@

build/%.o: %.c | build
	$(ARM_CC) $(CFLAGS) -c $< -o $@

build/%.o: %.s | build
	$(ARM_CC) --target=arm-none-eabi -mcpu=arm7tdmi -c $< -o $@

build/assets.o: build/art.stamp
build/art.stamp: art.py ../starline-courier/art.py | build
	$(PYTHON) art.py
	touch $@

build:
	mkdir -p build
