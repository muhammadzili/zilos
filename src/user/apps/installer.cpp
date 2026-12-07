#include "user/apps/installer.hpp"
#include "utils/ports.hpp"
#include "drivers/video/vga.hpp"
#include "drivers/input/keyboard.hpp"
#include "drivers/storage/ata.hpp"
#include "arch/i386/timer.hpp"
#include "fs/vfs.hpp"
#include "fs/config.hpp"
#include "drivers/net/rtl8139.hpp"
#include "drivers/rtc/rtc.hpp"
#include "net/dhcp.hpp"
#include "net/netutils.hpp"
#include "kernel/log.hpp"
#include "rust/zilos_rust.hpp"
#include "utils/version.hpp"

extern uint32_t system_ram_mb;

// install media state, filled by screen_network()
static bool g_network_ok = false;
static char g_network_method[16] = "none";

namespace {

// palette
const uint8_t C_TITLE_BG = 7;   // light grey title bar
const uint8_t C_BG       = 1;   // blue body
const uint8_t C_FG       = 15;
const uint8_t C_DIM      = 7;
const uint8_t C_SEL_BG   = 3;   // cyan selection
const uint8_t C_OK       = 10;
const uint8_t C_BAD      = 12;

const int BX = 1;   // frame x
const int BW = 78;  // frame width

void progress_bar(int y, int percent, const char* label) {
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;

    const int bar_w = 44;
    int x = BX + (BW - bar_w) / 2;

    VGA::set_color(VGA::entry_color(0, C_DIM));
    VGA::set_cursor(x, y);
    for (int i = 0; i < bar_w; i++) VGA::putchar(' ');

    int filled = (percent * bar_w) / 100;
    VGA::set_color(VGA::entry_color(0, C_OK));
    VGA::set_cursor(x, y);
    for (int i = 0; i < filled; i++) VGA::putchar(' ');

    char pct[8];
    VGA::itoa(percent, pct, 10);
    VGA::set_color(VGA::entry_color(C_FG, C_BG));
    VGA::set_cursor(x + bar_w + 2, y);
    VGA::print(pct);
    VGA::print("%");

    if (label) {
        VGA::set_cursor(BX + 3, y + 2);
        VGA::set_color(VGA::entry_color(C_DIM, C_BG));
        int n = 0;
        while (label[n] && n < BW - 6) VGA::putchar(label[n++]);
        while (n < BW - 6) { VGA::putchar(' '); n++; }
    }
    VGA::sync_cursor();
}

int g_len(const char* s) {
    int l = 0;
    while (s[l]) l++;
    return l;
}

}

void Installer::itoa(size_t val, char* buf, int base) { VGA::itoa(val, buf, base); }
int Installer::strlen(const char* s) { return g_len(s); }

// ---------------------------------------------------------------- drawing

void Installer::line(int y, const char* text, uint8_t fg, uint8_t bg) {
    VGA::set_color(VGA::entry_color(fg, bg));
    VGA::set_cursor(BX + 1, y);

    int n = 0;
    while (text[n] && n < BW - 2) {
        VGA::putchar(text[n]);
        n++;
    }
    // pad the rest of the row so a shorter string never leaves old text behind
    while (n < BW - 2) {
        VGA::putchar(' ');
        n++;
    }
    VGA::sync_cursor();
}

