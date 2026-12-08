#pragma once
#include "utils/types.hpp"

/// The graphical shell: a desktop with icons, a taskbar and a mouse, from
/// which the apps (update, files, calc, editor, terminal) are launched.
class Desktop {
public:
    /// with_updater: start with the zilOS Update window already open
    static void run(bool with_updater = false);
};