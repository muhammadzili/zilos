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
    int p = append_str(banner, 0, "zilOS ");
    p = append_str(banner, p, ZILOS_VERSION);
    p = append_str(banner, p, " i386 ");
    char ram_buf[16];
    VGA::itoa(system_ram_mb, ram_buf, 10);
    p = append_str(banner, p, ram_buf);
    append_str(banner, p, "mb");

    VGA::println(banner);
    Log::add(banner);

    if (Boot::safe_mode()) {
        VGA::println("safe mode: last boot failed");
        if (Boot::crashed_last_boot() && !Boot::safe_mode()) {
            VGA::print("  panic: ");
            VGA::println(Boot::last_panic_reason());
        }
        VGA::println("  installer/nic/mouse off");
        Log::add("safe mode");
    }

    Keyboard::initialize();
    Timer::initialize(100); // PIT before anything wants to sleep
    RTC::initialize();

    if (!Boot::safe_mode() && Mouse::initialize()) {
        Log::add("mouse");
    }

    Log::add("cpu tables ok, kbd, pit 100hz");

    static ATA ata_driver;
    bool have_disk = false;
    if (ATA::init()) {
        HAL::set_block_device(&ata_driver);
        have_disk = true;
        VGA::println("ata: ok");
        Log::add("ata ok");
    } else {
        VGA::println("ata: none");
        Log::add("no ata");
    }

    VFS::init();
    Config::init();
    ARP::init();
    TCP::init();
    Log::add("vfs+config");

    DateTime now;
    if (RTC::read(&now)) {
        char stamp[32];
        RTC::format(now, stamp);
        // short stamp for the boot log: 2026-12-07 23:59
        char short_stamp[24];
        VGA::itoa(now.year, short_stamp, 10);
        int sp = 4;
        short_stamp[sp++] = '-';
        if (now.month < 10) short_stamp[sp++] = '0';
        VGA::itoa(now.month, short_stamp + sp, 10);
        while (short_stamp[sp]) sp++;
        short_stamp[sp++] = '-';
        if (now.day < 10) short_stamp[sp++] = '0';
        VGA::itoa(now.day, short_stamp + sp, 10);
        while (short_stamp[sp]) sp++;
        short_stamp[sp++] = ' ';
        if (now.hour < 10) short_stamp[sp++] = '0';
        VGA::itoa(now.hour, short_stamp + sp, 10);
        while (short_stamp[sp]) sp++;
        short_stamp[sp++] = ':';
        if (now.minute < 10) short_stamp[sp++] = '0';
        VGA::itoa(now.minute, short_stamp + sp, 10);
        while (short_stamp[sp]) sp++;
        short_stamp[sp] = '\0';

        VGA::print("rtc: ");
        VGA::println(short_stamp);
        (void)stamp;
        Log::add("rtc ok");
    } else {
        VGA::println("rtc: n/a");
        Log::add("rtc fail");
    }

    VGA::println("net:");
    if (Boot::safe_mode()) {
        VGA::println("nic: off (safe mode)");
    } else if (RTL8139::init()) {
        uint8_t mac[6];
        RTL8139::get_mac(mac);
        net_memcpy(net_config.mac, mac, 6);
        VGA::println("nic: rtl8139");
        Log::add("nic rtl8139");
    } else {
        VGA::println("nic: none");
        Log::add("no nic");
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
                Log::add("autoinstall");
                Installer::run_unattended();
                installed = true;
            } else {
                installed = Installer::run();
            }

            Config::init();

            if (installed) {
                Log::add("installed");
            } else {
                Log::add("installer skipped");
                VGA::println("live: nothing saved");
                Timer::sleep_ms(700);
            }
        } else {
            VGA::clear();
            VGA::println("no disk: live session, ram only");
            VGA::println("attach an ide disk to install");
            VGA::println("");
            Log::add("live, no disk");
            Timer::sleep_ms(1500);
        }
    }

    VGA::println("net: apply");
    Commands::cmd_net("apply");

    // No /network/config.txt (a live session, or a fresh disk the installer did
    // not touch): ask dhcp, the way a linux install would, and keep the answer
    // so pkg/net/dns work without running the installer first.
    if (!VFS::get_file("network/config.txt") && RTL8139::is_available()) {
        VGA::print("net: dhcp ");
        if (DHCP::discover()) {
            char buf[192];
            int p = 0;
            char tmp[16];
            const char* head = "method=dhcp\nip=";
            for (int i = 0; head[i] && p < 180; i++) buf[p++] = head[i];
            ip_to_str(net_config.ip, tmp);
            for (int i = 0; tmp[i] && p < 180; i++) buf[p++] = tmp[i];
            const char* k = "\nsubnet=";
            for (int i = 0; k[i] && p < 180; i++) buf[p++] = k[i];
            ip_to_str(net_config.subnet, tmp);
            for (int i = 0; tmp[i] && p < 180; i++) buf[p++] = tmp[i];
            k = "\ngateway=";
            for (int i = 0; k[i] && p < 180; i++) buf[p++] = k[i];
            ip_to_str(net_config.gateway, tmp);
            for (int i = 0; tmp[i] && p < 180; i++) buf[p++] = tmp[i];
            k = "\ndns=";
            for (int i = 0; k[i] && p < 180; i++) buf[p++] = k[i];
            ip_to_str(net_config.dns, tmp);
            for (int i = 0; tmp[i] && p < 180; i++) buf[p++] = tmp[i];
            buf[p++] = '\n';
            buf[p] = '\0';

            if (!VFS::get_file("network")) VFS::create_file("network", true);
            if (!VFS::get_file("network/config.txt")) VFS::create_file("network/config.txt", false);
            VFS::write_file("network/config.txt", buf);

            VGA::print("ok ");
            VGA::println(tmp);   // tmp still holds the dns address, ip printed below
            Log::add("dhcp autoconfig");
        } else {
            VGA::println("no answer");
        }
    }

    Memory::PMM::initialize(system_ram_mb * 1024, (uint32_t)&kernel_end + 0x1000);

    // the heap arena is a fixed physical window, make sure the kernel image
    // does not grow into it
    if ((uint32_t)&kernel_end >= Memory::Heap::HEAP_START) {
        VGA::println("warn: kernel reaches heap arena");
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

    VGA::print("rust: ");
    if (zilos_rust_available()) {
        char cnt[8];
        VGA::itoa(rust_passed, cnt, 10);
        VGA::print(cnt);
        VGA::print("/");
        VGA::itoa(rust_total, cnt, 10);
        VGA::print(cnt);
        VGA::println(" ok");
    } else {
        VGA::println("not linked");
    }

    Log::add("pmm+heap+sched");

    VGA::clear();
    VGA::println("booted.");
    Log::add("booted");

    // the shell clears the failed-boot counter itself after 15 s of uptime

    Shell::init();
    Shell::run();

    while (true) {
        asm volatile("hlt");
    }
}
