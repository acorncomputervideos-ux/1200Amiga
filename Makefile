# 1200Amiga - bare-metal A1200 emulator for THEA1200 (Allwinner H6)
#
#   make            build the THEA1200 image   -> build/h6/amiga1200.bin
#   make qemu       build for QEMU virt        -> build/qemu/amiga1200.elf
#   make run-qemu   build and boot it in QEMU (ROM=path/to/kick.rom optional)
#   make test       build and run the host unit tests
#   make host       build the Linux host binary -> build/host/amiga1200

CLANG   ?= clang
BM_LD   ?= ld.lld
OBJCOPY ?= llvm-objcopy
HOSTCC  ?= cc

CORE_SRC := $(wildcard src/core/*.c) src/lib/kprintf.c
BM_SRC   := $(CORE_SRC) src/lib/string.c src/kernel/main.c src/platform/common/aarch64.c

WARN    := -Wall -Wextra -Wshadow -Wstrict-prototypes
# The MMU (and with it the caches) is still off, so all memory is
# Device-type: unaligned accesses would fault, hence -mstrict-align.
BM_CFLAGS := --target=aarch64-none-elf -mcpu=cortex-a53 -mstrict-align \
             -ffreestanding -fno-builtin -fno-stack-protector -fno-pic \
             -O2 -g -std=c11 $(WARN)
HOST_CFLAGS := -O2 -g -std=c11 $(WARN) -fsanitize=address,undefined

.PHONY: all h6 qemu host test run-qemu clean
all: h6

# ---- bare metal -------------------------------------------------------------
define baremetal
build/$(1)/%.o: %.c
	@mkdir -p $$(dir $$@)
	$(CLANG) $(BM_CFLAGS) -c $$< -o $$@
build/$(1)/%.o: %.S
	@mkdir -p $$(dir $$@)
	$(CLANG) $(BM_CFLAGS) -c $$< -o $$@
build/$(1)/amiga1200.elf: $(addprefix build/$(1)/,$(BM_SRC:.c=.o) src/platform/common/start.o src/platform/$(2)/platform.o) src/platform/common/link.ld
	$(BM_LD) -T src/platform/common/link.ld -o $$@ $$(filter %.o,$$^)
build/$(1)/amiga1200.bin: build/$(1)/amiga1200.elf
	$(OBJCOPY) -O binary $$< $$@
endef
$(eval $(call baremetal,h6,h6))
$(eval $(call baremetal,qemu,qemu-virt))

h6:   build/h6/amiga1200.bin
qemu: build/qemu/amiga1200.elf

, := ,
ROM ?=
QEMU_ROM := $(if $(ROM),-device loader$(,)file=$(ROM)$(,)addr=0x48000000$(,)force-raw=on)
run-qemu: build/qemu/amiga1200.elf
	qemu-system-aarch64 -machine virt -cpu cortex-a53 -m 512M -nographic \
	    -kernel $< $(QEMU_ROM)

# ---- host -------------------------------------------------------------------
build/host/amiga1200: $(CORE_SRC) src/kernel/main.c src/platform/host/platform.c
	@mkdir -p $(dir $@)
	$(HOSTCC) $(HOST_CFLAGS) $^ -o $@
build/host/test_core: tests/test_core.c $(CORE_SRC)
	@mkdir -p $(dir $@)
	$(HOSTCC) $(HOST_CFLAGS) $^ -o $@
build/host/mkfakerom: tools/mkfakerom.c src/core/rom.c
	@mkdir -p $(dir $@)
	$(HOSTCC) $(HOST_CFLAGS) $^ -o $@

host: build/host/amiga1200 build/host/mkfakerom
test: build/host/test_core
	./build/host/test_core

clean:
	rm -rf build
