# Try zilOS online

**https://try.hasuite.me** runs the real kernel: qemu on a small vps, the vga
output streamed to the browser with noVNC, keyboard and mouse forwarded as real
ps/2 events. No iso download, no virtualbox.

- `setup` (default) — boots with a fresh 64 MB blank disk, so you land in the
  installer wizard
- `live` — no disk, ram only, nothing is saved
- `reset` — power cycle + fresh disk, use it before you start poking around
- `ctrl+alt+del` — the kernel has no other reset if a test wedges it

It is one shared machine: everyone sees the same screen. The vm starts when the
page is loaded and is stopped a few minutes after the last viewer leaves.

The server side (`vm.js`, `server.js`, the page) lives in
[web/try](../web/try/README.md).
