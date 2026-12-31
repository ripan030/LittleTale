#pragma once

#include "app/app_context.h"

namespace littletales {

// The app with the mock model, for tests
inline AppOptions mockOptions() {
    AppOptions options;
    options.root_dir = PROJECT_ROOT_DIR;
    options.use_dummy = true;
    return options;
}

}  // namespace littletales
