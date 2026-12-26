#include "ui/window.hh"

#include <algorithm>
#include <cmath>
#include <format>
#include <span>
#include <string>
#include <string_view>

#include "ui/frame.hh"
#include "ui/hud.hh"
#include "ui/sight_view.hh"
#include "ui/thing_art.hh"

namespace sos::ui {
namespace {

// Sizes for a screen 1920x1080.
constexpr float kWidth = 1740;
constexpr float kHeight = 1010;
constexpr float kSidebar = 288;  // without the frame
constexpr float kSeam = 52;      // between the tree of pages and the page
constexpr float kInset = 14;     // between the page and the frame
constexpr float kHeader = 84;

constexpr ImGuiWindowFlags kPlainWindow = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                          ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse;

// After a hitch of the game the animations go on from where they were instead of jumping to the end.
float frame_time() { return std::min(ImGui::GetIO().DeltaTime, 0.05F); }

}  // namespace

void Window::setup() {
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.LogFilename = nullptr;
  Skin::load_fonts();
}

void Window::press(int key) {
  constexpr int kEscape = 0x1B;
  const bool fits = find_menu_key(key) != nullptr;
  if (!choosing_key_ || (!fits && key != kEscape)) return;
  choosing_key_ = false;
  if (!fits) return;
  preferences_.menu_key = key;
  send_({.kind = Command::Kind::kPreferences, .preferences = preferences_});
}

int Window::menu_key() const { return choosing_key_ || find_menu_key(preferences_.menu_key) == nullptr ? 0 : preferences_.menu_key; }

void Window::watch(const View& view) {
  if (view.status_number != status_number_) {
    status_number_ = view.status_number;
    status_age_ = 0;
  }
  status_age_ += ImGui::GetIO().DeltaTime;
  if (view.state.map != map_) {
    map_ = view.state.map;
    selection_.clear();
    ways_.clear();
  }
  // What is taken, destroyed or used leaves the selection by itself.
  const std::size_t gone = std::erase_if(selection_, [&](std::uint64_t id) { return !view.state.offers(id); });
  if (gone > 0) send_({.kind = Command::Kind::kSelection, .selection = selection_});
}

void Window::advance(bool menu_open) {
  constexpr float kOpening = 0.55F;
  constexpr float kClosing = 0.3F;
  constexpr float kLeaving = 0.14F;
  const float time = frame_time();
  if (menu_open && opening_ <= 0) page_age_ = -0.2F;  // the cards wait until the sheet is open
  opening_ = std::clamp(opening_ + (menu_open ? time / kOpening : -time / kClosing), 0.0F, 1.0F);
  page_age_ += time;
  if (page_ == wanted_page_) {
    leaving_ = 0;
    return;
  }
  leaving_ += time / kLeaving;
  if (leaving_ < 1) return;
  page_ = wanted_page_;
  leaving_ = page_age_ = 0;
}

void Window::draw(const View& view, const game::SightFrame& seen, bool menu_open) {
  const game::SightFrame sight = is_sound(seen) ? seen : game::SightFrame{};
  choosing_key_ &= menu_open && page_ == Page::kMenu;
  advance(menu_open);
  keeper_.advance(view.state, preferences_.cheats.peaceful, frame_time());
  skin_.begin_frame(keeper_.look(), preferences_.scale, page_age_, 1 - leaving_);
  watch(view);
  pictures_.use(view.floors);
  const game::Player& player = view.state.player;
  const Stand stand = sight.present ? Stand{true, sight.player, sight.camera.yaw} : Stand{player.present, player.at, player.yaw};
  if (stand.present) ways_.advance(view.routes, stand.at, frame_time());
  const i18n::Translator tr(preferences_.language);
  const std::vector<story::Task> tasks = preferences_.target ? story::plan_for(*preferences_.target, view.state, view.barriers) : std::vector<story::Task>{};
  const std::vector<std::uint64_t> wanted = story::wanted_objects(tasks, view.state);
  const Context ui{skin_, tr, view, send_, preferences_, selection_, tasks, wanted, ways_.all(), stand, pictures_, wanted_page_};
  if (opening_ < 1) draw_game_hud(ui);
  if (opening_ > 0) draw_menu(ui, menu_open);
  draw_status(ui);
}

// The radar and the open tasks while the player plays. They give way to the menu softly. The marks over the game are in MarkLayer.
void Window::draw_game_hud(const Context& ui) {
  constexpr float kComing = 0.7F;
  ImDrawList& behind = *ImGui::GetBackgroundDrawList();
  const float closed = 1 - ornament::ease(opening_);
  const game::LevelInfo* level = game::find_level(ui.view.state.level);
  if (!ui.player.present || level == nullptr || !level->playable) {
    hud_ = 0;
    return;
  }
  hud_ = std::min(hud_ + frame_time() / kComing, 1.0F);
  draw_hud(ui, behind, ornament::ease(hud_) * closed);
}

// Silk with piping around it, waves sewn into its corner, and blood when the player is wounded.
void Window::draw_silk(ImDrawList& draw, ImVec2 from, ImVec2 to) const {
  const Look& look = skin_.look();
  const Theme& now = look.theme;
  const auto time = static_cast<float>(ImGui::GetTime());
  const float px = skin_.px(1);
  draw.AddRectFilledMultiColor(from, to, faded(now.silk, 0.97F), faded(now.silk, 0.97F), faded(now.silk_low, 0.98F), faded(now.silk_low, 0.98F));
  // Folds: soft bands of light that lie across the cloth.
  constexpr int kFolds = 5;
  const float width = to.x - from.x;
  const float height = to.y - from.y;
  for (int i = 0; i < kFolds; ++i) {
    const auto number = static_cast<float>(i);
    const float x = from.x + width * (0.08F + 0.2F * number + 0.012F * std::sin(time * 0.23F + number * 2));
    const float wide = width * (0.035F + 0.02F * std::sin(number * 2.4F));
    const float lean = height * 0.16F;
    const ImU32 shine = faded(ornament::mixed(now.silk, now.text, 0.4F), 0.10F);
    const ImU32 none = faded(shine, 0);
    for (const float side : {-1.0F, 1.0F}) {
      const int first = draw.VtxBuffer.Size;
      const float a = x + side * wide;
      draw.AddQuadFilled({x + lean, from.y}, {a + lean, from.y}, {a - lean, to.y}, {x - lean, to.y}, shine);
      for (int k = first; k < draw.VtxBuffer.Size; ++k) {
        ImDrawVert& corner = draw.VtxBuffer[k];
        const float line = x + lean - 2 * lean * (corner.pos.y - from.y) / height;
        if (std::abs(corner.pos.x - line) > wide * 0.5F) corner.col = none;
      }
    }
  }
  ornament::glow(draw, {to.x - 260 * px, to.y + 60 * px}, 640 * px, faded(now.light, 0.10F + 0.08F * look.anger + 0.03F * std::sin(time * 0.9F)));
  {  // The circle of the ritual turns behind everything, hardly seen.
    const float half = 520 * px;
    const ImVec2 middle{to.x - 420 * px, from.y + height * 0.56F};
    const int first = draw.VtxBuffer.Size;
    skin_.art().draw(draw, art::Picture::kCircle, {middle.x - half, middle.y - half}, {middle.x + half, middle.y + half}, faded(now.trim, 0.10F));
    ornament::turn_since(draw, first, middle, std::fmod(time * 0.02F, 6.2832F));
  }
  if (look.level == game::Level::kFinalFight || look.anger > 0.02F) {
    // The heart beats behind the cloth: two strokes and a rest.
    const float phase = time * (1.05F + 0.7F * look.anger) - std::floor(time * (1.05F + 0.7F * look.anger));
    const float beat = std::exp(-phase * 9) + 0.6F * std::exp(-std::abs(phase - 0.26F) * 14);
    const float power = look.level == game::Level::kFinalFight ? 1.0F : look.anger;
    ornament::glow(draw, {(from.x + to.x) / 2, (from.y + to.y) / 2}, 900 * px, faded(now.lining, 0.26F * beat * power));
  }
  if (look.wound > 0.01F) {
    const float size = (260 + 170 * look.wound) * px;
    const ImU32 blood = faded(ornament::mixed(IM_COL32(150, 6, 14, 255), now.lining, 0.25F), std::min(look.wound * 1.5F, 0.95F));
    const auto& sheet = skin_.art();
    const int first = draw.VtxBuffer.Size;
    sheet.part(draw, art::Picture::kBlood, from, {from.x + size, from.y + size}, {0, 0}, {1, 1}, blood);
    sheet.part(draw, art::Picture::kBlood, {to.x - size, from.y}, {to.x, from.y + size}, {1, 0}, {0, 1}, blood);
    for (int i = first; i < draw.VtxBuffer.Size; ++i) {  // thinner on the way down
      if (draw.VtxBuffer[i].pos.y > from.y + size / 2) draw.VtxBuffer[i].col = faded(blood, 0);
    }
  }
}

// The seam between the pages and the sheet, closed with frog knots.
void Window::draw_seam(ImDrawList& draw, float x, float top, float bottom) const {
  const Theme& now = skin_.theme();
  const float px = skin_.px(1);
  draw.AddRectFilled({x - 5 * px, top}, {x + 5 * px, bottom}, ornament::mixed(now.lining, now.silk_low, 0.35F));
  draw.AddRectFilled({x - 3.5F * px, top}, {x - 0.5F * px, bottom}, now.lining);
  draw.AddLine({x + 7.5F * px, top}, {x + 7.5F * px, bottom}, faded(now.trim, 0.65F), px);
  draw.AddLine({x - 7.5F * px, top}, {x - 7.5F * px, bottom}, faded(now.trim, 0.65F), px);
  constexpr int kKnots = 3;
  for (int i = 0; i < kKnots; ++i) {
    const float y = top + (bottom - top) * (0.1F + 0.375F * static_cast<float>(i));
    const ImVec2 half{44 * px, 15 * px};
    draw_tassel(skin_, draw, {x, y + 6 * px}, 104 * px, 0.045F * std::sin(static_cast<float>(ImGui::GetTime()) * 1.1F + static_cast<float>(i) * 1.7F));
    const auto& sheet = skin_.art();
    sheet.draw(draw, art::Picture::kKnot, {x - half.x + 2 * px, y - half.y + 3 * px}, {x + half.x + 2 * px, y + half.y + 3 * px}, IM_COL32(0, 0, 0, 130));
    sheet.draw(draw, art::Picture::kKnot, {x - half.x, y - half.y}, {x + half.x, y + half.y}, ornament::mixed(now.lining, IM_COL32_WHITE, 0.08F));
  }
}

// The sheet opens like an eye: a bright slit in the middle that grows up and down. Nothing on the sheet moves or stretches.
void Window::draw_menu(const Context& ui, bool menu_open) {
  const Look& look = skin_.look();
  const Theme& now = look.theme;
  const ImVec2 screen = ImGui::GetIO().DisplaySize;
  const float margin = skin_.px(16);
  const ImVec2 size{std::min(skin_.px(kWidth), screen.x - 2 * margin), std::min(skin_.px(kHeight), screen.y - 2 * margin)};
  const ImVec2 from{std::floor((screen.x - size.x) / 2), std::floor((screen.y - size.y) / 2)};
  const ImVec2 to{from.x + size.x, from.y + size.y};
  const float open = ornament::ease(opening_);
  const float middle = (from.y + to.y) / 2;
  const float half = std::max(size.y / 2 * open, 1.0F);
  const ImVec2 slit_from{from.x, middle - half};
  const ImVec2 slit_to{to.x, middle + half};

  ImDrawList& behind = *ImGui::GetBackgroundDrawList();
  behind.AddRectFilled({0, 0}, screen, faded(ornament::mixed(now.silk_low, IM_COL32_BLACK, 0.5F), 0.6F * open));
  const ImU32 haze = faded(now.lining, 0.24F * open);
  behind.AddRectFilledMultiColor({0, screen.y * 0.55F}, screen, 0, 0, haze, haze);
  // Sparks and burnt paper rise with her anger, dust falls in the dark, petals fall when she is at peace.
  const bool dust = look.level == game::Level::kSilent;
  const float speed = (dust ? -0.45F : 0.8F) * (1 - look.love) - 0.5F * look.love + 1.6F * look.anger;
  ornament::drift(behind, {0, 0}, screen, skin_.px(1),
                  {.glow = now.light, .core = ornament::mixed(now.light, now.paper, 0.4F), .speed = speed, .hearts = 0.5F * look.love,
                   .scraps = (dust ? 0.05F : 0.3F) * (1 - look.love), .alpha = open});
  ornament::shadow(behind, slit_from, slit_to, skin_.px(46), faded(IM_COL32_BLACK, 0.6F * open));

  ImGui::SetNextWindowPos(slit_from);
  ImGui::SetNextWindowSize({size.x, 2 * half});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1, 1));
  const bool visible = ImGui::Begin("hub", nullptr, kPlainWindow | (menu_open ? 0 : ImGuiWindowFlags_NoInputs));
  ImGui::PopStyleVar(2);
  if (visible) {
    ImDrawList& draw = *ImGui::GetWindowDrawList();
    draw_silk(draw, from, to);
    draw_sidebar(ui, from, to);
    const float frame = skin_.px(kFrame);
    const float seam = from.x + frame + skin_.px(kSidebar + kSeam / 2 - 4);
    draw_seam(draw, seam, from.y + frame, to.y - frame);
    draw_menu_frame(skin_, draw, from, to);
    const float inset = skin_.px(kInset);
    const ImVec2 corner{seam + skin_.px(kSeam / 2), from.y + frame + skin_.px(8)};
    ImGui::SetCursorScreenPos(corner);
    ImGui::PushID(static_cast<int>(page_));  // every page scrolls on its own
    if (ImGui::BeginChild("page", {to.x - frame - inset - corner.x, to.y - frame - inset - corner.y}, 0,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
      draw_header(ui);
      draw_page(ui);
      ornament::fade_since(*ImGui::GetWindowDrawList(), 0, skin_.arrival(0));
    }
    ImGui::EndChild();
    ImGui::PopID();
  }
  ImGui::End();

  // The light of the slit goes out when the sheet is open.
  ImDrawList& front = *ImGui::GetForegroundDrawList();
  const float light = 1 - opening_ * opening_;
  const float center = (from.x + to.x) / 2;
  for (const float y : {slit_from.y, slit_to.y}) {
    const ImU32 bright = faded(now.light, light);
    const ImU32 none = faded(now.lining, 0);
    front.AddRectFilledMultiColor({from.x, y - skin_.px(1.5F)}, {center, y + skin_.px(1.5F)}, none, bright, bright, none);
    front.AddRectFilledMultiColor({center, y - skin_.px(1.5F)}, {to.x, y + skin_.px(1.5F)}, bright, none, none, bright);
  }
}

