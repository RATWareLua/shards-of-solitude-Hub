#include "radar/body_box.hh"

#include <algorithm>
#include <limits>

namespace sos::radar {

std::optional<ScreenBox> box_around(const game::SightFrame& frame, const Projection& project) {
  constexpr double kNearest = 12;  // units before the camera; what is closer has no place on the screen
  constexpr double kClosest = 30;  // nearer to the camera the thickness of a limb does not grow any more
  constexpr float kNothing = std::numeric_limits<float>::max();
  if (!frame.ghost) return std::nullopt;
  ScreenBox box{kNothing, kNothing, -kNothing, -kNothing};
  const auto cover = [&](const Projected& at, float wide, float high) {
    box = {std::min(box.left, at.x - wide), std::min(box.top, at.y - high), std::max(box.right, at.x + wide), std::max(box.bottom, at.y + high)};
  };
  for (std::size_t i = 0; i < game::kBones; ++i) {
    const game::Point& bone = frame.body[i];
    const Projected at = project(bone);
    if (at.depth >= kNearest) {
      const Projection::Extent size = project.extent(game::kBoneList[i].radius, std::max(at.depth, kClosest));
      cover(at, size.x, size.y);
    }
    // A limb that goes past the camera ends where it crosses the plane of the screen.
    const game::Point& joint = frame.body[static_cast<std::size_t>(game::kBoneList[i].parent)];
    const double before = project(joint).depth;
    if ((at.depth >= kNearest) == (before >= kNearest)) continue;
    const double share = (kNearest - at.depth) / (before - at.depth);
    cover(project({bone.x + (joint.x - bone.x) * share, bone.y + (joint.y - bone.y) * share, bone.z + (joint.z - bone.z) * share}), 0, 0);
  }
  if (box.left > box.right) return std::nullopt;
  return box;
}

}  // namespace sos::radar
