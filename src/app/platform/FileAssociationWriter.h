#pragma once

#include <string>

#include "mss/platform/FileAssociations.h"

namespace mss::platform {

// Writes the plan under HKEY_CURRENT_USER. The user's existing default choices
// are left alone: Windows only lets the user pick the default application.
bool writeAssociations(const AssociationPlan& plan, std::string& error);

[[nodiscard]] bool associationsAvailable();

}  // namespace mss::platform