void Installer::frame(const char* title) {
    VGA::clear();

    VGA::set_color(VGA::entry_color(C_DIM, C_BG));
    VGA::set_cursor(BX, 0);
    VGA::putchar('+');
    for (int i = 0; i < BW - 2; i++) VGA::putchar('-');
    VGA::putchar('+');

    // title bar
    char buf[BW];
    int p = 0;
    buf[p++] = ' ';
    for (int i = 0; title[i] && p < BW - 3; i++) buf[p++] = title[i];
    while (p < BW - 2) buf[p++] = ' ';
    buf[p] = '\0';

    VGA::set_color(VGA::entry_color(0, C_TITLE_BG));
    VGA::set_cursor(BX, 1);
    VGA::putchar('|');
    VGA::print(buf);
    VGA::putchar('|');

    VGA::set_color(VGA::entry_color(C_DIM, C_BG));
    for (int y = 2; y <= 22; y++) {
        if (y == 2 || y == 22) {
            VGA::set_cursor(BX, y);
            VGA::putchar('+');
            for (int i = 0; i < BW - 2; i++) VGA::putchar('-');
            VGA::putchar('+');
        }
    }

    for (int y = 3; y <= 21; y++) {
        VGA::set_color(VGA::entry_color(C_DIM, C_BG));
        VGA::set_cursor(BX, y);
        VGA::putchar('|');
        VGA::set_color(VGA::entry_color(C_FG, C_BG));
        for (int i = 0; i < BW - 2; i++) VGA::putchar(' ');
        VGA::set_color(VGA::entry_color(C_DIM, C_BG));
        VGA::putchar('|');
    }

    VGA::set_color(VGA::entry_color(C_DIM, C_BG));
    VGA::set_cursor(BX, 23);
    VGA::putchar('|');
    VGA::set_color(VGA::entry_color(C_DIM, C_BG));
    for (int i = 0; i < BW - 2; i++) VGA::putchar(' ');
    VGA::putchar('|');

    VGA::set_cursor(BX, 24);
    VGA::putchar('+');
    for (int i = 0; i < BW - 2; i++) VGA::putchar('-');
    VGA::putchar('+');

    VGA::sync_cursor();
}

void Installer::footer(const char* hints) {
    char buf[BW];
    int p = 0;
    buf[p++] = ' ';
    for (int i = 0; hints[i] && p < BW - 3; i++) buf[p++] = hints[i];
    while (p < BW - 2) buf[p++] = ' ';
    buf[p] = '\0';

    VGA::set_color(VGA::entry_color(C_DIM, C_BG));
    VGA::set_cursor(BX, 23);
    VGA::putchar('|');
    VGA::print(buf);
    VGA::putchar('|');
    VGA::sync_cursor();
}

void Installer::clear_body() {
    for (int y = 3; y <= 21; y++) line(y, "", C_FG, C_BG);
}

void Installer::center(int y, const char* text, uint8_t fg, uint8_t bg) {
    int len = g_len(text);
    int x = BX + (BW - len) / 2;
    if (x < BX + 1) x = BX + 1;

    VGA::set_color(VGA::entry_color(fg, bg));
    VGA::set_cursor(x, y);
    VGA::print(text);
    VGA::sync_cursor();
}

// ---------------------------------------------------------------- controls

int Installer::menu(int y, const char* const* items, int count, int selected) {
    int sel = selected;

    while (true) {
        for (int i = 0; i < count; i++) {
            char buf[80];
            int p = 0;
            buf[p++] = (i == sel) ? '>' : ' ';
            buf[p++] = ' ';
            for (int j = 0; items[i][j] && p < BW - 4; j++) buf[p++] = items[i][j];
            buf[p] = '\0';

            if (i == sel) line(y + i, buf, 0, C_SEL_BG);
            else line(y + i, buf, C_FG, C_BG);
        }

        char c = Keyboard::wait_get_char();

        if (c == KEY_CODE_UP) {
            sel = (sel + count - 1) % count;
        } else if (c == KEY_CODE_DOWN) {
            sel = (sel + 1) % count;
        } else if (c == '\n') {
            return sel;
        } else if (c == KEY_CODE_ESC || c == 'q' || c == KEY_CODE_CTRL_C) {
            return -1;
        } else if (c >= '1' && c <= '9') {
            int idx = c - '1';
            if (idx < count) return idx;
        }
    }
}

