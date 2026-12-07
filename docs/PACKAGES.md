# Packages

zilOS has a package manager and a public repository at
**http://pkg.hasuite.me/zilos** (plain http, because the kernel has no TLS).

```text
pkg update                 fetch the index
pkg avail                  everything available (* = installed)
pkg search <text>          search names and summaries
pkg info <name>            details for one package
pkg install <name>         download + install
pkg remove <name>          uninstall
pkg repo                   print the repository url
pkg repo <url>             point at another repository
```

The repository url is a single line in `/etc/pkg/repo.conf`:

```
http://pkg.hasuite.me/zilos
```

Edit it with `edit /etc/pkg/repo.conf` or `pkg repo <url>`. Nothing is compiled
in, so a mirror only has to serve two paths.

## What a package can be

zilOS has no native code loading (no ELF loader, no user mode), so a package is
either a **script** or a set of **files**:

| type | what happens |
| --- | --- |
| `script` | payload is written to `/bin/<name>` and runs like a builtin |
| `files` | payload is a series of `>>> /path` blocks written into the VFS |

Scripts are executed line by line by the shell, one command per line, `#` starts
a comment, `$*` / `$1..$9` expand to the arguments. There are no loops or
conditionals yet — a script is a small recipe, not a shell language.

## Package file

```
ZPKG1
name=taskmgr
version=1.0
type=script
desc=process viewer: list tasks, kill by pid
---
# taskmgr - opens the task manager
tasks
```

A `files` package instead looks like:

```
ZPKG1
name=motd-plain
version=1.0
type=files
desc=replaces /etc/motd with a short banner
---
>>> /etc/motd
zilOS 1.2.1 - help for commands, pkg avail for packages
```

## Repository layout

```
index.txt                 name|version|size|type|summary
pkgs/<name>-<ver>.zpkg    the package text
index.html                the human page served at the same url
```

`index.txt` is parsed line by line; `#` lines are comments.

## Running your own repository

```bash
mkdir -p myrepo/pkgs
printf 'ZPKG1\nname=hello\nversion=1.0\ntype=script\ndesc=prints a line\n---\necho hi\n' \
  > myrepo/pkgs/hello-1.0.zpkg
printf 'name|version|size|type|summary\nhello|1.0|%s|script|prints a line\n' \
  "$(stat -c%s myrepo/pkgs/hello-1.0.zpkg)" > myrepo/index.txt

python3 -m http.server 8000     # in myrepo/
```

Then in zilOS:

```text
pkg repo http://10.0.2.2:8000
pkg update
pkg install hello
hello
```

(QEMU user networking maps the host to `10.0.2.2`, which is handy for testing.)

## Installed state

```
/var/lib/pkg/installed     name|version|file1,file2
/var/cache/pkg/index.txt   the last fetched index
/var/log/panic.log         last panic (not a package, but same idea)
```

`pkg install` writes the VFS back to the disk, so installed packages survive a
reboot.