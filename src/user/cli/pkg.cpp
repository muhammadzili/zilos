#include "user/cli/pkg.hpp"
#include "drivers/video/vga.hpp"
#include "fs/vfs.hpp"
#include "net/netutils.hpp"
#include "user/net/http.hpp"
#include "utils/version.hpp"
#include "arch/i386/timer.hpp"

namespace Pkg {



// ---- console output the gui can silence ------------------------------------
static bool g_quiet = false;
static void (*g_hook)(int, int, int) = 0;

static void pout(const char* s) { if (!g_quiet) VGA::print(s); }
static void poutln(const char* s) { if (!g_quiet) VGA::println(s); }

// ---------------------------------------------------------------- progress
// A real bar: the fill comes from the bytes the server actually sent (the
// index size or Content-Length). While dns/connect are pending it shows a
// spinner, and the last frames are paced so a 130 byte package on a fast link
// does not finish before the line is even visible.
static const int BAR_CELLS = 22;
static int g_bar_drawn = -1;

static void bar_stage(const char* text) {
    if (g_quiet) return;
    VGA::putchar('\r');
    pout("  ");
    pout(text);
    for (int i = 0; text[i]; i++) { }
    g_bar_drawn = -1;
}

static void bar_bytes(int got, int expected, bool final) {
    if (g_quiet) return;
    int cells = 0;
    if (expected > 0) {
        cells = (int)(((long)got * BAR_CELLS) / expected);
        if (cells > BAR_CELLS) cells = BAR_CELLS;
    }
    if (!final && cells == g_bar_drawn) return;   // nothing changed, skip the redraw
    g_bar_drawn = final ? -1 : cells;

    char num[16];
    VGA::putchar('\r');
    pout("  fetch [");
    for (int i = 0; i < BAR_CELLS; i++) VGA::putchar(i < cells ? '#' : '.');
    pout("] ");
    if (expected > 0) {
        VGA::itoa((size_t)((cells * 100) / BAR_CELLS), num, 10);
        pout(num);
        pout("%  ");
    }
    VGA::itoa((size_t)got, num, 10);
    pout(num);
    if (expected > 0) {
        pout("/");
        VGA::itoa((size_t)expected, num, 10);
        pout(num);
    }
    pout(" b");
}

static void bar_newline() {
    if (!g_quiet) poutln("");
}

// called from the http client while a download runs
static void pkg_progress(int stage, int got, int expected) {
    static int spin = 0;

    if (g_hook) {
        // the updater draws its own bar and does its own pacing
        g_hook(stage, got, expected);
        return;
    }
    if (g_quiet) return;
    switch (stage) {
    case 0:
        bar_stage("dns ...");
        break;
    case 1:
        bar_stage("connect ok, waiting");
        break;
    case 2: {
        // spinner until the first bytes arrive, then the bar
        if (got <= 0) {
            const char* frames = "|/-\\";
            char text[24];
            int n = 0;
            const char* base = "receiving ";
            for (int i = 0; base[i]; i++) text[n++] = base[i];
            text[n++] = frames[spin++ & 3];
            text[n] = '\0';
            bar_stage(text);
        } else {
            bar_bytes(got, expected, false);
        }
        break;
    }
    case 3:
        // pace the finish so the bar is actually seen
        if (expected > 0) {
            for (int pct = 0; pct <= BAR_CELLS; pct += 2) {
                bar_bytes((expected * pct) / BAR_CELLS, expected, false);
                Timer::sleep_ms(12);
            }
        } else {
            bar_bytes(got, got, false);
        }
        bar_bytes(expected > 0 ? expected : got, expected > 0 ? expected : got, true);
        bar_newline();
        break;
    }
}

static void stage_line(const char* what, const char* detail) {
    if (g_quiet) return;
    pout("  ");
    pout(what);
    if (detail && detail[0]) {
        pout(" ");
        pout(detail);
    }
    poutln("");
}

static const char* DEFAULT_REPO = "http://pkg.hasuite.me/zilos";
static const char* REPO_CONF = "/etc/pkg/repo.conf";
static const char* INDEX_CACHE = "/var/cache/pkg/index.txt";
static const char* DB_FILE = "/var/lib/pkg/installed";

// --- tiny string helpers ---------------------------------------------------

static int slen(const char* s) {
    int n = 0;
    while (s[n]) n++;
    return n;
}

static bool seq(const char* a, const char* b) {
    while (*a && (*a == *b)) { a++; b++; }
    return *a == *b;
}

static void scpy(char* d, const char* s, int max) {
    int i = 0;
    for (; s[i] && i < max - 1; i++) d[i] = s[i];
    d[i] = '\0';
}

static bool starts_with(const char* s, const char* prefix) {
    while (*prefix) {
        if (*s != *prefix) return false;
        s++; prefix++;
    }
    return true;
}

// --- files -----------------------------------------------------------------

bool read_text_file(const char* path, char* out, uint32_t max) {
    VFile* f = VFS::get_file(path);
    if (!f || f->is_dir) return false;

    uint32_t n = f->size < max - 1 ? f->size : max - 1;
    for (uint32_t i = 0; i < n; i++) out[i] = f->content[i];
    out[n] = '\0';
    return true;
}

bool write_text_file(const char* path, const char* text) {
    if (!VFS::get_file(path)) {
        if (!VFS::create_file(path, false)) return false;
    }
    return VFS::write_file(path, text);
}

const char* default_repo() { return DEFAULT_REPO; }

const char* repo_url() {
    static char url[128];
    url[0] = '\0';
    if (!read_text_file(REPO_CONF, url, sizeof(url)) || url[0] == '\0') {
        scpy(url, DEFAULT_REPO, sizeof(url));
        return url;
    }
    // strip trailing newline/space
    int n = slen(url);
    while (n > 0 && (url[n - 1] == '\n' || url[n - 1] == '\r' || url[n - 1] == ' ')) {
        url[--n] = '\0';
    }
    if (n == 0) scpy(url, DEFAULT_REPO, sizeof(url));
    return url;
}

bool set_repo(const char* url) {
    if (!url || !url[0]) return false;
    if (!starts_with(url, "http://")) {
        poutln("pkg: http:// only (no tls)");
        return false;
    }

    char buf[160];
    scpy(buf, url, sizeof(buf) - 2);
    int n = slen(buf);
    buf[n] = '\n';
    buf[n + 1] = '\0';

    if (!write_text_file(REPO_CONF, buf)) {
        poutln("pkg: cannot write repo.conf");
        return false;
    }
    VFS::save_to_disk();

    pout("pkg: repo ");
    poutln(url);
    poutln("pkg: run pkg update");
    return true;
}

// --- installed DB ----------------------------------------------------------

static bool db_lookup(const char* name, char* version_out, int version_len) {
    char db[4096];
    if (!read_text_file(DB_FILE, db, sizeof(db))) return false;

    const char* p = db;
    while (*p) {
        const char* eol = p;
        while (*eol && *eol != '\n') eol++;

        if (starts_with(p, name)) {
            const char* bar = p;
            while (bar < eol && *bar != '|') bar++;
            if (bar < eol) {
                const char* v = bar + 1;
                int i = 0;
                while (v < eol && *v != '|' && i < version_len - 1) version_out[i++] = *v++;
                version_out[i] = '\0';
                return true;
            }
        }

        p = (*eol == '\n') ? eol + 1 : eol;
    }
    return false;
}

bool installed(const char* name) {
    char v[24];
    return db_lookup(name, v, sizeof(v));
}

const char* installed_version(const char* name) {
    static char v[24];
    if (!db_lookup(name, v, sizeof(v))) return 0;
    return v;
}

// add or replace a line: name|version|files
static bool db_put(const char* name, const char* version, const char* files) {
    char db[4096];
    char out[4096];
    int o = 0;

    db[0] = '\0';
    read_text_file(DB_FILE, db, sizeof(db));

    const char* p = db;
    while (*p) {
        const char* eol = p;
        while (*eol && *eol != '\n') eol++;

        if (!starts_with(p, name)) {
            for (const char* c = p; c < eol && o < (int)sizeof(out) - 1; c++) out[o++] = *c;
            if (o < (int)sizeof(out) - 1) out[o++] = '\n';
        }

        p = (*eol == '\n') ? eol + 1 : eol;
    }

    for (const char* c = name; *c && o < (int)sizeof(out) - 1; c++) out[o++] = *c;
    if (o < (int)sizeof(out) - 1) out[o++] = '|';
    for (const char* c = version; *c && o < (int)sizeof(out) - 1; c++) out[o++] = *c;
    if (o < (int)sizeof(out) - 1) out[o++] = '|';
    for (const char* c = files; *c && o < (int)sizeof(out) - 1; c++) out[o++] = *c;
    if (o < (int)sizeof(out) - 1) out[o++] = '\n';
    out[o] = '\0';

    return write_text_file(DB_FILE, out);
}

static bool db_del(const char* name) {
    char db[4096];
    char out[4096];
    int o = 0;

    db[0] = '\0';
    if (!read_text_file(DB_FILE, db, sizeof(db))) return false;

    const char* p = db;
    while (*p) {
        const char* eol = p;
        while (*eol && *eol != '\n') eol++;

        if (!starts_with(p, name)) {
            for (const char* c = p; c < eol && o < (int)sizeof(out) - 1; c++) out[o++] = *c;
            if (o < (int)sizeof(out) - 1) out[o++] = '\n';
        }

        p = (*eol == '\n') ? eol + 1 : eol;
    }
    out[o] = '\0';

    return write_text_file(DB_FILE, out);
}

// --- index -----------------------------------------------------------------

struct Entry {
    char name[32];
    char version[16];
    char size[12];
    char type[12];
    char summary[64];
};

static bool parse_line(const char* line, const char* eol, Entry* e) {
    const char* field[5];
    const char* end[5];
    int n = 0;
    const char* p = line;

    while (n < 5) {
        field[n] = p;
        const char* sep = p;
        while (sep < eol && *sep != '|') sep++;
        end[n] = sep;
        n++;
        if (sep >= eol) break;
        p = sep + 1;
    }
    if (n < 5) return false;

    auto copy = [](char* dst, int max, const char* b, const char* e) {
        int i = 0;
        while (b < e && i < max - 1) dst[i++] = *b++;
        dst[i] = '\0';
    };

    copy(e->name, sizeof(e->name), field[0], end[0]);
    copy(e->version, sizeof(e->version), field[1], end[1]);
    copy(e->size, sizeof(e->size), field[2], end[2]);
    copy(e->type, sizeof(e->type), field[3], end[3]);
    copy(e->summary, sizeof(e->summary), field[4], end[4]);
    return e->name[0] != '\0';
}

// walk the cached index, calling fn per entry; stops when fn returns false
template <typename Fn>
static void for_each_entry(Fn fn) {
    char index[4096];
    if (!read_text_file(INDEX_CACHE, index, sizeof(index))) return;

    const char* p = index;
    while (*p) {
        const char* eol = p;
        while (*eol && *eol != '\n') eol++;

        if (*p != '#' && *p != '\n' && eol > p) {
            Entry e;
            if (parse_line(p, eol, &e)) {
                if (!fn(e)) return;
            }
        }

        p = (*eol == '\n') ? eol + 1 : eol;
    }
}

static bool find_entry(const char* name, Entry* out) {
    bool found = false;
    for_each_entry([&](Entry& e) {
        if (seq(e.name, name)) {
            *out = e;
            found = true;
            return false;
        }
        return true;
    });
    return found;
}

// --- commands --------------------------------------------------------------

void update() {
    const char* repo = repo_url();

    char url[192];
    scpy(url, repo, sizeof(url) - 12);
    int n = slen(url);
    if (n > 0 && url[n - 1] == '/') url[n - 1] = '\0';
    for (const char* s = "/index.txt"; *s; s++) url[slen(url)] = *s;

    pout("pkg: get ");
    poutln(url);

    if (!VFS::get_file(INDEX_CACHE)) {
        VFS::create_file(INDEX_CACHE, false);
    }
    if (!VFS::get_file("/var/cache/pkg/index.txt.bak")) {
        // keeps the old index around if the download fails
        char old[4096];
        if (read_text_file(INDEX_CACHE, old, sizeof(old)) && old[0]) {
            write_text_file("/var/cache/pkg/index.txt.bak", old);
        }
    }

    if (!HTTP::get(url, INDEX_CACHE, pkg_progress)) {
        poutln("pkg: update failed");
        char old[4096];
        if (read_text_file("/var/cache/pkg/index.txt.bak", old, sizeof(old)) && old[0]) {
            write_text_file(INDEX_CACHE, old);
            poutln("pkg: kept old index");
        }
        return;
    }

    uint32_t count = 0;
    uint32_t installed_count = 0;
    for_each_entry([&](Entry& e) {
        count++;
        if (installed(e.name)) installed_count++;
        return true;
    });

    VFS::save_to_disk();

    char buf[16];
    pout("pkg: ");
    VGA::itoa(count, buf, 10);
    pout(buf);
    pout(" pkgs, ");
    VGA::itoa(installed_count, buf, 10);
    pout(buf);
    poutln(" installed");
}

void list() {
    char db[4096];
    if (!read_text_file(DB_FILE, db, sizeof(db)) || db[0] == '\0') {
        poutln("pkg: none installed");
        return;
    }

    poutln("installed:");
    const char* p = db;
    while (*p) {
        const char* eol = p;
        while (*eol && *eol != '\n') eol++;

        if (eol > p) {
            pout("  ");
            const char* c = p;
            while (c < eol) VGA::putchar(*c++);
            poutln("");
        }
        p = (*eol == '\n') ? eol + 1 : eol;
    }
    VGA::sync_cursor();
}

void available() {
    uint32_t shown = 0;
    for_each_entry([&](Entry& e) {
        pout("  ");
        pout(installed(e.name) ? "* " : "  ");
        pout(e.name);
        int len = slen(e.name);
        for (int i = len; i < 16; i++) pout(" ");
        pout(e.version);
        pout("  ");
        poutln(e.summary);
        shown++;
        return true;
    });

    if (shown == 0) {
        poutln("pkg: no index, run pkg update");
    }
}

void search(const char* query) {
    if (!query || !query[0]) {
        poutln("usage: pkg search <text>");
        return;
    }

    uint32_t hits = 0;
    for_each_entry([&](Entry& e) {
        bool match = false;
        for (int i = 0; e.name[i] && !match; i++) {
            const char* a = &e.name[i];
            const char* b = query;
            while (*a && *b && *a == *b) { a++; b++; }
            if (!*b) match = true;
        }
        for (int i = 0; e.summary[i] && !match; i++) {
            const char* a = &e.summary[i];
            const char* b = query;
            while (*a && *b && *a == *b) { a++; b++; }
            if (!*b) match = true;
        }

        if (match) {
            pout("  ");
            pout(e.name);
            pout("  ");
            pout(e.version);
            pout("  ");
            poutln(e.summary);
            hits++;
        }
        return true;
    });

    if (hits == 0) poutln("pkg: no match");
}

void info(const char* name) {
    if (!name || !name[0]) {
        poutln("usage: pkg info <package>");
        return;
    }

    Entry e;
    if (!find_entry(name, &e)) {
        pout("pkg: ");
        pout(name);
        poutln(": not in the index (run 'pkg update')");
        return;
    }

    pout("name    "); poutln(e.name);
    pout("version "); poutln(e.version);
    pout("size    "); pout(e.size); poutln(" b");
    pout("type    "); poutln(e.type);
    pout("what    "); poutln(e.summary);
    pout("installed ");
    poutln(installed(e.name) ? "yes" : "no");
}

// split the payload of a `files` package into VFS writes
static bool install_files(const char* payload, char* files_out, int files_max) {
    const char* p = payload;
    files_out[0] = '\0';
    int f = 0;
    bool any = false;

    while (*p) {
        // find a ">>> " marker
        const char* marker = 0;
        for (const char* q = p; *q; q++) {
            if (q[0] == '>' && q[1] == '>' && q[2] == '>' && q[3] == ' ') {
                marker = q;
                break;
            }
        }
        if (!marker) break;

        const char* path_begin = marker + 4;
        const char* path_end = path_begin;
        while (*path_end && *path_end != '\n') path_end++;
        if (*path_end != '\n') break;

        char path[64];
        int n = 0;
        for (const char* c = path_begin; c < path_end && n < 63; c++) path[n++] = *c;
        path[n] = '\0';

        const char* body = path_end + 1;
        const char* next = body;
        while (*next) {
            if (next[0] == '>' && next[1] == '>' && next[2] == '>' && next[3] == ' ') break;
            next++;
        }

        char content[MAX_FILESIZE];
        int m = 0;
        for (const char* c = body; c < next && m < (int)sizeof(content) - 1; c++) content[m++] = *c;
        content[m] = '\0';

        if (!write_text_file(path, content)) {
            pout("pkg: cannot write ");
            poutln(path);
            return false;
        }

        for (const char* c = path; *c && f < files_max - 1; c++) files_out[f++] = *c;
        if (f < files_max - 1) files_out[f++] = '\n';
        files_out[f] = '\0';
        any = true;

        p = next;
    }

    if (!any) poutln("pkg: empty package");
    return any;
}

bool install(const char* name) {
    if (!name || !name[0]) {
        poutln("usage: pkg install <package>");
        return false;
    }

    Entry e;
    if (!find_entry(name, &e)) {
        pout("pkg: ");
        pout(name);
        poutln(": not in the index (run 'pkg update')");
        return false;
    }

    if (installed(e.name)) {
        pout("pkg: ");
        pout(e.name);
        poutln(" already installed");
        return false;
    }

    const char* repo = repo_url();
    char url[192];
    scpy(url, repo, sizeof(url) - 40);
    int n = slen(url);
    if (n > 0 && url[n - 1] == '/') url[n - 1] = '\0';

    const char* parts[] = {"/pkgs/", e.name, "-", e.version, ".zpkg"};
    for (int i = 0; i < 5; i++) {
        for (const char* s = parts[i]; *s && n < (int)sizeof(url) - 1; s++) url[n++] = *s;
    }
    url[n] = '\0';

    pout("pkg: install ");
    pout(e.name);
    pout(" ");
    poutln(e.version);

    const char* tmp = "/tmp/pkg.download";
    if (!VFS::get_file(tmp)) VFS::create_file(tmp, false);
    if (!HTTP::get(url, tmp, pkg_progress)) {
        poutln("pkg: download failed");
        return false;
    }

    char body[MAX_FILESIZE];
    if (!read_text_file(tmp, body, sizeof(body))) {
        poutln("pkg: empty download");
        return false;
    }
    VFS::delete_file(tmp);

    if (!starts_with(body, "ZPKG1")) {
        poutln("pkg: not a zpkg");
        return false;
    }

    // manifest up to the --- separator
    const char* sep = body;
    while (sep[0]) {
        if (sep[0] == '-' && sep[1] == '-' && sep[2] == '-') break;
        sep++;
    }
    if (!sep[0]) {
        poutln("pkg: bad manifest");
        return false;
    }
    const char* payload = sep + 3;
    while (*payload == '\r' || *payload == '\n') payload++;

    stage_line("unpack", "zpkg ok");

    char type[12] = "script";
    char desc[64] = "";
    {
        const char* p = body;
        while (p < sep) {
            const char* eol = p;
            while (eol < sep && *eol != '\n') eol++;

            if (starts_with(p, "type=")) {
                int i = 0;
                for (const char* c = p + 5; c < eol && i < 11; c++) type[i++] = *c;
                type[i] = '\0';
            } else if (starts_with(p, "desc=")) {
                int i = 0;
                for (const char* c = p + 5; c < eol && i < 63; c++) desc[i++] = *c;
                desc[i] = '\0';
            }

            p = (*eol == '\n') ? eol + 1 : eol;
        }
    }

    char files[512];
    files[0] = '\0';

    if (seq(type, "script")) {
        char path[64];
        scpy(path, "/bin/", sizeof(path));
        int pn = slen(path);
        for (const char* c = e.name; *c && pn < 62; c++) path[pn++] = *c;
        path[pn] = '\0';

        // scripts get a shebang-free body; the runner skips '#' lines
        if (!write_text_file(path, payload)) {
            poutln("pkg: write failed");
            return false;
        }
        scpy(files, path, sizeof(files));
        stage_line("write", path);
    } else if (seq(type, "files")) {
        if (!install_files(payload, files, sizeof(files))) {
            poutln("pkg: install failed");
            return false;
        }
        stage_line("write", files);
    } else {
        poutln("pkg: unknown type");
        return false;
    }

    db_put(e.name, e.version, files);
    stage_line("sync", "vfs -> disk");
    VFS::save_to_disk();

    pout("pkg: installed ");
    pout(e.name);
    pout(" ");
    pout(e.version);
    if (desc[0]) {
        pout(" - ");
        pout(desc);
    }
    poutln("");
    poutln("");
    return true;
}

bool remove(const char* name) {
    if (!name || !name[0]) {
        poutln("usage: pkg remove <package>");
        return false;
    }

    if (!installed(name)) {
        pout("pkg: ");
        pout(name);
        poutln(" is not installed");
        return false;
    }

    // the DB stores the file list after the second '|'
    char db[4096];
    if (read_text_file(DB_FILE, db, sizeof(db))) {
        const char* p = db;
        while (*p) {
            const char* eol = p;
            while (*eol && *eol != '\n') eol++;

            if (starts_with(p, name)) {
                const char* bar = p;
                int bars = 0;
                while (bar < eol) {
                    if (*bar == '|') bars++;
                    if (bars == 2) break;
                    bar++;
                }
                if (bars == 2) {
                    const char* f = bar + 1;
                    while (f < eol) {
                        const char* fe = f;
                        while (fe < eol && *fe != '\n') fe++;
                        if (fe > f) {
                            char path[64];
                            int n = 0;
                            for (const char* c = f; c < fe && n < 63; c++) path[n++] = *c;
                            path[n] = '\0';
                            VFS::delete_file(path);
                        }
                        f = fe + 1;
                    }
                }
                break;
            }
            p = (*eol == '\n') ? eol + 1 : eol;
        }
    }

    db_del(name);
    VFS::save_to_disk();

    pout("pkg: removed ");
    poutln(name);
    return true;
}


// ---- graphical front end ---------------------------------------------------
void set_quiet(bool quiet) { g_quiet = quiet; }
void set_progress_hook(void (*fn)(int, int, int)) { g_hook = fn; }

int index_count() {
    char buf[MAX_FILESIZE];
    if (!read_text_file(INDEX_CACHE, buf, sizeof(buf))) return 0;
    int n = 0;
    const char* p = buf;
    while (*p) {
        const char* eol = p;
        while (*eol && *eol != '\n') eol++;
        if (*p != '#' && *p != '\n' && *p != '\r' && eol > p) n++;
        p = (*eol == '\n') ? eol + 1 : eol;
    }
    return n;
}

bool index_entry(int want, char* name, int nc, char* version, int vc,
                 char* type, int tc, char* summary, int sc) {
    char buf[MAX_FILESIZE];
    if (!read_text_file(INDEX_CACHE, buf, sizeof(buf))) return false;

    int n = 0;
    const char* p = buf;
    while (*p) {
        const char* eol = p;
        while (*eol && *eol != '\n') eol++;
        if (*p != '#' && *p != '\n' && *p != '\r' && eol > p) {
            if (n == want) {
                Entry e;
                if (!parse_line(p, eol, &e)) return false;
                scpy(name, e.name, nc);
                scpy(version, e.version, vc);
                scpy(type, e.type, tc);
                scpy(summary, e.summary, sc);
                return true;
            }
            n++;
        }
        p = (*eol == '\n') ? eol + 1 : eol;
    }
    return false;
}


}