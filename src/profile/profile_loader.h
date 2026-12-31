#pragma once

#include "common/result.h"
#include "profile/profile_types.h"
#include <string>

namespace littletales {

// Reads and validates a profile file such as config/child.json.
Result<ChildProfile, ProfileError> loadProfile(const std::string& path);

} // namespace littletales
