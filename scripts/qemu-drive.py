#!/usr/bin/env python3
"""
Drive ZilOS inside QEMU without a human at the keyboard.

Boots the ISO in QEMU, types shell commands through the QEMU monitor
(`sendkey`), then dumps:

  * the serial log (everything the kernel printed, VGA is mirrored to COM1)
  * a screenshot of the text console (screendump -> PNG)

Usage:
    python3 scripts/qemu-drive.py                     # default command list
    python3 scripts/qemu-drive.py --iso zilos.iso --disk build/test-disk.img
    python3 scripts/qemu-drive.py --cmds "uname;free;rust"

This is the tool used to eyeball shell features (history, tab completion,
rust/bench/crc) without sitting in front of a VM.
"""

import argparse
import os
import socket
import subprocess
import sys
import time
from pathlib import Path

KEYS = {
    ' ': 'spc', '\n': 'ret', '\t': 'tab', '-': 'minus', '=': 'equal',
    '/': 'slash', '.': 'dot', ',': 'comma', ';': 'semicolon', "'": 'apostrophe',
    '[': 'bracket_left', ']': 'bracket_right', '\\': 'backslash', '`': 'grave_accent',
}

SHIFTED = {
    '_': 'minus', ':': 'semicolon', '"': 'apostrophe', '~': 'grave_accent',
    '|': 'backslash', '{': 'bracket_left', '}': 'bracket_right', '+': 'equal',
    '!': '1', '@': '2', '#': '3', '$': '4', '%': '5', '^': '6',
    '&': '7', '*': '8', '(': '9', ')': '0', '<': 'comma', '>': 'dot', '?': 'slash',
}


def keynames(text):
    for ch in text:
        if ch in KEYS:
            yield KEYS[ch]
        elif ch in SHIFTED:
            yield f"shift-{SHIFTED[ch]}"
        elif ch.isalnum():
            yield ch.lower()
        else:
            raise ValueError(f"no key mapping for {ch!r}")


class Monitor:
    def __init__(self, path, timeout=10.0):
        self.path = path
        self.timeout = timeout
        deadline = time.time() + timeout
        while time.time() < deadline:
            try:
                self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                self.sock.connect(path)
                self.sock.settimeout(1.0)
                break
            except (FileNotFoundError, ConnectionRefusedError):
                time.sleep(0.2)
        else:
            raise RuntimeError("QEMU monitor socket never appeared")
        time.sleep(0.3)
        self.drain()

    def drain(self):
        try:
            while True:
                if not self.sock.recv(65536):
                    return
        except socket.timeout:
            return

    def cmd(self, line, settle=0.25):
        self.sock.sendall((line + "\n").encode())
        time.sleep(settle)
        self.drain()

    def type_text(self, text, per_key=0.03, enter=True):
        for name in keynames(text):
            self.cmd(f"sendkey {name}", settle=per_key)
        if enter:
            self.cmd("sendkey ret", settle=0.3)

    def sendkey(self, name, settle=0.2):
        self.cmd(f"sendkey {name}", settle=settle)


def ppm_to_png(ppm_path, png_path):
    try:
        from PIL import Image
    except ImportError:
        print("PIL missing, leaving the raw screendump in place")
        return None
    img = Image.open(ppm_path)
    img = img.resize((img.width * 2, img.height * 2), Image.Resampling.NEAREST)
    img.save(png_path)
    return png_path


def main():
    here = Path(__file__).resolve().parent.parent
    ap = argparse.ArgumentParser()
    ap.add_argument("--iso", default=str(here / "zilos.iso"))
    ap.add_argument("--disk", default=str(here / "build" / "test-disk.img"),
                    help="existing disk image with ZilOS installed (skips the installer)")
    ap.add_argument("--work", default=str(here / "build"))
    ap.add_argument("--boot-wait", type=float, default=7.0)
    ap.add_argument("--cmds", default=";".join([
        "help",
        "uname",
        "rust",
        "crc",
        "crc .zilos_config",
        "bench 200000",
        "date",
        "uptime",
        "free",
        "ls",
        "echo zilos rocks",
        "sysinfo",
        "dmesg",
    ]))
    ap.add_argument("--extra-keys", default="history,completion",
                    help="history / completion / none")
    ap.add_argument("--keep-running", action="store_true")
    args = ap.parse_args()

    work = Path(args.work)
    work.mkdir(parents=True, exist_ok=True)
    log = work / "drive-serial.log"
    ppm = work / "drive-screen.ppm"
    mon = work / "drive-monitor.sock"

    for f in (log, ppm, mon):
        if f.exists():
            f.unlink()

    cmd = [
        "qemu-system-i386", "-m", "64",
        "-display", "none",
        "-serial", f"file:{log}",
        "-no-reboot",
        "-monitor", f"unix:{mon},server,nowait",
        "-netdev", "user,id=n0", "-device", "rtl8139,netdev=n0",
        "-cdrom", args.iso, "-boot", "d",
    ]
    if args.disk and Path(args.disk).exists():
        cmd += ["-drive", f"file={args.disk},format=raw,index=0,media=disk,if=ide"]

    print("qemu:", " ".join(cmd))
    proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)

    try:
        mon_ctl = Monitor(str(mon))
        print(f"waiting {args.boot_wait}s for the shell...")
        time.sleep(args.boot_wait)

        for raw in args.cmds.split(";"):
            cmdline = raw.strip()
            if not cmdline:
                continue
            if cmdline == "top":
                mon_ctl.type_text("top")
                time.sleep(2)
                mon_ctl.sendkey("q", settle=0.5)
                continue
            print(f"  > {cmdline}")
            mon_ctl.type_text(cmdline)
            time.sleep(0.4)

        if args.extra_keys == "history":
            print("  > [Up][Up] (command history)")
            mon_ctl.sendkey("up", settle=0.4)
            mon_ctl.sendkey("up", settle=0.4)
            mon_ctl.sendkey("ret", settle=0.4)

        if args.extra_keys == "completion":
            print("  > [tab] completion of 'ru'")
            mon_ctl.type_text("ru", enter=False)
            mon_ctl.sendkey("tab", settle=0.6)

        mon_ctl.cmd(f"screendump {ppm}", settle=1.0)
        mon_ctl.cmd("info registers", settle=0.5)

        if args.keep_running:
            print("VM still running, ctrl-c to stop")
            while True:
                time.sleep(1)
    finally:
        if not args.keep_running:
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()

    png = ppm_to_png(str(ppm), str(work / "drive-screen.png"))
    print()
    print("=" * 70)
    print("SERIAL LOG")
    print("=" * 70)
    print(log.read_text(errors="replace") if log.exists() else "(no log)")
    if png:
        print(f"\nscreenshot: {png}")


if __name__ == "__main__":
    sys.exit(main())
