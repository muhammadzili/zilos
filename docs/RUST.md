# The ZilOS Rust core

ZilOS is a C++ kernel, but since v1.2.0 part of it is written in Rust and linked
straight into `zilos.bin`. This document explains how that works and how to add
more Rust code.

## Why

* Prove the kernel can host a second language runtime with zero dependencies.
* Get memory-safe code for the fiddly parts (hashing, formatting, arithmetic)
  without pulling in libc or an allocator.
* Keep a clean, small C ABI boundary that is easy to audit.

## How it is built

`rust/` is a normal cargo crate with a few non-standard settings:

```
rust/Cargo.toml          crate-type = ["staticlib"], panic = "abort"
rust/.cargo/config.toml  target = i686-unknown-none, build-std = core + compiler_builtins
rust/rust-toolchain.toml nightly + rust-src
rust/src/lib.rs          #![no_std] implementation
rust/build.rs            bakes the building rustc version into the kernel
```

`i686-unknown-none` is a tier-3 bare metal target, so `core` and
`compiler_builtins` are compiled from source (`-Zbuild-std`), which needs the
nightly toolchain plus the `rust-src` component:

```bash
rustup toolchain install nightly --component rust-src
make rust          # builds rust/target/i686-unknown-none/release/libzilos_rust.a
```

The Makefile passes that archive to `ld` together with the C++ objects and
defines `-DZILOS_HAVE_RUST`, so the C++ side knows the real core is present.

Building with `make RUST=0` skips the crate entirely. In that case
`src/kernel/rust_fallback.cpp` provides the same symbols (and
`zilos_rust_available()` returns 0) so the kernel still links and the `rust`
command honestly reports "not linked".

## The C ABI

`src/include/rust/zilos_rust.hpp` declares everything C++ may call:

| Symbol | Purpose |
| --- | --- |
| `zilos_rust_available()` | 1 = real Rust lib linked |
| `zilos_rust_version()` | `"zilos_rust 0.1.0 / rustc 1.102.0-nightly ..."` |
| `zilos_rust_crc32(ptr, len)` | CRC32 (IEEE, poly 0xEDB88320) |
| `zilos_rust_fnv1a(ptr, len)` | FNV-1a 32 bit hash |
| `zilos_rust_hex32(value, out)` | writes 8 lowercase hex chars |
| `zilos_rust_bench(n)` | wrapping-arith benchmark, returns the accumulator |
| `zilos_rust_selftest()` | bitmask of 4 internal checks |
| `zilos_rust_selftest_count()` | how many checks exist |

Rules for the boundary:

* everything is `extern "C"`, no Rust types leak out;
* no allocation, no `core::fmt`, no floats (the kernel never enables the FPU);
* raw pointers are checked for null before being turned into slices;
* the Rust panic handler calls `zilos_kernel_panic(msg, len)` implemented in
  `src/kernel/panic.cpp`, which prints to VGA + COM1 and halts.

## It is verified at boot, not just linked

`kernel_main()` runs `zilos_rust_selftest()` right after memory is up and prints
the result:

```
Rust core: 4/4 checks passed (zilos_rust 0.1.0 / rustc ...)
```

`scripts/qemu-smoke.sh` asserts on that line, so a broken Rust core fails CI
instead of silently linking. The same checks are available from the shell with
`rust` and `crc` (test vectors: `crc32("123456789") == 0xCBF43926`,
`fnv1a("hello") == 0x4F9F2CAB`).

## Adding a function

1. Add it to `rust/src/lib.rs`:

   ```rust
   #[no_mangle]
   pub extern "C" fn zilos_rust_add(a: u32, b: u32) -> u32 {
       a.wrapping_add(b)
   }
   ```

2. Declare it in `src/include/rust/zilos_rust.hpp`.
3. Call it from C++ (see `src/user/cli/commands_rust.cpp` for the pattern).
4. If it is worth guarding, add a check to `zilos_rust_selftest()` and bump
   `zilos_rust_selftest_count()` — the boot line and CI pick it up for free.
5. If you added a new symbol, add a matching stub in
   `src/kernel/rust_fallback.cpp` so `make RUST=0` keeps working.

## Things to watch out for

* **No SSE.** The kernel never enables SSE/FPU state, so the code (and the
  `core` it is built against) must not emit SSE instructions. Keep floats out;
  `objdump -d` on the archive should show zero `xmm` usage.
* **Alignment matters** for the arrays and slices you pass in: keep to
  naturally aligned buffers.
* **Keep `panic = "abort"`** — there is no unwinder and no `eh_personality`.
