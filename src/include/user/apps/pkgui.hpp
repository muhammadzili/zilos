#pragma once
#include "utils/types.hpp"

/// The updater: a window that checks the package index, lists what is
/// available with checkboxes, installs what you ticked with a real progress
/// bar, and then offers to restart. Mouse and keyboard both work.
class PkgUI {
public:
    static void run();
};