# try.hasuite.me — zilOS in the browser

A shared QEMU vm whose vga output is streamed to the page with noVNC. Nothing
to install on your side: open the page, click the screen, type.

    vm.js       spawns qemu (setup = fresh 64 MB disk, live = ram only)
    server.js   static files, /api/status, /api/reset?mode=setup|live, and the
                websocket at /ws that proxies to the vnc port on 127.0.0.1
    index.html  the page: noVNC core + a small toolbar (mode, reset, ctrl+alt+del)

## run it

    cd /opt/zilos-try
    curl -sL https://github.com/novnc/noVNC/archive/refs/tags/v1.6.0.tar.gz | tar xz
    cp -r noVNC-1.6.0/{core,app,vendor} public/
    cp zilos-v1.2.1.iso zilos.iso
    npm install ws
    PORT=31990 node server.js

Then point a cloudflared ingress (`try.hasuite.me`) at 127.0.0.1:31990.
Websockets pass through the tunnel, so no extra port has to be exposed.

## notes

- one vm, shared: everyone sees the same screen, `reset` gives you a fresh one
- the vm starts on page load and stops a few minutes after the last viewer
  leaves (IDLE_MINUTES), 64 MB of ram and one core while it runs
- the vnc port is bound to 127.0.0.1, only the proxy can reach it
- vnc gives the guest real ps/2 keyboard and mouse events, so no driver work is
  needed on either side
