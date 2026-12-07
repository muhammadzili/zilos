#pragma once

#include "utils/types.hpp"

/**
 * @file pkg.hpp
 * @brief package manager
 *
 * Repository layout (plain HTTP, static files):
 *
 *   <repo>/index.txt                 one line per package:
 *                                    name|version|size|type|summary
 *   <repo>/pkgs/<name>-<ver>.zpkg     the package itself
 *
 * The repo URL lives in /etc/pkg/repo.conf (one line, editable with `edit`), so
 * it can be pointed somewhere else without rebuilding anything.
 *
 * Package file:
 *
 *   ZPKG1
 *   name=foo
 *   version=1.0
 *   type=script          (script -> /bin/<name>, files -> payload paths)
 *   desc=...
 *   ---
 *   <payload>
 *
 * `script` packages are small shell scripts (one command per line, # comments,
 * $* = arguments). `files` packages carry `>>> /path` markers before each file.
 */

namespace Pkg {

const char* default_repo();
const char* repo_url();
bool set_repo(const char* url);

void update();                 // fetch index.txt into /var/cache/pkg/index.txt
void list();                   // installed packages
void available();              // everything in the index
void search(const char* query);
void info(const char* name);
bool install(const char* name);
bool remove(const char* name);
bool installed(const char* name);
const char* installed_version(const char* name);

/// helpers used by the script runner
bool read_text_file(const char* path, char* out, uint32_t max);
bool write_text_file(const char* path, const char* text);

}