#!/usr/bin/env node
/**
 * zilOS web terminal — runs the real kernel in QEMU and bridges its COM1 to a
 * browser over WebSocket.
 *
 *   HTTP  : page, /api/status
 *   WS    : {t:'k',d:'...'} keys, {t:'reset'}, {t:'power'}, {t:'factory'}
 *   QEMU  : -serial stdio  (kernel mirrors VGA to COM1, and reads input from it)
 *           -monitor unix socket (system_reset)
 *
 * One shared VM: every visitor sees the same screen and can type. "Factory"
 * restores the pristine disk image so the demo can't stay broken.
 */

'use strict';

const http = require('http');
const fs = require('fs');
const path = require('path');
const net = require('net');
const { spawn } = require('child_process');
const { WebSocketServer } = require('ws');

const PORT = Number(process.env.PORT || 31980);
const ROOT = __dirname;
const ISO = path.join(ROOT, 'zilos.iso');
const DISK = path.join(ROOT, 'disk.img');
const GOLDEN = path.join(ROOT, 'disk.golden.img');
const MON = '/run/zilos-web/monitor.sock';
const QEMU = process.env.QEMU || '/usr/bin/qemu-system-i386';

const MAX_CLIENTS = 24;
const RING_BYTES = 48 * 1024;

let qemu = null;
let state = 'starting';
let startedAt = Date.now();
let serialRing = '';
const clients = new Set();
let inputQueue = [];
let restartTimer = null;

function log(...args) {
    console.log(new Date().toISOString(), ...args);
}

function broadcast(obj) {
    const msg = JSON.stringify(obj);
    for (const ws of clients) {
        if (ws.readyState === 1) ws.send(msg);
    }
}

function pushSerial(text) {
    serialRing += text;
    if (serialRing.length > RING_BYTES) {
        serialRing = serialRing.slice(-RING_BYTES);
    }
    broadcast({ t: 'o', d: text });
}

function ensureDirs() {
    try { fs.mkdirSync('/run/zilos-web', { recursive: true }); } catch {}
    if (!fs.existsSync(GOLDEN)) {
        fs.copyFileSync(DISK, GOLDEN);
        log('golden disk image created');
    }
}

function monitorCommand(cmd) {
    return new Promise((resolve) => {
        const sock = net.createConnection(MON);
        let done = false;
        const finish = (ok) => {
            if (done) return;
            done = true;
            try { sock.end(); } catch {}
            resolve(ok);
        };
        sock.on('connect', () => sock.write(cmd + '\n'));
        sock.on('data', () => { /* banner */ });
        sock.on('error', () => finish(false));
        setTimeout(() => finish(true), 400);
    });
}

function startQemu(reason) {
    if (qemu) return;

    try { fs.unlinkSync(MON); } catch {}

    state = 'booting';
    startedAt = Date.now();
    serialRing = '';
    broadcast({ t: 'state', state, reason });

    const args = [
        '-m', '64',
        '-display', 'none',
        '-serial', 'stdio',
        '-monitor', `unix:${MON},server,nowait`,
        '-cdrom', ISO,
        '-boot', 'd',
        '-drive', `file=${DISK},format=raw,index=0,media=disk,if=ide`,
        '-netdev', 'user,id=n0',
        '-device', 'rtl8139,netdev=n0',
        '-rtc', 'base=utc',
        '-name', 'zilOS',
    ];

    qemu = spawn(QEMU, args, { stdio: ['pipe', 'pipe', 'pipe'] });
    log('qemu started pid', qemu.pid, reason || '');

    qemu.stdout.setEncoding('latin1');
    qemu.stdout.on('data', (chunk) => {
        pushSerial(chunk);
        if (state === 'booting' && /successfully booted/.test(serialRing)) {
            state = 'running';
            broadcast({ t: 'state', state });
            log('kernel booted, shell is live');
        }
    });

    qemu.stderr.on('data', (chunk) => {
        const text = chunk.toString();
        if (!/^qemu-system/.test(text)) log('qemu stderr:', text.trim());
    });

    qemu.on('exit', (code, signal) => {
        log('qemu exited', code, signal);
        qemu = null;
        state = 'restarting';
        broadcast({ t: 'state', state });
        if (restartTimer) clearTimeout(restartTimer);
        restartTimer = setTimeout(() => startQemu('auto-restart after exit'), 1500);
    });

    qemu.stdin.on('error', () => {});
}

function stopQemu() {
    if (restartTimer) { clearTimeout(restartTimer); restartTimer = null; }
    if (!qemu) return Promise.resolve();
    const p = qemu;
    qemu = null;
    try { p.kill('SIGTERM'); } catch {}
    return new Promise((resolve) => {
        const t = setTimeout(() => { try { p.kill('SIGKILL'); } catch {} resolve(); }, 1500);
        p.on('exit', () => { clearTimeout(t); resolve(); });
    });
}

