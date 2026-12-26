#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <iterator>
#include <optional>
#include <string>

#include "ui/context.hh"
#include "ui/frame.hh"
#include "ui/level_signs.hh"
#include "ui/thing_art.hh"

namespace sos::ui {
namespace {

constexpr float kTitle = 34;
constexpr float kNote = 19;
constexpr float kPart = 22;

// What a task is about, in one picture.
std::optional<art::Picture> picture_for(const story::Task& task) {
  using story::TaskId;
  switch (task.id) {
    case TaskId::kTrial: return art::Picture::kThingExit;
    case TaskId::kPadlock: return art::Picture::kThingPadlock;
    case TaskId::kDoorA: return art::Picture::kThingKeyA;
    case TaskId::kDoorB: return art::Picture::kThingKeyB;
    case TaskId::kAnswers: return art::Picture::kThingLetter;
    case TaskId::kOfferings: return art::Picture::kSlabFirst;
    case TaskId::kCursedThing: return art::Picture::kThingPicture;
    case TaskId::kPlanks: return art::Picture::kThingCrowbar;
    case TaskId::kExitKey: return art::Picture::kThingExitKey;
    case TaskId::kCapture: return art::Picture::kCircle;
    case TaskId::kLeave: return art::Picture::kThingExit;
    case TaskId::kReturn: return art::Picture::kThingLockedDoor;
    case TaskId::kGive: return art::Picture::kThingChest;
    case TaskId::kQuestions: return art::Picture::kThingDiary;
    case TaskId::kWait: return art::Picture::kThingLocker;
    case TaskId::kHeart: return std::nullopt;
  }
  return std::nullopt;
}

void draw_task_picture(const Skin& skin, ImDrawList& draw, const story::Task& task, ImVec2 center, float radius, float alpha) {
  const Theme& now = skin.theme();
  draw.AddCircleFilled(center, radius, faded(ornament::mixed(now.silk_low, now.cloth, 0.5F), alpha), 40);
  ornament::glow(draw, center, radius * 1.1F, faded(IM_COL32_WHITE, 0.3F * alpha));
  draw.AddCircle(center, radius, faded(now.lining, alpha), 40, skin.px(3));
  draw.AddCircle(center, radius - skin.px(4), faded(now.trim, 0.8F * alpha), 40, skin.px(1.2F));
  if (const auto picture = picture_for(task)) {
    draw_thing(skin, draw, *picture, center, radius * 0.74F, 1, alpha);
  } else {
    const float beat = 1 + 0.08F * std::sin(static_cast<float>(ImGui::GetTime()) * 4);
    ornament::heart(draw, center, radius * 0.5F * beat, faded(now.light, alpha));
  }
}

std::string_view name_of_door(const Context& ui, game::Thing door) { return ui.tr(game::info_of(door).name); }

// One task that can be done right now: a plate with a picture, the note and all of its parts.
class Sheet {
 public:
  // `grown`: how much larger than usual everything on it is.
  Sheet(const Context& ui, const story::Task& task, float grown) : ui_(ui), skin_(ui.skin), task_(task), grown_(grown) {}

