#pragma once
#include <optional>

#include "game/things.hh"
#include "ui/skin.hh"

namespace sos::ui {

// The picture of a thing as it looks in the game. Miyuki, the hearts and the code on a wall have none.
[[nodiscard]] std::optional<art::Picture> picture_of(game::Thing thing);
// The same for one object: every picture of the puzzle has a canvas of its own.
[[nodiscard]] std::optional<art::Picture> picture_of(const game::Object& object);
[[nodiscard]] i18n::Text name_of(const game::Object& object);
// Its own colour. Miyuki has the one of her eyes, what is used up and the wrong pictures have a dull one.
[[nodiscard]] ImU32 tint_of(const Skin& skin, game::Thing thing);
[[nodiscard]] ImU32 tint_of(const Skin& skin, const game::Object& object);
[[nodiscard]] inline bool is_right_picture(const game::Object& object) { return object.thing == game::Thing::kPicture && object.detail == 1; }
// The picture in a square. `lit` goes from 0, only its shadow, to 1.
void draw_thing(const Skin& skin, ImDrawList& draw, art::Picture picture, ImVec2 center, float half, float lit, float alpha = 1);
// The same on a dark coin, for marks on the map and in the game. The shape of the coin tells the group: goals are on
// diamonds, supplies on circles, places on squares, dangers on triangles.
void draw_coin(const Skin& skin, ImDrawList& draw, art::Picture picture, game::Group group, ImVec2 center, float radius, ImU32 rim, float alpha);
// Makes the letters of the signs of this size without drawing them.
void prepare_signs(const Skin& skin, float size);
// The mark of an object: its picture on a coin, a plain shape where there is no room for one, or a tick if it is used up.
void draw_sign(const Skin& skin, ImDrawList& draw, const game::Object& object, ImVec2 at, float size, float alpha);
// The same at the beginning of a line of text.
void draw_line_sign(const Skin& skin, ImDrawList& draw, const game::Object& object, ImVec2 at, float alpha);
// A picture of the puzzle in its frame; the right one shines and has a tick. `half` is half of its width.
void draw_painting(const Skin& skin, ImDrawList& draw, const game::Object& object, ImVec2 at, float half, float alpha);

}  // namespace sos::ui
