// zilOS try - http + websocket server.
//
//  GET  /                 the page (noVNC embedded, minimal ui)
//  GET  /core /app /vendor  noVNC modules
//  GET  /api/status       vm state for the toolbar
//  POST /api/reset?mode=setup|live
//  WS   /ws               byte pipe to the qemu vnc port
//
// The vm is started on the first websocket connection and stopped again a few
// minutes after the last viewer leaves.

const http = require('node:http');
const fs = require('node:fs');
const net = require('node:net');
const path = require('node:path');
const { WebSocketServer } = require('ws');
const vm = require('./vm.js');

const PORT = Number(process.env.PORT || 31990);
const PUBLIC = path.join(__dirname, 'public');
const IDLE_MINUTES = Number(process.env.IDLE_MINUTES || 4);
const MAX_VIEWERS = Number(process.env.MAX_VIEWERS || 6);

const MIME = {
    '.html': 'text/html; charset=utf-8',
    '.js': 'text/javascript; charset=utf-8',
    '.mjs': 'text/javascript; charset=utf-8',
    '.css': 'text/css; charset=utf-8',
    '.json': 'application/json; charset=utf-8',
    '.png': 'image/png',
    '.svg': 'image/svg+xml',
    '.woff2': 'font/woff2',
    '.ico': 'image/x-icon',
    '.txt': 'text/plain; charset=utf-8',
};

let viewers = 0;
let requests = 0;

function send(res, code, body, type) {
    res.writeHead(code, {
        'content-type': type || 'application/json; charset=utf-8',
        'cache-control': 'no-store',
    });
    res.end(body);
}

function serveFile(res, file) {
    fs.readFile(file, (err, data) => {
        if (err) {
            send(res, 404, JSON.stringify({ error: 'not found' }));
            return;
        }
        send(res, 200, data, MIME[path.extname(file).toLowerCase()] || 'application/octet-stream');
    });
}

const server = http.createServer((req, res) => {
    requests++;
    const url = new URL(req.url, 'http://localhost');
    const route = url.pathname;

    // start the vm while the page is still loading: the qemu boot hides behind
    // the page load instead of making the first websocket wait for it
    if (route === '/') {
        vm.cancelIdleStop();
        vm.start();
    }

    if (route === '/api/status') {
        const s = vm.state();
        send(res, 200, JSON.stringify({ ...s, viewers, requests }));
        return;
    }

    if (route === '/api/reset') {
        const mode = url.searchParams.get('mode');
        const wanted = mode === 'live' || mode === 'setup' ? mode : null;
        vm.cancelIdleStop();
        const s = vm.restart(wanted);
        send(res, 200, JSON.stringify({ ...s, viewers, requests }));
        return;
    }

    if (route === '/api/stop') {
        const s = vm.stop();
        send(res, 200, JSON.stringify({ ...s, viewers, requests }));
        return;
    }

    // static files, no directory listing, no escaping public/
    let rel = route === '/' ? '/index.html' : route;
    if (rel.includes('..')) {
        send(res, 400, JSON.stringify({ error: 'bad path' }));
        return;
    }
    const file = path.join(PUBLIC, rel);
    if (!file.startsWith(PUBLIC)) {
        send(res, 400, JSON.stringify({ error: 'bad path' }));
        return;
    }
    serveFile(res, file);
});

const wss = new WebSocketServer({ server, path: '/ws', maxPayload: 4 * 1024 * 1024 });

wss.on('connection', (ws) => {
    if (viewers >= MAX_VIEWERS) {
        ws.close(1013, 'too many viewers');
        return;
    }
    viewers++;
    vm.cancelIdleStop();
    const st = vm.start();
    console.log(new Date().toISOString(), 'viewer in', st.state, st.mode, 'viewers', viewers);

    let sock = null;
    let retries = 0;
    let closed = false;

    const cleanup = () => {
        if (closed) return;
        closed = true;
        viewers = Math.max(0, viewers - 1);
        console.log(new Date().toISOString(), 'viewer out, viewers', viewers);
        if (viewers === 0) vm.scheduleIdleStop(IDLE_MINUTES);
        if (sock) sock.destroy();
    };

    // the vnc port needs a moment after qemu starts
    const connectUpstream = () => {
        if (closed) return;
        sock = net.connect(vm.VNC_PORT, '127.0.0.1');
        sock.setNoDelay(true);

        sock.on('connect', () => {
            console.log(new Date().toISOString(), 'vnc up');
            retries = 0;
        });
        sock.on('data', (d) => {
            if (ws.readyState === ws.OPEN) ws.send(d, { binary: true });
        });
        sock.on('error', () => {
            if (closed) return;
            retries++;
            if (retries <= 30) setTimeout(connectUpstream, 500);
            else ws.close(1011, 'vnc unreachable');
        });
        sock.on('close', () => {
            if (!closed) ws.close(1011, 'vnc closed');
        });
    };

    ws.on('message', (data, isBinary) => {
        if (!sock || sock.destroyed) return;
        sock.write(isBinary ? data : Buffer.from(data));
    });
    ws.on('close', cleanup);
    ws.on('error', cleanup);

    connectUpstream();
});

server.listen(PORT, '127.0.0.1', () => {
    console.log(new Date().toISOString(), `zilos-try on http://127.0.0.1:${PORT}`);
});
