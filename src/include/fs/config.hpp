#pragma once
#include "utils/types.hpp"

#define CONFIG_FILENAME ".zilos_config"
#define MAX_USERNAME 24
#define MAX_HOSTNAME 32

struct SystemConfig {
    bool installed;
    bool gui_enabled;
    char username[MAX_USERNAME];
    char hostname[MAX_HOSTNAME];
};

class Config {
public:
    static void init();
    static bool is_installed();
    static bool is_gui_enabled();
    static const char* get_username();
    static const char* get_hostname();

    static void set_installed(bool val);
    static void set_gui_enabled(bool val);
    static void set_username(const char* name);
    static void set_hostname(const char* name);

    static bool save();
    static bool load();

private:
    static SystemConfig config;
};