// Where the player is and what for, the tree of pages, and how Miyuki is.
void Window::draw_sidebar(const Context& ui, ImVec2 from, ImVec2 to) {
  constexpr float kPlace = 198;
  constexpr float kGhost = 94;
  const float frame = skin_.px(kFrame);
  const float left = from.x + frame + skin_.px(14);
  const float right = from.x + frame + skin_.px(kSidebar);
  const float top = from.y + frame + skin_.px(14);
  const float low = to.y - frame - skin_.px(8);
  draw_place(ui, {left, top}, {right, top + skin_.px(kPlace)});
  ImGui::SetCursorScreenPos({left, top + skin_.px(kPlace + 6)});
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
  if (ImGui::BeginChild("pages", {right - left, low - skin_.px(kGhost) - top - skin_.px(kPlace + 6)}, 0, ImGuiWindowFlags_NoScrollbar)) {
    for (std::size_t section = 0; section < kSectionList.size(); ++section) {
      const SectionInfo& info = kSectionList[section];
      const auto pages = std::span(kPageList).subspan(static_cast<std::size_t>(info.first), info.count);
      ImGui::PushID(static_cast<int>(section));
      if (skin_.chapter(ui.tr(info.name), info.character, section_of(wanted_page_) == section, info.count == 1)) open(info.first);
      for (const PageInfo& entry : info.count > 1 ? pages : pages.first(0)) {
        ImGui::PushID(static_cast<int>(entry.page));
        if (skin_.leaf(ui.tr(entry.name), wanted_page_ == entry.page)) open(entry.page);
        ImGui::PopID();
      }
      ImGui::PopID();
    }
  }
  ImGui::EndChild();
  ImGui::PopStyleVar();
  draw_ghost_line(ui, {left, low - skin_.px(kGhost - 6)}, {right, low});
}

