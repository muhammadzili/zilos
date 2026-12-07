// standard / boot headers
#include "boot/multiboot.hpp"
#include "arch/i386/gdt.hpp"
#include "arch/i386/idt.hpp"
#include "arch/i386/interrupts.hpp"
#include "arch/i386/timer.hpp"

// hardware drivers
#include "drivers/storage/ata.hpp"
#include "drivers/input/keyboard.hpp"
#include "drivers/input/mouse.hpp"
#include "drivers/net/rtl8139.hpp"
#include "drivers/serial/serial.hpp"
#include "drivers/rtc/rtc.hpp"
#include "drivers/video/vga.hpp"

// hal, fs & net
#include "hal/hal.hpp"
#include "fs/config.hpp"
#include "fs/vfs.hpp"
#include "net/arp.hpp"
#include "net/dhcp.hpp"
#include "net/netutils.hpp"
#include "net/tcp.hpp"

// user space
#include "user/apps/installer.hpp"
#include "user/cli/commands.hpp"
#include "user/cli/shell.hpp"

#include "kernel/scheduler.hpp"
#include "kernel/memory.hpp"
#include "kernel/log.hpp"
#include "kernel/boot.hpp"
#include "rust/zilos_rust.hpp"

#include "utils/version.hpp"

uint32_t system_ram_mb = 64;

// kernel_end comes from linker.ld - everything below it belongs to the kernel
extern "C" uint32_t kernel_end;

static int append_str(char* dst, int pos, const char* src) {
    for (int i = 0; src[i] && pos < 78; i++) dst[pos++] = src[i];
    dst[pos] = '\0';
    return pos;
}

static bool cmdline_has(const char* cmdline, const char* needle) {
    if (!cmdline || !needle) return false;
    for (uint32_t i = 0; cmdline[i]; i++) {
        uint32_t j = 0;
        while (needle[j] && cmdline[i + j] == needle[j]) j++;
        if (!needle[j]) return true;
    }
    return false;
}

