zilos (hobby project)
ts is my hobby project; idc what ur say about my code

zilOS v1.2.1 "Nova" — 32-bit x86 kernel, c++ with a rust core, no libc.
boots from grub on real hw, qemu and virtualbox.

whats in it
- shell with history, tab completion, scrollback; com1 serial console (in + out)
- vfs on an ata pio disk, zedit, installer
- rtl8139 + arp/ipv4/icmp/udp/tcp/dhcp/dns, plain http client (no tls)
- pkg: packages from pkg.hasuite.me/zilos, repo url in /etc/pkg/repo.conf
- tasks (process manager), ps/top, panic screen, safe mode after 3 failed boots
- ps/2 keyboard (scancode set 1 + 2), ps/2 mouse, vga/ega + mda text modes
- rust core: crc32, fnv1a, hex, benchmark, self test, panic hook
- make test boots the iso headless and checks the serial log

build
```
sudo apt install build-essential nasm binutils qemu-system-x86 grub-pc-bin xorriso mtools
rustup toolchain install nightly --component rust-src     # only for the rust core

make          # kernel + 64mb disk image       make RUST=0 skips rust
make iso      # zilos-v1.2.1.iso
make test     # headless boot test
make run-vbox # qemu with virtualbox's device layout
```

online: **https://try.hasuite.me** runs it in the browser (no download) —
[docs/TRY-ONLINE.md](docs/TRY-ONLINE.md)

windows: iso from releases + [docs/INSTALL-VIRTUALBOX.md](docs/INSTALL-VIRTUALBOX.md)
(other/unknown 32-bit, 64mb ram, 64mb vdi on the ide controller, optical first).
virtualbox has no rtl8139, use qemu for networking.

shell
```
help                                             all commands
pkg update | avail | search | info | install | remove | repo
tasks                                            arrows, k kill, q quit
ls cat mkdir touch rm cp mv edit grep head tail wc man which less
calc fm gui update
free df hw sysinfo dmesg date uptime hostname rust bench crc
net ifconfig ping dns wget mouse panic run kbench
```
tab completes, up/down history, ctrl+l redraw, ctrl+c cancel.

layout
```
src/kernel/  entry, memory, sched, panic, boot, process, log
src/arch/    boot.s, gdt, idt, interrupts, pit, paging stubs
src/drivers/ ata, rtl8139, vga, keyboard, mouse, pci, serial, rtc
src/fs/      vfs + config        src/net/  ethernet .. dns
src/user/    shell, commands, pkg, installer, editor, http
rust/        in-kernel no_std core
scripts/     qemu-smoke.sh (boot test), qemu-drive.py (scripted shell)
```

docs: [build](docs/BUILD.md) · [try online](docs/TRY-ONLINE.md) · [packages](docs/PACKAGES.md) · [rust](docs/RUST.md) ·
[architecture](docs/ARCHITECTURE.md) · [windows](docs/INSTALL-VIRTUALBOX.md) · [changelog](CHANGELOG.md)

branches: `main` released, `development` in progress. tags get a release with the iso.

mit license
idc about ur use, just give credit ig
