# Building ZilOS

## Prerequisites

| Tool | Why |
| --- | --- |
| `g++` with 32-bit support | compiles the kernel (`-m32 -ffreestanding`) |
| `nasm` | assembles the boot/GDT/interrupt stubs |
| `ld` (binutils) | links `zilos.bin` for `elf_i386` |
| `grub-mkrescue` + `xorriso` + `mtools` | build the bootable ISO |
| `qemu-system-i386` | run / smoke test |
| nightly Rust + `rust-src` | *optional*: the in-kernel Rust core |

### Ubuntu/Debian
```bash
sudo apt install build-essential nasm binutils qemu-system-x86 grub-pc-bin xorriso mtools
# optional, for the rust core:
rustup toolchain install nightly --component rust-src
```

### Arch Linux
```bash
sudo pacman -S base-devel nasm qemu grub xorriso mtools rustup
rustup toolchain install nightly --component rust-src
```

## Build Commands

| Command | Description |
|---------|-------------|
| `make` | Build `zilos.bin` and a 64 MB `zilos.img` |
| `make rust` | Build only the Rust core static lib |
| `make RUST=0` | Build without the Rust core (C++ stub) |
| `make iso` | Bootable ISO: `zilos-<version>.iso` and `zilos.iso` |
| `make iso-test` | ISO that installs unattended (`autoinstall` cmdline) |
| `make dist` | Copy the ISO into `dist/` (release artifact) |
| `make test` | Headless QEMU boot test, asserts on the serial log |
| `make size` | Kernel size + section sizes |
| `make clean` | Remove all build artifacts |
| `make help` | List all targets |

## Running

| Command | Description |
|---------|-------------|
| `make run` | QEMU, disk attached, serial on stdio |
| `make run-net` | QEMU + rtl8139 (user-mode network) |
| `make run-iso` | Boot the ISO (live session, nothing persists) |
| `make run-vbox` | QEMU with the same devices VirtualBox provides |

Everything the kernel prints goes to VGA **and** COM1, so `-serial stdio`
doubles as a debug console. Fully headless:

```bash
qemu-system-i386 -m 64 -cdrom zilos.iso -display none -serial stdio
```

To script the shell itself (no keyboard), use `scripts/qemu-drive.py`: it boots
the ISO, types commands through the QEMU monitor and dumps the serial log plus a
screenshot.

## Build Output

- `zilos.bin` — kernel binary (multiboot v1)
- `zilos.img` — 64 MB raw disk image
- `zilos.iso` / `zilos-vX.Y.Z.iso` — bootable ISO
- `build/` — object files, smoke-test logs, screenshots
- `rust/target/` — Rust core archive (`libzilos_rust.a`)
- `dist/` — release-ready ISO

## Troubleshooting

* **`undefined reference to zilos_rust_*`** — the Rust lib was not built. Run
  `make rust`, or build without it: `make RUST=0`.
* **missing `core` / nightly errors** — install the nightly toolchain and
  `rust-src` (`rustup toolchain install nightly --component rust-src`);
  `rust/rust-toolchain.toml` pins nightly for the crate automatically.
* **`grub-mkrescue: command not found`** — install `grub-pc-bin` (Debian) or
  `grub` (Arch) plus `xorriso` and `mtools`.
* **`ld: cannot find -lgcc`** — something is being linked as a hosted binary;
  use the provided Makefile rules (`-nostdlib -ffreestanding`).
* **No serial output** — QEMU needs `-serial stdio` or `-serial file:...`. When
  no 16550 is present the driver stays quiet instead of hanging the kernel.
