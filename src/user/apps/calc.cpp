#include "user/apps/calc.hpp"
#include "drivers/video/vga.hpp"
#include "drivers/input/keyboard.hpp"
#include "net/netutils.hpp"

// Integer calculator with two decimals. Everything is kept scaled by 100 so
// there is no floating point in the kernel, and the parser is the usual
// recursive descent: expr -> term -> power -> atom.

#define CALC_MEM ((uint16_t*)0xB8000)

static const int COLS = 80;
static const int ROWS = 25;

static void put(int x, int y, char c, uint8_t color) {
    if (x < 0 || x >= COLS || y < 0 || y >= ROWS) return;
    CALC_MEM[y * COLS + x] = (uint16_t)(uint8_t)c | ((uint16_t)color << 8);
}

static void fill(int y, uint8_t color) {
    for (int x = 0; x < COLS; x++) put(x, y, ' ', color);
}

static void text_at(int x, int y, const char* s, uint8_t color) {
    for (int i = 0; s[i] && x + i < COLS; i++) put(x + i, y, s[i], color);
}

// ---- number formatting: scaled integer -> "12.34" (or "12") ----------------
static void format_scaled(int64_t v, char* out) {
    char tmp[24];
    int n = 0;
    bool neg = v < 0;
    uint64_t a = neg ? (uint64_t)(-v) : (uint64_t)v;

    uint64_t whole = a / 100;
    uint64_t frac = a % 100;

    char w[16];
    int wn = 0;
    if (whole == 0) w[wn++] = '0';
    while (whole > 0) { w[wn++] = (char)('0' + (whole % 10)); whole /= 10; }

    int p = 0;
    if (neg) tmp[n++] = '-';
    for (int i = wn - 1; i >= 0; i--) tmp[n++] = w[i];
    if (frac != 0) {
        tmp[n++] = '.';
        tmp[n++] = (char)('0' + (frac / 10));
        if (frac % 10 != 0) tmp[n++] = (char)('0' + (frac % 10));
    }
    tmp[n] = '\0';
    for (int i = 0; i <= n; i++) out[i] = tmp[i];
    (void)p;
}

// ---- parser ---------------------------------------------------------------
struct Parser {
    const char* s;
    bool err;
};

static int64_t parse_expr(Parser* p);

static void skip_spaces(Parser* p) {
    while (*p->s == ' ') p->s++;
}

static int64_t parse_atom(Parser* p) {
    skip_spaces(p);
    if (*p->s == '(') {
        p->s++;
        int64_t v = parse_expr(p);
        skip_spaces(p);
        if (*p->s == ')') p->s++;
        else p->err = true;
        return v;
    }
    if (*p->s == '-') {
        p->s++;
        return -parse_atom(p);
    }
    if (*p->s < '0' || *p->s > '9') {
        p->err = true;
        return 0;
    }

    int64_t whole = 0;
    while (*p->s >= '0' && *p->s <= '9') {
        whole = whole * 10 + (*p->s - '0');
        p->s++;
    }
    int64_t frac = 0;
    int digits = 0;
    if (*p->s == '.') {
        p->s++;
        while (*p->s >= '0' && *p->s <= '9' && digits < 2) {
            frac = frac * 10 + (*p->s - '0');
            digits++;
            p->s++;
        }
        while (*p->s >= '0' && *p->s <= '9') p->s++;   // ignore beyond 2 dp
    }
    while (digits < 2) { frac *= 10; digits++; }
    return whole * 100 + frac;
}

static int64_t parse_power(Parser* p) {
    int64_t base = parse_atom(p);
    skip_spaces(p);
    if (*p->s == '^') {
        p->s++;
        // the operand is scaled by 100, so the exponent has to be unscaled
        // back before it can drive a loop (this is why 2^10 said err)
        int64_t e_scaled = parse_power(p);
        if (e_scaled % 100 != 0) { p->err = true; return base; }
        int64_t e = e_scaled / 100;
        if (e < 0 || e > 12) { p->err = true; return base; }
        int64_t acc = 100;             // 1.00 scaled
        for (int64_t i = 0; i < e; i++) acc = (acc * base) / 100;
        return acc;
    }
    return base;
}

static int64_t parse_term(Parser* p) {
    int64_t v = parse_power(p);
    while (true) {
        skip_spaces(p);
        char op = *p->s;
        if (op != '*' && op != '/' && op != '%') break;
        p->s++;
        int64_t r = parse_power(p);
        if ((op == '/' || op == '%') && r == 0) { p->err = true; return 0; }
        if (op == '*') v = (v * r) / 100;
        else if (op == '/') v = (v * 100) / r;
        else { if (r < 0) r = -r; v = ((v % r) + r) % r; }
    }
    return v;
}

