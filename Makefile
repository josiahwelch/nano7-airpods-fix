# needs clang + llvm's ld.lld, and: pip install -r requirements.txt
CLANG   ?= clang
LLD     ?= ld.lld
PYTHON  ?= python3
VERSION ?= 1
CFLAGS  := --target=armv7-none-eabi -mcpu=cortex-a8 -mthumb -mfloat-abi=soft -mno-movt \
           -fno-pic -ffreestanding -fno-builtin -fno-unwind-tables -Os -Wall -Wextra

Library/resident.hbapp: src/airpods_fix.c src/link.ld tools/pack.py
	mkdir -p build Library
	$(CLANG) $(CFLAGS) -c src/airpods_fix.c -o build/airpods_fix.o
	$(LLD) --emit-relocs --build-id=none -T src/link.ld build/airpods_fix.o -o build/airpods_fix.elf
	$(PYTHON) tools/pack.py build/airpods_fix.elf $@ $(VERSION)

test: Library/resident.hbapp
	$(PYTHON) tools/test.py

clean:
	rm -rf build

.PHONY: test clean
