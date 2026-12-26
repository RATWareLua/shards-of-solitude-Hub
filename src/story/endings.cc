#include "story/endings.hh"

#include <algorithm>
#include <utility>

#include "util/contains.hh"

namespace sos::story {
namespace {

using game::Level;
using game::State;
using game::Thing;

// Factory_Easy is the training: neither Miyuki nor an ending is there.
std::vector<Level> normal_level() { return {Level::kNormal}; }
std::vector<Level> hard_levels() { return {Level::kHard, Level::kHell, Level::kUltraHell, Level::kSilent}; }
std::vector<Level> liberation_levels() {
  return {Level::kHard, Level::kHell, Level::kUltraHell, Level::kSilent, Level::kFinalFight};
}

constexpr std::array<EndingInfo, kEndings> kList{{
    {Ending::kDespair, "despair", "ending.despair", "ending.despair.condition", normal_level},
    {Ending::kResignation, "resignation", "ending.resignation", "ending.resignation.condition", normal_level},
    {Ending::kTogether, "together", "ending.together", "ending.together.condition", normal_level},
    {Ending::kNoEscape, "no_escape", "ending.no_escape", "ending.no_escape.condition", hard_levels},
    {Ending::kBelongToMe, "belong_to_me", "ending.belong_to_me", "ending.belong_to_me.condition", hard_levels},
    {Ending::kReconciliation, "reconciliation", "ending.reconciliation", "ending.reconciliation.condition", normal_level},
    {Ending::kLiberation, "liberation", "ending.liberation", "ending.liberation.condition", liberation_levels},
}};

}  // namespace

const std::array<EndingInfo, kEndings>& endings() { return kList; }
const EndingInfo& info_of(Ending ending) { return kList[static_cast<std::size_t>(ending)]; }

const EndingInfo* find_ending(std::string_view id) {
  const auto found = std::ranges::find(kList, id, &EndingInfo::id);
  return found == kList.end() ? nullptr : &*found;
}

bool reachable_on(Ending ending, game::Level level) { return util::contains(info_of(ending).levels(), level); }

}  // namespace sos::story