  // Returns the height; draws only when there is a list.
  float draw(ImDrawList* draw, ImVec2 from, float width, float height = 0) const {
    const Theme& now = skin_.theme();
    const float inside = px(22);
    const float coin = px(36);
    if (draw != nullptr) {
      const ImVec2 to{from.x + width, from.y + height};
      const ImU32 top = faded(ornament::mixed(now.silk, now.cloth, 0.75F), 0.95F);
      const ImU32 low = faded(ornament::mixed(now.silk_low, now.cloth, 0.25F), 0.95F);
      draw->AddRectFilledMultiColor(from, to, top, top, low, low);
      draw->AddRect(from, to, faded(now.trim, 0.45F), 0, px(1.3F));
      draw->AddRectFilled(from, {from.x + px(4), to.y}, now.lining);
      draw_task_picture(skin_, *draw, task_, {from.x + inside + coin, from.y + px(16) + coin}, coin, 1);
    }
    const float x = from.x + inside + 2 * coin + px(14);
    const float wrap = from.x + width - inside - x;
    float y = from.y + px(12);
    y += line(draw, Face::kHeading, kTitle * grown_, {x, y}, now.trim, ui_.tr(task_.text), wrap);
    y += line(draw, Face::kBody, kNote * grown_, {x, y}, skin_.tone(Tone::kMuted), ui_.tr(task_.note), wrap);
    y = std::max(y, from.y + px(24) + 2 * coin) + px(8);
    ImGui::PushID(static_cast<int>(task_.id));
    for (std::size_t i = 0; i < task_.parts.size(); ++i) {
      ImGui::PushID(static_cast<int>(i));
      y += row(draw, task_.parts[i], {from.x + inside, y}, width - 2 * inside);
      ImGui::PopID();
    }
    ImGui::PopID();
    return y + px(14) - from.y;
  }

 private:
  [[nodiscard]] float px(float units) const { return skin_.px(units * grown_); }

  float line(ImDrawList* draw, Face face, float size, ImVec2 at, ImU32 tint, std::string_view text, float wrap) const {
    if (draw != nullptr) skin_.label(*draw, face, size, at, tint, text, wrap);
    return skin_.measure(face, size, text, wrap).y;
  }

  float row(ImDrawList* draw, const story::Part& part, ImVec2 at, float width) const {
    const Theme& now = skin_.theme();
    std::string value;
    bool blocked = false;
    const game::Object* object = part.done || !part.thing ? nullptr : nearest_for(ui_, part);
    if (part.answer) {
      value = ui_.tr(*part.answer);
    } else if (!part.done && part.behind) {
      value = ui_.tr("tasks.behind", name_of_door(ui_, *part.behind));
      blocked = true;
    } else if (object != nullptr) {
      value = ui_.tr("common.meters", ui_.meters_to(*object));
    }
    const float indent = px(36);
    const ImVec2 box = skin_.measure(Face::kBody, kPart * grown_, value);
    const bool jumps = object != nullptr && ui_.can_jump_to(*object);
    const std::string_view go = ui_.tr("jump.go");
    const ImVec2 slip = jumps ? skin_.slip_size(kNote * grown_, go) : ImVec2(0, 0);
    const float side = jumps ? slip.x + px(12) : 0;  // for the button
    const float right = side + (value.empty() || blocked ? 0 : box.x + px(10));
    const std::string_view name = ui_.tr(part.text);
    const float wrap = width - indent - right;
    const float tall = skin_.measure(Face::kBody, kPart * grown_, name, wrap).y;
    const float height = std::max(tall, px(26)) + (blocked ? skin_.measure(Face::kBody, kNote * grown_, value, wrap).y : 0) + px(6);
    if (draw == nullptr) return height;
    if (jumps && skin_.slip({at.x + width - slip.x, at.y + px(14) - slip.y / 2}, kNote * grown_, go)) ui_.jump_to(*object);
    const ImVec2 mark{at.x + px(14), at.y + px(14)};
    if (part.ready) {
      draw->AddRectFilledMultiColor(at, {at.x + width, at.y + height - px(2)}, faded(now.trim, 0.14F), 0, 0, faded(now.trim, 0.14F));
    }
    skin_.check(*draw, mark, px(10), part.done, part.ready ? 1.0F : 0.0F);
    const ImU32 ink = part.done ? skin_.tone(Tone::kMuted) : now.text;
    skin_.label(*draw, Face::kBody, kPart * grown_, {at.x + indent, at.y + px(1)}, ink, name, wrap);
    if (blocked) {  // the reason stands under the name
      skin_.label(*draw, Face::kBody, kNote * grown_, {at.x + indent, at.y + px(1) + tall}, skin_.tone(Tone::kWarn), value, wrap);
      return height;
    }
    const ImU32 tint = part.done ? skin_.tone(Tone::kMuted) : now.trim;
    if (!value.empty()) skin_.label(*draw, Face::kBody, kPart * grown_, {at.x + width - side - box.x, at.y + px(1)}, tint, value);
    return height;
  }