bool Installer::prompt_text(int y, const char* label, char* buf, int max_len, bool ip_only) {
    int len = g_len(buf);

    while (true) {
        line(y, "", C_FG, C_BG);

        VGA::set_color(VGA::entry_color(C_DIM, C_BG));
        VGA::set_cursor(BX + 3, y);
        VGA::print(label);

        VGA::set_color(VGA::entry_color(C_FG, C_BG));
        if (len > 0) {
            VGA::set_cursor(BX + 3 + g_len(label) + 1, y);
            VGA::print(buf);
        }

        // block cursor at the end of the input
        VGA::set_cursor(BX + 3 + g_len(label) + 1 + len, y);
        VGA::set_color(VGA::entry_color(C_BG, C_FG));
        VGA::putchar(' ');
        VGA::sync_cursor();

        char c = Keyboard::wait_get_char();

        if (c == '\n') {
            if (len == 0) return false;
            buf[len] = '\0';
            return true;
        }
        if (c == KEY_CODE_ESC) return false;
        if (c == '\b') {
            if (len > 0) len--;
            continue;
        }
        if (len >= max_len - 1) continue;

        bool ok = false;
        if (ip_only) {
            ok = (c >= '0' && c <= '9') || c == '.';
        } else {
            ok = (c >= 32 && c < 127);
        }
        if (ok) {
            buf[len++] = c;
            buf[len] = '\0';
        }
    }
}

// ---------------------------------------------------------------- screens

int Installer::screen_main() {
    static const char* const items[] = {
        "Install ZilOS to the disk",
        "Try it live (RAM only, nothing is saved)",
        "System information",
        "Reboot",
    };

    frame("ZilOS " ZILOS_VERSION " (" ZILOS_CODENAME ") System Setup");
    center(4, "Welcome to ZilOS", C_FG, C_BG);
    center(5, "A tiny 32-bit OS with TCP/IP and a Rust core", C_DIM, C_BG);
    footer("UP/DOWN select   ENTER ok   1-4 shortcut   ESC quit");

    return menu(8, items, 4, 0);
}

bool Installer::screen_disk() {
    frame("Setup - target disk");
    center(4, "Disk check", C_FG, C_BG);

    char buf[64];

    if (!ATA::is_present()) {
        center(7, "No ATA drive detected.", C_BAD, C_BG);
        center(9, "ZilOS needs a disk on the IDE controller to install.", C_DIM, C_BG);
        center(10, "In VirtualBox: Storage -> Controller IDE -> add a VDI.", C_DIM, C_BG);
        footer("ENTER back");
        Keyboard::wait_get_char();
        return false;
    }

    // disk present
    uint32_t sectors = 131072; // ata pio driver reports a fixed 64 MB image
    uint32_t mb = (sectors / 2048);
    VGA::itoa(mb, buf, 10);

    center(7, "ATA drive detected on the primary IDE channel.", C_OK, C_BG);

    VGA::set_color(VGA::entry_color(C_DIM, C_BG));
    VGA::set_cursor(BX + 6, 9);
    VGA::print("Device     : ata-master");
    VGA::set_cursor(BX + 6, 10);
    VGA::print("Capacity   : ");
    VGA::print(buf);
    VGA::print(" MB");
    VGA::set_cursor(BX + 6, 11);
    VGA::print("Mode       : LBA28 / PIO");

    center(13, "Everything on this disk will be overwritten.", C_BAD, C_BG);
    footer("ENTER continue   ESC back");

    char c = Keyboard::wait_get_char();
    return (c == '\n');
}

