#pragma once

#include "filesystem.h"

namespace xoj::personal {

/// Prepare a new private profile before Settings loads. Any existing content belongs to the user.
void initializeProfile(const fs::path& profile);

}  // namespace xoj::personal
