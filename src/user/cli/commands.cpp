#include "user/cli/commands.hpp"
#include "user/cli/shell.hpp"
#include "drivers/video/vga.hpp"
#include "drivers/storage/ata.hpp"
#include "fs/vfs.hpp"
#include "net/dhcp.hpp"
#include "net/netutils.hpp"
#include "user/apps/editor.hpp"
#include "utils/ports.hpp"
#include "net/netutils.hpp"
#include "net/ethernet.hpp"
#include "net/ipv4.hpp"
#include "net/dns.hpp"
#include "user/net/http.hpp"
#include "drivers/net/rtl8139.hpp"
#include "fs/config.hpp"
#include "kernel/scheduler.hpp"
#include "kernel/memory.hpp"
#include "kernel/log.hpp"
#include "arch/i386/timer.hpp"
#include "drivers/input/keyboard.hpp"
#include "drivers/rtc/rtc.hpp"
#include "drivers/serial/serial.hpp"
#include "rust/zilos_rust.hpp"
#include "utils/version.hpp"

extern uint32_t system_ram_mb;

bool Commands::strcmp(const char* s1, const char* s2) {
    while (*s1 && (*s1 == *s2)) {
        s1++;
        s2++;
    }
    return *s1 == *s2;
}

void Commands::itoa(size_t value, char* str, int base) {
    char* ptr = str;
    char* ptr1 = str;
    char tmp_char;
    size_t tmp_value;
    
    do {
        tmp_value = value;
        value /= base;
        *ptr++ = "0123456789abcdef"[tmp_value - value * base];
    } while (value);
    
    *ptr-- = '\0';
    while (ptr1 < ptr) {
        tmp_char = *ptr;
        *ptr-- = *ptr1;
        *ptr1++ = tmp_char;
    }
}

void Commands::sleep(uint32_t ms) {
    // real milliseconds now (the old nop loop was a fake delay)
    Timer::sleep_ms(ms);
}

// execute: main dispatcher for cli commands idc about efficiency here lol
void Commands::execute(const char* cmd, const char* args) {
    if (strcmp(cmd, "help")) {
        cmd_help();
    } else if (strcmp(cmd, "clear")) {
        cmd_clear();
    } else if (strcmp(cmd, "echo")) {
        cmd_echo(args);
    } else if (strcmp(cmd, "about")) {
        cmd_about();
    } else if (strcmp(cmd, "mkdir")) {
        cmd_mkdir(args);
    } else if (strcmp(cmd, "ls")) {
        cmd_ls();
    } else if (strcmp(cmd, "install")) {
        cmd_install();
    } else if (strcmp(cmd, "save")) {
        cmd_save();
    } else if (strcmp(cmd, "cat")) {
        cmd_cat(args);
    } else if (strcmp(cmd, "rm")) {
        cmd_rm(args);
    } else if (strcmp(cmd, "edit")) {
        cmd_edit(args);
    } else if (strcmp(cmd, "cpu")) {
        cmd_cpu();
    } else if (strcmp(cmd, "memory")) {
        cmd_memory();
    } else if (strcmp(cmd, "storage")) {
        cmd_storage();
    } else if (strcmp(cmd, "ifconfig")) {
        cmd_ifconfig();
    } else if (strcmp(cmd, "ping")) {
        cmd_ping(args);
    } else if (strcmp(cmd, "dns")) {
        cmd_dns(args);
    } else if (strcmp(cmd, "wget")) {
        cmd_wget(args);
    } else if (strcmp(cmd, "reboot")) {
        cmd_reboot();
    } else if (strcmp(cmd, "shutdown")) {
        cmd_shutdown();
    } else if (strcmp(cmd, "touch")) {
        cmd_touch(args);
    } else if (strcmp(cmd, "pwd")) {
        cmd_pwd();
    } else if (strcmp(cmd, "whoami")) {
        cmd_whoami();
    } else if (strcmp(cmd, "uname")) {
        cmd_uname();
    } else if (strcmp(cmd, "date")) {
        cmd_date();
    } else if (strcmp(cmd, "df")) {
        cmd_storage();
    } else if (strcmp(cmd, "free")) {
        cmd_memory();
    } else if (strcmp(cmd, "lscpu")) {
        cmd_cpu();
    } else if (strcmp(cmd, "hostname")) {
        cmd_hostname(args);
    } else if (strcmp(cmd, "uptime")) {
        cmd_uptime();
    } else if (strcmp(cmd, "sleep")) {
        cmd_sleep_cmd(args);
    } else if (strcmp(cmd, "dmesg")) {
        cmd_dmesg();
    } else if (strcmp(cmd, "poweroff") || strcmp(cmd, "halt")) {
        cmd_shutdown();
    } else if (strcmp(cmd, "id")) {
        cmd_whoami();
    } else if (strcmp(cmd, "sync")) {
        cmd_save();
    } else if (strcmp(cmd, "net")) {
        cmd_net(args);
    } else if (strcmp(cmd, "ps")) {
        cmd_ps();
    } else if (strcmp(cmd, "top")) {
        cmd_top();
    } else if (strcmp(cmd, "kill")) {
        cmd_kill(args);
    } else if (strcmp(cmd, "sysinfo")) {
        cmd_sysinfo();
    } else if (strcmp(cmd, "vmstat")) {
        cmd_vmstat();
    } else if (strcmp(cmd, "debug")) {
        cmd_debug(args);
    } else if (strcmp(cmd, "rust")) {
        cmd_rust(args);
    } else if (strcmp(cmd, "bench")) {
        cmd_bench(args);
    } else if (strcmp(cmd, "crc")) {
        cmd_crc(args);
    } else if (strcmp(cmd, "grep")) {
        cmd_grep(args);
    } else if (strcmp(cmd, "head")) {
        cmd_head(args);
    } else if (strcmp(cmd, "tail")) {
        cmd_tail(args);
    } else if (strcmp(cmd, "wc")) {
        cmd_wc(args);
    } else if (strcmp(cmd, "cp")) {
        cmd_cp(args);
    } else if (strcmp(cmd, "mv")) {
        cmd_mv(args);
    } else if (strcmp(cmd, "history")) {
        cmd_history();
    } else if (strcmp(cmd, "man")) {
        cmd_man(args);
    } else if (strcmp(cmd, "which")) {
        cmd_which(args);
    } else {
        VGA::print("Unknown command: ");
        VGA::println(cmd);
    }
}