bool Installer::screen_confirm() {
    static const char* const items[] = {
        "Start installation",
        "Back to the main menu",
    };

    frame("Setup - confirm");
    center(4, "Ready to install", C_FG, C_BG);

    char buf[32];
    VGA::itoa(system_ram_mb, buf, 10);

    VGA::set_color(VGA::entry_color(C_DIM, C_BG));
    VGA::set_cursor(BX + 8, 7);
    VGA::print("RAM        : ");
    VGA::print(buf);
    VGA::print(" MB");

    VGA::set_cursor(BX + 8, 8);
    VGA::print("Target     : ata-master (first 400 KB of the disk)");

    VGA::set_cursor(BX + 8, 9);
    VGA::print("Filesystem : ZilOS VFS (32 slots x 4 KB)");

    VGA::set_cursor(BX + 8, 10);
    VGA::print("Network    : configured in the next step");

    footer("UP/DOWN select   ENTER ok   ESC back");

    int r = menu(13, items, 2, 0);
    return r == 0;
}

bool Installer::screen_network() {
    static const char* const items[] = {
        "Automatic (DHCP)",
        "Static IP (manual)",
        "Skip network setup",
    };

    while (true) {
        frame("Setup - network");
        center(4, "Network configuration", C_FG, C_BG);

        if (!RTL8139::is_available()) {
            center(6, "No network card detected.", C_BAD, C_BG);
            center(8, "ZilOS supports the RTL8139 only (QEMU -device rtl8139).", C_DIM, C_BG);
            center(9, "VirtualBox has no RTL8139, so this is expected there.", C_DIM, C_BG);
            footer("ENTER continue   ESC back");
            char c = Keyboard::wait_get_char();
            if (c == KEY_CODE_ESC) return false;
            g_network_ok = false;
            write_network_config(false);
            return true;
        }

        footer("UP/DOWN select   ENTER ok   ESC back");
        int r = menu(12, items, 3, 0);
        if (r < 0) return false;

        if (r == 0) {
            center(17, "Discovering DHCP...", C_DIM, C_BG);
            if (DHCP::discover()) {
                char ip[16], gw[16];
                ip_to_str(net_config.ip, ip);
                ip_to_str(net_config.gateway, gw);

                clear_body();
                center(7, "DHCP configuration successful", C_OK, C_BG);
                VGA::set_color(VGA::entry_color(C_DIM, C_BG));
                VGA::set_cursor(BX + 10, 10);
                VGA::print("IP      : ");
                VGA::print(ip);
                VGA::set_cursor(BX + 10, 11);
                VGA::print("Gateway : ");
                VGA::print(gw);
                footer("ENTER continue");
                Keyboard::wait_get_char();
                g_network_ok = true;
                for (int i = 0; i < 5; i++) g_network_method[i] = "dhcp"[i];
                write_network_config(true);
                return true;
            }

            center(18, "DHCP failed, try static or skip.", C_BAD, C_BG);
            footer("ENTER back");
            Keyboard::wait_get_char();
            continue;
        }

        if (r == 1) {
            char ip[20] = "", gw[20] = "", sn[20] = "", dns[20] = "";

            clear_body();
            center(4, "Static IPv4 configuration", C_FG, C_BG);
            footer("ENTER accept   ESC abort");

            if (!prompt_text(7, "IP      : ", ip, 16, true)) continue;
            if (!prompt_text(9, "Netmask : ", sn, 16, true)) continue;
            if (!prompt_text(11, "Gateway : ", gw, 16, true)) continue;
            if (!prompt_text(13, "DNS     : ", dns, 16, true)) continue;

            if (!ip_parse(ip, net_config.ip) ||
                !ip_parse(sn, net_config.subnet) ||
                !ip_parse(gw, net_config.gateway)) {
                center(16, "Invalid address, try again.", C_BAD, C_BG);
                footer("ENTER back");
                Keyboard::wait_get_char();
                continue;
            }
            if (dns[0]) {
                if (!ip_parse(dns, net_config.dns)) {
                    center(16, "Invalid DNS address, try again.", C_BAD, C_BG);
                    footer("ENTER back");
                    Keyboard::wait_get_char();
                    continue;
                }
            } else {
                net_config.dns[0] = net_config.dns[1] = 0;
                net_config.dns[2] = net_config.dns[3] = 0;
            }
            net_config.configured = true;
            g_network_ok = true;
            const char* m = "static";
            for (int i = 0; i < 7; i++) g_network_method[i] = m[i];
            write_network_config(true);

            center(16, "Static configuration saved.", C_OK, C_BG);
            footer("ENTER continue");
            Keyboard::wait_get_char();
            return true;
        }

        // skip
        g_network_ok = false;
        write_network_config(false);
        return true;
    }
}

