#include "ui/map_page.hh"

#include <algorithm>
#include <cmath>
#include <format>
#include <string>
#include <vector>

#include "radar/door_leaf.hh"
#include "ui/frame.hh"
#include "ui/level_signs.hh"
#include "ui/thing_art.hh"
#include "util/contains.hh"

namespace sos::ui {
namespace {

constexpr float kMinZoom = 0.03F;
constexpr float kMaxZoom = 0.6F;

i18n::Text state_of(const game::Door& door) {
  if (door.lock == game::Lock::kBroken) return "radar.door_broken";
  if (radar::is_open(door)) return "radar.door_open";
  return "radar.door_shut";
}

void toggle(std::vector<std::uint64_t>& selection, std::uint64_t object) {
  if (std::erase(selection, object) == 0) selection.push_back(object);
}

}  // namespace

void MapPage::draw(const Context& ui) {
  const float panel = ui.skin.px(430);
  const float gap = ui.skin.px(18);
  const Place room = free_place();
  draw_canvas(ui, {room.size.x - panel - gap, room.size.y});
  const Card card(ui.skin, 1, {}, {{room.at.x + room.size.x - panel, room.at.y}, {panel, room.size.y}});
  draw_panel(ui);
}

void MapPage::draw_canvas(const Context& ui, ImVec2 size) {
  const Stand& player = ui.player;
  const ImGuiIO& io = ImGui::GetIO();
  if (follows_ && player.present) center_ = player.at;
  MapFrame frame;
  frame.from = ImGui::GetCursorScreenPos();
  frame.to = {frame.from.x + size.x, frame.from.y + size.y};
  frame.center = center_;
  frame.scale = ui.skin.px(zoom_);
  frame.storey = storey_.value_or(ui.storey_of(player.at));

  ImGui::InvisibleButton("map", size);
  const bool hovered = ImGui::IsItemHovered();
  if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, ui.skin.px(4))) {
    center_.x += static_cast<double>(io.MouseDelta.y / frame.scale);
    center_.y -= static_cast<double>(io.MouseDelta.x / frame.scale);
    follows_ = false;
    dragged_ = true;
  }
  if (hovered && io.MouseWheel != 0) {
    // The place under the cursor stays under it.
    const game::Point before = frame.to_level(io.MousePos);
    zoom_ = std::clamp(zoom_ * std::pow(1.18F, io.MouseWheel), kMinZoom, kMaxZoom);
    frame.scale = ui.skin.px(zoom_);
    const game::Point after = frame.to_level(io.MousePos);
    if (!follows_) {
      center_.x += before.x - after.x;
      center_.y += before.y - after.y;
    }
  }
  frame.center = center_;
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const std::uint64_t under = draw_map(ui, draw, frame, {});
  const Theme& now = ui.skin.theme();
  draw_card_frame(ui.skin, draw, frame.from, frame.to);
  // Which storey this is.
  const std::string_view storey = ui.tr(name_of(frame.storey));
  const ImVec2 words = ui.skin.measure(Face::kHeading, 40, storey);
  const ImVec2 tag{frame.from.x + ui.skin.px(22), frame.from.y + ui.skin.px(20)};
  ui.skin.tag(draw, tag, {tag.x + words.x + ui.skin.px(40), tag.y + words.y + ui.skin.px(6)}, 1);
  ui.skin.label(draw, Face::kHeading, 40, {tag.x + ui.skin.px(20), tag.y + ui.skin.px(2)}, now.ink, storey);
  if (ui.view.floors == nullptr && player.present) {
    ui.skin.label(draw, Face::kBody, 21, {frame.from.x + ui.skin.px(24), frame.to.y - ui.skin.px(46)}, ui.skin.tone(Tone::kMuted), ui.tr("radar.taking"));
  }
  const game::Object* object = hovered ? ui.view.state.find(under) : nullptr;
  if (object != nullptr) draw_tooltip(ui, *object);
  const auto door = std::ranges::find(ui.view.state.doors, under, &game::Door::id);
  if (hovered && object == nullptr && door != ui.view.state.doors.end()) draw_tooltip(ui, *door);
  if (object != nullptr && ImGui::IsMouseReleased(ImGuiMouseButton_Right) && ui.can_jump_to(*object)) ui.jump_to(*object);
  if (ImGui::IsItemDeactivated()) {
    if (object != nullptr && !dragged_) {
      toggle(ui.selection, object->id);
      ui.save_selection();
    }
    dragged_ = false;
  }
}