extern "C" void kernel_main(uint32_t magic, multiboot_info* mbd) {
    bool autoinstall = false;
    const char* cmdline = 0;

    if (magic == MULTIBOOT_BOOTLOADER_MAGIC) {
        system_ram_mb = (mbd->mem_lower + mbd->mem_upper) / 1024;
        if (mbd->flags & (1u << 2)) {
            cmdline = (const char*)mbd->cmdline;
            autoinstall = cmdline_has(cmdline, "autoinstall");
        }
    }
    if (system_ram_mb < 8) system_ram_mb = 8; // guard against a bogus multiboot map

    GDT::initialize();
    IDT::initialize();
    VGA::initialize();

    // bring up the serial port first so the whole boot log is captured
    Serial::initialize(Serial::COM1);
    Log::initialize();
    Boot::initialize();

    char banner[80];
    int p = append_str(banner, 0, "ZilOS ");
    p = append_str(banner, p, ZILOS_VERSION_FULL);
    p = append_str(banner, p, " booting (i386, ");
    char ram_buf[16];
    VGA::itoa(system_ram_mb, ram_buf, 10);
    p = append_str(banner, p, ram_buf);
    append_str(banner, p, " MB)");

    VGA::println(banner);
    Log::add(banner);

    if (Boot::safe_mode()) {
        VGA::println("safe mode: last boot did not reach the shell");
        if (Boot::crashed_last_boot() && !Boot::safe_mode()) {
            VGA::print("  last panic: ");
            VGA::println(Boot::last_panic_reason());
        }
        VGA::println("  skipping installer, nic and mouse");
        Log::add("safe mode: minimal init");
    }

    Keyboard::initialize();
    Timer::initialize(100); // PIT before anything wants to sleep
    RTC::initialize();

    if (!Boot::safe_mode() && Mouse::initialize()) {
        Log::add("ps/2 mouse present");
    }

    Log::add("GDT+IDT loaded, keyboard ready, PIT at 100 Hz");

    static ATA ata_driver;
    bool have_disk = false;
    if (ATA::init()) {
        HAL::set_block_device(&ata_driver);
        have_disk = true;
        VGA::println("ATA: Drive detected and registered to HAL.");
        Log::add("ATA drive detected, registered to HAL");
    } else {
        VGA::println("ATA: No drive detected (CD-ROM / live boot).");
        Log::add("no ATA drive found");
    }

    VFS::init();
    Config::init();
    ARP::init();
    TCP::init();
    Log::add("VFS + config loaded");

    DateTime now;
    if (RTC::read(&now)) {
        char stamp[32];
        RTC::format(now, stamp);
        VGA::print("RTC: ");
        VGA::println(stamp);
        Log::add("RTC clock read OK");
    } else {
        VGA::println("RTC: clock read failed, timestamps limited to uptime.");
        Log::add("RTC clock read FAILED");
    }

    VGA::println("Initializing networking hardware...");
    if (Boot::safe_mode()) {
        VGA::println("NIC: skipped in safe mode.");
    } else if (RTL8139::init()) {
        uint8_t mac[6];
        RTL8139::get_mac(mac);
        net_memcpy(net_config.mac, mac, 6);
        VGA::println("NIC: RTL8139 ready.");
        Log::add("RTL8139 NIC ready");
    } else {
        VGA::println("NIC: no RTL8139 found.");
        Log::add("no RTL8139 NIC found");
    }

    asm volatile("sti");

    // old build burned 50 million nops here (multi second hang on real hw).
    // A real 150 ms PIT wait does the same job.
    Timer::sleep_ms(150);

    if (!Config::is_installed() && !Boot::safe_mode()) {
        if (have_disk) {
            VGA::clear();
            bool installed = false;

            if (autoinstall) {
                Log::add("running unattended installer (autoinstall=1)");
                Installer::run_unattended();
                installed = true;
            } else {
                installed = Installer::run();
            }

            Config::init();

            if (installed) {
                Log::add("installation finished");
            } else {
                Log::add("installer skipped: live session (nothing persists)");
                VGA::println("Booting without installing - live session, nothing is saved.");
                Timer::sleep_ms(700);
            }
        } else {
            VGA::clear();
            VGA::println("No ATA disk attached - starting a LIVE session.");
            VGA::println("Files live in RAM only and are lost on reboot.");
            VGA::println("Attach an IDE disk and reboot to install ZilOS.");
            VGA::println("");
            Log::add("LIVE session (no disk, nothing persists)");
            Timer::sleep_ms(1500);
        }
    }

    VGA::println("Loading network configuration...");
    Commands::cmd_net("apply");

    Memory::PMM::initialize(system_ram_mb * 1024, (uint32_t)&kernel_end + 0x1000);

    // the heap arena is a fixed physical window, make sure the kernel image
    // does not grow into it
    if ((uint32_t)&kernel_end >= Memory::Heap::HEAP_START) {
        VGA::println("WARNING: kernel image reached the heap arena at 4 MB!");
        Log::add("WARNING: kernel_end >= Heap::HEAP_START");
    }

    Memory::Heap::initialize();
    initialize(); // scheduler
    Timer::set_handler(tick);

    // prove the linked Rust core actually executes in ring 0 at boot, not just
    // that it linked. Asserted on by scripts/qemu-smoke.sh.
    uint32_t rust_total = zilos_rust_selftest_count();
    uint32_t rust_mask = zilos_rust_selftest();
    uint32_t rust_passed = 0;
    for (uint32_t i = 0; i < rust_total; i++) {
        if (rust_mask & (1u << i)) rust_passed++;
    }

    VGA::print("Rust core: ");
    if (zilos_rust_available()) {
        char cnt[8];
        VGA::itoa(rust_passed, cnt, 10);
        VGA::print(cnt);
        VGA::print("/");
        VGA::itoa(rust_total, cnt, 10);
        VGA::print(cnt);
        VGA::print(" checks passed (");
        VGA::print(zilos_rust_version());
        VGA::println(")");
    } else {
        VGA::println("not linked (C++ stub, build with RUST=1)");
    }

    Log::add("PMM + heap + scheduler initialized");

    VGA::clear();
    VGA::println("ZilOS successfully booted.");
    Log::add("ZilOS successfully booted.");

    // the shell clears the failed-boot counter itself after 15 s of uptime

    Shell::init();
    Shell::run();

    while (true) {
        asm volatile("hlt");
    }
}