void Installer::screen_sysinfo() {
    frame("System information");

    char buf[32];

    VGA::set_color(VGA::entry_color(C_DIM, C_BG));
    VGA::set_cursor(BX + 4, 4);
    VGA::print("Kernel    : ZilOS " ZILOS_VERSION " (" ZILOS_CODENAME ")");

    VGA::set_cursor(BX + 4, 5);
    VGA::print("Build     : ");
    VGA::print(__DATE__);

    VGA::set_cursor(BX + 4, 6);
    VGA::print("Arch      : i386 (32-bit, ring 0)");

    VGA::set_cursor(BX + 4, 7);
    VGA::print("RAM       : ");
    VGA::itoa(system_ram_mb, buf, 10);
    VGA::print(buf);
    VGA::print(" MB");

    VGA::set_cursor(BX + 4, 8);
    VGA::print("Disk      : ");
    VGA::print(ATA::is_present() ? "ATA PIO (IDE)" : "none");

    VGA::set_cursor(BX + 4, 9);
    VGA::print("Network   : ");
    VGA::print(RTL8139::is_available() ? "RTL8139" : "none");

    VGA::set_cursor(BX + 4, 10);
    VGA::print("Serial    : COM1 (mirrors the screen)");

    DateTime dt;
    VGA::set_cursor(BX + 4, 11);
    VGA::print("RTC       : ");
    if (RTC::read(&dt)) {
        char stamp[32];
        RTC::format(dt, stamp);
        VGA::print(stamp);
    } else {
        VGA::print("not readable");
    }

    VGA::set_cursor(BX + 4, 12);
    VGA::print("Rust core : ");
    VGA::print(zilos_rust_available() ? zilos_rust_version() : "not linked (C++ stub)");

    VGA::set_cursor(BX + 4, 14);
    VGA::set_color(VGA::entry_color(C_DIM, C_BG));
    VGA::print("Files live in RAM until 'save' writes them to the disk.");

    footer("any key back");
    Keyboard::wait_get_char();
}

void Installer::screen_username() {
    char name[24] = "zil";

    while (true) {
        frame("Setup - user account");
        center(4, "Create your administrator account", C_FG, C_BG);
        center(6, "This becomes the shell user (whoami) and the prompt name.", C_DIM, C_BG);
        footer("ENTER accept   ESC back");

        if (!prompt_text(9, "Username: ", name, 20, false)) return;

        if (g_len(name) == 0) continue;
        Config::set_username(name);
        Config::set_hostname("zilos-core");
        return;
    }
}

void Installer::screen_installing() {
    static const char* const steps[] = {
        "Preparing the disk",
        "Creating the filesystem",
        "Writing /etc and /home",
        "Installing the shell",
        "Saving the configuration",
    };

    frame("Setup - installing");

    for (int step = 0; step < 5; step++) {
        for (int pct = step * 20; pct <= (step + 1) * 20; pct += 4) {
            progress_bar(8, pct, steps[step]);
            Timer::sleep_ms(60);
        }

        VGA::set_color(VGA::entry_color(C_OK, C_BG));
        VGA::set_cursor(BX + 4, 12 + step);
        VGA::print("[ok] ");
        VGA::set_color(VGA::entry_color(C_DIM, C_BG));
        VGA::print(steps[step]);
        VGA::sync_cursor();
    }

    // actually persist: config first, then the whole VFS table
    Config::set_installed(true);
    Config::save();
    bool ok = VFS::save_to_disk();

    VGA::set_color(VGA::entry_color(ok ? C_OK : C_BAD, C_BG));
    VGA::set_cursor(BX + 4, 19);
    VGA::print(ok ? "Configuration written to the disk." : "Disk write FAILED (read-only?)");

    footer("please wait");
    Timer::sleep_ms(400);
}

