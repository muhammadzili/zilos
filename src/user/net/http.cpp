#include "user/net/http.hpp"
#include "net/tcp.hpp"
#include "net/dns.hpp"
#include "net/netutils.hpp"
#include "fs/vfs.hpp"
#include "drivers/video/vga.hpp"

int HTTP::str_len(const char* s) {
    int l = 0;
    while (s[l]) l++;
    return l;
}

void HTTP::str_cpy(char* dst, const char* src) {
    while (*src) *dst++ = *src++;
    *dst = '\0';
}

bool HTTP::parse_url(const char* url, char* host, char* path, uint16_t* port, bool* is_https) {
    *port = 80;
    *is_https = false;
    int i = 0;
    
    if (url[0]=='h' && url[1]=='t' && url[2]=='t' && url[3]=='p' && url[4]=='s' &&
        url[5]==':' && url[6]=='/' && url[7]=='/') {
        *is_https = true;
        *port = 443;
        i = 8;
    } else if (url[0]=='h' && url[1]=='t' && url[2]=='t' && url[3]=='p' &&
               url[4]==':' && url[5]=='/' && url[6]=='/') {
        i = 7;
    }

    int h = 0;
    while (url[i] && url[i] != '/' && url[i] != ':') {
        host[h++] = url[i++];
    }
    host[h] = '\0';

    if (url[i] == ':') {
        i++;
        *port = 0;
        while (url[i] >= '0' && url[i] <= '9') {
            *port = *port * 10 + (url[i] - '0');
            i++;
        }
    }

    if (url[i] == '/') {
        str_cpy(path, url + i);
    } else {
        path[0] = '/';
        path[1] = '\0';
    }
    return h > 0;
}

static bool resolve_host(const char* host, uint8_t* server_ip) {
    if (ip_parse(host, server_ip)) {
        return true;
    }
    VGA::print("Resolving "); VGA::print(host); VGA::println("...");
    return DNS::resolve(host, server_ip);
}

// Content-Length, when the server sent one: the caller draws a real progress
// bar with it instead of a made up animation. -1 means "unknown".
static int parse_content_length(const char* buf, int len) {
    for (int i = 0; i + 16 < len; i++) {
        const char* p = buf + i;
        if ((p[0] == 'C' || p[0] == 'c') && p[1] == 'o' && p[2] == 'n' && p[3] == 't' &&
            p[4] == 'e' && p[5] == 'n' && p[6] == 't' && p[7] == '-' && p[8] == 'L' &&
            p[9] == 'e' && p[10] == 'n' && p[11] == 'g' && p[12] == 't' && p[13] == 'h') {
            int v = 0;
            bool any = false;
            for (int j = i + 14; j < len && buf[j] != '\r' && buf[j] != '\n'; j++) {
                if (buf[j] >= '0' && buf[j] <= '9') { v = v * 10 + (buf[j] - '0'); any = true; }
            }
            if (any) return v;
        }
    }
    return -1;
}

bool HTTP::get(const char* url, const char* save_filename, HttpProgress progress) {
    char host[128] = {0};
    char path[256] = {0};
    uint16_t port = 80;
    bool is_https = false;

    if (!parse_url(url, host, path, &port, &is_https)) {
        VGA::println("http: bad url");
        return false;
    }

    if (is_https) {
        VGA::println("http: no tls, use http://");
        return false;
    }

    uint8_t server_ip[4];
    if (!resolve_host(host, server_ip)) {
        VGA::println("http: dns fail");
        return false;
    }

    char ip_str[16];
    ip_to_str(server_ip, ip_str);
    if (progress) progress(0, 0, -1);
    VGA::print("http: "); VGA::print(ip_str); VGA::println("");

    int conn = TCP::connect(server_ip, port);
    if (conn < 0) {
        // one retry: the first connection on a cold arp cache can be dropped
        TCP::close(conn);
        for (volatile int i = 0; i < 200000; i++) { }
        conn = TCP::connect(server_ip, port);
    }
    if (conn < 0) {
        VGA::println("http: connect fail");
        return false;
    }
    if (progress) progress(1, 0, -1);

    

    char request[512];
    int pos = 0;

    const char* get_str = "GET ";
    for (int i = 0; get_str[i]; i++) request[pos++] = get_str[i];
    for (int i = 0; path[i]; i++) request[pos++] = path[i];

    const char* http_ver = " HTTP/1.0\r\nHost: ";
    for (int i = 0; http_ver[i]; i++) request[pos++] = http_ver[i];
    for (int i = 0; host[i]; i++) request[pos++] = host[i];

    const char* conn_close = "\r\nConnection: close\r\n\r\n";
    for (int i = 0; conn_close[i]; i++) request[pos++] = conn_close[i];
    request[pos] = '\0';

    TCP::send(conn, request, pos);

    char response[8192];
    int total = 0;
    int received;
    int expected_len = -1;
    int header_end = -1;

    while ((received = TCP::receive(conn, response + total, 8192 - total - 1)) > 0) {
        total += received;
        if (expected_len < 0) expected_len = parse_content_length(response, total);
        if (header_end < 0) {
            // progress is reported in body bytes, so the caller's bar lines up
            // with content-length instead of running past 100%
            for (int i = 0; i + 3 < total; i++) {
                if (response[i] == '\r' && response[i+1] == '\n' &&
                    response[i+2] == '\r' && response[i+3] == '\n') {
                    header_end = i + 4;
                    break;
                }
            }
        }
        int body_got = header_end > 0 ? total - header_end : 0;
        if (body_got < 0) body_got = 0;
        if (progress) progress(2, body_got, expected_len);
        if (total >= 8192 - 1) break;
    }
    response[total] = '\0';

    TCP::close(conn);

    if (total == 0) {
        // a lost packet on the first request of a session: try the whole
        // exchange once more before giving up
        TCP::close(conn);
        for (volatile int i = 0; i < 400000; i++) { }
        int retry = TCP::connect(server_ip, port);
        if (retry >= 0) {
            TCP::send(retry, request, pos);
            while ((received = TCP::receive(retry, response + total, 8192 - total - 1)) > 0) {
                total += received;
                if (total >= 8192 - 1) break;
            }
            response[total] = '\0';
            TCP::close(retry);
        }
    }

    if (total == 0) {
        VGA::println("http: no data");
        return false;
    }

    char* body = response;
    for (int i = 0; i < total - 3; i++) {
        if (response[i] == '\r' && response[i+1] == '\n' &&
            response[i+2] == '\r' && response[i+3] == '\n') {
            body = response + i + 4;
            break;
        }
    }

    VFile* existing = VFS::get_file(save_filename);
    if (!existing) {
        VFS::create_file(save_filename, false);
    }
    VFS::write_file(save_filename, body);

    int body_len = total - (body - response);
    char buf[16];
    int bi = 0;
    int tmp = body_len;
    if (tmp == 0) buf[bi++] = '0';
    else {
        char rev[16]; int ri = 0;
        while (tmp > 0) { rev[ri++] = '0' + (tmp % 10); tmp /= 10; }
        for (int i = ri - 1; i >= 0; i--) buf[bi++] = rev[i];
    }
    buf[bi] = '\0';

    if (progress) progress(3, body_len, expected_len);
    VGA::print("http: "); VGA::print(buf); VGA::print(" b -> ");
    VGA::println(save_filename);

    return true;
}