void MapPage::draw_tooltip(const Context& ui, const game::Object& object) const {
  if (!ImGui::BeginTooltip()) return;
  if (object.canvas != 0) {  // large enough to recognise it on the wall
    const ImVec2 size{ui.skin.px(250), ui.skin.px(166)};
    const ImVec2 at = ImGui::GetCursorScreenPos();
    draw_painting(ui.skin, *ImGui::GetWindowDrawList(), object, {at.x + size.x / 2, at.y + size.y / 2}, size.x * 0.44F, 1);
    ImGui::Dummy(size);
  }
  ImGui::TextUnformatted(ui.tr(name_of(object)).data());
  ImGui::PushStyleColor(ImGuiCol_Text, ui.skin.tone(Tone::kMuted));
  ImGui::TextUnformatted(ui.tr("radar.storey_and_distance", ui.tr(name_of(ui.storey_of(object.at))), ui.meters_to(object)).c_str());
  if (object.spent) ImGui::TextUnformatted(ui.tr("radar.spent").data());
  if (object.thing == game::Thing::kBrokenGlass) ImGui::TextUnformatted(ui.tr("radar.glass").data());
  ImGui::TextUnformatted(ui.tr("radar.click").data());
  if (ui.can_jump_to(object)) ImGui::TextUnformatted(ui.tr("jump.click").data());
  ImGui::PopStyleColor();
  ImGui::EndTooltip();
}

void MapPage::draw_tooltip(const Context& ui, const game::Door& door) const {
  if (!ImGui::BeginTooltip()) return;
  ImGui::TextUnformatted(ui.tr("radar.door").data());
  ImGui::PushStyleColor(ImGuiCol_Text, ui.skin.tone(Tone::kMuted));
  ImGui::TextUnformatted(ui.tr(state_of(door)).data());
  ImGui::PopStyleColor();
  ImGui::EndTooltip();
}

void MapPage::draw_panel(const Context& ui) {
  const Skin& skin = ui.skin;
  const float gap = ImGui::GetStyle().ItemSpacing.x;
  const float half = (ImGui::GetContentRegionAvail().x - gap) / 2;
  if (skin.choice(ui.tr("radar.my_storey"), !storey_, {half, skin.px(46)})) storey_.reset();
  constexpr radar::Storey kOrder[] = {radar::Storey::kMain, radar::Storey::kHalls, radar::Storey::kBasement};
  for (const radar::Storey storey : kOrder) {
    if (storey != radar::Storey::kHalls) ImGui::SameLine();
    if (skin.choice(ui.tr(name_of(storey)), storey_ == storey, {half, skin.px(46)})) storey_ = storey;
  }
  if (skin.toggle(ui.tr("radar.routes"), {}, ui.preferences.routes)) ui.save_preferences();
  skin.toggle(ui.tr("radar.follow"), {}, follows_);
  draw_goals(ui);
  draw_kinds(ui);
}

