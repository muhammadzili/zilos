# ZilOS Documentation

## Project Structure

```
zilos/
├── src/                    # Source code
│   ├── arch/              # Architecture-specific code (i386)
│   ├── drivers/           # Device drivers (ata, rtl8139, vga, serial, rtc, ...)
│   ├── fs/                # File system + config
│   ├── hal/               # Hardware Abstraction Layer
│   ├── include/           # Header files
│   ├── kernel/            # Kernel core (entry, memory, scheduler, log, panic)
│   ├── net/               # Networking stack
│   └── user/              # Shell, commands, installer, editor, http client
├── rust/                  # in-kernel Rust core (no_std, i686-unknown-none)
├── scripts/               # qemu-smoke.sh (boot test), qemu-drive.py (scripted shell)
├── build/                 # Build output (generated)
├── docs/                  # Documentation
├── tests/                 # Host-side test scaffolding
├── linker.ld              # Linker script (exports kernel_end for the PMM)
└── Makefile               # Build system
```

## Guides

- [BUILD.md](BUILD.md) — toolchain, targets, troubleshooting
- [INSTALL-VIRTUALBOX.md](INSTALL-VIRTUALBOX.md) — running on Windows (VirtualBox / QEMU)
- [RUST.md](RUST.md) — the Rust core, its C ABI, how to extend it
- [ARCHITECTURE.md](ARCHITECTURE.md) — components and boot order
- [PACKAGES.md](PACKAGES.md) — package format, repo, mirrors
- [TRY-ONLINE.md](TRY-ONLINE.md) — run it in the browser (try.hasuite.me)
- [../CHANGELOG.md](../CHANGELOG.md) — version history

## Building

```bash
make            # Build zilos.bin and zilos.img
make rust       # Build only the Rust core
make RUST=0     # Build without the Rust core
make iso        # Create a bootable ISO
make test       # Headless QEMU boot test (serial assertions)
make run        # Run in QEMU with a disk
make run-net    # Run with rtl8139 networking
make help       # All targets
```

## Branches

`main` is stable/released, `development` is where new work lands. Version tags
follow `vX.Y.Z` and each one gets a GitHub release with the ISO attached.

## Development

See [CONTRIBUTING.md](../CONTRIBUTING.md) for development guidelines.