async function powerCycle(factory) {
    broadcast({ t: 'state', state: 'restarting' });
    state = 'restarting';
    await stopQemu();

    if (factory) {
        try {
            fs.copyFileSync(GOLDEN, DISK);
            log('disk restored from golden image');
        } catch (e) {
            log('could not restore disk:', e.message);
        }
    }

    if (restartTimer) { clearTimeout(restartTimer); restartTimer = null; }
    startQemu(factory ? 'factory reset' : 'power cycle');
}

// ------------------------------------------------------------------ http

const MIME = {
    '.html': 'text/html; charset=utf-8',
    '.js': 'text/javascript; charset=utf-8',
    '.css': 'text/css; charset=utf-8',
    '.png': 'image/png',
    '.svg': 'image/svg+xml',
    '.ico': 'image/x-icon',
};

const server = http.createServer((req, res) => {
    if (req.url === '/api/status') {
        const body = JSON.stringify({
            state,
            uptime: Math.floor((Date.now() - startedAt) / 1000),
            clients: clients.size,
            pid: qemu ? qemu.pid : null,
        });
        res.writeHead(200, { 'content-type': 'application/json' });
        res.end(body);
        return;
    }

    let file = req.url.split('?')[0];
    if (file === '/' || file === '') file = '/index.html';
    if (file.includes('..')) { res.writeHead(400); res.end('bad path'); return; }

    const full = path.join(ROOT, 'public', file);
    fs.readFile(full, (err, data) => {
        if (err) {
            res.writeHead(404, { 'content-type': 'text/plain' });
            res.end('not found\n');
            return;
        }
        res.writeHead(200, {
            'content-type': MIME[path.extname(full)] || 'application/octet-stream',
            'cache-control': 'no-cache',
        });
        res.end(data);
    });
});

// ------------------------------------------------------------------- ws

const wss = new WebSocketServer({ server, path: '/ws', maxPayload: 8 * 1024 });

wss.on('connection', (ws, req) => {
    if (clients.size >= MAX_CLIENTS) {
        ws.send(JSON.stringify({ t: 'o', d: '\r\n[too many viewers, try again in a bit]\r\n' }));
        ws.close();
        return;
    }

    clients.add(ws);
    log('client connected', req.socket.remoteAddress, 'total', clients.size);
    broadcast({ t: 'count', n: clients.size });

    ws.send(JSON.stringify({ t: 'state', state, hello: true }));
    if (serialRing) ws.send(JSON.stringify({ t: 'o', d: serialRing }));

    ws.on('message', (raw) => {
        let msg;
        try { msg = JSON.parse(raw.toString()); } catch { return; }

        if (msg.t === 'k' && typeof msg.d === 'string') {
            // pace the bytes: the 16550 FIFO is 16 bytes, dumping a paste in one
            // go drops characters
            for (const ch of msg.d) {
                if (ch === '\0') continue;
                inputQueue.push(ch);
            }
            if (inputQueue.length > 4096) inputQueue = inputQueue.slice(-4096);
            return;
        }

        if (msg.t === 'reset') {
            log('reset requested');
            monitorCommand('system_reset');
            return;
        }

        if (msg.t === 'power') {
            log('power cycle requested');
            powerCycle(false);
            return;
        }

        if (msg.t === 'factory') {
            log('factory reset requested');
            powerCycle(true);
        }
    });

    ws.on('close', () => {
        clients.delete(ws);
        broadcast({ t: 'count', n: clients.size });
    });

    ws.on('error', () => {});
});

// 1 byte every 2 ms -> ~500 bytes/s, fast enough for typing, safe for the FIFO
setInterval(() => {
    if (!qemu || !qemu.stdin.writable || inputQueue.length === 0) return;
    const ch = inputQueue.shift();
    try { qemu.stdin.write(ch); } catch {}
}, 2);

// ------------------------------------------------------------------ boot

ensureDirs();

if (!fs.existsSync(ISO) || !fs.existsSync(DISK)) {
    console.error('missing ISO or disk image in', ROOT);
    process.exit(1);
}

server.listen(PORT, '127.0.0.1', () => {
    log(`zilOS web terminal on http://127.0.0.1:${PORT}`);
    startQemu('initial boot');
});

function shutdown() {
    log('shutting down');
    stopQemu().then(() => process.exit(0));
    setTimeout(() => process.exit(0), 2500);
}

process.on('SIGTERM', shutdown);
process.on('SIGINT', shutdown);