void Commands::cmd_help() {
    VGA::println("Available commands:");
    VGA::println("  -- Basic --");
    VGA::println("  help  - Show this help message");
    VGA::println("  clear - Clear the screen");
    VGA::println("  echo  - Print text to the screen");
    VGA::println("  about - Show system information");
    VGA::println("  -- Filesystem & Editor --");
    VGA::println("  ls           - List files in VFS");
    VGA::println("  mkdir <name> - Create an empty folder at VFS");
    VGA::println("  cat <name>   - Read a file from VFS");
    VGA::println("  rm <name>    - Delete a file/folder");
    VGA::println("  touch <name> - Create an empty file");
    VGA::println("  pwd          - Print working directory");
    VGA::println("  install      - Format ATA disk for ZilOS");
    VGA::println("  save         - Save VFS to ATA disk");
    VGA::println("  edit <name>  - Open ZEDIT (Text Editor)");
    VGA::println("  reboot       - Restart ZilOS");
    VGA::println("  shutdown     - Power off ZilOS");
    VGA::println("  -- System --");
    VGA::println("  cpu/lscpu       - Show CPU Vendor info");
    VGA::println("  memory/free     - Show RAM info");
    VGA::println("  storage/df      - Show VFS Storage usage");
    VGA::println("  whoami/id       - Show current user");
    VGA::println("  uname           - Show kernel info");
    VGA::println("  date            - Show system time");
    VGA::println("  hostname        - Show system hostname");
    VGA::println("  uptime          - Show system uptime");
    VGA::println("  dmesg           - Show kernel boot log");
    VGA::println("  sleep <ms>      - Pause execution");
    VGA::println("  -- Network --");
    VGA::println("  net <status|apply> - Manage Network config from /network/config.txt");
    VGA::println("  ifconfig         - Show network configuration");
    VGA::println("  ping <ip>        - Ping an IP address (ICMP)");
    VGA::println("  dns <hostname>   - Resolve hostname to IP");
    VGA::println("  wget <url> <file> - Download file via HTTP");
    VGA::println("  -- Process Monitoring --");
    VGA::println("  ps           - List running processes");
    VGA::println("  top          - Show system resource usage");
    VGA::println("  kill <pid>   - Terminate a process");
    VGA::println("  sysinfo      - Detailed system information");
    VGA::println("  vmstat       - Virtual memory statistics");
    VGA::println("  -- Rust core (linked into the kernel) --");
    VGA::println("  rust         - Rust version + runtime self test");
    VGA::println("  bench [n]    - Rust compute benchmark");
    VGA::println("  crc [file]   - Rust CRC32/FNV-1a hashing");
    VGA::println("  -- Shell --");
    VGA::println("  Tab          - Complete a command name");
    VGA::println("  Up/Down      - Command history");
    VGA::println("  Ctrl+L       - Redraw screen, Ctrl+C - cancel line");
    VGA::println("  Shift+PgUp/PgDn - Scrollback buffer");
    VGA::println("  -- Linux-style tools --");
    VGA::println("  grep <pat> <file>  - Print matching lines");
    VGA::println("  head/tail <file> [n] - First/last n lines (default 10)");
    VGA::println("  wc <file>          - Lines, words, bytes");
    VGA::println("  cp/mv <src> <dst>  - Copy / rename a file");
    VGA::println("  history            - Command history");
    VGA::println("  man [command]      - One line description");
    VGA::println("  which <command>    - Is it a shell builtin?");
}

void Commands::cmd_clear() { VGA::clear(); }
void Commands::cmd_echo(const char* args) { VGA::println(args ? args : ""); }
void Commands::cmd_about() {
    VGA::print("ZilOS ");
    VGA::print(ZILOS_VERSION_FULL);
    VGA::println(" - Network Edition");
    VGA::println("A pure CLI operating system with TCP/IP and a Rust core.");
    VGA::println("Created for Zill.");
}

void Commands::cmd_date() {
    DateTime dt;
    if (RTC::read(&dt) && dt.valid) {
        char stamp[32];
        RTC::format(dt, stamp);
        char buf[8];
        itoa(dt.year, buf, 10);
        VGA::println(stamp);
        VGA::print("(CMOS RTC read, year ");
        VGA::print(buf);
        VGA::println(")");
    } else {
        VGA::print("RTC unavailable, uptime is ");
        char buf[16];
        itoa(Timer::uptime_seconds(), buf, 10);
        VGA::print(buf);
        VGA::println("s of wall-clock time elapsed.");
    }
}

void Commands::cmd_pwd() {
    VGA::println("/");
}

void Commands::cmd_uname() {
    VGA::print("ZilOS ");
    VGA::print(ZILOS_VERSION);
    VGA::print("-generic ");
    VGA::println(ZILOS_ARCH);
}

void Commands::cmd_whoami() {
    VGA::println(Config::get_username());
}

void Commands::cmd_hostname(const char* args) {
    if (args && args[0]) {
        Config::set_hostname(args);
        Config::save();
        VGA::print("Hostname set to: ");
        VGA::println(Config::get_hostname());
        return;
    }
    VGA::println(Config::get_hostname());
}

void Commands::cmd_uptime() {
    uint32_t seconds = Timer::uptime_seconds();
    uint32_t hours = seconds / 3600;
    uint32_t minutes = (seconds % 3600) / 60;
    uint32_t secs = seconds % 60;

    char buf[16];
    VGA::print("Uptime: ");
    itoa(hours, buf, 10); VGA::print(buf); VGA::print("h ");
    itoa(minutes, buf, 10); VGA::print(buf); VGA::print("m ");
    itoa(secs, buf, 10); VGA::print(buf); VGA::println("s");

    VGA::print("Ticks : ");
    itoa(Timer::get_ticks(), buf, 10);
    VGA::print(buf);
    VGA::print(" at ");
    itoa(Timer::get_frequency(), buf, 10);
    VGA::print(buf);
    VGA::println(" Hz");

    uint32_t count = get_task_count();
    uint32_t runnable = 0;
    PCB* tasks = get_all_tasks();
    for (uint32_t i = 0; i < count; i++) {
        if (tasks[i].state == TASK_RUNNING || tasks[i].state == TASK_READY) runnable++;
    }
    VGA::print("Load   : ");
    itoa(runnable, buf, 10);
    VGA::print(buf);
    VGA::print(" runnable / ");
    itoa(count, buf, 10);
    VGA::print(buf);
    VGA::println(" tasks");
}

void Commands::cmd_dmesg() {
    Log::dump();
}

void Commands::cmd_sleep_cmd(const char* args) {
    if (!args[0]) { VGA::println("Usage: sleep <milliseconds>"); return; }
    // very naive atoi idc
    uint32_t val = 0;
    while (*args >= '0' && *args <= '9') {
        val = val * 10 + (*args - '0');
        args++;
    }
    sleep(val); // ts sleep uses global nop loop fr
}

void Commands::cmd_touch(const char* args) {
    if (!args[0]) { VGA::println("Usage: touch <filename>"); return; }
    if (VFS::create_file(args, false)) {
        VGA::println("File created.");
        VFS::save_to_disk();
    } else {
        VGA::println("Error: Creation failed or file already exists.");
    }
}

void Commands::cmd_mkdir(const char* args) {
    if (!args[0]) { VGA::println("Usage: mkdir <folder_name>"); return; }
    if (VFS::create_file(args, true)) {
        VGA::print("Directory created: "); VGA::println(args);
        VFS::save_to_disk();
    } else {
        VGA::println("Error: No space left or name already exists!");
    }
}

