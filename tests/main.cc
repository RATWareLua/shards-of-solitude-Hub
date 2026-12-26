#include <algorithm>
#include <chrono>
#include <cstdio>
#include <span>
#include <string_view>

#include "check.hh"
#include "console.hh"

namespace {

struct Suite {
  std::string_view name;
  void (*run)();
};

constexpr Suite kSuites[] = {{"endings", test_endings}, {"radar", test_radar}, {"paths", test_paths},     {"preferences", test_preferences}, {"coats", test_coats}, {"util", test_util},
                             {"cursor", test_game_cursor}, {"locales", test_locales}, {"look", test_look}, {"ui", test_ui},
                             {"ui_states", test_ui_states}, {"ui_jumps", test_ui_jumps}, {"ui_cursor", test_ui_cursor}, {"ui_cursor_rest", test_ui_cursor_rest}};

}  // namespace

// hub_tests [not] [suite ...]: only these suites, or all but these, so that slow ones can run side by side.
int main(int count, char** words) {
  report_to_console();
  std::span<char*> named(words + 1, static_cast<std::size_t>(std::max(count - 1, 0)));
  const bool others = named.empty() || std::string_view(named.front()) == "not";
  if (others && !named.empty()) named = named.subspan(1);
  for (const std::string_view name : named) {
    if (std::ranges::find(kSuites, name, &Suite::name) != std::end(kSuites)) continue;
    std::printf("no such suite: %s\n", name.data());
    return 2;
  }
  for (const Suite& suite : kSuites) {
    const bool is_named = std::ranges::find(named, suite.name, [](const char* word) { return std::string_view(word); }) != named.end();
    if (is_named == others) continue;
    const auto start = std::chrono::steady_clock::now();
    suite.run();
    const auto taken = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
    std::printf("%s: %lld ms\n", suite.name.data(), static_cast<long long>(taken.count()));
  }
  std::printf(g_failures == 0 ? "all tests passed\n" : "failures: %d\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
