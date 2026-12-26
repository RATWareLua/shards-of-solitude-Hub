#include <algorithm>
#include <format>
#include <string>

#include "ui/context.hh"
#include "ui/ritual_scene.hh"
#include "ui/thing_art.hh"

namespace sos::ui {
namespace {

i18n::Text stage_of(const game::Ritual& ritual) {
  if (ritual.trapped) return "ritual.stage_trapped";
  if (ritual.started) return "ritual.stage_waits";
  if (ritual.answered()) return "ritual.stage_answered";
  if (ritual.awake) return "ritual.stage_awake";
  return "ritual.stage_asleep";
}

void draw_ritual(const Context& ui, const Place& place) {
  const Skin& skin = ui.skin;
  const i18n::Translator& tr = ui.tr;
  const game::Ritual& ritual = ui.view.state.ritual;
  const Card card(skin, 0, tr("ritual.circle"), place);
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const float answers = skin.px(172);
  const float room = place.size.y - skin.px(70) - answers;
  const float half = std::min(room / 2 / kSceneFlatness, width * 0.48F);
  draw_ritual_scene(skin, draw, {at.x + width / 2, at.y + room / 2}, half, ritual, skin.arrival(3));
  const float y = at.y + room + skin.px(6);
  ImGui::SetCursorScreenPos({at.x, y});
  if (!ritual.present) {
    skin.text(tr("ritual.no_circle"), Tone::kMuted);
    return;
  }
  const float gap = skin.px(20);
  const float column = (width - gap * 3) / 4;
  const auto fact = [&](int index, i18n::Text name, std::string_view value, Tone tone) {
    ImGui::SetCursorScreenPos({at.x + (column + gap) * static_cast<float>(index), y});
    ImGui::PushID(index);
    if (ImGui::BeginChild("fact", {column, skin.px(122)}, 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) skin.large_fact(tr(name), value, tone);
    ImGui::EndChild();
    ImGui::PopID();
  };
  fact(0, "ritual.name", tr(story::name_of(ritual.name)), ritual.name_solved ? Tone::kGood : Tone::kStrong);
  fact(1, "ritual.date", tr(story::name_of(ritual.date)), ritual.date_solved ? Tone::kGood : Tone::kStrong);
  if (ritual.offerings_placed()) {
    fact(2, "ritual.offerings", tr("ritual.in_circle"), Tone::kGood);
  } else {
    fact(2, "ritual.offerings_carried", std::format("{} / 3", ritual.carried_count()), ritual.carried_count() == 3 ? Tone::kStrong : Tone::kText);
  }
  fact(3, "ritual.stage", tr(stage_of(ritual)), Tone::kText);
  if (!ritual.ghost_near || ritual.offerings_placed()) return;
  ImGui::SetCursorScreenPos({at.x, y + skin.px(128)});
  skin.text(tr("ritual.ghost_near"), Tone::kWarn);
}

// The padlock as it hangs in the game, with the code set on its wheels.
void draw_code(const Context& ui, const Place& place) {
  const Skin& skin = ui.skin;
  const game::Padlock& padlock = ui.view.state.padlock;
  const Card card(skin, 1, ui.tr("ritual.code"), place);
  if (!padlock.present) {
    skin.text(ui.tr("common.not_set"), Tone::kMuted);
    return;
  }
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const ImVec2 room = ImGui::GetContentRegionAvail();
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const ImVec2 middle{at.x + room.x / 2, at.y + room.y / 2};
  ornament::glow(draw, middle, room.y * 0.62F, faded(skin.theme().light, 0.16F));
  draw_padlock(skin, draw, middle, room.y - skin.px(8), padlock);
  if (padlock.open) {
    const ImVec2 stamp{at.x + room.x - skin.px(46), at.y + skin.px(40)};
    skin.stamp(draw, stamp, skin.px(30), "了", 1, 0.14F);
    skin.centered(draw, Face::kBody, 22, {stamp.x, stamp.y + skin.px(46)}, skin.tone(Tone::kGood), ui.tr("common.open"));
  }
  ImGui::Dummy(room);
}

// The picture that opens the chest, and the planks on the exit.
void draw_other(const Context& ui, const Place& place) {
  const Skin& skin = ui.skin;
  const i18n::Translator& tr = ui.tr;
  const game::State& state = ui.view.state;
  const Card card(skin, 2, tr("ritual.picture"), place);
  const auto right = std::ranges::find_if(state.objects, [](const game::Object& object) { return is_right_picture(object); });
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const float half = skin.px(104);
  if (right != state.objects.end()) {
    draw_painting(skin, *ImGui::GetWindowDrawList(), *right, {at.x + half + skin.px(8), at.y + skin.px(74)}, half, 1);
    ImGui::SetCursorScreenPos({at.x + 2 * half + skin.px(46), at.y});
  }
  if (ImGui::BeginChild("facts", {right != state.objects.end() ? width - 2 * half - skin.px(46) : width, 0}, 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
    if (right == state.objects.end()) {
      skin.text(tr("common.not_set"), Tone::kMuted);
    } else if (right->spent) {
      skin.fact(tr("thing.right_picture"), tr("common.found"), Tone::kGood);
    } else {
      skin.fact(tr(name_of(ui.storey_of(right->at))), tr("common.meters", ui.meters_to(*right)), Tone::kStrong);
    }
    if (state.exit.present) {
      if (state.exit.planks == 0) {
        skin.text(tr("ritual.exit_free"), Tone::kGood);
      } else {
        skin.text(tr("ritual.exit_nailed", state.exit.planks), Tone::kWarn);
      }
    }
  }
  ImGui::EndChild();
}

}  // namespace

// The padlock hangs over the whole height of the page: its digits have to be read at a glance.
void draw_circle(const Context& ui) {
  const Skin& skin = ui.skin;
  const Place room = free_place();
  const float gap = skin.px(18);
  const float right = std::min(room.size.y * 0.5F, room.size.x * 0.34F);
  const float left = room.size.x - right - gap;
  const float low = skin.px(240);
  draw_ritual(ui, {room.at, {left, room.size.y - low - gap}});
  draw_other(ui, {{room.at.x, room.at.y + room.size.y - low}, {left, low}});
  draw_code(ui, {{room.at.x + left + gap, room.at.y}, {right, room.size.y}});
}

}  // namespace sos::ui