  const Context& ui_;
  const Skin& skin_;
  const story::Task& task_;
  float grown_;
};

// The sheets lie in two columns, the next one always goes to the shorter column. Without a list it only measures. Returns the height.
float draw_sheets(const Context& ui, ImDrawList* draw, ImVec2 start, float room, float grown) {
  const Skin& skin = ui.skin;
  const float gap = skin.px(16);
  const auto count = std::ranges::count(ui.tasks, story::TaskState::kOpen, &story::Task::state);
  const bool two = count > 1;
  const float width = two ? (room - gap) / 2 : room;
  std::array<float, 2> bottom{start.y, start.y};
  for (const story::Task& task : ui.tasks) {
    if (task.state != story::TaskState::kOpen) continue;
    const std::size_t column = two && bottom[1] < bottom[0] ? 1 : 0;
    const Sheet sheet(ui, task, grown);
    const float height = sheet.draw(nullptr, {}, width);
    const ImVec2 at{start.x + static_cast<float>(column) * (width + gap), bottom[column]};
    if (draw != nullptr) sheet.draw(draw, at, width, height);
    if (task.optional) {
      const std::string_view hint = ui.tr("tasks.optional");
      const ImVec2 box = skin.measure(Face::kBody, 19, hint);
      if (draw != nullptr) skin.label(*draw, Face::kBody, 19, {at.x + width - box.x - skin.px(24), at.y + height + skin.px(2)}, skin.tone(Tone::kMuted), hint);
      bottom[column] += skin.px(22);
    }
    bottom[column] += height + gap;
  }
  return std::max(bottom[0], bottom[1]) - start.y;
}

void draw_open(const Context& ui, const Place& place) {
  constexpr std::array<float, 5> kSizes{1.4F, 1.3F, 1.2F, 1.1F, 1.0F};
  const Skin& skin = ui.skin;
  const Card card(skin, 0, ui.tr("tasks.now"), place);
  if (std::ranges::find(ui.tasks, story::TaskState::kOpen, &story::Task::state) == ui.tasks.end()) {
    const bool over = std::ranges::all_of(ui.tasks, [](const story::Task& task) { return task.optional || task.state == story::TaskState::kDone; });
    skin.text(ui.tr(over ? i18n::Text("tasks.nothing_left") : i18n::Text("tasks.nothing_now")), Tone::kMuted);
    return;
  }
  const ImVec2 start = ImGui::GetCursorScreenPos();
  const ImVec2 room = ImGui::GetContentRegionAvail();
  // As large as the card allows.
  const auto fits = std::ranges::find_if(kSizes, [&](float size) { return draw_sheets(ui, nullptr, start, room.x, size) <= room.y; });
  const float height = draw_sheets(ui, ImGui::GetWindowDrawList(), start, room.x, fits != kSizes.end() ? *fits : kSizes.back());
  ImGui::Dummy({room.x, height});
}

// Tasks that wait for others, and why.
void draw_waiting(const Context& ui, const story::Task& task) {
  const Skin& skin = ui.skin;
  std::string reason;
  for (const story::TaskId id : task.after) {
    const story::Task* first = story::find_task(ui.tasks, id);
    if (first == nullptr || first->state == story::TaskState::kDone) continue;
    if (!reason.empty()) reason += ", ";
    reason += ui.tr(first->text);
  }
  if (!reason.empty()) {
    reason = ui.tr("tasks.after", reason);
  } else {
    const auto part = std::ranges::find_if(task.parts, [](const story::Part& one) { return !one.done && one.behind; });
    if (part != task.parts.end()) reason = ui.tr("tasks.behind", name_of_door(ui, *part->behind));
  }
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const float indent = skin.px(62);
  const float wrap = width - indent;
  const std::string_view name = ui.tr(task.text);
  const std::string_view note = ui.tr(task.note);
  const float title = skin.measure(Face::kBody, 24, name, wrap).y;
  const float why = skin.measure(Face::kBody, kNote, reason, wrap).y;
  const float hint = skin.measure(Face::kBody, kNote, note, wrap).y;
  const float height = std::max(title + why + hint, skin.px(56));
  draw_task_picture(skin, draw, task, {at.x + skin.px(26), at.y + skin.px(28)}, skin.px(23), 0.62F);
  skin.label(draw, Face::kBody, 24, {at.x + indent, at.y}, skin.tone(Tone::kText), name, wrap);
  skin.label(draw, Face::kBody, kNote, {at.x + indent, at.y + title}, skin.tone(Tone::kWarn), reason, wrap);
  skin.label(draw, Face::kBody, kNote, {at.x + indent, at.y + title + why}, skin.tone(Tone::kMuted), note, wrap);
  ImGui::Dummy({width, height + skin.px(6)});
}

void draw_done(const Context& ui, const story::Task& task) {
  const Skin& skin = ui.skin;
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const float indent = skin.px(36);
  skin.check(draw, {at.x + skin.px(14), at.y + skin.px(14)}, skin.px(10), true, 0);
  skin.label(draw, Face::kBody, 22, {at.x + indent, at.y}, skin.tone(Tone::kMuted), ui.tr(task.text), width - indent);
  ImGui::Dummy({width, std::max(skin.measure(Face::kBody, 22, ui.tr(task.text), width - indent).y, skin.px(26))});
}

void draw_rest(const Context& ui, const Place& place) {
  const auto has = [&](story::TaskState state) { return std::ranges::find(ui.tasks, state, &story::Task::state) != ui.tasks.end(); };
  const Card card(ui.skin, 1, has(story::TaskState::kWaiting) ? ui.tr("tasks.later") : ui.tr("tasks.done"), place);
  for (const story::Task& task : ui.tasks) {
    if (task.state == story::TaskState::kWaiting) draw_waiting(ui, task);
  }
  if (!has(story::TaskState::kDone)) return;
  if (has(story::TaskState::kWaiting)) ui.skin.section(ui.tr("tasks.done"));
  for (const story::Task& task : ui.tasks) {
    if (task.state == story::TaskState::kDone) draw_done(ui, task);
  }
}

// Everything the player can carry; what is still missing is only a shadow.
void draw_pockets(const Context& ui, const Place& place) {
  const Skin& skin = ui.skin;
  const game::Player& player = ui.view.state.player;
  const struct {
    game::Thing thing;
    bool have;
  } kPockets[] = {{game::Thing::kPistol, player.pistol},     {game::Thing::kCandle, player.candle},
                  {game::Thing::kMedkit, player.medkit},     {game::Thing::kTrapPart, player.trap_part},
                  {game::Thing::kDrink, player.drink},       {game::Thing::kFlashlight, player.flashlight},
                  {game::Thing::kKeyA, player.key_a},        {game::Thing::kKeyB, player.key_b},
                  {game::Thing::kExitKey, player.exit_key},  {game::Thing::kCrowbar, player.crowbar},
                  {game::Thing::kDiary, player.diary},       {game::Thing::kPhone, player.phone}};
  const Card card(skin, 2, ui.tr("ritual.pockets"), place);
  constexpr int kColumns = 6;
  constexpr int kRows = (static_cast<int>(std::size(kPockets)) + kColumns - 1) / kColumns;
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const ImVec2 start = ImGui::GetCursorScreenPos();
  const ImVec2 room = ImGui::GetContentRegionAvail();
  const float gap = skin.px(7);
  const float line = skin.px(25);  // for the name of the thing under the cursor
  const ImVec2 cell{(room.x - gap * (kColumns - 1)) / kColumns, (room.y - line - gap * (kRows - 1)) / kRows};
  std::string_view pointed;
  int have = 0;
  int index = 0;
  for (const auto& pocket : kPockets) {
    const std::string_view name = ui.tr(game::info_of(pocket.thing).name);
    const ImVec2 from{start.x + (cell.x + gap) * static_cast<float>(index % kColumns), start.y + (cell.y + gap) * static_cast<float>(index / kColumns)};
    const ImVec2 to{from.x + cell.x, from.y + cell.y};
    const ImVec2 center{(from.x + to.x) / 2, (from.y + to.y) / 2};
    const bool over = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(from, to);
    const float lit = Skin::animate(ImGui::GetID(2 * index), pocket.have ? 1.0F : 0.0F, 5);
    const float hover = Skin::animate(ImGui::GetID(2 * index + 1), over ? 1.0F : 0.0F, 10);
    const ImU32 fill = ornament::mixed(skin.theme().silk, skin.theme().cloth, 0.35F + 0.35F * lit + 0.2F * hover);
    ornament::plate(draw, from, to, skin.px(6), faded(fill, 0.75F), faded(ornament::mixed(skin.tone(Tone::kMuted), skin.theme().trim, lit), 0.3F + 0.5F * std::max(lit, hover)), skin.px(1.2F));
    if (lit > 0.01F) ornament::glow(draw, center, cell.y * 0.6F, faded(skin.theme().light, 0.16F * lit));
    if (const auto picture = picture_of(pocket.thing)) draw_thing(skin, draw, *picture, center, std::min(cell.x, cell.y) * (0.43F + 0.05F * hover), lit);
    if (over) pointed = name;
    have += pocket.have ? 1 : 0;
    ++index;
  }
  const std::string shown = pointed.empty() ? std::format("{} / {}", have, std::size(kPockets)) : std::string(pointed);
  skin.centered(draw, Face::kBody, 21, {start.x + room.x / 2, start.y + room.y - line * 0.42F}, skin.tone(pointed.empty() ? Tone::kMuted : Tone::kText), shown);
  ImGui::Dummy(room);
}

// There is nothing to do until the player chooses an ending that this level has.
void draw_no_plan(const Context& ui, const Place& place) {
  const Skin& skin = ui.skin;
  const std::optional<story::Ending>& target = ui.preferences.target;
  const Card card(skin, 0, target ? ui.tr(story::info_of(*target).name) : ui.tr("plan.title"), place, Surface::kPaper);
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const ImVec2 room = ImGui::GetContentRegionAvail();
  const float tall = room.y - skin.px(target ? 230.0F : 130.0F);
  const float wide = std::min(room.x, tall);
  const ImVec2 from{at.x + (room.x - wide) / 2, at.y};
  draw_still(skin, *ImGui::GetWindowDrawList(), target ? still_of(*target) : still_of(ui.view.state.level), from, {from.x + wide, from.y + tall}, 0.9F);
  ImGui::Dummy({room.x, tall + skin.px(10)});
  skin.text(target ? std::string_view(ui.tr("plan.other_level", ui.tr(story::info_of(*target).name))) : ui.tr("plan.no_target"));
  if (target) level_buttons(ui, *target);
  skin.space(6);
  if (skin.button(ui.tr("page.endings"), {}, target ? ButtonLook::kPlain : ButtonLook::kPrimary)) ui.page = Page::kEndings;
}

}  // namespace

void draw_tasks(const Context& ui) {
  const Skin& skin = ui.skin;
  const Place room = free_place();
  const float gap = skin.px(18);
  const float right = room.size.x * 0.37F;
  const float left = room.size.x - right - gap;
  const float low = skin.px(236);
  const float x = room.at.x + left + gap;
  if (ui.tasks.empty()) {
    draw_no_plan(ui, {room.at, {left, room.size.y}});
    draw_pockets(ui, {{x, room.at.y}, {right, low}});
    return;
  }
  draw_open(ui, {room.at, {left, room.size.y}});
  draw_rest(ui, {{x, room.at.y}, {right, room.size.y - low - gap}});
  draw_pockets(ui, {{x, room.at.y + room.size.y - low}, {right, low}});
}

}  // namespace sos::ui