void Commands::cmd_ls() {
    VFile* files = VFS::get_all_files();
    bool found = false;
    VGA::println(" Name                       Type    Size");
    VGA::println(" -----------------------------------------");
    for (int i = 0; i < MAX_FILES; i++) {
        if (files[i].exists) {
            found = true;
            VGA::print(" ");
            VGA::print(files[i].name);
            int len = 0; while(files[i].name[len]) len++;
            for(int p=len; p<26; p++) VGA::print(" ");
            
            if (files[i].is_dir) VGA::print(" DIR     ");
            else VGA::print(" FILE    ");
            
            char buf[16];
            itoa(files[i].size, buf, 10);
            VGA::println(buf);
        }
    }
    if (!found) VGA::println(" (empty directory)");
}

void Commands::cmd_install() {
    VGA::println("Installing ZilOS to disk...");
    
    if (!ATA::is_present()) {
        VGA::println("  [FAIL] No ATA drive detected! Check Proxmox Bus Type (must be IDE).");
        return;
    }

    char buf[16];
    uint32_t data_sz = sizeof(VFile) * MAX_FILES;
    itoa(data_sz, buf, 10);
    VGA::print("  VFS data size: "); VGA::print(buf); VGA::println(" bytes");
    
    uint32_t sectors = (data_sz / 512) + 1;
    itoa(sectors, buf, 10);
    VGA::print("  Sectors needed: "); VGA::println(buf);
    
    if (VFS::save_to_disk()) {
        VGA::println("  [OK] Data written to disk successfully!");
    } else {
        VGA::println("  [FAIL] Write failed! Drive exists but is not responding.");
    }
}

void Commands::cmd_save() {
    VGA::print("Saving VFS to disk... ");
    if (VFS::save_to_disk()) {
        VGA::println("[OK]");
    } else {
        VGA::println("[FAIL] - ATA drive not detected.");
    }
}

void Commands::cmd_cat(const char* args) {
    if (!args[0]) { VGA::println("Usage: cat <file_name>"); return; }
    VFile* f = VFS::get_file(args);
    if (f) {
        if (f->is_dir) {
            VGA::println("Error: Is a directory");
        } else {
            VGA::println(f->content);
        }
    } else {
        VGA::println("Error: File not found");
    }
}

void Commands::cmd_rm(const char* args) {
    if (!args[0]) { VGA::println("Usage: rm <name>"); return; }
    if (VFS::delete_file(args)) {
        VGA::println("File/Folder removed!");
        VFS::save_to_disk();
    } else {
        VGA::println("Error: File not found");
    }
}

void Commands::cmd_edit(const char* args) {
    if (!args[0]) { VGA::println("Usage: edit <file_name>"); return; }
    Editor::start(args);
}

void Commands::cmd_cpu() {
    uint32_t eax, ebx, ecx, edx;
    __asm__ volatile("cpuid"
                     : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx)
                     : "a"(0));
    
    char vendor[13];
    vendor[0] = ebx & 0xFF;
    vendor[1] = (ebx >> 8) & 0xFF;
    vendor[2] = (ebx >> 16) & 0xFF;
    vendor[3] = (ebx >> 24) & 0xFF;
    vendor[4] = edx & 0xFF;
    vendor[5] = (edx >> 8) & 0xFF;
    vendor[6] = (edx >> 16) & 0xFF;
    vendor[7] = (edx >> 24) & 0xFF;
    vendor[8] = ecx & 0xFF;
    vendor[9] = (ecx >> 8) & 0xFF;
    vendor[10] = (ecx >> 16) & 0xFF;
    vendor[11] = (ecx >> 24) & 0xFF;
    vendor[12] = '\0';
    
    VGA::print("CPU Vendor String: ");
    VGA::println(vendor);
    
    // Core count from CPUID 1
    __asm__ volatile("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "a"(1));
    uint32_t logical_cores = (ebx >> 16) & 0xFF;
    if (logical_cores == 0) logical_cores = 1;
    
    itoa(logical_cores, vendor, 10);
    VGA::print("Logical Cores   : ");
    VGA::println(vendor);
}

void Commands::cmd_memory() {
    char buf[16];
    itoa(system_ram_mb, buf, 10);

    VGA::println("RAM Information (Read via GRUB Multiboot):");
    VGA::print("Total Physical Memory : ");
    VGA::print(buf);
    VGA::println(" MB");

    VGA::print("Tracked by PMM        : ");
    itoa(Memory::PMM::get_tracked_bytes() / (1024 * 1024), buf, 10);
    VGA::print(buf);
    VGA::println(" MB");

    VGA::print("Page frames           : ");
    itoa(Memory::PMM::get_total_frames(), buf, 10);
    VGA::print(buf); VGA::print(" total / ");
    itoa(Memory::PMM::get_free_frames(), buf, 10);
    VGA::print(buf); VGA::println(" free");

    VGA::print("Kernel heap           : ");
    itoa(Memory::Heap::get_used(), buf, 10);
    VGA::print(buf); VGA::print(" bytes used / ");
    itoa(Memory::Heap::get_free(), buf, 10);
    VGA::print(buf); VGA::println(" bytes free");
}

void Commands::cmd_storage() {
    char buf[16];
    size_t used = VFS::get_used_storage();
    itoa(used, buf, 10);
    VGA::println("Storage Information (VFS RAM Disk):");
    VGA::print("Used Storage: ");
    VGA::print(buf);
    VGA::print(" bytes (");
    itoa(used / (1024 * 1024), buf, 10);
    VGA::print(buf);
    VGA::println(" MB)");
    
    uint32_t total_capacity = MAX_FILES * (sizeof(VFile));
    itoa(total_capacity, buf, 10);
    VGA::print("Total VFS Capacity: ");
    VGA::print(buf);
    VGA::print(" bytes (");
    itoa(total_capacity / (1024 * 1024), buf, 10);
    VGA::print(buf);
    VGA::println(" MB)");
    
    if (total_capacity > 0) {
        uint32_t pct = (used * 100) / total_capacity;
        itoa(pct, buf, 10);
        VGA::print("Usage Percentage: ");
        VGA::print(buf);
        VGA::println("%");
    }
}

// ---- Network Commands ----

// parse_config_line: helper for extracting ips from config.txt fr
static void parse_config_line(const char* line, const char* key, uint8_t* ip_out) {
    int kl = 0; while(key[kl]) kl++;
    
    // check prefix match ngl
    for(int i=0; i<kl; i++) {
        if (line[i] != key[i]) return;
    }
    
    char val[32];
    int p = 0;
    int i = kl;
    while(line[i] && line[i] != '\n' && line[i] != '\r' && p < 31) {
        val[p++] = line[i++];
    }
    val[p] = '\0';
    ip_parse(val, ip_out);
}

