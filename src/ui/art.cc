#include "ui/art.hh"

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstring>


namespace sos::ui::art {
namespace {

constexpr ImU32 colour_of(int red, int green, int blue) {
  return IM_COL32(std::clamp(red, 0, 255), std::clamp(green, 0, 255), std::clamp(blue, 0, 255), 255);
}

}  // namespace

std::vector<std::uint8_t> unpack(std::span<const std::uint8_t> block, std::size_t size) {
  std::vector<std::uint8_t> result;
  result.reserve(size);
  std::size_t at = 0;
  // A length above 14 goes on in the next bytes until one of them is not 255.
  const auto length = [&](std::size_t short_length) {
    std::size_t sum = short_length;
    std::uint8_t more = short_length == 15 ? 255 : 0;
    while (more == 255 && at < block.size()) {  // bound: the size of the block
      more = block[at++];
      sum += more;
    }
    return sum;
  };
  while (at < block.size()) {  // bound: every step reads at least one byte
    const std::uint8_t token = block[at++];
    const std::size_t literals = length(token >> 4U);
    if (literals > block.size() - at || literals > size - result.size()) return {};
    result.insert(result.end(), block.begin() + static_cast<std::ptrdiff_t>(at), block.begin() + static_cast<std::ptrdiff_t>(at + literals));
    at += literals;
    if (at == block.size()) break;  // the last sequence has no copy
    if (block.size() - at < 2) return {};
    const std::size_t back = block[at] | static_cast<std::size_t>(block[at + 1]) << 8U;
    at += 2;
    const std::size_t copied = length(token & 15U) + 4;
    if (back == 0 || back > result.size() || copied > size - result.size()) return {};
    for (std::size_t i = 0; i < copied; ++i) result.push_back(result[result.size() - back]);
  }
  if (result.size() != size) return {};
  return result;
}

Sheet::~Sheet() {
  if (texture_ == nullptr) return;
  if (ImGui::GetCurrentContext() != nullptr) ImGui::UnregisterUserTexture(texture_);
  IM_DELETE(texture_);
}

namespace {

struct Pixels {
  int width = 0;
  int height = 0;
  std::vector<std::uint32_t> pixels;
};

// The whole sheet in full colours.
Pixels whole_sheet() {
  const Packed all = packed();
  Pixels sheet{all.width, all.grey + all.colour + all.stills, {}};
  sheet.pixels.resize(static_cast<std::size_t>(sheet.width) * static_cast<std::size_t>(sheet.height));
  const std::vector<std::uint8_t> planes = unpack({reinterpret_cast<const std::uint8_t*>(all.data.data()), all.bytes}, all.unpacked());
  if (planes.empty()) return sheet;
  const auto wide = static_cast<std::size_t>(all.width);
  const std::size_t grey = wide * static_cast<std::size_t>(all.grey);
  const std::size_t colour = wide * static_cast<std::size_t>(all.colour);
  const std::size_t still = wide * static_cast<std::size_t>(all.stills);
  std::uint32_t* pixels = sheet.pixels.data();
  const std::uint8_t* from = planes.data();
  for (std::size_t i = 0; i < grey; ++i) pixels[i] = static_cast<std::uint32_t>(from[grey + i]) << 24U | from[i] * 0x010101U;
  pixels += grey;
  from += 2 * grey;
  for (std::size_t i = 0; i < colour; ++i) {
    pixels[i] = static_cast<std::uint32_t>(from[3 * colour + i]) << 24U | static_cast<std::uint32_t>(from[2 * colour + i]) << 16U |
                static_cast<std::uint32_t>(from[colour + i]) << 8U | from[i];
  }
  pixels += colour;
  from += 4 * colour;
  for (std::size_t i = 0; i < still; ++i) {
    const std::size_t near = i / wide / 2 * (wide / 2) + i % wide / 2;  // its colours
    const int light = from[i];
    const int orange = 2 * (from[still + near] - 128);
    const int green = 2 * (from[still + still / 4 + near] - 128);
    pixels[i] = colour_of(light - green + orange, light + green, light - green - orange);
  }
  return sheet;
}

// Every pixel is the mean of all that lie under it.
SmallPicture reduced(const Pixels& sheet, Picture picture, int longest) {
  const Region& region = region_of(picture);
  const float share = std::min(static_cast<float>(longest) / static_cast<float>(std::max(region.width, region.height)), 1.0F);
  SmallPicture small{picture, std::max(static_cast<int>(static_cast<float>(region.width) * share), 1), std::max(static_cast<int>(static_cast<float>(region.height) * share), 1), {}};
  for (int y = 0; y < small.height; ++y) {
    for (int x = 0; x < small.width; ++x) {
      const int left = x * region.width / small.width;
      const int top = y * region.height / small.height;
      const int right = std::max((x + 1) * region.width / small.width, left + 1);
      const int low = std::max((y + 1) * region.height / small.height, top + 1);
      std::array<std::uint64_t, 3> light{};
      std::uint64_t alpha = 0;
      for (int from_y = top; from_y < low; ++from_y) {
        for (int from_x = left; from_x < right; ++from_x) {
          const std::uint32_t pixel = sheet.pixels[static_cast<std::size_t>(region.y + from_y) * static_cast<std::size_t>(sheet.width) + static_cast<std::size_t>(region.x + from_x)];
          const std::uint32_t own = pixel >> 24U;
          for (std::size_t i = 0; i < light.size(); ++i) light[i] += std::uint64_t{pixel >> (8 * i) & 0xFFU} * own;
          alpha += own;
        }
      }
      std::uint32_t mean = static_cast<std::uint32_t>(alpha / static_cast<std::uint64_t>((right - left) * (low - top))) << 24U;
      for (std::size_t i = 0; i < light.size() && alpha > 0; ++i) mean |= static_cast<std::uint32_t>(light[i] / alpha) << (8 * i);
      small.pixels.push_back(mean);
    }
  }
  return small;
}

}  // namespace

std::vector<SmallPicture> small_pictures() {
  constexpr int kSign = 64;
  constexpr int kPainting = 112;
  const Pixels sheet = whole_sheet();
  std::vector<SmallPicture> result{reduced(sheet, Picture::kSeal, kSign)};
  for (int i = static_cast<int>(Picture::kThingLetter); i <= static_cast<int>(Picture::kCanvasFifth); ++i) {
    const auto picture = static_cast<Picture>(i);
    result.push_back(reduced(sheet, picture, picture < Picture::kCanvasFirst ? kSign : kPainting));
  }
  return result;
}

void Sheet::load() {
  if (texture_ != nullptr || small_) return;
  const Pixels sheet = whole_sheet();
  texture_ = IM_NEW(ImTextureData)();
  texture_->Create(ImTextureFormat_RGBA32, sheet.width, sheet.height);
  std::memcpy(texture_->GetPixels(), sheet.pixels.data(), sheet.pixels.size() * sizeof(std::uint32_t));
  texture_->UseColors = true;
  texture_->SetStatus(ImTextureStatus_WantCreate);
  ImGui::RegisterUserTexture(texture_);
}

void Sheet::load_beside_letters(std::span<const SmallPicture> pictures) {
  small_ = true;
  ImFontAtlas& letters = *ImGui::GetIO().Fonts;
  for (const SmallPicture& picture : pictures) {
    ImFontAtlasRect place;
    const ImFontAtlasRectId id = letters.AddCustomRect(picture.width, picture.height, &place);
    if (id == ImFontAtlasRectId_Invalid) continue;
    beside_[static_cast<std::size_t>(picture.picture)] = id + 1;
    for (int y = 0; y < picture.height; ++y) {
      std::memcpy(letters.TexData->GetPixelsAt(place.x, place.y + y), picture.pixels.data() + static_cast<std::ptrdiff_t>(y) * picture.width, static_cast<std::size_t>(picture.width) * sizeof(std::uint32_t));
    }
  }
}

bool Sheet::has(Picture picture) const { return texture_ != nullptr || beside_[static_cast<std::size_t>(picture)] != 0; }

ImTextureRef Sheet::texture() const { return texture_ != nullptr ? texture_->GetTexRef() : ImGui::GetIO().Fonts->TexRef; }

ImVec2 Sheet::uv(Picture picture, float u, float v) const {
  if (texture_ == nullptr) {  // the letters move when their texture grows
    ImFontAtlasRect place;
    if (!ImGui::GetIO().Fonts->GetCustomRect(beside_[static_cast<std::size_t>(picture)] - 1, &place)) return {};
    return {place.uv0.x + (place.uv1.x - place.uv0.x) * u, place.uv0.y + (place.uv1.y - place.uv0.y) * v};
  }
  const Region& region = region_of(picture);
  return {(static_cast<float>(region.x) + static_cast<float>(region.width) * u) / static_cast<float>(texture_->Width),
          (static_cast<float>(region.y) + static_cast<float>(region.height) * v) / static_cast<float>(texture_->Height)};
}

void Sheet::draw(ImDrawList& list, Picture picture, ImVec2 from, ImVec2 to, ImU32 tint) const { part(list, picture, from, to, {0, 0}, {1, 1}, tint); }

void Sheet::part(ImDrawList& list, Picture picture, ImVec2 from, ImVec2 to, ImVec2 uv_from, ImVec2 uv_to, ImU32 tint) const {
  if (has(picture)) list.AddImage(texture(), from, to, uv(picture, uv_from.x, uv_from.y), uv(picture, uv_to.x, uv_to.y), tint);
}

void Sheet::quad(ImDrawList& list, Picture picture, const std::array<ImVec2, 4>& corners, ImU32 tint) const {
  quad(list, picture, corners, {ImVec2{0, 0}, ImVec2{1, 0}, ImVec2{1, 1}, ImVec2{0, 1}}, tint);
}

void Sheet::quad(ImDrawList& list, Picture picture, const std::array<ImVec2, 4>& corners, const std::array<ImVec2, 4>& part, ImU32 tint) const {
  if (!has(picture)) return;
  list.AddImageQuad(texture(), corners[0], corners[1], corners[2], corners[3], uv(picture, part[0].x, part[0].y), uv(picture, part[1].x, part[1].y),
                    uv(picture, part[2].x, part[2].y), uv(picture, part[3].x, part[3].y), tint);
}

void Sheet::rows(ImDrawList& list, Picture picture, const std::array<ImVec2, 4>& corners, float from, float to, ImU32 upper, ImU32 lower) const {
  const int first = list.VtxBuffer.Size;
  quad(list, picture, corners, {ImVec2{0, from}, ImVec2{1, from}, ImVec2{1, to}, ImVec2{0, to}}, upper);
  for (int i = first + 2; i < list.VtxBuffer.Size; ++i) list.VtxBuffer[i].col = lower;  // the lower two of four corners
}

void Sheet::paper(ImDrawList& list, ImVec2 from, ImVec2 to, float edge, bool lying, ImU32 tint) const {
  if (!has(Picture::kPaper)) return;
  constexpr float kEdge = 16;  // pixels of the picture
  const Region& region = region_of(Picture::kPaper);
  const float u = kEdge / static_cast<float>(region.width);
  const float v = kEdge / static_cast<float>(region.height);
  const float x = std::min(edge, (to.x - from.x) / 2);
  const float y = std::min(edge, (to.y - from.y) / 2);
  const std::array<float, 4> across{from.x, from.x + x, to.x - x, to.x};
  const std::array<float, 4> down{from.y, from.y + y, to.y - y, to.y};
  const std::array<float, 4> along_u = lying ? std::array<float, 4>{0, v, 1 - v, 1} : std::array<float, 4>{0, u, 1 - u, 1};
  const std::array<float, 4> along_v = lying ? std::array<float, 4>{0, u, 1 - u, 1} : std::array<float, 4>{0, v, 1 - v, 1};
  const auto place = [&](std::size_t column, std::size_t row) {
    return lying ? uv(Picture::kPaper, along_v[row], 1 - along_u[column]) : uv(Picture::kPaper, along_u[column], along_v[row]);
  };
  for (std::size_t row = 0; row < 3; ++row) {
    for (std::size_t column = 0; column < 3; ++column) {
      list.AddImageQuad(texture(), {across[column], down[row]}, {across[column + 1], down[row]}, {across[column + 1], down[row + 1]},
                        {across[column], down[row + 1]}, place(column, row), place(column + 1, row), place(column + 1, row + 1), place(column, row + 1), tint);
    }
  }
}

void Sheet::tiles(ImDrawList& list, Picture picture, ImVec2 from, ImVec2 to, float side, ImU32 tint) const {
  constexpr int kMax = 64;
  if (side <= 0) return;
  const int columns = std::min(static_cast<int>(std::ceil((to.x - from.x) / side)), kMax);
  const int rows = std::min(static_cast<int>(std::ceil((to.y - from.y) / side)), kMax);
  for (int row = 0; row < rows; ++row) {
    for (int column = 0; column < columns; ++column) {
      const ImVec2 at{from.x + side * static_cast<float>(column), from.y + side * static_cast<float>(row)};
      const ImVec2 share{std::min((to.x - at.x) / side, 1.0F), std::min((to.y - at.y) / side, 1.0F)};
      part(list, picture, at, {at.x + side * share.x, at.y + side * share.y}, {0, 0}, share, tint);
    }
  }
}

void Sheet::cover(ImDrawList& list, Picture picture, ImVec2 from, ImVec2 to, ImU32 tint, float shift) const {
  const Region& region = region_of(picture);
  const float own = static_cast<float>(region.width) / static_cast<float>(region.height);
  const float wanted = (to.x - from.x) / std::max(to.y - from.y, 1.0F);
  const ImVec2 share{std::min(wanted / own, 1.0F), std::min(own / wanted, 1.0F)};
  const ImVec2 start{(1 - share.x) / 2 * (1 + shift), (1 - share.y) / 2 * (1 + shift)};
  part(list, picture, from, to, start, {start.x + share.x, start.y + share.y}, tint);
}

void Sheet::coat(ImDrawList& list, ImDrawCallback painter, Picture form, shaders::CoatQuad quad) const {
  if (texture_ == nullptr || painter == nullptr) return;
  const ImVec2 from = uv(form, 0, 0);
  const ImVec2 to = uv(form, 1, 1);
  quad.part_from = {from.x, from.y};
  quad.part_to = {to.x, to.y};
  list.PushTexture(texture());
  list.AddCallback(painter, &quad, sizeof(quad));
  list.AddCallback(ImGui::GetPlatformIO().DrawCallback_ResetRenderState, nullptr);
  list.PopTexture();
}

}  // namespace sos::ui::art
