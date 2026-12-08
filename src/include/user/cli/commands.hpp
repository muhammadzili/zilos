#pragma once
#include "utils/types.hpp"

class Commands {
public:
    static void execute(const char* cmd, const char* args);
    static void cmd_net(const char* args);
    static void cmd_ifconfig();

    /// tab completion helper used by Shell (completes a command name)
    static void complete(char* buffer, size_t* pos);

    /// executes /bin/<name>; false when that script does not exist
    static bool run_script(const char* name, const char* args);

private:
    static bool strcmp(const char* s1, const char* s2);
    static void cmd_help();
    static void cmd_clear();
    static void cmd_echo(const char* args);
    static void cmd_about();

    // File system commands
    static void cmd_mkdir(const char* args);
    static void cmd_ls();
    static void cmd_install();
    static void cmd_save();
    static void cmd_cat(const char* args);
    static void cmd_rm(const char* args);
    static void cmd_edit(const char* args);

    // System commands
    static void cmd_cpu();
    static void cmd_memory();
    static void cmd_storage();
    static void cmd_date();
    static void cmd_whoami();
    static void cmd_uname();
    static void cmd_pwd();
    static void cmd_touch(const char* args);
    // New Commands
    static void cmd_hostname(const char* args);
    static void cmd_uptime();
    static void cmd_sleep_cmd(const char* args);
    static void cmd_dmesg();
    static void cmd_ps();
    static void cmd_top();
    static void cmd_kill(const char* args);
    static void cmd_sysinfo();
    static void cmd_vmstat();
    static void cmd_debug(const char* args);

    // Rust core commands (implemented in user/cli/commands_rust.cpp)
    static void cmd_rust(const char* args);
    static void cmd_bench(const char* args);
    static void cmd_crc(const char* args);

    // Linux-style file tools
    static void cmd_grep(const char* args);
    static void cmd_head(const char* args);
    static void cmd_tail(const char* args);
    static void cmd_wc(const char* args);
    static void cmd_cp(const char* args);
    static void cmd_mv(const char* args);
    static void cmd_history();
    static void cmd_man(const char* args);
    static void cmd_which(const char* args);

    // packages, processes, diagnostics
    static void cmd_pkg(const char* args);
    static void cmd_tasks();
    static void cmd_panic(const char* args);
    static void cmd_hw();
    static void cmd_kbench();
    static void cmd_less(const char* args);
    static void cmd_mouse(const char* args);

    // Network commands
    static void cmd_ping(const char* args);
    static void cmd_dns(const char* args);
    static void cmd_wget(const char* args);
    static void cmd_reboot();
    static void cmd_shutdown();

    // Helpers
    static void itoa(size_t value, char* str, int base);
    static void sleep(uint32_t ms);
};