void Commands::cmd_net(const char* args) {
    if (!args[0]) {
        VGA::println("Usage: net status");
        VGA::println("       net apply");
        return;
    }

    if (strcmp(args, "status")) {
        VFile* f = VFS::get_file("network/config.txt");
        if (f) {
            VGA::println("--- Content of /network/config.txt ---");
            VGA::println(f->content);
        } else {
            VGA::println("Error: /network/config.txt not found.");
        }
        VGA::println("--- Current Effective State ---");
        cmd_ifconfig();
    } else if (strcmp(args, "apply")) {
        VFile* f = VFS::get_file("network/config.txt");
        if (!f) {
            VGA::println("Fail: /network/config.txt does not exist!");
            return;
        }

        if (!RTL8139::is_available()) {
            VGA::println("Fail: No Network Interface found.");
            return;
        }
        
        // nuke current config temporarily idc
        net_config.configured = false;
        
        char lineBuf[64];
        int pos = 0;
        size_t i = 0;
        bool is_dhcp = false;
        
        while (i < f->size) {
            char c = f->content[i++];
            if (c == '\n' || c == '\r' || i == f->size) {
                if (i == f->size && c != '\n' && c != '\r') lineBuf[pos++] = c;
                lineBuf[pos] = '\0';
                
                if (strcmp(lineBuf, "method=dhcp")) is_dhcp = true;
                else {
                    parse_config_line(lineBuf, "ip=", net_config.ip);
                    parse_config_line(lineBuf, "gateway=", net_config.gateway);
                    parse_config_line(lineBuf, "subnet=", net_config.subnet);
                    parse_config_line(lineBuf, "dns=", net_config.dns);
                }
                pos = 0;
                if (c == '\r' && f->content[i] == '\n') i++; // skip crlf
            } else {
                if (pos < 63) lineBuf[pos++] = c;
            }
        }
        
        if (is_dhcp) {
            VGA::println("Executing DHCP Discovery...");
            if (DHCP::discover()) {
                VGA::println("DHCP Apply Successful.");
            } else {
                VGA::println("DHCP Apply Failed.");
            }
        } else {
            // static config: a DNS server is only useful if we actually have one
            if (net_config.dns[0] == 0 && net_config.dns[1] == 0 &&
                net_config.dns[2] == 0 && net_config.dns[3] == 0) {
                VGA::println("Static IP configuration applied (no dns= entry, DNS disabled).");
            } else {
                VGA::println("Static IP configuration applied.");
            }
            net_config.configured = true;
        }
    } else {
        VGA::println("Unknown subcommand.");
    }
}

void Commands::cmd_ifconfig() {
    if (!RTL8139::is_available()) {
        VGA::println("No network interface available.");
        return;
    }

    VGA::println("eth0 (RTL8139):");
    
    // mac display
    VGA::print("  MAC Address : ");
    uint8_t mac[6];
    RTL8139::get_mac(mac);
    char hex[] = "0123456789ABCDEF";
    for (int i = 0; i < 6; i++) {
        char buf[3] = {hex[mac[i] >> 4], hex[mac[i] & 0xF], 0};
        VGA::print(buf);
        if (i < 5) VGA::print(":");
    }
    VGA::println("");

    if (!net_config.configured) {
        VGA::println("  Status      : DHCP not configured");
        return;
    }

    char ip_str[16];
    ip_to_str(net_config.ip, ip_str);
    VGA::print("  IP Address  : "); VGA::println(ip_str);
    ip_to_str(net_config.subnet, ip_str);
    VGA::print("  Subnet Mask : "); VGA::println(ip_str);
    ip_to_str(net_config.gateway, ip_str);
    VGA::print("  Gateway     : "); VGA::println(ip_str);
    ip_to_str(net_config.dns, ip_str);
    VGA::print("  DNS Server  : "); VGA::println(ip_str);
}

void Commands::cmd_ping(const char* args) {
    if (!args[0]) { VGA::println("Usage: ping <ip_address>"); return; }
    if (!net_config.configured) { VGA::println("Error: Network not configured"); return; }

    uint8_t target_ip[4];
    if (!ip_parse(args, target_ip)) {
        VGA::println("Error: Invalid IP address");
        return;
    }

    VGA::print("PING "); VGA::print(args); VGA::println(" ...");

    for (int i = 0; i < 4; i++) {
        // build icmp echo request fr
        uint8_t icmp[64];
        icmp[0] = 8;  // echo request
        icmp[1] = 0;  // code
        icmp[2] = 0; icmp[3] = 0; // checksum placeholder
        icmp[4] = 0; icmp[5] = 1; // identifier
        icmp[6] = 0; icmp[7] = (uint8_t)(i + 1); // sequence
 
        // fill dummy data
        for (int d = 8; d < 64; d++) icmp[d] = (uint8_t)d;

        // calc checksum ts is required
        uint16_t cksum = IPv4::checksum(icmp, 64);
        icmp[2] = cksum & 0xFF;
        icmp[3] = (cksum >> 8) & 0xFF;

        IPv4::send(target_ip, IP_PROTO_ICMP, icmp, 64);
        IPv4::icmp_received = false;

        // wait for reply by polling ethernet stack
        bool got_reply = false;
        for (int t = 0; t < 200; t++) {
            for (int k = 0; k < 20000; k++) Ethernet::poll();
            if (IPv4::icmp_received) {
                got_reply = true;
                break;
            }
        }

        VGA::print("64 bytes from "); VGA::print(args);
        VGA::println(got_reply ? ": icmp_seq OK" : ": timeout");
    }
}

void Commands::cmd_dns(const char* args) {
    if (!args[0]) { VGA::println("Usage: dns <hostname>"); return; }
    if (!net_config.configured) { VGA::println("Error: Network not configured"); return; }

    uint8_t ip[4];
    VGA::print("Resolving "); VGA::print(args); VGA::println("...");

    if (DNS::resolve(args, ip)) {
        char ip_str[16];
        ip_to_str(ip, ip_str);
        VGA::print(args); VGA::print(" -> "); VGA::println(ip_str);
    } else {
        VGA::println("Error: DNS resolution failed");
    }
}

void Commands::cmd_wget(const char* args) {
    if (!args[0]) { VGA::println("Usage: wget <url> <filename>"); return; }
    if (!net_config.configured) { VGA::println("Error: Network not configured"); return; }

    // parse "url filename" from args idk why ts is so crude
    char url[256] = {0};
    char filename[32] = {0};

    int i = 0;
    int u = 0;
    while (args[i] && args[i] != ' ' && u < (int)sizeof(url) - 1) {
        url[u++] = args[i++];
    }
    url[u] = '\0';

    // skip to the next token even if the url was truncated, so we don't read
    // garbage as a filename
    while (args[i] && args[i] != ' ') i++;

    if (args[i] == ' ') {
        i++;
        int f = 0;
        while (args[i] && f < (int)sizeof(filename) - 1) {
            filename[f++] = args[i++];
        }
        filename[f] = '\0';
    }

    if (args[i]) {
        VGA::println("Error: filename too long (max 31 chars)");
        return;
    }

    if (!url[0] || !filename[0]) {
        VGA::println("Usage: wget <url> <filename>");
        return;
    }

    HTTP::get(url, filename);
}

void Commands::cmd_reboot() {
    VGA::println("Saving VFS to disk...");
    VFS::save_to_disk();
    VGA::println("Rebooting system...");
    outb(0x64, 0xFE); // keyboard controller reset hack fr
}

void Commands::cmd_shutdown() {
    VGA::println("Saving VFS to disk...");
    VFS::save_to_disk();
    VGA::println("Attempting shutdown...");
    outw(0x604, 0x2000); // qemu shutdown port idc if it doesn't work on real hw
}

