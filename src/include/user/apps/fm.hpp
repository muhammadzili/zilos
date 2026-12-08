#pragma once
#include "utils/types.hpp"

/// Two pane file manager: the vfs listing on the left, a preview of the
/// selected file on the right. Enter opens a file in the editor, save with esc.
class FileManager {
public:
    static void run();
};