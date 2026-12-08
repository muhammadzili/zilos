#pragma once
#include "utils/types.hpp"

/// Windows-Update style updater. It runs as a window inside the desktop: the
/// desktop owns the event loop and calls draw/click/key, so the window can be
/// dragged, focused and closed like any other.
class PkgUI {
public:
    static void open(int x, int y, int w, int h);
    static void move(int x, int y);      // dragging, keeps all state
    static void close();
    static bool is_open();

    static void draw(bool focused);
    /// returns true when the close box was hit
    static bool click(int mx, int my);
    static void key(char c);

    static int x();
    static int y();
    static int w();
    static int h();

private:
    static void check();
    static void install();
    static void restart_now();
};

/// progress callback handed to the package manager while it downloads
void pkgui_progress_hook(int stage, int got, int expected);
