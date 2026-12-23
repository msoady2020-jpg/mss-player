#pragma once

#include <string>

namespace mss::diag {

// Everything here runs before Qt is created, so a failure to start still leaves
// a file on disk that says what happened.

// Folder that holds the executable.
std::string exeDirectory();

// Folder that holds mss-player-diag.log and mss-player-crash.txt. Uses the
// executable's own folder when it is writable, then %LOCALAPPDATA%, then %TEMP%.
const std::string& logDirectory();

std::string diagPath();
std::string crashPath();

// Unattended runs (self-test, CI) must never open a modal dialog: nothing would
// close it and the process would hang instead of failing.
void setSilent(bool silent);

// Writes the header (version, paths, loaded modules) and installs the handlers
// that turn a crash into a log line and an error dialog instead of silence.
void install();

// Appends one line to the diagnostic log. Safe to call from any thread.
void note(const std::string& line);

// Empty when the previous run did not crash. Otherwise the module that faulted,
// e.g. "Qt6Widgets.dll", or "unknown".
std::string lastCrashModule();

// Records the module that faulted so the next run can pick a safer renderer.
void writeCrashReport(const std::string& module, const std::string& details);

}  // namespace mss::diag