void Commands::cmd_ps() {
    VGA::println("  PID   NAME           STATE      CPU   MEM");
    VGA::println(" ------------------------------------------------");
    
    PCB* tasks = get_all_tasks();
    uint32_t count = get_task_count();
    char pid_str[8];
    
    for (uint32_t i = 0; i < count; i++) {
        if (tasks[i].state == TASK_DEAD) continue;
        
        itoa(tasks[i].pid, pid_str, 10);
        VGA::print(" ");
        if (tasks[i].pid < 10) VGA::print(" ");
        VGA::print(pid_str);
        VGA::print("   ");
        
        VGA::print(tasks[i].name);
        int len = 0; while(tasks[i].name[len]) len++;
        for (int p = len; p < 14; p++) VGA::print(" ");
        
        uint32_t state = tasks[i].state;
        if (state == TASK_RUNNING) VGA::print("RUNNING ");
        else if (state == TASK_READY) VGA::print("READY   ");
        else if (state == TASK_BLOCKED) VGA::print("BLOCKED ");
        else VGA::print("UNKNOWN ");
        
        itoa(tasks[i].total_ticks, pid_str, 10);
        VGA::print(pid_str);
        VGA::print("     ");
        
        uint32_t mem_kb = tasks[i].stack_base ? 4 : 0;
        itoa(mem_kb, pid_str, 10);
        VGA::println(pid_str);
    }
    
    VGA::println("");
    VGA::print("Total processes: ");
    itoa(count, pid_str, 10);
    VGA::println(pid_str);
}

void Commands::cmd_top() {
    if (!initialized) {
        VGA::println("top - Scheduler not initialized");
        return;
    }
    
    VGA::clear();
    VGA::disable_cursor();
    
    uint32_t last_idle = 0;
    uint32_t last_total = 0;
    
    while (true) {
        uint32_t count = get_task_count();
        PCB* tasks = get_all_tasks();
        uint32_t total_ticks = Timer::get_ticks();
        uint32_t idle_ticks = 0;
        
        for (uint32_t i = 0; i < count; i++) {
            if (strcmp(tasks[i].name, "IDLE")) {
                idle_ticks = tasks[i].total_ticks;
            }
        }
        
        VGA::set_cursor(0, 0);
        VGA::print("top - REALTIME (Press 'q' to exit)           \n");
        VGA::print("Tasks: ");
        char buf[16];
        itoa(count, buf, 10);
        VGA::print(buf);
        VGA::print(" total, 1 running, ");
        itoa(count - 1, buf, 10);
        VGA::print(buf);
        VGA::println(" sleeping         ");
        
        uint32_t diff_total = total_ticks - last_total;
        uint32_t diff_idle = idle_ticks - last_idle;
        uint32_t usage = 0;
        if (diff_total > 0) {
            if (diff_idle > diff_total) diff_idle = diff_total;
            usage = 100 - (diff_idle * 100 / diff_total);
        }
        
        VGA::print("Cpu(s): ");
        itoa(usage, buf, 10);
        VGA::print(buf);
        VGA::println("% us, 0.0% sy          ");
        
        uint32_t total_frames = Memory::PMM::get_total_frames();
        uint32_t free_frames = Memory::PMM::get_free_frames();
        uint32_t mem_total_kb = total_frames * 4;
        uint32_t mem_used_kb = (total_frames - free_frames) * 4;
        
        VGA::print("Mem: ");
        if (mem_total_kb < 1024) {
            itoa(mem_total_kb, buf, 10); VGA::print(buf); VGA::print("K total, ");
            itoa(mem_used_kb, buf, 10); VGA::print(buf); VGA::println("K used          ");
        } else {
            itoa(mem_total_kb / 1024, buf, 10); VGA::print(buf); VGA::print("M total, ");
            itoa(mem_used_kb / 1024, buf, 10); VGA::print(buf); VGA::println("M used          ");
        }
        
        VGA::println("\n  PID  NAME         STATE      TICKS  MEM");
        VGA::println(" ------------------------------------------------");
        
        for (uint32_t i = 0; i < count; i++) {
            if (tasks[i].pid == 0) continue;
            
            itoa(tasks[i].pid, buf, 10);
            VGA::print(" ");
            if (tasks[i].pid < 10) VGA::print(" ");
            VGA::print(buf);
            VGA::print("  ");
            
            VGA::print(tasks[i].name);
            int len = 0;
            while (tasks[i].name[len] && len < 12) len++;
            for (int p = len; p < 12; p++) VGA::print(" ");
            
            uint32_t state = tasks[i].state;
            if (state == TASK_RUNNING) VGA::print("RUNNING   ");
            else if (state == TASK_READY) VGA::print("READY     ");
            else if (state == TASK_BLOCKED) VGA::print("BLOCKED   ");
            else VGA::print("DEAD      ");
            
            itoa(tasks[i].total_ticks, buf, 10);
            VGA::print(buf);
            for (int p = 0; buf[p]; p++) len = p;
            for (int p = len; p < 6; p++) VGA::print(" ");
            
            uint32_t mem_kb = tasks[i].stack_base ? 4 : 0;
            itoa(mem_kb, buf, 10);
            VGA::println(buf);
        }
        
        last_total = total_ticks;
        last_idle = idle_ticks;
        
        // Non-blocking wait with exit check
        for (int i = 0; i < 10; i++) {
            if (Keyboard::get_char() == 'q') {
                VGA::clear();
                VGA::enable_cursor(14, 15);
                return;
            }
            ::sleep(100); // System sleep to yield execution to IDLE task
        }
    }
}

void Commands::cmd_kill(const char* args) {
    if (!args[0]) { VGA::println("Usage: kill <pid>"); return; }

    // keep a copy: the old version advanced `args` and then printed nothing
    char pid_str[16];
    int len = 0;
    while (args[len] && args[len] != ' ' && len < 15) {
        pid_str[len] = args[len];
        len++;
    }
    pid_str[len] = '\0';

    uint32_t pid = 0;
    const char* p = args;
    while (*p >= '0' && *p <= '9') {
        pid = pid * 10 + (uint32_t)(*p - '0');
        p++;
    }

    if (len == 0 || p == args) {
        VGA::println("Usage: kill <pid>");
        return;
    }

    if (pid == 1) {
        VGA::println("Error: Cannot kill init process");
        return;
    }

    if (kill_task(pid)) {
        VGA::print("Process ");
        VGA::print(pid_str);
        VGA::println(" killed");
    } else {
        VGA::print("Error: Process ");
        VGA::print(pid_str);
        VGA::println(" not found");
    }
}