// A view of the level with its name, and the ending the player goes for with what is done of it.
void Window::draw_place(const Context& ui, ImVec2 from, ImVec2 to) const {
  constexpr float kGoal = 52;
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const Theme& now = skin_.theme();
  const float low = to.y - skin_.px(kGoal);
  ImGui::SetCursorScreenPos(from);
  const Touch picture = skin_.touch("place", {to.x - from.x, low - from.y});
  if (picture.clicked) ui.page = Page::kLevels;
  draw.AddRectFilledMultiColor(from, {to.x, low}, now.cloth, now.silk, now.silk_low, now.silk_low);
  const float edge = skin_.px(9);
  const float side = low - from.y - 2 * edge;
  draw_still(skin_, draw, still_of(ui.view.state.level), {from.x + edge, from.y + edge}, {from.x + edge + side, low - edge}, 0.9F + 0.1F * picture.hover);
  draw_card_frame(skin_, draw, from, {to.x, low}, 0.3F * picture.hover);
  const game::LevelInfo* level = game::find_level(ui.view.state.level);
  const std::string_view place = level != nullptr ? ui.tr(level->name) : std::string_view(ui.view.state.map);
  const float x = from.x + edge + side + skin_.px(10);
  const float middle_x = (x + to.x - edge) / 2 - skin_.px(3);
  const float fits = std::min((to.x - edge - x - skin_.px(16)) / std::max(skin_.measure(Face::kHeading, 40, place).x, 1.0F), 1.0F) * 40;
  skin_.stamp(draw, {middle_x, from.y + (low - from.y) * 0.34F}, skin_.px(26), character_of(ui.view.state.level), 1, -0.07F);
  skin_.centered(draw, Face::kHeading, fits, {middle_x, from.y + (low - from.y) * 0.74F}, now.text, place);

  ImGui::SetCursorScreenPos({from.x, low});
  const Touch goal = skin_.touch("goal", {to.x - from.x, to.y - low});
  if (goal.clicked) ui.page = Page::kEndings;
  skin_.tag(draw, {from.x + skin_.px(4), low + skin_.px(6)}, {to.x - skin_.px(4), to.y - skin_.px(2)}, 0.85F + 0.15F * goal.hover);
  const float middle = (low + to.y) / 2 + skin_.px(2);
  const bool chosen = preferences_.target.has_value();
  const std::string_view ending = chosen ? ui.tr(story::info_of(*preferences_.target).name) : ui.tr("menu.no_ending");
  const Progress progress = progress_of(ui.tasks);
  const std::string count = progress.all > 0 ? std::format("{}/{}", progress.done, progress.all) : std::string();
  const float right = count.empty() ? 0 : skin_.measure(Face::kHeading, 30, count).x + skin_.px(14);
  const float room = to.x - from.x - skin_.px(36) - right;
  float size = 23;
  const float wide = skin_.measure(Face::kBody, size, ending).x;
  if (wide > room) size *= room / wide;
  const ImVec2 words = skin_.measure(Face::kBody, size, ending);
  skin_.label(draw, Face::kBody, size, {from.x + skin_.px(20), middle - words.y / 2}, now.ink, ending);
  if (count.empty()) return;
  const ImVec2 number = skin_.measure(Face::kHeading, 30, count);
  skin_.label(draw, Face::kHeading, 30, {to.x - skin_.px(18) - number.x, middle - number.y / 2}, now.seal, count);
}

