#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "i18n/text.hh"

namespace sos::ui {

enum class Page : std::uint8_t { kTasks, kCircle, kMap, kRadar, kGhostSight, kItemSight, kMarks, kCheats, kEndings, kLevels, kMenu, kSigns };
inline constexpr std::size_t kPages = 12;

struct PageInfo {
  Page page;
  i18n::Text name;
  i18n::Text about;
};
inline constexpr std::array<PageInfo, kPages> kPageList{{
    {Page::kTasks, "page.tasks", "page.tasks_about"},
    {Page::kCircle, "page.circle", "page.circle_about"},
    {Page::kMap, "page.map", "page.map_about"},
    {Page::kRadar, "page.radar", "page.radar_about"},
    {Page::kGhostSight, "page.ghost_sight", "page.ghost_sight_about"},
    {Page::kItemSight, "page.item_sight", "page.item_sight_about"},
    {Page::kMarks, "page.marks", "page.marks_about"},
    {Page::kCheats, "page.cheats", "page.cheats_about"},
    {Page::kEndings, "page.endings", "page.endings_about"},
    {Page::kLevels, "page.levels", "page.levels_about"},
    {Page::kMenu, "page.menu", "page.menu_about"},
    {Page::kSigns, "page.signs", "page.signs_about"},
}};
[[nodiscard]] constexpr const PageInfo& info_of(Page page) { return kPageList[static_cast<std::size_t>(page)]; }

// The pages of a section follow each other in kPageList. A section with one page is opened by its own heading.
struct SectionInfo {
  i18n::Text name;
  std::string_view character;
  Page first;
  std::size_t count;
};
inline constexpr std::array<SectionInfo, 6> kSectionList{{
    {"section.plan", "令", Page::kTasks, 2},
    {"section.map", "図", Page::kMap, 2},
    {"section.sight", "見", Page::kGhostSight, 3},
    {"section.cheats", "禁", Page::kCheats, 1},
    {"section.run", "命", Page::kEndings, 2},
    {"section.settings", "設", Page::kMenu, 2},
}};
[[nodiscard]] constexpr std::size_t section_of(Page page) {
  std::size_t section = 0;
  while (section + 1 < kSectionList.size() && kSectionList[section + 1].first <= page) ++section;  // bound: the number of sections
  return section;
}

}  // namespace sos::ui