void Commands::cmd_sysinfo() {
    VGA::println("=== System Information ===");
    VGA::println("");
    
    VGA::println("ZilOS Kernel Information:");
    VGA::print("  Version    : "); VGA::println(ZILOS_VERSION_FULL);
    VGA::print("  Build Date : "); VGA::println(__DATE__);
    VGA::print("  Architecture: "); VGA::println("i386 (32-bit)");
    VGA::print("  Compiler   : "); VGA::println("GCC");
    VGA::print("  Memory     : "); 
    char buf[16];
    itoa(system_ram_mb, buf, 10);
    VGA::print(buf); VGA::println(" MB");
    
    VGA::println("");
    VGA::println("Hardware:");
    
    uint32_t eax, ebx, ecx, edx;
    __asm__ volatile("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "a"(0));
    char vendor[13];
    vendor[0] = ebx & 0xFF; vendor[1] = (ebx >> 8) & 0xFF; vendor[2] = (ebx >> 16) & 0xFF; vendor[3] = (ebx >> 24) & 0xFF;
    vendor[4] = edx & 0xFF; vendor[5] = (edx >> 8) & 0xFF; vendor[6] = (edx >> 16) & 0xFF; vendor[7] = (edx >> 24) & 0xFF;
    vendor[8] = ecx & 0xFF; vendor[9] = (ecx >> 8) & 0xFF; vendor[10] = (ecx >> 16) & 0xFF; vendor[11] = (ecx >> 24) & 0xFF;
    vendor[12] = '\0';
    VGA::print("  CPU        : "); VGA::println(vendor);
    
    VGA::print("  ATA Drive  : ");
    VGA::println(ATA::is_present() ? "Present" : "Not detected");
    
    VGA::print("  NIC (8139) : ");
    VGA::println(RTL8139::is_available() ? "Present" : "Not detected");
    
    VGA::print("  Timer      : ");
    VGA::println("PIT (Programmable Interval Timer)");

    VGA::print("  Serial     : ");
    if (Serial::is_ready()) {
        VGA::print("COM1 @ 115200 8N1, loopback ");
        VGA::println(Serial::loopback_ok() ? "OK" : "unsupported");
    } else {
        VGA::println("not initialized");
    }

    VGA::print("  RTC        : ");
    DateTime dt;
    VGA::println(RTC::read(&dt) ? "CMOS clock readable" : "not readable");

    VGA::print("  Rust core  : ");
    VGA::println(zilos_rust_available() ? zilos_rust_version() : "not linked (C++ stub)");

    VGA::println("");
    VGA::println("Kernel Statistics:");
    VGA::print("  PMM Frames : ");
    itoa(Memory::PMM::get_total_frames(), buf, 10);
    VGA::print(buf); VGA::print(" total, ");
    itoa(Memory::PMM::get_free_frames(), buf, 10);
    VGA::print(buf); VGA::print(" free, ");
    itoa(Memory::PMM::get_used_frames(), buf, 10);
    VGA::print(buf); VGA::println(" used");
    
    VGA::print("  Heap       : ");
    itoa(Memory::Heap::get_used(), buf, 10);
    VGA::print(buf); VGA::print(" bytes used, ");
    itoa(Memory::Heap::get_free(), buf, 10);
    VGA::print(buf); VGA::println(" bytes free");
    
    VGA::print("  Tasks      : ");
    itoa(get_task_count(), buf, 10);
    VGA::println(buf);
    
    VGA::print("  Timer Ticks: ");
    itoa(Timer::get_ticks(), buf, 10);
    VGA::println(buf);
}

void Commands::cmd_vmstat() {
    VGA::println("procs -----------memory---------- ---swap-- -----io---- -system-- ----cpu----");
    VGA::print("r  b   swpd   free   buff  cache   si   so    bi    bo   in   cs us sy id wa");
    VGA::println("");
    
    char buf[16];
    
    uint32_t running = 0;
    PCB* tasks = get_all_tasks();
    uint32_t count = get_task_count();
    for (uint32_t i = 0; i < count; i++) {
        if (tasks[i].state == TASK_RUNNING) running++;
    }
    
    itoa(running, buf, 10);
    VGA::print(buf); VGA::print("  0 ");
    
    itoa(Memory::PMM::get_free_frames() * 4, buf, 10);
    VGA::print(buf); VGA::print("     0      ");
    itoa(Memory::Heap::get_used(), buf, 10);
    VGA::print(buf); VGA::print("    0     0 ");
    
    itoa(Timer::get_ticks() % 1000, buf, 10);
    VGA::print(buf); VGA::print("    ");
    itoa(count * 10, buf, 10);
    VGA::print(buf); VGA::print("   ");
    
    uint32_t uptime = Timer::get_ticks() / 100;
    uint32_t idle_pct = uptime > 0 ? 95 : 100;
    VGA::print(" ");
    itoa(5, buf, 10);
    VGA::print(buf); VGA::print("  ");
    itoa(100 - idle_pct, buf, 10);
    VGA::print(buf); VGA::print(" ");
    itoa(idle_pct, buf, 10);
    VGA::print(buf); VGA::println("  0");
    
    VGA::println("");
    VGA::print("uptime: ");
    itoa(Timer::get_ticks() / 100, buf, 10);
    VGA::println(buf);
}

extern "C" void test_task_1() {
    volatile int c = 0;
    while (c < 10000000) c++;
}

extern "C" void test_task_2() {
    volatile int c = 0;
    while (c < 10000000) c++;
}

extern "C" void test_task_3() {
    volatile int c = 0;
    while (c < 10000000) c++;
}

void Commands::cmd_debug(const char* args) {
    char buf[16];
    
    if (!args[0] || strcmp(args, "status")) {
        VGA::println("=== Debug Status ===");
        VGA::print("Scheduler initialized: ");
        VGA::println(initialized ? "Yes" : "No");
        VGA::print("Current PID: ");
        if (current) {
            itoa(current->pid, buf, 10);
            VGA::println(buf);
        } else {
            VGA::println("None");
        }
        VGA::print("Total tasks: ");
        itoa(get_task_count(), buf, 10);
        VGA::println(buf);
        VGA::print("PMM total frames: ");
        itoa(Memory::PMM::get_total_frames(), buf, 10);
        VGA::println(buf);
        VGA::print("PMM free frames: ");
        itoa(Memory::PMM::get_free_frames(), buf, 10);
        VGA::println(buf);
        VGA::print("Heap used: ");
        itoa(Memory::Heap::get_used(), buf, 10);
        VGA::println(buf);
        VGA::print("Timer ticks: ");
        itoa(Timer::get_ticks(), buf, 10);
        VGA::println(buf);
        return;
    }
    
    if (strcmp(args, "tasks")) {
        VGA::println("=== Task List ===");
        PCB* tasks = get_all_tasks();
        uint32_t count = get_task_count();
        for (uint32_t i = 0; i < count; i++) {
            VGA::print("Task ");
            itoa(i, buf, 10);
            VGA::print(buf);
            VGA::print(": PID=");
            itoa(tasks[i].pid, buf, 10);
            VGA::print(buf);
            VGA::print(" name=");
            VGA::print(tasks[i].name);
            VGA::print(" state=");
            if (tasks[i].state == TASK_RUNNING) VGA::print("RUNNING");
            else if (tasks[i].state == TASK_READY) VGA::print("READY");
            else if (tasks[i].state == TASK_BLOCKED) VGA::print("BLOCKED");
            else if (tasks[i].state == TASK_DEAD) VGA::print("DEAD");
            else VGA::print("UNKNOWN");
            VGA::print(" ticks=");
            itoa(tasks[i].ticks, buf, 10);
            VGA::println(buf);
        }
        return;
    }
    
    if (strcmp(args, "test")) {
        VGA::println("Creating test tasks...");
        
        uint32_t pid1 = create_task(test_task_1, "test1", 4096);
        uint32_t pid2 = create_task(test_task_2, "test2", 4096);
        uint32_t pid3 = create_task(test_task_3, "test3", 4096);
        
        VGA::print("Created tasks: ");
        itoa(pid1, buf, 10); VGA::print(buf); VGA::print(", ");
        itoa(pid2, buf, 10); VGA::print(buf); VGA::print(", ");
        itoa(pid3, buf, 10); VGA::println(buf);
        
        VGA::print("Total tasks now: ");
        itoa(get_task_count(), buf, 10);
        VGA::println(buf);
        return;
    }
    
    VGA::println("Usage: debug [status|tasks|test]");
}

// --- tab completion --------------------------------------------------------

static const char* const command_names[] = {
    "help", "clear", "echo", "about", "ls", "mkdir", "cat", "rm", "touch", "pwd",
    "install", "save", "edit", "cpu", "lscpu", "memory", "free", "storage", "df",
    "ifconfig", "ping", "dns", "wget", "net", "reboot", "shutdown", "poweroff",
    "halt", "whoami", "id", "uname", "date", "hostname", "uptime", "dmesg",
    "sleep", "sync", "ps", "top", "kill", "sysinfo", "vmstat", "debug",
    "rust", "bench", "crc",
    "grep", "head", "tail", "wc", "cp", "mv", "history", "man", "which",
    0
};

// complete: single match fills the rest in, several matches get listed
void Commands::complete(char* buffer, size_t* pos) {
    if (!buffer || !pos || *pos == 0) return;

    // only complete the command word, not the arguments
    for (size_t i = 0; i < *pos; i++) {
        if (buffer[i] == ' ') return;
    }

    const char* match = 0;
    uint32_t matches = 0;
    for (int i = 0; command_names[i]; i++) {
        const char* name = command_names[i];
        size_t j = 0;
        while (j < *pos && name[j] && name[j] == buffer[j]) j++;
        if (j == *pos) {
            match = name;
            matches++;
        }
    }

    if (matches == 0) return;

    if (matches > 1) {
        VGA::println("");
        for (int i = 0; command_names[i]; i++) {
            const char* name = command_names[i];
            size_t j = 0;
            while (j < *pos && name[j] && name[j] == buffer[j]) j++;
            if (j == *pos) {
                VGA::print(name);
                VGA::print("  ");
            }
        }
        VGA::println("");
        return;
    }

    size_t len = 0;
    while (match[len]) len++;
    for (size_t i = *pos; i < len; i++) {
        buffer[i] = match[i];
        VGA::putchar(match[i]);
    }
    if (len < 250) {
        buffer[len] = ' ';
        buffer[len + 1] = '\0';
        VGA::putchar(' ');
        *pos = len + 1;
    } else {
        buffer[len] = '\0';
        *pos = len;
    }
}

// --- Linux-style file tools ------------------------------------------------

static int split_two(const char* args, char* a, int alen, char* b, int blen) {
    int i = 0;
    while (args[i] == ' ') i++;

    int p = 0;
    while (args[i] && args[i] != ' ' && p < alen - 1) a[p++] = args[i++];
    a[p] = '\0';

    while (args[i] == ' ') i++;
    p = 0;
    while (args[i] && p < blen - 1) b[p++] = args[i++];
    b[p] = '\0';

    return (a[0] ? 1 : 0) + (b[0] ? 1 : 0);
}

static bool line_contains(const char* begin, const char* end, const char* pat) {
    if (!pat[0]) return false;
    for (const char* p = begin; p < end; p++) {
        const char* q = p;
        const char* r = pat;
        while (q < end && *r && *q == *r) { q++; r++; }
        if (!*r) return true;
    }
    return false;
}

static void print_span(const char* begin, const char* end) {
    while (begin < end) VGA::putchar(*begin++);
    VGA::putchar('\n');
}

static int vfs_line_count(const VFile* f) {
    int lines = 0;
    bool any = false;
    for (uint32_t i = 0; i < f->size; i++) {
        any = true;
        if (f->content[i] == '\n') lines++;
    }
    if (any && f->content[f->size - 1] != '\n') lines++;
    return lines;
}

static void print_n_lines(const VFile* f, int skip, int count) {
    int line = 0;
    const char* p = f->content;

    while (*p && line < skip) {
        while (*p && *p != '\n') p++;
        if (*p == '\n') p++;
        line++;
    }

    while (*p && count > 0) {
        const char* eol = p;
        while (*eol && *eol != '\n') eol++;
        print_span(p, eol);
        p = (*eol == '\n') ? eol + 1 : eol;
        count--;
    }
    VGA::sync_cursor();
}

// parse a decimal argument, returns def when there is none
static int parse_or(const char* s, int def) {
    int v = 0;
    if (!s || !*s) return def;
    while (*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); s++; }
    return v > 0 ? v : def;
}

