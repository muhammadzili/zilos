# Running ZilOS on Windows (VirtualBox, QEMU)

ZilOS is a 32-bit x86 kernel that boots from a GRUB ISO, so it runs fine inside
a normal Windows VM — no build tools required, you only need the ISO from the
[releases page](https://github.com/muhammadzili/zilos/releases).

Two paths, pick one:

* **VirtualBox** — easiest, GUI, works with the release ISO. Network card is not
  supported (see the note below).
* **QEMU for Windows** — gives you the RTL8139 network card ZilOS actually
  supports, plus a serial console.

---

## 1. VirtualBox

### What you need
* VirtualBox 7.x (or 6.1)
* `zilos-v1.2.0.iso` from the releases page

### Create the machine
1. **New** → Name `ZilOS`, Type `Other`, Version `Other/Unknown (32-bit)`.
2. Memory: **64 MB** is what ZilOS is tuned for (minimum ~32 MB, more is fine).
3. Hard disk: **Create a virtual hard disk now** → VDI → **64 MB**, dynamically
   allocated. ZilOS installs into the first sectors of the raw disk, no
   partitioning needed.
4. **Settings → Storage**:
   * Controller: **IDE** (ZilOS only has an ATA PIO driver; do NOT switch to
     SATA/SCSI/AHCI or the installer will report "No ATA drive detected").
   * IDE controller → click the **CD icon** → *Choose/Create a disk file* →
     pick `zilos-v1.2.0.iso`.
   * IDE controller → the **hard disk** you just created (attach it as IDE
     primary master).
5. **Settings → System → Motherboard → Boot Order**: enable **Optical** first,
   then **Hard Disk**.
6. **Settings → System → Processor**: enable PAE/NX is not needed, but
   VirtualBox 6+/7 requires hardware virtualisation (VT-x / AMD-V) to be enabled
   in your BIOS/UEFI. If the VM refuses to start with a hardware
   virtualisation error, enable VT-x in firmware.
7. **Settings → Network**: leave **NAT**. See the warning below.

### Install
1. Start the VM. GRUB shows the ZilOS menu (3 s), the kernel boots and you land
   in the **ZilOS System Setup** wizard.
2. `ENTER` through the welcome/hardware screens. Networking will report
   *"No Network Card Detected"* — that is expected, VirtualBox does not emulate
   an RTL8139 (details below). Press `ENTER` to continue.
3. Type a username (e.g. `zil`) and press `ENTER`. The wizard writes the config
   and the VFS to the virtual disk.
4. Press `ENTER` to boot into the shell. You should see:

   ```
   ZilOS successfully booted.
   Rust core: 4/4 checks passed (zilos_rust 0.1.0 / rustc ...)
   === ZilOS v1.2.0 (Nova) ===
   Type 'help' for commands.
   zilos>
   ```

5. Next boot goes straight to the shell, because the config is now on the disk.

### Network card warning (important)
ZilOS' only NIC driver is **RTL8139**. VirtualBox emulates Intel PRO/1000,
PCnet-FAST III and a paravirtualised adapter — **not** RTL8139. So inside
VirtualBox the NIC will not be detected: `ifconfig`, `ping`, `dns` and `wget`
will report no interface. Everything else (install, VFS, editor, Rust core,
shell) works normally.

If you need working networking, use QEMU with `-device rtl8139` (below).

### Extra tips
* Convert the repo's disk image instead of creating a VDI by hand:
  `VBoxManage convertfromraw zilos.img zilos.vdi --format VDI`
* `VBoxManage startvm "ZilOS" --type headless` + `VBoxManage controlvm "ZilOS"`
  is handy if you want to script it.
* Guest Additions and clipboard integration do not exist for ZilOS (there is no
  guest OS interface) — use the serial console instead.

---

## 2. QEMU on Windows (full networking)

QEMU gives ZilOS the exact hardware it supports.

```powershell
# install once
winget install SoftwareFreedomConservancy.QEMU

# boot the ISO with an IDE disk and the RTL8139 NIC ZilOS knows
qemu-system-i386.exe -m 64 -cdrom zilos-v1.2.0.iso `
  -drive file=zilos.img,format=raw,if=ide `
  -netdev user,id=n0 -device rtl8139,netdev=n0 `
  -serial stdio
```

* `-serial stdio` mirrors the VGA screen to the console, so you get a text
  log of the boot even from a terminal.
* The first boot runs the installer, the second one goes to the shell.
* `-netdev user` is QEMU's built-in NAT + DHCP server, so `net apply` (if
  configured with `method=dhcp`) gets an address and `ping`/`dns`/`wget` can be
  tested. For an HTTP test, remember ZilOS has no TLS: use plain `http://` URLs.

Prefer a GUI? Drop `-serial stdio` and keep the default window.

---

## 3. WSL2 alternative

Inside WSL2 (Ubuntu) the Linux instructions work unchanged:

```bash
sudo apt install build-essential nasm qemu-system-x86 grub-pc-bin xorriso mtools
make iso && make run-vbox
```

`make run-vbox` uses the same device layout VirtualBox gives you, which is a
quick way to check something before blaming the hypervisor.

---

## Troubleshooting

| Symptom | Cause / fix |
| --- | --- |
| GRUB menu, then nothing | ISO truncated — re-download and check the SHA256 in the release notes. |
| `ATA: No drive detected` | Controller is not IDE, or no hard disk attached. |
| `No ATA disk attached - starting a LIVE session` | Same as above: ZilOS keeps running from RAM but nothing is saved. |
| `NIC: no RTL8139 found` | Expected on VirtualBox. Use QEMU with `-device rtl8139`. |
| `no such device: /boot/zilos.bin` in GRUB | The ISO was modified or the download is corrupt. |
| VM won't start: hardware virtualisation disabled | Enable VT-x/AMD-V in the BIOS/UEFI. |
| Screen is blank but the VM is running | VirtualBox may hand over a graphics mode ZilOS does not set up; make sure the machine type is `Other/Unknown (32-bit)` and the RAM is at least 32 MB. |
