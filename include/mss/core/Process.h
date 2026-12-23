#pragma once

#include <string>
#include <vector>

namespace mss {

struct ProcessResult {
    bool started = false;
    int exitCode = -1;
    std::string output;   // stdout and stderr combined
    std::string error;    // reason the process could not run
};

// Runs a helper executable (ffprobe/ffmpeg) and captures its combined output.
// No shell features are used: every argument is quoted for the platform.
ProcessResult runProcess(const std::vector<std::string>& args);

std::string quoteCommandArg(const std::string& arg);

// Finds an executable in the app directory, an explicit directory, then PATH.
std::string findExecutable(const std::string& name, const std::string& preferredDir = {});

}  // namespace mss