void Commands::cmd_grep(const char* args) {
    char pat[64];
    char name[64];
    if (split_two(args, pat, sizeof(pat), name, sizeof(name)) < 2) {
        VGA::println("Usage: grep <pattern> <file>");
        return;
    }

    VFile* f = VFS::get_file(name);
    if (!f) {
        VGA::print("grep: ");
        VGA::print(name);
        VGA::println(": no such file");
        return;
    }
    if (f->is_dir) {
        VGA::println("grep: is a directory");
        return;
    }

    int line_no = 1;
    int hits = 0;
    const char* p = f->content;

    while (*p) {
        const char* eol = p;
        while (*eol && *eol != '\n') eol++;

        if (line_contains(p, eol, pat)) {
            char num[12];
            VGA::itoa((size_t)line_no, num, 10);
            VGA::print(num);
            VGA::print(": ");
            print_span(p, eol);
            hits++;
        }

        p = (*eol == '\n') ? eol + 1 : eol;
        line_no++;
    }

    VGA::sync_cursor();
    char buf[12];
    VGA::itoa((size_t)hits, buf, 10);
    VGA::print(hits ? "" : "grep: no match, ");
    VGA::print(buf);
    VGA::println(" matching line(s)");
}

void Commands::cmd_head(const char* args) {
    char name[64];
    char count_s[16];
    if (split_two(args, name, sizeof(name), count_s, sizeof(count_s)) < 1) {
        VGA::println("Usage: head <file> [lines]");
        return;
    }

    VFile* f = VFS::get_file(name);
    if (!f || f->is_dir) { VGA::println("head: no such file"); return; }

    print_n_lines(f, 0, parse_or(count_s, 10));
}

