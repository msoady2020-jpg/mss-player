#pragma once

#include <QString>

#include "mss/core/Types.h"

namespace mss::platform {

// Resolves where the app keeps its data on each platform. Portable mode keeps
// everything beside the executable (the Windows portable build), while the
// installed build uses the per-user application data directory.
AppPaths resolvePaths(bool portable, const QString& appDir = {});

QString openInFileManagerCommand(const QString& path);
bool revealInFileManager(const QString& path);

QString gpuName();
QString operatingSystem();
double primaryRefreshRate();

}  // namespace mss::platform
