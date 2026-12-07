#include "fs/config.hpp"
#include "fs/vfs.hpp"

SystemConfig Config::config;

static void config_strcpy(char* dest, const char* src) {
    while (*src) *dest++ = *src++;
    *dest = '\0';
}

static bool config_strcmp(const char* a, const char* b) {
    while (*a && (*a == *b)) { a++; b++; }
    return *a == *b;
}

void Config::init() {
    config.installed = false;
    config.gui_enabled = false;
    config.username[0] = '\0';
    config_strcpy(config.hostname, "zilos-core");
    load();
}

bool Config::is_installed() { return config.installed; }
bool Config::is_gui_enabled() { return config.gui_enabled; }
const char* Config::get_username() { return config.username; }
const char* Config::get_hostname() { return config.hostname; }

void Config::set_installed(bool val) { config.installed = val; }
void Config::set_gui_enabled(bool val) { config.gui_enabled = val; }
void Config::set_username(const char* name) {
    int i = 0;
    while (name[i] && i < MAX_USERNAME - 1) {
        config.username[i] = name[i];
        i++;
    }
    config.username[i] = '\0';
}

void Config::set_hostname(const char* name) {
    int i = 0;
    while (name && name[i] && i < MAX_HOSTNAME - 1) {
        config.hostname[i] = name[i];
        i++;
    }
    config.hostname[i] = '\0';
}

// small bounded append helpers (the buffers here are fixed size)
static void append(char* buf, int* pos, const char* text, int limit) {
    for (int i = 0; text[i] && *pos < limit - 1; i++) {
        buf[(*pos)++] = text[i];
    }
    buf[*pos] = '\0';
}

static void append_char(char* buf, int* pos, char c, int limit) {
    if (*pos < limit - 1) {
        buf[(*pos)++] = c;
        buf[*pos] = '\0';
    }
}

// save: store config as simple key=value pairs in vfs fr
bool Config::save() {
    VFile* f = VFS::get_file(CONFIG_FILENAME);
    if (!f) {
        VFS::create_file(CONFIG_FILENAME, false);
    }

    char buf[256];
    int p = 0;
    buf[0] = '\0';

    append(buf, &p, "installed=", 256);
    append_char(buf, &p, config.installed ? '1' : '0', 256);
    append_char(buf, &p, '\n', 256);

    append(buf, &p, "gui=", 256);
    append_char(buf, &p, config.gui_enabled ? '1' : '0', 256);
    append_char(buf, &p, '\n', 256);

    append(buf, &p, "user=", 256);
    append(buf, &p, config.username, 256);
    append_char(buf, &p, '\n', 256);

    append(buf, &p, "hostname=", 256);
    append(buf, &p, config.hostname, 256);
    append_char(buf, &p, '\n', 256);

    return VFS::write_file(CONFIG_FILENAME, buf);
}

// load: parse key=value lines from config file idc about complex parsing
bool Config::load() {
    VFile* f = VFS::get_file(CONFIG_FILENAME);
    if (!f) return false;

    const char* data = f->content;
    int i = 0;

    while (data[i]) {
        // parse key=value pairs
        char key[32] = {0};
        char val[40] = {0};
        int ki = 0, vi = 0;

        // consume key until = or newline
        while (data[i] && data[i] != '=' && data[i] != '\n') {
            if (ki < 31) key[ki++] = data[i];
            i++;
        }
        key[ki] = '\0';

        if (data[i] == '=') {
            i++; // skip '='
            // consume value until newline
            while (data[i] && data[i] != '\n') {
                if (vi < 39) val[vi++] = data[i];
                i++;
            }
            val[vi] = '\0';
        }

        if (data[i] == '\n') i++;

        // apply settings to global config object
        if (config_strcmp(key, "installed")) {
            config.installed = (val[0] == '1');
        } else if (config_strcmp(key, "gui")) {
            config.gui_enabled = (val[0] == '1');
        } else if (config_strcmp(key, "user")) {
            config_strcpy(config.username, val);
        } else if (config_strcmp(key, "hostname")) {
            set_hostname(val);
        }
    }

    return true;
}
