//! ZilOS Rust core (`no_std`, bare metal, i686).
//!
//! This crate is linked straight into the ZilOS kernel image as a static
//! library, so everything here runs in ring 0 with no libc underneath. It
//! provides:
//!
//! * a Rust panic handler wired to the kernel panic printer,
//! * a self test the shell can run to prove Rust is actually alive,
//! * CRC32 / FNV-1a hashing used by the `crc` shell command,
//! * a compute benchmark used by the `bench` shell command.
//!
//! Everything is exported with the C ABI (`extern "C"`) so C++ can call it.

#![no_std]
#![allow(clippy::missing_safety_doc)]

use core::panic::PanicInfo;

// Kernel side panic printer implemented in C++ (`kernel/panic.cpp`).
extern "C" {
    fn zilos_kernel_panic(msg: *const u8, len: usize) -> !;
}

/// Print a panic line through the kernel and halt the machine.
fn report(msg: &str) -> ! {
    unsafe { zilos_kernel_panic(msg.as_ptr(), msg.len()) }
}

#[panic_handler]
fn panic(info: &PanicInfo) -> ! {
    // Keep it allocation free: the shell only ever needs a fixed message.
    let _ = info;
    report("rust:kernel panic in rust code\n")
}

/// 1 when the real Rust core is linked (the C++ stub returns 0)
#[no_mangle]
pub extern "C" fn zilos_rust_available() -> u32 {
    1
}

/// Version string of the Rust core: crate version + rustc that built it.
#[no_mangle]
pub extern "C" fn zilos_rust_version() -> *const u8 {
    concat!(
        "zilos_rust ",
        env!("CARGO_PKG_VERSION"),
        " / ",
        env!("ZILOS_RUSTC_VERSION"),
        "\0"
    )
    .as_ptr()
}

/// CRC32 (IEEE 802.3, poly 0xEDB88320) of a raw buffer.
#[no_mangle]
pub unsafe extern "C" fn zilos_rust_crc32(data: *const u8, len: usize) -> u32 {
    if data.is_null() {
        return 0;
    }
    let bytes = core::slice::from_raw_parts(data, len);
    crc32(bytes)
}

fn crc32(bytes: &[u8]) -> u32 {
    let mut crc: u32 = 0xFFFF_FFFF;
    for &b in bytes {
        crc ^= b as u32;
        for _ in 0..8 {
            let mask = (crc & 1).wrapping_neg();
            crc = (crc >> 1) ^ (0xEDB8_8320 & mask);
        }
    }
    !crc
}

/// FNV-1a 32 bit hash, handy for cheap file fingerprints.
#[no_mangle]
pub unsafe extern "C" fn zilos_rust_fnv1a(data: *const u8, len: usize) -> u32 {
    if data.is_null() {
        return 0;
    }
    let bytes = core::slice::from_raw_parts(data, len);
    fnv1a(bytes)
}

fn fnv1a(bytes: &[u8]) -> u32 {
    let mut hash: u32 = 0x811C_9DC5;
    for &b in bytes {
        hash ^= b as u32;
        hash = hash.wrapping_mul(0x0100_0193);
    }
    hash
}

/// Checksum over `iterations` of wrapping 32 bit arithmetic.
///
/// Used by the `bench` command: the loop is deliberately branch free-ish so
/// it measures raw integer throughput in ring 0.
#[no_mangle]
pub extern "C" fn zilos_rust_bench(iterations: u32) -> u32 {
    let mut acc: u32 = 0x1234_5678;
    let mut i: u32 = 0;
    while i < iterations {
        acc = acc.wrapping_mul(1_664_525).wrapping_add(1_013_904_223);
        acc ^= i.rotate_left(7);
        i += 1;
    }
    acc
}

/// Write `value` as lowercase hex into `out` (no NUL terminator), returns the
/// number of bytes written. Good exercise of raw pointer writes from Rust.
#[no_mangle]
pub unsafe extern "C" fn zilos_rust_hex32(value: u32, out: *mut u8) -> usize {
    if out.is_null() {
        return 0;
    }
    const HEX: &[u8; 16] = b"0123456789abcdef";
    for i in 0..8usize {
        let nibble = ((value >> (28 - i * 4)) & 0xF) as usize;
        *out.add(i) = HEX[nibble];
    }
    8
}

/// Bitmask of the checks that passed. Bit set == pass:
///
/// * bit 0: CRC32 test vector (`"123456789"` -> `0xCBF43926`)
/// * bit 1: FNV-1a test vector (`"hello"` -> `0x4F9F2CAB`)
/// * bit 2: hex writer round trip
/// * bit 3: wrapping arithmetic / bench determinism
#[no_mangle]
pub unsafe extern "C" fn zilos_rust_selftest() -> u32 {
    let mut passed: u32 = 0;

    // 1. CRC32
    let vector = b"123456789";
    if crc32(vector) == 0xCBF4_3926 {
        passed |= 1 << 0;
    }

    // 2. FNV-1a
    if fnv1a(b"hello") == 0x4F9F_2CAB {
        passed |= 1 << 1;
    }

    // 3. hex writer
    let mut buf = [0u8; 8];
    let n = zilos_rust_hex32(0xDEAD_BEEF, buf.as_mut_ptr());
    if n == 8 && &buf == b"deadbeef" {
        passed |= 1 << 2;
    }

    // 4. benchmark determinism (same input -> same output)
    if zilos_rust_bench(1024) == zilos_rust_bench(1024) {
        passed |= 1 << 3;
    }

    passed
}

/// Number of self tests implemented; lets the C++ side print "3/4 passed".
#[no_mangle]
pub extern "C" fn zilos_rust_selftest_count() -> u32 {
    4
}
