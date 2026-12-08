// zilOS try - the QEMU side.
//
// One shared VM, two ways to boot it:
//   setup  blank 64 MB disk  -> the installer wizard, the disk is wiped on start
//   live   no disk at all    -> read only session in ram
//
// The screen is exported over VNC on 127.0.0.1 only; server.js proxies the
// websocket from the browser to that port, so nothing but the proxy can reach
// the VM.

const { spawn } = require('node:child_process');
const fs = require('node:fs');
const path = require('node:path');

const DIR = __dirname;
const ISO = path.join(DIR, 'zilos.iso');
const DISK = path.join(DIR, 'disk.img');
const SERIAL = path.join(DIR, 'serial.log');
const MONITOR = path.join(DIR, 'monitor.sock');
const VNC_DISPLAY = 10;          // 5900 + 10
const VNC_PORT = 5900 + VNC_DISPLAY;
const DISK_MB = 64;
let proc = null;
let mode = 'setup';
let startedAt = 0;
let lastError = '';
let stopTimer = null;

function log(...args) {
    console.log(new Date().toISOString(), ...args);
}

function wipeDisk() {
    fs.writeFileSync(DISK, Buffer.alloc(DISK_MB * 1024 * 1024));
}

function args() {
    const a = [
        '-m', '64',
        '-vga', 'std',
        '-cdrom', ISO,
        '-boot', 'd',
        '-vnc', `127.0.0.1:${VNC_DISPLAY}`,
        '-serial', `file:${SERIAL}`,
        '-monitor', `unix:${MONITOR},server,nowait`,
        '-netdev', 'user,id=n0',
        '-device', 'rtl8139,netdev=n0',
        '-rtc', 'base=utc',
        '-no-reboot',
    ];
    if (mode === 'setup') {
        a.push('-drive', `file=${DISK},format=raw,index=0,media=disk,if=ide`);
    }
    return a;
}

function state() {
    return {
        state: proc ? 'running' : 'stopped',
        mode,
        pid: proc ? proc.pid : null,
        uptime: proc ? Math.round((Date.now() - startedAt) / 1000) : 0,
        error: lastError,
        vnc: VNC_PORT,
    };
}

function start(wanted) {
    if (wanted) mode = wanted;
    if (proc) return state();

    if (!fs.existsSync(ISO)) {
        lastError = 'iso missing';
        log('cannot start:', lastError);
        return state();
    }
    if (mode === 'setup') wipeDisk();
    if (fs.existsSync(MONITOR)) fs.unlinkSync(MONITOR);
    try {
        fs.writeFileSync(SERIAL, '');
    } catch (e) {
        lastError = e.message;
    }

    lastError = '';
    log('starting qemu', mode);
    proc = spawn('qemu-system-i386', args(), { stdio: ['ignore', 'ignore', 'pipe'] });
    startedAt = Date.now();

    proc.stderr.on('data', (d) => {
        const text = d.toString().trim();
        if (text) log('qemu:', text);
    });
    proc.on('exit', (code) => {
        log('qemu exited', code);
        proc = null;
    });

    // the vnc port takes a moment to open; the proxy retries, so nothing here
    return state();
}

function stop() {
    if (stopTimer) {
        clearTimeout(stopTimer);
        stopTimer = null;
    }
    if (!proc) return state();
    log('stopping qemu');
    const p = proc;
    proc = null;
    try {
        p.kill('SIGTERM');
        setTimeout(() => { try { p.kill('SIGKILL'); } catch (_) { /* gone */ } }, 2000);
    } catch (_) { /* already gone */ }
    return state();
}

function restart(wanted) {
    stop();
    mode = wanted || mode;
    return start(mode);
}

// stop the VM a while after the last viewer leaves, so an idle box is not
// burning a core for nobody
function scheduleIdleStop(minutes) {
    if (stopTimer) clearTimeout(stopTimer);
    stopTimer = setTimeout(() => {
        log('idle timeout, stopping');
        stop();
    }, minutes * 60 * 1000);
}

function cancelIdleStop() {
    if (stopTimer) {
        clearTimeout(stopTimer);
        stopTimer = null;
    }
}

module.exports = { start, stop, restart, state, scheduleIdleStop, cancelIdleStop, VNC_PORT };
