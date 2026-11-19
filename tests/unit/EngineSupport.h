// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - harness for the engine-core tests (suite T1).
//
// The engine keeps process-wide state, so every engine test shares one
// core start-up. The filesystem can be brought up, restarted with another
// language or write path, and is always rooted in a temporary write path so
// no test touches the real home folder.
#pragma once

#include "fakktest.h"

#include <string>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmacro-redefined"   // q_shared.h and <sys/param.h> both define ALIGN
#endif
#include "q_shared.h"
#include "qcommon.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

namespace enginetest {

// Zone, command and cvar systems, the hunk budget, and the cvars the
// filesystem reads. Safe to call from every test.
void CoreInit();

// Starts (or restarts) the filesystem on the retail "fakk" folder with the
// given write path. language is fs_language ("" for none). Returns false if
// the filesystem could not find default.cfg.
bool FilesystemUp(const std::string &fakkDir, const std::string &writePath, const std::string &language = "");

// A new, empty directory under the test temporary folder.
std::string MakeTempDirectory(const char *label);

// The engine's view of a file: its bytes, or false when the search path has none.
bool ReadEngineFile(const std::string &qpath, std::string *out);

// Bytes of a file on disk, or false.
bool ReadDiskFile(const std::string &path, std::string *out);

// Writes bytes to a file on disk, creating parent directories.
bool WriteDiskFile(const std::string &path, const std::string &bytes);

} // namespace enginetest
