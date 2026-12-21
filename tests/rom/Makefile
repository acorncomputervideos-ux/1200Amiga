# Regenerates testrom.inc and bootblock.inc from their sources (needs m68k-linux-gnu binutils).
AS      = m68k-linux-gnu-as
LD      = m68k-linux-gnu-ld
OBJCOPY = m68k-linux-gnu-objcopy

all: testrom.inc bootblock.inc

bootblock.inc: bootblock.s
	$(AS) -m68020 -o bootblock.o $<
	$(LD) -Ttext=0 -e _start -o bootblock.elf bootblock.o
	$(OBJCOPY) -O binary bootblock.elf bootblock.bin
	python3 -c "import sys; d=open('bootblock.bin','rb').read(); \
	print('/* generated from bootblock.s by tests/rom/Makefile */'); \
	print('static const unsigned char bootblock[] = {'); \
	[print('    ' + ', '.join('0x%02x' % b for b in d[i:i+12]) + ',') for i in range(0, len(d), 12)]; \
	print('};')" > $@
	rm -f bootblock.o bootblock.elf bootblock.bin

testrom.inc: testrom.s
	$(AS) -m68020 -m68881 -o testrom.o $<
	$(LD) -Ttext=0xF80000 -e _start -o testrom.elf testrom.o
	$(OBJCOPY) -O binary testrom.elf testrom.bin
	python3 -c "import sys; d=open('testrom.bin','rb').read(); \
	print('/* generated from testrom.s by tests/rom/Makefile */'); \
	print('static const unsigned char testrom[] = {'); \
	[print('    ' + ', '.join('0x%02x' % b for b in d[i:i+12]) + ',') for i in range(0, len(d), 12)]; \
	print('};')" > $@
	rm -f testrom.o testrom.elf testrom.bin
