# ZilOS — changelog

All notable changes to ZilOS. Version numbers follow the tags in this repo.

## v1.2.0 "Nova" — 2026-12-07

The first release with a Rust core, working hardware clocks, headless
debugging and an automated boot test.

### Added
- **Rust core linked into the kernel.** `rust/` is a `no_std` crate built for
  `i686-unknown-none` (nightly + `build-std`) and linked straight into
  `zilos.bin`. It provides CRC32 (IEEE), FNV-1a, a hex writer, a compute
  benchmark, a boot-time self test and a Rust panic handler wired to the kernel
  panic printer. `make RUST=0` builds without it (C++ stub) if you have no
  nightly toolchain.
- **New shell commands:** `rust` (version + live self test), `bench [n]`
  (Rust compute benchmark), `crc [file]` (CRC32/FNV-1a of a VFS file).
- **Serial (COM1) driver.** Everything VGA prints is mirrored to the serial
  port, so the kernel can be watched and tested headless
  (`qemu-system-i386 -serial stdio`).
- **CMOS RTC driver.** `date` now reports the real date/time, and it is shown
  once during boot.
- **Kernel log ring buffer.** `dmesg` prints the real boot log with PIT
  timestamps instead of a hardcoded string.
- **Live session.** Booting the ISO with no ATA disk now enters a RAM-only live
  session instead of running an installer that cannot persist anything.
- **Unattended install.** `multiboot /boot/zilos.bin autoinstall` installs with
  no keyboard input — used by the CI smoke test and for hands-off installs.
- **Shell ergonomics:** command history (Up/Down), tab completion, Ctrl+L
  (redraw), Ctrl+C (cancel line), `hostname <name>` is now persistent.
- **Automated boot test** (`make test`, `scripts/qemu-smoke.sh`): boots the ISO
  in QEMU twice (live + unattended install) and asserts on the serial log.
- **`scripts/qemu-drive.py`**: drive the shell from a script through the QEMU
  monitor, dumps the serial log and a screenshot.
- Documentation for running ZilOS on Windows/VirtualBox (`docs/INSTALL-VIRTUALBOX.md`)
  and for the Rust core (`docs/RUST.md`).

### Fixed
- **PMM handed out physical frame 0.** The low 1 MB (IVT/BDA/VGA) and the
  kernel image are now reserved, and the frame allocator skips stale free-list
  entries instead of returning an in-use frame.
- **Kernel heap pointed at 0xC0000000** — an address that does not exist
  because paging is never enabled, so every heap write was silently dropped.
  The heap now lives at the 4 MB physical mark and is reserved in the PMM.
- **`Timer::sleep(ms)` was 10x too long** (ticks were compared directly against
  milliseconds at a 100 Hz PIT). All timing now goes through
  `Timer::ms_to_ticks()` / `sleep_ms()`.
- **`cmd_wget` stack overflow** — an over-long filename wrote past a 32 byte
  buffer. Now bounds checked with a clear error.
- **`cmd_kill` always printed an empty PID** (it printed `args` after advancing
  it to the end of the string).
- **Boot delay**: 50 million NOPs replaced with a real 150 ms PIT wait.
- **Unhandled CPU exceptions** now print the vector, name, error code and EIP,
  then panic instead of silently spinning with interrupts disabled.
- **`net apply` ignored `dns=`**, so DNS broke after a reboot with a static
  config; the installer now persists `dns=` too.
- **`uptime`/`hostname`/`date`** no longer print hardcoded strings.
- Duplicate/misplaced version strings (`v1.1` in five places) now come from
  `src/include/utils/version.hpp`.
- Assembly files got a `.note.GNU-stack` section (no more executable-stack
  linker warning).
- CI workflows actually build the kernel with Rust and run the boot test
  instead of `|| true` swallowing every failure.

## v1.1 — 2026-04-09
- Idle-aware CPU accounting in the scheduler, TLS dropped, version bump.

## v1.0 — 2026-04-03
- Initial release: 32-bit CLI kernel, ATA PIO, VFS, RTL8139 + TCP/IP stack.
