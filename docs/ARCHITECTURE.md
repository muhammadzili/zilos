# ZilOS Architecture

## Overview

ZilOS is a hobby 32-bit x86 (i386) kernel. It boots as a multiboot v1 image
loaded by GRUB, runs in ring 0 (no user mode yet) and drives the hardware
directly: ATA PIO for storage, RTL8139 for Ethernet, VGA text mode + COM1 for
output, PS/2 for input.

```
GRUB (multiboot)
  └─ boot.s            sets up the stack, calls kernel_main(magic, mbd)
       └─ kernel.cpp   bring-up order, see below
```

### Boot order (`src/kernel/kernel.cpp`)

1. GDT → IDT → VGA
2. **serial (COM1) + kernel log** — everything printed from here on is captured
3. keyboard, PIT (100 Hz), CMOS RTC
4. ATA probe → registered with the HAL if found
5. VFS + config load, then ARP/TCP init
6. RTL8139 probe → MAC into the global `net_config`
7. `sti`, short PIT wait
8. installer (interactive, or unattended with `autoinstall`) **or** a live
   session when there is no disk
9. `net apply` (DHCP or the static config in `/network/config.txt`)
10. PMM → kernel heap → scheduler, then the Rust core self test
11. shell

## Components

### Kernel Core (`src/kernel/`)
- `kernel.cpp` — entry point and bring-up order
- `memory.cpp` — physical frame allocator (PMM) + kernel heap. Reserves the low
  1 MB, the kernel image (`kernel_end` from the linker script) and the heap
  arena so nothing hands out memory that is already in use
- `scheduler.cpp` — task table + round-robin bookkeeping (no context switch yet)
- `panic.cpp` — panic printer, CPU exception names, and the Rust panic hook
- `log.cpp` — kernel log ring buffer that `dmesg` prints
- `boot.cpp` — boot attempt counter in CMOS, safe mode, reboot
- `process.cpp` — the process API (`Process::at/kill/...`) the task manager uses
- `rust_fallback.cpp` — C++ stub for the Rust core symbols when `RUST=0`

### Architecture (`src/arch/i386/`)
- `boot.s` — multiboot header, stack, `_start`
- `gdt.cpp/s`, `idt.cpp/s`, `interrupts.cpp/s` — descriptors and ISR/IRQ stubs;
  unhandled exceptions print vector, name, error code and EIP, then panic
- `timer.cpp` — PIT; `ms_to_ticks`/`ticks_to_ms` conversions live here
- `paging.cpp` — page table helpers (built but not enabled yet)

### Drivers (`src/drivers/`)
- **Storage**: ATA PIO (`ata.cpp`)
- **Network**: RTL8139 (`rtl8139.cpp`) — the only supported NIC
- **Video**: VGA text mode with a scrollback buffer (`video/vga.cpp`)
- **Input**: PS/2 keyboard with shift/ctrl tracking (`input/keyboard.cpp`)
- **Bus**: PCI config space scan (`bus/pci.cpp`)
- **Serial**: 16550 UART on COM1, mirrors all VGA output (`serial/serial.cpp`)
- **Clock**: CMOS RTC (`rtc/rtc.cpp`)
- **Mouse**: PS/2 aux port, IRQ12, 3-byte packets, text-mode pointer

### File System (`src/fs/`)
- `vfs.cpp` — 32 file slots of 4 KB, persisted to the ATA disk via the HAL
- `config.cpp` — `.zilos_config` (installed flag, username, hostname)

### Networking (`src/net/`)
- `ethernet.cpp`, `arp.cpp`, `ipv4.cpp` (ICMP), `udp.cpp`, `tcp.cpp`,
  `dhcp.cpp`, `dns.cpp`; the HTTP client lives in `src/user/net/http.cpp`

### User Space (`src/user/`)
- `cli/shell.cpp` — line editing, history, tab completion, scrollback keys
- `cli/commands.cpp` — command table, dispatch, tab completion
- `cli/commands_rust.cpp` — the commands that call into the Rust core
- `cli/commands_more.cpp` — pkg/tasks/panic/hw/mouse and the script runner
- `cli/pkg.cpp` — package manager (index, install, remove, repo config)
- `apps/installer.cpp` — setup wizard + unattended install
- `apps/editor.cpp` — zedit

### Rust core (`rust/`)
`no_std` static lib for `i686-unknown-none`, linked into `zilos.bin`. See
[docs/RUST.md](RUST.md). The C ABI is declared in
`src/include/rust/zilos_rust.hpp`; the boundary is verified at boot by
`scripts/qemu-smoke.sh`.

### Hardware Abstraction (`src/hal/`)
- `hal.cpp` — the single block device the VFS talks to

## Testing

- `make test` (`scripts/qemu-smoke.sh`) — boots the ISO in QEMU twice (live CD
  and unattended install onto a blank IDE disk) and asserts on the serial log,
  including that the Rust self test passes.
- `scripts/qemu-drive.py` — types commands into the running VM through the QEMU
  monitor and dumps the serial log + a screenshot.