void Window::draw_ghost_line(const Context& ui, ImVec2 from, ImVec2 to) const {
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const Theme& now = skin_.theme();
  const Mood mood = skin_.look().mood;
  draw.AddRectFilledMultiColor(from, {to.x, from.y + skin_.px(1.4F)}, faded(now.trim, 0.6F), 0, 0, faded(now.trim, 0.6F));
  if (!ui.view.attached) {
    const std::string_view line = ui.view.status.empty() ? ui.tr("menu.waiting") : std::string_view(ui.view.status);
    skin_.label(draw, Face::kBody, 19, {from.x, from.y + skin_.px(8)}, skin_.tone(Tone::kWarn), line, to.x - from.x);
    return;
  }
  const float middle = from.y + skin_.px(34);
  if (mood != Mood::kAbsent) ornament::glow(draw, {from.x + skin_.px(24), middle}, skin_.px(40), faded(tint_of(skin_, game::Thing::kGhost), 0.25F + 0.3F * skin_.look().gaze));
  skin_.stamp(draw, {from.x + skin_.px(24), middle}, skin_.px(19), character_of(mood), mood == Mood::kAbsent ? 0.6F : 1.0F, 0.05F);
  std::string state(ui.tr(name_of(mood)));
  if (mood != Mood::kAbsent) state += "  ·  " + ui.tr("common.meters", meters_between(ui.player.at, ui.view.state.ghost.at));
  const Tone tone = mood == Mood::kFurious || mood == Mood::kDemon ? Tone::kBad : mood == Mood::kHunting ? Tone::kWarn : mood == Mood::kAbsent ? Tone::kMuted : Tone::kGood;
  skin_.label(draw, Face::kHeading, 30, {from.x + skin_.px(54), middle - skin_.px(25)}, now.text, ui.tr("thing.ghost"));
  skin_.label(draw, Face::kBody, 20, {from.x + skin_.px(54), middle + skin_.px(4)}, skin_.tone(tone), state);
  skin_.label(draw, Face::kBody, 17, {from.x + skin_.px(4), to.y - skin_.px(20)}, skin_.tone(Tone::kMuted), ui.tr("menu.hide", menu_key_name(preferences_.menu_key)));
}

