#pragma once
#include "utils/types.hpp"

/// progress reporter for a download.
/// stage 0 = name resolved, 1 = connected, 2 = body bytes (got/expected),
/// 3 = finished. expected is -1 when the server sent no Content-Length.
typedef void (*HttpProgress)(int stage, int got, int expected);

class HTTP {
public:
    static bool get(const char* url, const char* save_filename, HttpProgress progress = 0);

private:
    static bool parse_url(const char* url, char* host, char* path, uint16_t* port, bool* is_https);
    static int str_len(const char* s);
    static void str_cpy(char* dst, const char* src);
};
