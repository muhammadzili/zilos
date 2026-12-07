CXX  = g++
AS   = nasm
LD   = ld
QEMU ?= qemu-system-i386

# version comes from one header so ISO names and banners can't drift
VERSION := $(shell sed -n 's/^#define ZILOS_VERSION *"\([^"]*\)".*/\1/p' src/include/utils/version.hpp)
ISO_NAME ?= zilos-$(VERSION).iso

# RUST=0 builds the kernel without the Rust core (C++ stub instead)
RUST ?= 1
# AUTOINSTALL=1 puts `autoinstall` on the GRUB command line (used by CI/tests)
AUTOINSTALL ?= 0
GRUB_DEFAULT ?= 0

ifeq ($(AUTOINSTALL),1)
KERNEL_CMDLINE = autoinstall
else
KERNEL_CMDLINE =
endif

CXXFLAGS = -m32 -ffreestanding -O2 -Wall -Wextra -fno-exceptions -fno-rtti -Isrc/include
LDFLAGS  = -m elf_i386 -T linker.ld -nostdlib

# source lists with new hierarchical structure fr
SRC_CXX = $(wildcard src/kernel/*.cpp) \
          $(wildcard src/arch/i386/*.cpp) \
          $(wildcard src/drivers/storage/*.cpp) \
          $(wildcard src/drivers/net/*.cpp) \
          $(wildcard src/drivers/input/*.cpp) \
          $(wildcard src/drivers/video/*.cpp) \
          $(wildcard src/drivers/bus/*.cpp) \
          $(wildcard src/drivers/serial/*.cpp) \
          $(wildcard src/drivers/rtc/*.cpp) \
          $(wildcard src/hal/*.cpp) \
          $(wildcard src/fs/*.cpp) \
          $(wildcard src/net/*.cpp) \
          $(wildcard src/user/apps/*.cpp) \
          $(wildcard src/user/cli/*.cpp) \
          src/user/net/http.cpp

OBJ_CXX = $(patsubst src/%.cpp, build/%.o, $(SRC_CXX))

# assembly objects relocated fr
OBJ_ASM = build/arch/i386/boot.o \
          build/arch/i386/gdt_asm.o \
          build/arch/i386/interrupts_asm.o

# rust core (bare metal i686-unknown-none static lib)
RUST_DIR    = rust
RUST_TARGET = i686-unknown-none
RUST_LIB    = $(RUST_DIR)/target/$(RUST_TARGET)/release/libzilos_rust.a

ifeq ($(RUST),1)
CXXFLAGS += -DZILOS_HAVE_RUST
LIBS = $(RUST_LIB)
else
LIBS =
endif

OBJ = $(OBJ_ASM) $(OBJ_CXX)

.PHONY: all clean rust run run-net iso iso-test run-iso run-iso-net run-vbox dist test size help

all: zilos.bin zilos.img

# --- rust core -------------------------------------------------------------

rust: $(RUST_LIB)

$(RUST_LIB): $(wildcard $(RUST_DIR)/src/*.rs) $(RUST_DIR)/Cargo.toml $(RUST_DIR)/build.rs
	@echo "[rust] building $(RUST_TARGET) static lib (needs nightly + rust-src)"
	cd $(RUST_DIR) && cargo build --release --target $(RUST_TARGET)

# --- kernel ----------------------------------------------------------------

zilos.bin: $(OBJ) $(LIBS)
	$(LD) $(LDFLAGS) -o $@ $^

# shared rules for compiling cpp idc about subfolders
build/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

# assembly rules fr
build/arch/i386/boot.o: src/arch/i386/boot.s
	@mkdir -p $(dir $@)
	$(AS) -f elf32 $< -o $@

build/arch/i386/gdt_asm.o: src/arch/i386/gdt.s
	@mkdir -p $(dir $@)
	$(AS) -f elf32 $< -o $@

build/arch/i386/interrupts_asm.o: src/arch/i386/interrupts.s
	@mkdir -p $(dir $@)
	$(AS) -f elf32 $< -o $@

# disk management idc
zilos.img:
	@if [ ! -f zilos.img ]; then \
		echo "Creating new zilos.img..."; \
		dd if=/dev/zero of=zilos.img bs=1M count=64; \
	fi

# --- boot images -----------------------------------------------------------

iso: zilos.bin
	@mkdir -p iso/boot/grub
	cp zilos.bin iso/boot/
	@printf '%s\n' \
	  'set timeout=3' \
	  'set default=$(GRUB_DEFAULT)' \
	  'menuentry "ZilOS $(VERSION)" {' \
	  '    multiboot /boot/zilos.bin $(KERNEL_CMDLINE)' \
	  '}' \
	  'menuentry "ZilOS $(VERSION) (safe mode)" {' \
	  '    multiboot /boot/zilos.bin safe' \
	  '}' \
	  > iso/boot/grub/grub.cfg
	grub-mkrescue -o $(ISO_NAME) iso
	@if [ "$(ISO_NAME)" = "zilos-$(VERSION).iso" ]; then cp $(ISO_NAME) zilos.iso; fi
	@echo "[iso] $(ISO_NAME) ready"

# unattended ISO used by the smoke test and for hands-off installs
iso-test:
	$(MAKE) AUTOINSTALL=1 ISO_NAME=zilos-autoinstall.iso iso

dist: iso
	@mkdir -p dist
	cp $(ISO_NAME) dist/
	@echo "[dist] dist/$(ISO_NAME)"

# --- running ---------------------------------------------------------------

run: zilos.bin zilos.img
	$(QEMU) -kernel zilos.bin -drive file=zilos.img,format=raw,index=0,media=disk -serial stdio

run-net: zilos.bin zilos.img
	$(QEMU) -kernel zilos.bin -drive file=zilos.img,format=raw,index=0,media=disk -netdev user,id=n0 -device rtl8139,netdev=n0 -serial stdio

run-iso-net: iso
	$(QEMU) -cdrom zilos.iso -netdev user,id=n0 -device rtl8139,netdev=n0 -serial stdio

run-iso: iso
	$(QEMU) -cdrom zilos.iso -serial stdio

# same device layout VirtualBox gives you: ISO + an IDE disk + rtl8139
run-vbox: iso zilos.img
	$(QEMU) -cdrom zilos.iso -drive file=zilos.img,format=raw,index=0,media=disk,if=ide -netdev user,id=n0 -device rtl8139,netdev=n0 -serial stdio

# --- checks ----------------------------------------------------------------

test: zilos.bin
	bash scripts/qemu-smoke.sh

size: zilos.bin
	@echo "kernel  : $$(stat -c%s zilos.bin) bytes"
	@size zilos.bin || true

clean:
	rm -rf build zilos.bin zilos.iso iso dist zilos-*.iso rust/target

help:
	@echo "ZilOS $(VERSION) build targets:"
	@echo "  all        - kernel + disk image"
	@echo "  rust       - build the in-kernel Rust core only"
	@echo "  iso        - bootable ISO ($(ISO_NAME) + zilos.iso)"
	@echo "  iso-test   - ISO that installs unattended (CI/smoke test)"
	@echo "  dist       - ISO into dist/ (the file attached to a release)"
	@echo "  test       - headless QEMU boot test over the serial port"
	@echo "  run        - QEMU with a disk, serial on stdio"
	@echo "  run-net    - QEMU with rtl8139 networking"
	@echo "  run-iso    - QEMU booting the ISO (live session)"
	@echo "  run-vbox   - QEMU with the device layout VirtualBox uses"
	@echo "  RUST=0     - build without the Rust core"
