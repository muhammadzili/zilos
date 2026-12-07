# zilOS in the browser (web terminal)

`https://zilos.lubu.biz.id` runs the **real kernel**. A single QEMU instance on
the VPS boots `zilos-v1.2.1.iso`, and its COM1 port is bridged to xterm.js in
the page over a WebSocket. Visitors type into the actual 32-bit OS; the buttons
reset it.

```
browser (xterm.js)  <--ws-->  node server.js  <--stdio-->  qemu-system-i386
                                   |                          ^
                                   +--- unix monitor socket --+  (system_reset)
```

## Why serial, not VNC

The kernel already mirrors every VGA character to COM1 and (since v1.2.1) reads
input from COM1 with ANSI decoding. So the whole OS fits through one text pipe:
no framebuffer streaming, ~10 KB/s, works on a phone, and every command is
copy-pasteable. The tradeoff is that anything drawn with cursor addressing (the
installer wizard, `top`) looks like a stream of redraws instead of a fixed
screen — that is why the demo boots straight into the shell.

## Files

| file | what |
| --- | --- |
| `server.js` | HTTP + WebSocket server, QEMU supervisor, input pacing, disk restore |
| `public/index.html` | the page: xterm.js, buttons, quick commands |
| `deploy.sh` | install to `/opt/zilos-web`, build the golden disk, enable the unit |
| `zilos-web.service` | systemd unit (port 31980, localhost only) |

## Deploy

```bash
# from the repo root, after building both ISOs:
make iso iso-test

sudo web/deploy.sh ./zilos-autoinstall.iso ./zilos-v1.2.1.iso
curl -s http://127.0.0.1:31980/api/status
```

The script installs into `/opt/zilos-web`, creates a 64 MB disk, installs zilOS
into it unattended (that image becomes `disk.golden.img`), and starts
`zilos-web.service` on `127.0.0.1:31980`.

## Expose it with a Cloudflare tunnel

The ingress is a normal HTTP origin — WebSockets pass through automatically:

```yaml
# /etc/cloudflared/<tunnel>/config.yml
ingress:
  - hostname: zilos.lubu.biz.id
    service: http://127.0.0.1:31980
    originRequest:
      connectTimeout: 30s
      httpHostHeader: zilos.lubu.biz.id
      keepAliveConnections: 32
      keepAliveTimeout: 90s
  - service: http_status:404
```

Then a proxied DNS record in the `lubu.biz.id` zone:

```
zilos   CNAME   <tunnel-id>.cfargotunnel.com   (proxied)
```

Restart cloudflared and the page is live over HTTPS/WSS.

## Controls

| control | what it does |
| --- | --- |
| click + type | sends keys to the guest's serial console |
| **Reset VM** | QEMU monitor `system_reset` — reboots the guest, disk untouched |
| **Power cycle** | kills and restarts QEMU |
| **Factory reset** | restores `disk.golden.img` over `disk.img`, then boots |
| **Ctrl+C / Ctrl+L** | sends `^C` (cancel the line) / `^L` (redraw) |
| quick command buttons | type `help`, `rust`, `bench`, `sysinfo`, ... for you |

## Notes / limits

* It is **one shared VM**: everybody sees the same screen and can type. The
  "viewers" pill shows how many people are attached.
* Input is paced at ~1 byte per 2 ms. The 16550 FIFO is 16 bytes deep, so
  dumping a long paste in one write drops characters.
* The golden disk image is what "Factory reset" restores, so a visitor can
  break the demo without it staying broken.
* The guest gets QEMU user-mode networking (`10.0.2.15`), so `address`, `dns`
  and (plain HTTP) `wget` work. There is no inbound path into the guest.
* The service listens on `127.0.0.1` only; the tunnel is the public door.