#pragma once
#include "utils/types.hpp"

/**
 * @file installer.hpp
 * @brief full screen setup wizard
 *
 * Layout:
 *   +--------------------------------------------+
 *   | title bar                                  |
 *   +--------------------------------------------+
 *   |  > menu items / content                    |
 *   +--------------------------------------------+
 *   | key hints                                  |
 *   +--------------------------------------------+
 *
 * Controls: Up/Down move, Enter selects, Esc goes back (at the main menu it
 * means "boot without installing"), 1..9 jumps straight to an item.
 */

class Installer {
public:
    /// interactive wizard; returns true when ZilOS was written to the disk
    static bool run();

    /// non-interactive install used by CI / `multiboot ... autoinstall`
    static void run_unattended();

private:
    static void frame(const char* title);
    static void footer(const char* hints);
    static void clear_body();
    static void line(int y, const char* text, uint8_t fg, uint8_t bg);
    static void center(int y, const char* text, uint8_t fg, uint8_t bg);
    static int menu(int y, const char* const* items, int count, int selected);
    static bool prompt_text(int y, const char* label, char* buf, int max_len, bool ip_only);

    static int screen_main();
    static bool screen_disk();
    static bool screen_confirm();
    static bool screen_network();
    static void screen_sysinfo();
    static void screen_username();
    static void screen_installing();
    static void screen_complete();

    static void write_network_config(bool network_ok);
    static void itoa(size_t val, char* buf, int base);
    static int strlen(const char* s);
};