void MapPage::draw_goals(const Context& ui) const {
  const Skin& skin = ui.skin;
  skin.section(ui.preferences.target ? ui.tr(story::info_of(*ui.preferences.target).name) : ui.tr("plan.title"));
  if (!ui.preferences.target) {
    skin.text(ui.tr("plan.no_target"), Tone::kMuted);
  } else if (ui.tasks.empty()) {
    skin.text(ui.tr("plan.other_level", ui.tr(story::info_of(*ui.preferences.target).name)), Tone::kWarn);
    skin.text(std::string(ui.tr("plan.levels")) + ' ' + level_names(ui, *ui.preferences.target));
  }
  // Goals of the plan first, then what the player picked.
  std::vector<std::uint64_t> goals = ui.wanted;
  for (const std::uint64_t id : ui.selection) {
    if (!util::contains(goals, id)) goals.push_back(id);
  }
  for (const std::uint64_t id : goals) {
    const game::Object* object = ui.view.state.find(id);
    if (object == nullptr) continue;
    const radar::Route* route = ui.route_to(id);
    const bool blocked = route != nullptr && !route->complete;
    const float room = skin.px(34);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    draw_line_sign(skin, *ImGui::GetWindowDrawList(), *object, {at.x + room * 0.42F, at.y + skin.px(13)}, 1);
    ImGui::Indent(room);
    constexpr float kSlip = 18;
    const std::string_view go = ui.tr("jump.go");
    const ImVec2 slip = ui.can_jump_to(*object) ? skin.slip_size(kSlip, go) : ImVec2(0, 0);
    const float side = slip.x > 0 ? slip.x + skin.px(10) : 0;
    if (side > 0) {
      ImGui::PushID(static_cast<int>(object->id >> 4U));
      if (skin.slip({ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x - slip.x, at.y + skin.px(14) - slip.y / 2}, kSlip, go)) ui.jump_to(*object);
      ImGui::PopID();
    }
    skin.fact(ui.tr(name_of(*object)), blocked ? std::string(ui.tr("radar.blocked")) : ui.tr("common.meters", ui.meters_to(*object)),
              blocked ? Tone::kWarn : util::contains(ui.selection, id) ? Tone::kPicked : Tone::kStrong, side);
    ImGui::Unindent(room);
  }
  if (!ui.selection.empty() && skin.button(ui.tr("radar.clear"))) {
    ui.selection.clear();
    ui.save_selection();
  }
}

void MapPage::draw_kinds(const Context& ui) const {
  constexpr i18n::Text kGroupNames[game::kGroups] = {"group.goal", "group.supply", "group.place", "group.danger"};
  for (std::size_t group = 0; group < game::kGroups; ++group) {
    ui.skin.section(ui.tr(kGroupNames[group]));
    for (const game::ThingInfo& info : game::kThingList) {
      if (static_cast<std::size_t>(info.group) != group) continue;
      std::vector<std::uint64_t> ids;
      for (const game::Object& object : ui.view.state.objects) {
        if (object.thing == info.thing && !object.spent) ids.push_back(object.id);
      }
      bool& shown = ui.preferences.filter[static_cast<std::size_t>(info.thing)];
      const bool all = !ids.empty() && std::ranges::all_of(ids, [&](std::uint64_t id) { return util::contains(ui.selection, id); });
      const ImVec2 at = ImGui::GetCursorScreenPos();
      const KindClick click = ui.skin.kind(ui.tr(info.name), std::format("{}", ids.size()), shown, all);
      const ImVec2 middle{at.x + ui.skin.px(17), at.y + ui.skin.px(17)};
      draw_line_sign(ui.skin, *ImGui::GetWindowDrawList(), {.thing = info.thing, .detail = 1}, middle, shown ? 1.0F : 0.38F);
      switch (click) {
        case KindClick::kShow:
          shown = !shown;
          ui.save_preferences();
          break;
        case KindClick::kPick:
          for (const std::uint64_t id : ids) {
            if (all) {
              std::erase(ui.selection, id);
            } else if (!util::contains(ui.selection, id)) {
              ui.selection.push_back(id);
            }
          }
          ui.save_selection();
          break;
        case KindClick::kNone: break;
      }
    }
  }
}

}  // namespace sos::ui