void Installer::screen_complete() {
    frame("Setup - finished");
    center(6, "Installation complete", C_OK, C_BG);
    center(8, "ZilOS " ZILOS_VERSION " is on the disk.", C_FG, C_BG);
    center(10, "The next boot goes straight to the shell.", C_DIM, C_BG);
    center(12, "Type 'help' to see every command.", C_DIM, C_BG);
    footer("ENTER boot ZilOS");

    while (Keyboard::wait_get_char() != '\n');

    VGA::set_color(VGA::entry_color(15, 0));
    VGA::clear();
}

// ---------------------------------------------------------------- network file

void Installer::write_network_config(bool network_ok) {
    if (!VFS::get_file("network/config.txt")) {
        VFS::create_file("network/config.txt", false);
    }
    if (!VFS::get_file("network")) {
        VFS::create_file("network", true);
    }

    char buf[256];
    int p = 0;

    auto put = [&](const char* s) {
        for (int i = 0; s[i] && p < 250; i++) buf[p++] = s[i];
        buf[p] = '\0';
    };
    auto put_ip = [&](const char* key, const uint8_t* ip) {
        put(key);
        char tmp[16];
        ip_to_str(ip, tmp);
        put(tmp);
        put("\n");
    };

    buf[0] = '\0';

    if (!network_ok) {
        put("method=none\n");
    } else {
        put("method=");
        put(g_network_method);
        put("\n");
        put_ip("ip=", net_config.ip);
        put_ip("subnet=", net_config.subnet);
        put_ip("gateway=", net_config.gateway);
        put_ip("dns=", net_config.dns);
    }

    VFS::write_file("network/config.txt", buf);
}

// ---------------------------------------------------------------- entry point

bool Installer::run() {
    int action = screen_main();

    while (true) {
        if (action < 0) {
            return false; // ESC at the main menu = boot without installing
        }

        if (action == 1) {
            return false; // live session
        }

        if (action == 2) {
            screen_sysinfo();
            action = screen_main();
            continue;
        }

        if (action == 3) {
            VGA::println("Rebooting...");
            outb(0x64, 0xFE);
            return false;
        }

        // install
        if (!screen_disk()) { action = screen_main(); continue; }
        if (!screen_confirm()) { action = screen_main(); continue; }
        if (!screen_network()) { action = screen_main(); continue; }

        screen_username();
        screen_installing();
        screen_complete();
        return true;
    }
}

// run_unattended: used by the CI smoke test and `multiboot ... autoinstall`.
void Installer::run_unattended() {
    VGA::println("Unattended install starting...");
    Log::add("unattended install: probing network");

    g_network_ok = false;
    if (RTL8139::is_available()) {
        uint8_t mac[6];
        RTL8139::get_mac(mac);
        net_memcpy(net_config.mac, mac, 6);
        g_network_ok = DHCP::discover();
        if (g_network_ok) {
            const char* m = "dhcp";
            for (int i = 0; i < 5; i++) g_network_method[i] = m[i];
        }
    }
    write_network_config(g_network_ok);

    Config::set_username("zil");
    Config::set_installed(true);
    Config::save();

    bool saved = VFS::save_to_disk();

    VGA::print("Unattended install done. network=");
    VGA::print(g_network_ok ? "dhcp" : "none");
    VGA::print(", disk write=");
    VGA::println(saved ? "ok" : "FAILED");

    Log::add(saved ? "unattended install: config saved to disk"
                   : "unattended install: disk write FAILED");
}