void Commands::cmd_tail(const char* args) {
    char name[64];
    char count_s[16];
    if (split_two(args, name, sizeof(name), count_s, sizeof(count_s)) < 1) {
        VGA::println("Usage: tail <file> [lines]");
        return;
    }

    VFile* f = VFS::get_file(name);
    if (!f || f->is_dir) { VGA::println("tail: no such file"); return; }

    int want = parse_or(count_s, 10);
    int total = vfs_line_count(f);
    int skip = total > want ? total - want : 0;
    print_n_lines(f, skip, want);
}

void Commands::cmd_wc(const char* args) {
    char name[64];
    char extra[8];
    if (split_two(args, name, sizeof(name), extra, sizeof(extra)) < 1) {
        VGA::println("Usage: wc <file>");
        return;
    }

    VFile* f = VFS::get_file(name);
    if (!f || f->is_dir) { VGA::println("wc: no such file"); return; }

    int lines = vfs_line_count(f);
    int words = 0;
    bool in_word = false;
    for (uint32_t i = 0; i < f->size; i++) {
        char c = f->content[i];
        bool space = (c == ' ' || c == '\n' || c == '\t' || c == '\r');
        if (!space && !in_word) { words++; in_word = true; }
        else if (space) in_word = false;
    }

    char buf[16];
    VGA::itoa((size_t)lines, buf, 10);
    VGA::print(buf);
    VGA::print(" lines  ");
    VGA::itoa((size_t)words, buf, 10);
    VGA::print(buf);
    VGA::print(" words  ");
    VGA::itoa((size_t)f->size, buf, 10);
    VGA::print(buf);
    VGA::print(" bytes  ");
    VGA::println(f->name);
}

void Commands::cmd_cp(const char* args) {
    char src[64];
    char dst[64];
    if (split_two(args, src, sizeof(src), dst, sizeof(dst)) < 2) {
        VGA::println("Usage: cp <src> <dst>");
        return;
    }
    if (strcmp(src, dst)) {
        VGA::println("cp: source and destination are the same");
        return;
    }

    VFile* s = VFS::get_file(src);
    if (!s) { VGA::print("cp: "); VGA::print(src); VGA::println(": no such file"); return; }
    if (s->is_dir) { VGA::println("cp: directories are not supported"); return; }

    if (!VFS::get_file(dst)) {
        if (!VFS::create_file(dst, false)) {
            VGA::println("cp: cannot create destination (disk full?)");
            return;
        }
    }

    if (!VFS::write_file(dst, s->content)) {
        VGA::println("cp: write failed");
        return;
    }

    VFS::save_to_disk();
    VGA::print("copied ");
    VGA::print(src);
    VGA::print(" -> ");
    VGA::println(dst);
}

void Commands::cmd_mv(const char* args) {
    char src[64];
    char dst[64];
    if (split_two(args, src, sizeof(src), dst, sizeof(dst)) < 2) {
        VGA::println("Usage: mv <src> <dst>");
        return;
    }

    VFile* s = VFS::get_file(src);
    if (!s) { VGA::print("mv: "); VGA::print(src); VGA::println(": no such file"); return; }

    // copy the payload then drop the source; no chatty "copied" line here
    if (!VFS::get_file(dst)) {
        if (!VFS::create_file(dst, false)) {
            VGA::println("mv: cannot create destination");
            return;
        }
    }
    if (!VFS::write_file(dst, s->content)) {
        VGA::println("mv: write failed");
        return;
    }

    if (!VFS::delete_file(src)) {
        VGA::println("mv: could not remove the source");
        return;
    }

    VFS::save_to_disk();
    VGA::print("renamed ");
    VGA::print(src);
    VGA::print(" -> ");
    VGA::println(dst);
}

void Commands::cmd_history() {
    uint32_t n = Shell::history_entries();
    if (n == 0) {
        VGA::println("history: empty");
        return;
    }

    char num[12];
    for (uint32_t i = 0; i < n; i++) {
        VGA::itoa((size_t)(i + 1), num, 10);
        VGA::print("  ");
        VGA::print(num);
        VGA::print("  ");
        VGA::println(Shell::history_entry(i));
    }
}

struct ManPage {
    const char* name;
    const char* desc;
};

static const ManPage MAN_PAGES[] = {
    { "help",     "list every command" },
    { "ls",       "list files in the VFS" },
    { "cat",      "print a file" },
    { "mkdir",    "create a directory" },
    { "touch",    "create an empty file" },
    { "rm",       "delete a file or directory" },
    { "edit",     "open the zedit text editor" },
    { "cp",       "copy a file" },
    { "mv",       "rename a file" },
    { "grep",     "print lines matching a pattern" },
    { "head",     "print the first n lines" },
    { "tail",     "print the last n lines" },
    { "wc",       "count lines, words and bytes" },
    { "history",  "show the command history" },
    { "install",  "write the VFS to the ATA disk" },
    { "save",     "sync the VFS to the ATA disk" },
    { "rust",     "Rust core version and self test" },
    { "bench",    "Rust compute benchmark" },
    { "crc",      "CRC32/FNV-1a of a file" },
    { "ping",     "ICMP echo request" },
    { "dns",      "resolve a hostname" },
    { "wget",     "download over plain HTTP" },
    { "net",      "apply the network config" },
    { "ifconfig", "show the network configuration" },
    { "date",     "read the CMOS clock" },
    { "uptime",   "time since boot" },
    { "dmesg",    "kernel boot log" },
    { "free",     "memory usage" },
    { "df",       "VFS storage usage" },
    { "ps",       "task list" },
    { "top",      "live task/cpu view (q quits)" },
    { "sysinfo",  "hardware and kernel details" },
    { "hostname", "get or set the hostname" },
    { "reboot",   "restart" },
    { "shutdown", "power off" },
    { 0, 0 }
};

void Commands::cmd_man(const char* args) {
    if (!args || !args[0]) {
        VGA::println("Available manual pages (man <command>):");
        for (int i = 0; MAN_PAGES[i].name; i++) {
            VGA::print("  ");
            VGA::print(MAN_PAGES[i].name);
            int len = 0;
            while (MAN_PAGES[i].name[len]) len++;
            for (int p = len; p < 12; p++) VGA::print(" ");
            VGA::println(MAN_PAGES[i].desc);
        }
        return;
    }

    char name[32];
    int p = 0;
    while (args[p] && args[p] != ' ' && p < 31) { name[p] = args[p]; p++; }
    name[p] = '\0';

    for (int i = 0; MAN_PAGES[i].name; i++) {
        if (strcmp(name, MAN_PAGES[i].name)) {
            VGA::print(name);
            VGA::print(" - ");
            VGA::println(MAN_PAGES[i].desc);
            return;
        }
    }

    VGA::print("man: no entry for ");
    VGA::println(name);
}

void Commands::cmd_which(const char* args) {
    if (!args || !args[0]) {
        VGA::println("Usage: which <command>");
        return;
    }

    char name[32];
    int p = 0;
    while (args[p] && args[p] != ' ' && p < 31) { name[p] = args[p]; p++; }
    name[p] = '\0';

    for (int i = 0; command_names[i]; i++) {
        if (strcmp(name, command_names[i])) {
            VGA::print(name);
            VGA::println(": shell builtin");
            return;
        }
    }

    VGA::print(name);
    VGA::println(": not found");
}
