#pragma once

#include "utils/types.hpp"

/**
 * @file zilos_rust.hpp
 * @brief C ABI of the in-kernel Rust core (see `rust/` crate)
 *
 * The Rust static lib is linked straight into zilos.bin for
 * i686-unknown-none. When the build runs without Rust (`make RUST=0`) the stub
 * in kernel/rust_fallback.cpp provides the same symbols so the kernel still
 * links, and `zilos_rust_available()` reports 0.
 */

extern "C" {

/// "zilos_rust 0.1.0 / rustc 1.x" style version string
const char* zilos_rust_version();

/// CRC32 (IEEE) of a raw buffer
uint32_t zilos_rust_crc32(const void* data, size_t len);

/// FNV-1a 32 bit hash
uint32_t zilos_rust_fnv1a(const void* data, size_t len);

/// wrapping arithmetic benchmark loop, returns the accumulator
uint32_t zilos_rust_bench(uint32_t iterations);

/// writes 8 lowercase hex chars into `out`, returns bytes written
size_t zilos_rust_hex32(uint32_t value, char* out);

/// bitmask of passed internal checks (see rust/src/lib.rs)
uint32_t zilos_rust_selftest();

/// how many selftest bits are meaningful
uint32_t zilos_rust_selftest_count();

/// 1 when the real Rust lib is linked, 0 for the fallback stub
uint32_t zilos_rust_available();

}
