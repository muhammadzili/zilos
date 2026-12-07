/**
 * @file commands_rust.cpp
 * @brief shell commands that exercise the in-kernel Rust core
 *
 * Kept in its own translation unit so the C++/Rust boundary is easy to find:
 * everything below calls the `zilos_rust_*` C ABI declared in
 * include/rust/zilos_rust.hpp (real Rust lib, or the C++ stub when built with
 * RUST=0).
 */

#include "user/cli/commands.hpp"
#include "drivers/video/vga.hpp"
#include "drivers/serial/serial.hpp"
#include "arch/i386/timer.hpp"
#include "fs/vfs.hpp"
#include "rust/zilos_rust.hpp"
#include "utils/version.hpp"

static void print_u32(uint32_t value) {
    char buf[16];
    VGA::itoa(value, buf, 10);
    VGA::print(buf);
}

static void print_hex32(uint32_t value) {
    char buf[9];
    zilos_rust_hex32(value, buf);
    buf[8] = '\0';
    VGA::print("0x");
    VGA::print(buf);
}

void Commands::cmd_rust(const char* args) {
    if (args && strcmp(args, "bench")) {
        cmd_bench("100000");
        return;
    }

    bool linked = zilos_rust_available() != 0;

    VGA::println("=== Rust core (in-kernel) ===");
    VGA::print("  Build     : ");
    VGA::println(linked ? "linked (i686-unknown-none, no_std)" : "NOT linked (C++ stub)");
    VGA::print("  Version   : ");
    VGA::println(zilos_rust_version());

    uint32_t total = zilos_rust_selftest_count();
    uint32_t passed_mask = zilos_rust_selftest();

    uint32_t passed = 0;
    for (uint32_t i = 0; i < total; i++) {
        if (passed_mask & (1u << i)) passed++;
    }

    VGA::println("");
    VGA::println("  Self test:");
    VGA::print("    crc32  \"123456789\" -> 0xcbf43926   ");
    VGA::println((passed_mask & (1u << 0)) ? "[PASS]" : (linked ? "[FAIL]" : "[SKIP]"));
    VGA::print("    fnv1a  \"hello\"     -> 0x4f9f2cab   ");
    VGA::println((passed_mask & (1u << 1)) ? "[PASS]" : (linked ? "[FAIL]" : "[SKIP]"));
    VGA::print("    hex32  0xdeadbeef   -> \"deadbeef\"   ");
    VGA::println((passed_mask & (1u << 2)) ? "[PASS]" : (linked ? "[FAIL]" : "[SKIP]"));
    VGA::print("    bench  determinism                  ");
    VGA::println((passed_mask & (1u << 3)) ? "[PASS]" : (linked ? "[FAIL]" : "[SKIP]"));

    VGA::print("  Result    : ");
    print_u32(passed);
    VGA::print("/");
    print_u32(total);
    VGA::print(" checks passed (mask ");
    print_hex32(passed_mask);
    VGA::println(")");

    if (linked) {
        char msg[64];
        char hex[9];
        zilos_rust_hex32(passed_mask, hex);
        hex[8] = '\0';
        const char* prefix = "[rust] selftest mask=0x";
        int p = 0;
        for (int i = 0; prefix[i]; i++) msg[p++] = prefix[i];
        for (int i = 0; hex[i]; i++) msg[p++] = hex[i];
        msg[p] = '\0';
        Serial::println(msg);
    }
}

void Commands::cmd_bench(const char* args) {
    // default is big enough that the 100 Hz PIT can actually time it
    uint32_t iterations = 20000000;
    if (args && args[0]) {
        uint32_t val = 0;
        while (*args >= '0' && *args <= '9') {
            val = val * 10 + (uint32_t)(*args - '0');
            args++;
        }
        if (val > 0) iterations = val;
    }

    VGA::print("Rust bench: ");
    print_u32(iterations);
    VGA::println(" iterations of wrapping mul/add/xor...");

    uint32_t start_ticks = Timer::get_ticks();
    uint32_t checksum = zilos_rust_bench(iterations);
    uint32_t elapsed_ticks = Timer::get_ticks() - start_ticks;

    uint32_t freq = Timer::get_frequency();
    uint32_t elapsed_ms = Timer::ticks_to_ms(elapsed_ticks);

    VGA::print("  checksum     : ");
    print_hex32(checksum);
    VGA::println("");

    VGA::print("  elapsed      : ");
    print_u32(elapsed_ticks);
    VGA::print(" ticks (");
    print_u32(elapsed_ms);
    VGA::println(" ms)");

    VGA::print("  throughput   : ");
    if (elapsed_ms == 0) {
        VGA::println("too fast to measure (bump the iteration count)");
    } else {
        // ops per second = iterations / (elapsed_ms / 1000)
        uint32_t ops_per_sec = (uint32_t)(((uint64_t)iterations * 1000) / elapsed_ms);
        print_u32(ops_per_sec / 1000);
        VGA::print("k ops/sec (");
        print_u32(freq);
        VGA::println(" Hz PIT)");
    }

    VGA::print("  where        : ");
    VGA::println("rust/src/lib.rs::zilos_rust_bench()");
}

void Commands::cmd_crc(const char* args) {
    if (!args || !args[0]) {
        // no argument: prove the hash functions with known vectors
        const char* vector = "123456789";
        uint32_t crc = zilos_rust_crc32(vector, 9);
        uint32_t fnv = zilos_rust_fnv1a("hello", 5);

        VGA::println("Rust hash self test:");
        VGA::print("  crc32(\"123456789\") = ");
        print_hex32(crc);
        VGA::println(crc == 0xCBF43926 ? "  [PASS]" : "  [FAIL]");
        VGA::print("  fnv1a(\"hello\")     = ");
        print_hex32(fnv);
        VGA::println(fnv == 0x4F9F2CAB ? "  [PASS]" : "  [FAIL]");
        VGA::println("usage: crc <vfs_file>   (checksum a real file)");
        return;
    }

    VFile* f = VFS::get_file(args);
    if (!f) {
        VGA::print("crc: file not found: ");
        VGA::println(args);
        return;
    }
    if (f->is_dir) {
        VGA::println("crc: is a directory");
        return;
    }

    uint32_t crc = zilos_rust_crc32(f->content, f->size);
    uint32_t fnv = zilos_rust_fnv1a(f->content, f->size);

    VGA::print(f->name);
    VGA::print("  size=");
    print_u32(f->size);
    VGA::println(" bytes");
    VGA::print("  crc32 = ");
    print_hex32(crc);
    VGA::print("   fnv1a = ");
    print_hex32(fnv);
    VGA::println("");
}
