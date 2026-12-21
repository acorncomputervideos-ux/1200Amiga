# Regenerates testrom.inc from testrom.s (needs m68k-linux-gnu binutils).
AS      = m68k-linux-gnu-as
LD      = m68k-linux-gnu-ld
OBJCOPY = m68k-linux-gnu-objcopy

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
