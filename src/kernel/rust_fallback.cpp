/**
 * @file rust_fallback.cpp
 * @brief C++ stub used when the kernel is built without the Rust core.
 *
 * `make RUST=0` skips the rust/ crate (handy on machines without a nightly
 * toolchain + rust-src). The kernel still links because these symbols exist,
 * but `zilos_rust_available()` returns 0 so the `rust` shell command can say so
 * instead of pretending.
 */

#ifndef ZILOS_HAVE_RUST

#include "rust/zilos_rust.hpp"

extern "C" {

uint32_t zilos_rust_available() { return 0; }

const char* zilos_rust_version() {
    return "zilos_rust not linked (build with Rust support)\0";
}

uint32_t zilos_rust_crc32(const void* data, size_t len) {
    const uint8_t* bytes = (const uint8_t*)data;
    uint32_t crc = 0xFFFFFFFF;
    for (size_t i = 0; data && i < len; i++) {
        crc ^= bytes[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = (uint32_t)(-(int32_t)(crc & 1));
            crc = (crc >> 1) ^ (0xEDB88320 & mask);
        }
    }
    return ~crc;
}

uint32_t zilos_rust_fnv1a(const void* data, size_t len) {
    const uint8_t* bytes = (const uint8_t*)data;
    uint32_t hash = 0x811C9DC5;
    for (size_t i = 0; data && i < len; i++) {
        hash ^= bytes[i];
        hash *= 0x01000193;
    }
    return hash;
}

uint32_t zilos_rust_bench(uint32_t iterations) {
    uint32_t acc = 0x12345678;
    for (uint32_t i = 0; i < iterations; i++) {
        acc = acc * 1664525u + 1013904223u;
        uint32_t rot = (i << 7) | (i >> 25);
        acc ^= rot;
    }
    return acc;
}

size_t zilos_rust_hex32(uint32_t value, char* out) {
    const char* hex = "0123456789abcdef";
    for (int i = 0; i < 8; i++) {
        out[i] = hex[(value >> (28 - i * 4)) & 0xF];
    }
    return 8;
}

uint32_t zilos_rust_selftest() { return 0; }
uint32_t zilos_rust_selftest_count() { return 0; }

}

#endif // ZILOS_HAVE_RUST