// The name of the page under a stroke of the brush, and the embroidery of the level that runs out to the right.
void Window::draw_header(const Context& ui) const {
  const PageInfo& entry = info_of(page_);
  const Theme& now = skin_.theme();
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const std::string_view section = ui.tr(kSectionList[section_of(page_)].name);
  const std::string_view name = ui.tr(entry.name);
  const float wide = skin_.measure(Face::kHeading, 64, name).x;
  const ImVec2 stamp{at.x + skin_.px(34), at.y + skin_.px(36)};
  skin_.stamp(draw, stamp, skin_.px(28), kSectionList[section_of(page_)].character, 1, -0.06F);
  const float x = at.x + skin_.px(78);
  skin_.brush_line(draw, {x - skin_.px(8), at.y + skin_.px(46)}, wide + skin_.px(70), skin_.px(22), skin_.arrival(2), faded(now.lining, 0.85F));
  skin_.label(draw, Face::kHeading, 64, {x, at.y - skin_.px(6)}, now.text, name);
  const float next = x + wide + skin_.px(40);
  skin_.label(draw, Face::kBody, 18, {next, at.y + skin_.px(10)}, faded(now.trim, 0.9F), section);
  skin_.label(draw, Face::kBody, 21, {next, at.y + skin_.px(30)}, skin_.tone(Tone::kMuted), ui.tr(entry.about));
  const float start = next + skin_.measure(Face::kBody, 21, ui.tr(entry.about)).x + skin_.px(30);
  float end = at.x + width - skin_.px(2);
  if (ui.view.way_back && story::can_jump(ui.view.state)) {
    const std::string back = ui.tr("jump.back", meters_between(ui.player.at, *ui.view.way_back));
    const float side = skin_.measure(Face::kBody, 24, back).x + skin_.px(52);
    ImGui::SetCursorScreenPos({end - side, at.y + skin_.px(14)});
    ImGui::PushID("way back");
    if (skin_.button(back + "###way", {side, skin_.px(46)}, ButtonLook::kPrimary)) ui.jump_back();
    ImGui::PopID();
    end -= side + skin_.px(24);
  }
  if (end - start > skin_.px(80)) {
    const float y = at.y + skin_.px(24);
    draw_band(draw, {start, y}, {end, y}, skin_.px(20), motif_of(skin_.look().level), faded(now.trim, 0.42F), skin_.px(1.3F));
    draw.AddLine({start, y - skin_.px(5)}, {end, y - skin_.px(5)}, faded(now.trim, 0.42F), skin_.px(1.2F));
    draw.AddLine({start, y + skin_.px(25)}, {end, y + skin_.px(25)}, faded(now.trim, 0.42F), skin_.px(1.2F));
  }
  ImGui::SetCursorScreenPos({at.x, at.y + skin_.px(kHeader)});
}

