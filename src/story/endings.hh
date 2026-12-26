#pragma once
#include <array>
#include <cstddef>
#include <string_view>
#include <vector>

#include "game/state.hh"

// The endings of the game. Pure data; what is left to do for one is in plan.hh.
namespace sos::story {

enum class Ending { kDespair, kResignation, kTogether, kNoEscape, kBelongToMe, kReconciliation, kLiberation };
inline constexpr std::size_t kEndings = 7;

struct EndingInfo {
  Ending ending;
  std::string_view id;  // for the settings file
  i18n::Text name;
  i18n::Text condition;
  std::vector<game::Level> (*levels)();  // where it can be reached
};

[[nodiscard]] const std::array<EndingInfo, kEndings>& endings();
[[nodiscard]] const EndingInfo& info_of(Ending ending);
[[nodiscard]] const EndingInfo* find_ending(std::string_view id);
[[nodiscard]] bool reachable_on(Ending ending, game::Level level);

}  // namespace sos::story
