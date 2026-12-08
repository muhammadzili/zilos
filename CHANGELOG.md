# ZilOS — changelog

All notable changes to ZilOS. Version numbers follow the tags in this repo.

## v1.2.1 "Nova" — 2026-12-07

Responsiveness pass, a setup wizard you can actually drive, Linux-style tools,
serial-console input and a browser build of the OS.

### Fixed
- **Dropped keystrokes.** The keyboard driver kept one `last_char` and
  overwrote it, so anything typed while the shell was busy was lost. PS/2 and
  serial input now share a 256 byte ring buffer, and the IRQ handler drains the
  whole 8042 output buffer instead of one byte per interrupt.
- **The VM burned a full CPU core while idle.** The shell busy-polled
  `Keyboard::get_char()`; it now `hlt`s until an interrupt (QEMU sits at ~0%
  when nobody types).
- **Long output stalled the kernel.** Every scrolled line copied 100 whole
  screens into the scrollback (400 KB) and, once full, shifted all of it. The
  buffer is now a 200 line ring (32 KB): one 80 cell copy per scroll plus a
  2 KB row shift.
- **Cursor reprogrammed 4 port writes per printed character.** The hardware
  cursor is synced once per `print()`/`println()` instead.
- **Serial TX could stall for ~100k port reads per character** when the far end
  was slow; it is a short bounded wait now and drops the glyph instead.
- Installer delays were nop loops (now real PIT waits) and its network screen
  persisted `method=none` even after a successful DHCP lease.
- `mv` printed "copied" before "renamed"; it copies quietly.

### Added
- **New setup wizard**: framed UI with a title bar and footer hints,
  Up/Down/Enter/Esc + `1-4` shortcuts, disk check, confirm screen, DHCP or
  manual static IPv4, progress steps and a final summary. Esc on the main menu
  means "boot without installing" (live session).
- **Serial console input** (`drivers/serial/serial_console.cpp`): COM1 RX with
  ANSI decoding — arrows, Home/End, PgUp/PgDn, Delete, Ctrl+C, Ctrl+L — pushed
  into the same queue as the PS/2 keyboard.
- **Linux-style tools**: `grep`, `head`, `tail`, `wc`, `cp`, `mv`, `history`,
  `man [command]`, `which <command>`.