static int64_t parse_expr(Parser* p) {
    int64_t v = parse_term(p);
    while (true) {
        skip_spaces(p);
        char op = *p->s;
        if (op != '+' && op != '-') break;
        p->s++;
        int64_t r = parse_term(p);
        v = (op == '+') ? v + r : v - r;
    }
    return v;
}

static bool evaluate(const char* in, int64_t* out) {
    Parser p;
    p.s = in;
    p.err = false;
    int64_t v = parse_expr(&p);
    skip_spaces(&p);
    if (p.err || *p.s != '\0') return false;
    *out = v;
    return true;
}

// ---- screen ---------------------------------------------------------------
static char input[48];
static int input_len = 0;
static char result[24] = "0";
static char history[6][52];
static int history_n = 0;

static void draw(void) {
    uint8_t bar = VGA::entry_color(VGA_COLOR_BLACK, VGA_COLOR_LIGHT_GREY);
    uint8_t bg = VGA::entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    uint8_t big = VGA::entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
    uint8_t dim = VGA::entry_color(VGA_COLOR_DARK_GREY, VGA_COLOR_BLACK);

    for (int y = 0; y < ROWS; y++) fill(y, bg);

    fill(0, bar);
    text_at(1, 0, "calc", bar);
    text_at(62, 0, "+ - * / % ^ ( )", bar);

    // history, oldest at the top
    for (int i = 0; i < history_n; i++) {
        text_at(3, 3 + i, history[i], dim);
    }

    // the running result, right aligned and big-ish
    int rl = 0;
    while (result[rl]) rl++;
    text_at(COLS - 2 - rl, 15, result, big);

    // input line
    text_at(3, 18, ">", bar);
    for (int i = 0; i < input_len; i++) put(5 + i, 18, input[i], VGA::entry_color(VGA_COLOR_WHITE, VGA_COLOR_BLACK));
    for (int x = 5 + input_len; x < COLS - 3; x++) put(x, 18, ' ', bg);

    fill(24, bar);
    text_at(1, 24, "enter =    c clear    q / esc quit    backspace edit", bar);

    VGA::set_cursor(5 + input_len, 18);
    VGA::sync_cursor();
}

void Calc::run() {
    input_len = 0;
    input[0] = '\0';
    history_n = 0;
    for (int i = 0; i < 24; i++) result[i] = 0;
    result[0] = '0';

    while (true) {
        draw();
        char c = Keyboard::wait_get_char();
        if (c == 0) continue;

        if (c == KEY_CODE_ESC || c == KEY_CODE_CTRL_Q || c == 'q') break;

        if (c == '\n') {
            if (input_len == 0) continue;
            int64_t v = 0;
            if (evaluate(input, &v)) {
                format_scaled(v, result);
                // history: "expr = result"
                if (history_n == 6) {
                    for (int i = 0; i < 5; i++) {
                        int k = 0;
                        while (history[i + 1][k]) { history[i][k] = history[i + 1][k]; k++; }
                        history[i][k] = '\0';
                    }
                    history_n--;
                }
                int k = 0;
                for (int i = 0; input[i] && k < 30; i++) history[history_n][k++] = input[i];
                history[history_n][k++] = ' ';
                history[history_n][k++] = '=';
                history[history_n][k++] = ' ';
                for (int i = 0; result[i] && k < 50; i++) history[history_n][k++] = result[i];
                history[history_n][k] = '\0';
                history_n++;
            } else {
                const char* e = "err";
                for (int i = 0; e[i]; i++) result[i] = e[i];
                result[3] = '\0';
            }
            input_len = 0;
            input[0] = '\0';
            continue;
        }

        if (c == 'c' || c == 'C') {
            input_len = 0;
            input[0] = '\0';
            const char* z = "0";
            for (int i = 0; z[i]; i++) result[i] = z[i];
            result[1] = '\0';
            continue;
        }

        if (c == '\b') {
            if (input_len > 0) input[--input_len] = '\0';
            continue;
        }

        bool ok = (c >= '0' && c <= '9') || c == '.' || c == '+' || c == '-' ||
                  c == '*' || c == '/' || c == '%' || c == '^' ||
                  c == '(' || c == ')' || c == ' ';
        if (ok && input_len < 45) {
            input[input_len++] = c;
            input[input_len] = '\0';
        }
    }

    VGA::clear();
}