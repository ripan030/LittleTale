#pragma once

#include <optional>
#include <string>
#include <vector>

#include "config/custom_theme.h"
#include "config/story_config.h"
#include "repository/story_repository.h"

// The built-in themes and the parent's own, looked up the same way
namespace littletales {

inline constexpr std::size_t kMaxThemeName = 30;     // Characters
inline constexpr std::size_t kMaxThemeSetting = 150;

enum class ThemeError { None, Invalid };

// Trims the text and checks it is fit to go into a prompt
Result<CustomTheme, ThemeError> validateTheme(const CustomTheme& raw);

// Empty if there is no such theme. A deleted one is found only when
// `include_deleted`, for the stories already made with it.
std::optional<ThemeContext> findTheme(const StoryConfig& config,
                                      const IStoryRepository& repository,
                                      const std::string& theme_id,
                                      bool include_deleted);
// The same, for a caller that has already listed the parent's themes
std::optional<ThemeContext> findTheme(const StoryConfig& config,
                                      const std::vector<CustomTheme>& own,
                                      const std::string& theme_id,
                                      bool include_deleted);

}  // namespace littletales