- **Web terminal** ([web/](web/), live at https://zilos.lubu.biz.id): QEMU in
  the background, COM1 bridged to xterm.js over WebSocket, with Reset / Power
  cycle / Factory reset and quick-command buttons.


### v1.2.1 test build 7 (unreleased)

- **The blinking text cursor is off in the gui** (`VGA::disable_cursor`), restored
  when a full screen app runs. Two cursors on screen was half the "cursor is
  wrong" problem: the blinking block was not the mouse.
- **Desktop environment.** Panel with a `menu` button, one button per open
  window and a live clock; a start menu (Update, Files, Calc, Editor, Terminal,
  About, Restart); windows with title bars, close boxes `[x]`, drop shadows,
  focus (focused window painted last), **drag by the title bar**, tab/focus
  switching, a right click desktop menu (new note, terminal, close windows,
  about), hover highlighted icons and notifications.
- **The updater is a window now**, not a full screen app: the desktop owns the
  event loop and calls draw/click/key, so it can be dragged, closed and focused
  while the progress bar keeps moving. `update` opens the desktop with the
  updater already checking; `gui` opens the empty desktop.
- Fixed two real desktop bugs found while testing: `W_WINDOWS_COUNT` auto
  incremented past the size of `wins[]` (out of bounds writes, caught by gcc),
  and `gfx::toast` shadowed the `text()` helper.
- Packages: `gui` opens the desktop, `updater` opens zilOS Update.

### v1.2.1 test build 6 (unreleased)

- **A real gui.** Text mode toolkit (`src/user/apps/gfx.cpp`): windows with
  double line borders, drop shadows, title bars, buttons, checkboxes, progress
  bars, icon tiles and a taskbar. Everything pokes the vga buffer and tells the
  mouse driver, so the pointer keeps working over the widgets.
- **Desktop** (`gui`): background, six icons (Update, Files, Calc, Edit, Shell,
  Restart) with hover highlight, a system panel (kernel, version, live cmos
  clock, mouse state), a taskbar and the mouse pointer. Icons are clickable; the
  keyboard works too (arrows + enter, esc leaves to the shell). Restart asks
  first and saves the vfs before resetting.
- **zilOS Update** (`update`): the windows-update flow — it checks the index by
  itself, lists every package with `[x]` checkboxes and "installed" markers,
  installs what you ticked with a progress bar fed by the real download bytes
  (the pkg progress hook drives a gui bar now), and finishes with
  "Updates installed. Restart to finish." plus `Restart now` / `Later`.
- **Mouse**: edge detected clicks (`consume_click`/`consume_right_click`) and
  `Mouse::refresh()` so a gui loop sees movement without waiting for an irq.
- **Input**: the desktops and the updater only repaint when something changed
  and `hlt` when idle — redrawing every loop made the screen look half painted
  (every frame was caught mid-draw) and burned a core.
- **http**: retry the connection and the whole exchange once when the first
  request of a session comes back empty (cold arp/dns cache).
- **Packages**: `gui` now opens the desktop, `updater` opens zilOS Update
  (29 total).

### v1.2.1 test build 5 (unreleased)

- **Blinking cursor follows the line.** The line editor assumed the input fits
  on one screen row: on a longer line (past ~73 characters) the redraw printed
  the buffer and never repositioned the cursor, so it stayed behind at the old
  spot and stopped following the arrows. The cursor row/col are computed in
  screen offsets now (prompt row + offset / 80), the screen scroll under a long
  line is compensated, and every key syncs the hardware cursor.
- **New editor.** The old one had a "ZEDIT v1.4 [PRO]" banner; it is gone
  (there is no version to show in a text editor). The header is the file name,
  a `*` when modified and `line N cNN`, the footer lists the keys: ctrl+s
  saves, ctrl+q quits without writing, esc saves and exits, home/end/pgup/pgdn,
  delete pulls the row left instead of only clearing the cell.
- **calc**: full screen calculator with a real recursive descent parser —
  precedence, parentheses, `^`, `%`, unary minus, decimals (fixed point, two
  places, no fp in the kernel), history of the last six results, `c` clears.
- **fm**: two pane file manager (`files`/`gui`): the vfs list with sizes on the
  left, a preview of the highlighted file on the right, enter/e opens it in the
  editor, `n` creates a file, `d` deletes after a y/n, `q` leaves.
- **4 new packages (28 total)**: calculator, gui, filemgr, zed (they launch the
  built in apps, since the kernel has no elf loader to ship them as binaries).
- keyboard: ctrl+s and ctrl+q are their own key codes now.

### v1.2.1 test build 4 (unreleased)

- **Backspace actually deletes now.** A stale handler from the first line editor
  was still ahead of the new one: it moved the cursor and erased the character
  on screen but never removed it from the buffer, so the "deleted" text was
  still part of the command (and the display no longer matched the line you
  thought you had typed). Removed it; the editor path is the only one left.
- **Package install shows progress.** The http client takes a callback and
  reports dns/connect/body; `pkg install` draws a real bar fed by the bytes the
  server sends (content-length), paced at the end so a 130 byte package is
  visible, then prints the unpack/write/sync stages.
- **DHCP at boot.** A live session (or a fresh disk) had no network at all
  because nothing wrote /network/config.txt. The kernel now asks dhcp when a nic
  is present and no config exists, and saves the lease, so `pkg` works without
  running the installer.
- **Pager.** `less` / `more`: 22 lines a page, space/n next, b/p back, g/G for
  the ends, q or esc to quit, pageup/pagedown, source name plus `more`/`end` on
  the last line.
- **10 new packages** (24 total): netdiag, sysreport, pkgrefresh, benchall,
  panictest, fixmouse (scripts) and linuxmap, cheatsheet, recovery, netdoc
  (docs under /usr/share/doc).
- scrollback is reachable from pageup/pagedown, shift+up/down and the mouse
  wheel; cheatsheet documents it.

### v1.2.1 test build 3 (unreleased)

- **try.hasuite.me**: the kernel runs in the browser now (qemu on a vps + noVNC
  over the cloudflare tunnel, real ps/2 keyboard and mouse). Server in web/try/.
- **Pointer**: hide the pointer cell before scrolling, guard redraw with a
  critical section (irq12 and the shell thread both draw), and skip the repaint
  when the pointer is already at that cell — peeking its own painted cell made
  it restore the inverted attribute later, which is what left a trail of pale
  blocks behind a fast mouse.

- **Shell line editor.** Left/right/home/end/delete move and edit inside the
  line. The arrow keys used to be inserted as characters, which is why the
  prompt filled with junk after pressing them. Enter now runs the whole line
  instead of truncating it at the cursor, and the buffer is cleared between
  commands (the next line used to inherit the previous tail).
- **Editor can be left again.** It compared esc against 27 while the driver
  reports 0x88; both are accepted, and delete/home/end work there too.
- **Keyboard.** Home/end mapped, delete is a delete (it was backspace).
- **Mouse rewritten.** Datasheet-order 8042 bring-up (ports offline, drain,
  validated config read, ports back), IntelliMouse probe for the wheel,
  tolerant ack reads, packet resync, soft revive then full bring-up, and a
  `cmd_phase` guard so the irq handler stops eating command acks. The pointer
  is repainted when screen output overwrites it (it no longer vanishes after a
  right click), it inverts the cell underneath instead of painting a block, and
  slow movement accumulates instead of being dropped. `mouse on|off|reset|
  speed 1..10`; the wheel scrolls the scrollback.
- **Kernel.** VGA scroll/clear use `rep movsw`/`rep stosw` (~1.4x on the smoke
  box), `Timer::micros()` for sub-millisecond timing, and `kbench` prints the
  measured numbers (scroll, PMM alloc/free, heap ops).

### v1.2.1 test build 2 (unreleased)

- **Package manager + repository.** `pkg update/avail/search/info/install/remove`
  over plain HTTP, index and packages cached in the VFS, repo url in
  `/etc/pkg/repo.conf` (also `pkg repo <url>`). Public repo:
  http://pkg.hasuite.me/zilos, 14 packages, scripts and files only.
- **Script runner.** `type=script` packages land in `/bin/<name>` and run line
  by line through the shell (`$*`, `$1..$9`, `#` comments, max 3 levels deep).
- **Task manager** (`tasks`): arrow keys, `k` to kill, `q` to quit, built on a
  small `Process::` API (`count/at/find/kill/state_name`) instead of poking PCB
  structs.
- **Panic mode**: red screen with reason, error code, eip, the full register
  block, cr0/cr2/cr3 and the boot attempt counter; state mirrored to COM1 and
  `/var/log/panic.log`; `R` reboots, `H` halts, `panic trap` faults on purpose.
- **Failover / safe mode**: boot attempts live in CMOS scratch RAM (with
  inverted copies), three failures in a row boot minimal (no installer, no nic,
  no mouse) and say so; the counter resets only after the shell has been up for
  15 s, so a panic loop cannot clear its own history.
- **Hardware compatibility**: ps/2 keyboard now detects and translates scancode
  set 2, the ps/2 aux mouse is initialised with a text-mode pointer
  (`mouse on`), and the vga driver picks its CRTC/framebuffer from the BDA
  (vga/ega 0xB8000 or mda 0xB0000).
- **Text pass**: help, about, banner and installer copy rewritten in plain
  language (dropped the marketing tone), MOTD is a file (`/etc/motd`) so a
  package can replace it.
- Removed the browser terminal (web/) and its tunnel; package repo lives on
  pkg.hasuite.me instead.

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