void Window::draw_page(const Context& ui) {
  switch (page_) {
    case Page::kTasks: draw_tasks(ui); break;
    case Page::kCircle: draw_circle(ui); break;
    case Page::kMap: map_page_.draw(ui); break;
    case Page::kRadar: draw_radar_page(ui); break;
    case Page::kGhostSight: draw_ghost_sight(ui); break;
    case Page::kItemSight: draw_item_sight(ui); break;
    case Page::kMarks: draw_marks_page(ui); break;
    case Page::kCheats: draw_cheats(ui); break;
    case Page::kEndings: draw_endings(ui); break;
    case Page::kLevels: draw_levels(ui); break;
    case Page::kMenu: draw_menu_page(ui, choosing_key_, unload_); break;
    case Page::kSigns: draw_signs(ui); break;
  }
}

// A message of the hub rises at the bottom and fades.
void Window::draw_status(const Context& ui) {
  constexpr float kVisible = 5;
  constexpr float kComing = 0.35F;
  constexpr float kFade = 0.7F;
  constexpr float kSize = 23;
  const std::string& line = ui.view.status;
  const float come = ornament::ease(status_age_ / kComing);
  const float alpha = come * std::clamp((kVisible - status_age_) / kFade, 0.0F, 1.0F);
  if (line.empty() || alpha <= 0) return;
  const ImVec2 screen = ImGui::GetIO().DisplaySize;
  const ImVec2 box = skin_.measure(Face::kBody, kSize, line);
  const float y = screen.y - skin_.px(84) + skin_.px(24) * (1 - come);
  const ImVec2 from{(screen.x - box.x) / 2 - skin_.px(52), y};
  const ImVec2 to{(screen.x + box.x) / 2 + skin_.px(30), y + skin_.px(50)};
  ImDrawList& draw = *ImGui::GetForegroundDrawList();
  const int first = draw.VtxBuffer.Size;
  skin_.tag(draw, from, to, 1);
  skin_.stamp(draw, {from.x + skin_.px(29), (from.y + to.y) / 2}, skin_.px(14), "令", 1, 0.08F);
  skin_.label(draw, Face::kBody, kSize, {from.x + skin_.px(52), (from.y + to.y - box.y) / 2}, skin_.theme().ink, line);
  ornament::fade_since(draw, first, alpha);
}

}  // namespace sos::ui
