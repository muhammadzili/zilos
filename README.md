zilos (hobby project)
ts is my hobby project; idc what ur say about my code

**ZilOS v1.2.0 "Nova"** — a 32-bit x86 CLI operating system with its own
TCP/IP stack, VFS, scheduler, a serial console and a small Rust core linked
straight into the kernel. No libc, no dependencies, boots from GRUB on real
hardware or in QEMU/VirtualBox.

whats in it
- - - - -
- **Rust core** (v1.2): `no_std` crate built for `i686-unknown-none` and linked
  into `zilos.bin`. CRC32 + FNV-1a hashing, a hex writer, a compute benchmark,
  a Rust panic handler, and a self test that runs at every boot
  (`rust`, `bench`, `crc` commands). see [docs/RUST.md](docs/RUST.md)
- **Networking**: RTL8139 + ARP/IPv4/ICMP/UDP/TCP/DHCP/DNS and an HTTP client
  (`ping`, `dns`, `wget` — plain HTTP only, there is no TLS)
- **Storage**: ATA PIO driver + a VFS that persists to disk via the HAL
- **Console**: VGA text mode with a scrollback buffer, plus **COM1 serial
  mirroring** so everything can be watched headless
- **Real hardware clocks**: CMOS RTC (`date`) and a 100 Hz PIT (`uptime`)
- **Kernel log ring buffer** (`dmesg`) and a `.zilos_config` (username,
  hostname, install state)
- **Serial console**: input *and* output over COM1, so the OS can be driven from
  a terminal, a CI job, or a browser tab
- **Package manager**: `pkg update` / `pkg install` over plain HTTP from
  pkg.hasuite.me/zilos, repo url editable in `/etc/pkg/repo.conf`
- **Task manager**: `tasks` (arrow keys, `k` kills, `q` quits) on top of the
  small process API
- **Panic mode + failover**: register dump, panic log, `R` to reboot; three
  failed boots in a row come up in safe mode
- **Input**: ps/2 keyboard (scancode set 1 and 2), ps/2 mouse (aux, irq12),
  serial console with ansi keys; vga/ega and mda text modes
- **Linux-style tools**: `grep`, `head`, `tail`, `wc`, `cp`, `mv`, `history`,
  `man`, `which` next to the usual `ls`/`cat`/`ps`/`top`
- **Boot test**: `make test` boots the ISO in QEMU and asserts on the serial log

quick start (linux / macos / wsl)
- - - - -
```bash
git clone https://github.com/muhammadzili/zilos.git
cd zilos
sudo apt install build-essential nasm qemu-system-x86 grub-pc-bin xorriso mtools
rustup toolchain install nightly --component rust-src   # only for the rust core

make            # kernel + disk image
make run        # boot in qemu with a disk
make iso        # bootable zilos-v1.2.0.iso
make test       # headless boot test over the serial port
```
no rust toolchain? `make RUST=0` builds without the rust core (the shell then
reports "not linked (C++ stub)").

run it on windows
- - - - -
grab `zilos-v1.2.0.iso` from [releases](../../releases) and follow
[docs/INSTALL-VIRTUALBOX.md](docs/INSTALL-VIRTUALBOX.md) — virtualbox (easy, but
its virtual NIC isn't one zilos supports) or qemu on windows (full rtl8139
networking). short version:

```
New VM -> Other/Unknown (32-bit), 64 MB RAM, 64 MB VDI disk
Settings -> Storage -> IDE controller: attach the ISO + the VDI
Boot order: Optical, then Hard Disk
Boot it, hammer ENTER through the installer, you're in the shell
```

shell commands
- - - - -
```
help            list every command
pkg update | avail | install <n> | remove <n>   packages
tasks           task manager (k kill, q quit)
panic <msg>     panic screen; panic trap faults on purpose
hw              detected hardware, boot attempts, safe mode
crc <file>      crc32 + fnv1a of a vfs file
ls mkdir cat rm touch edit   filesystem + zedit
install | save  write the vfs to the ATA disk
net status|apply, ifconfig, ping, dns, wget    networking
date | uptime | dmesg | free | df | sysinfo | ps | top | kill   system
hostname <name> set + persist the hostname
reboot | shutdown
```
shell keys: `Tab` completes a command, `Up`/`Down` is history, `Ctrl+L` redraws,
`Ctrl+C` cancels the line, `Shift+PgUp/PgDn` scrolls the buffer back.

project layout
- - - - -
```
src/kernel/       entry point, memory (PMM + heap), scheduler, panic, log
src/arch/i386/    boot.s, GDT, IDT, interrupts, PIT, paging stubs
src/drivers/      ata, rtl8139, vga, keyboard, pci, serial (COM1), rtc (CMOS)
src/fs/           vfs + config
src/net/          ethernet, arp, ipv4, icmp, udp, tcp, dhcp, dns
src/user/         shell, commands, pkg, installer, editor, http client
rust/             the in-kernel rust core (no_std, i686-unknown-none)
scripts/          qemu-smoke.sh (CI boot test), qemu-drive.py (scripted shell)
docs/             build, architecture, rust, packages, virtualbox/windows
```

docs
- - - - -
- [docs/BUILD.md](docs/BUILD.md) — toolchain, targets, troubleshooting
- [docs/INSTALL-VIRTUALBOX.md](docs/INSTALL-VIRTUALBOX.md) — windows/virtualbox/qemu
- [docs/RUST.md](docs/RUST.md) — the rust core and its C ABI
- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) — how the pieces fit
- [docs/PACKAGES.md](docs/PACKAGES.md) — the package format and the repo
- [CHANGELOG.md](CHANGELOG.md) — what changed, v1.0 → v1.2.1

branches: `main` is stable/released, `development` is where new work lands.

mit license
- - - - -
idc about ur use, just give credit ig
