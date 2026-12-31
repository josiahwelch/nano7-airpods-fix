# needs clang + llvm's ld.lld, and: pip install -r requirements.txt
CLANG   ?= clang
LLD     ?= ld.lld
PYTHON  ?= python3
VERSION ?= 1
CFLAGS  := --target=armv7-none-eabi -mcpu=cortex-a8 -mthumb -mfloat-abi=soft -mno-movt \
           -fno-pic -ffreestanding -fno-builtin -fno-unwind-tables -Os -Wall -Wextra

# volume the headphones get set to, 0-127
quiet  := 64
normal := 95
loud   := 127
KINDS  := quiet normal loud curved

# curved follows the ipod's volume. the number is only used if it can't read that
curved := 64 -DCURVE

all: $(KINDS:%=%/resident.hbapp)

%/resident.hbapp: src/airpods_fix.c src/link.ld tools/pack.py Makefile
	mkdir -p build $*
	$(CLANG) $(CFLAGS) -DSTART_VOLUME=$($*) -c src/airpods_fix.c -o build/$*.o
	$(LLD) --emit-relocs --build-id=none -T src/link.ld build/$*.o -o build/$*.elf
	$(PYTHON) tools/pack.py build/$*.elf $@ $(VERSION)

test: all
	$(PYTHON) tools/test.py quiet/resident.hbapp $(quiet)
	$(PYTHON) tools/test.py normal/resident.hbapp $(normal)
	$(PYTHON) tools/test.py loud/resident.hbapp $(loud)
	$(PYTHON) tools/test.py curved/resident.hbapp curve

clean:
	rm -rf build

.PHONY: all test clean
