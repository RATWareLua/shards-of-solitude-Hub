#pragma once
#include <optional>

// The bodies in coats are drawn into a layer of the hub and not into the scene: with its own depth, so that the nearest side
// of a body is seen through walls too, and with colours that neither the light of the level nor the camera changes. The
// layer lies over the picture of the game and under its interface.
//
// The game itself draws the meshes. While it uses a pipeline of the coats (coat_pipelines.hh), the hub puts its own
// pipeline and its own targets in the place of those of the game. Then the canvas of the game draws a small texture over
// the whole screen, and what stands behind this texture is the layer.
namespace sos::platform {

struct LayerSize {
  int width = 0;
  int height = 0;
  friend bool operator==(const LayerSize&, const LayerSize&) = default;
};

// A texture of the game with exactly this size shows the layer, from the moment it is made.
inline constexpr LayerSize kLayerKey{61, 7};

// The size in which the game draws the bodies, when there is no layer of this size. Any thread.
[[nodiscard]] std::optional<LayerSize> coat_layer_wanted() noexcept;
[[nodiscard]] bool has_coat_layer() noexcept;
// Textures of the key size that were made before show the layer of before: they have to be made again.
[[nodiscard]] bool make_coat_layer(LayerSize size);

// Which of the coats show the body as a mesh. Such a coat is drawn with the bigger triangles of coat_nets.hh.
struct MeshCoats {
  bool open = false;
  bool hidden = false;
  bool distant = false;  // the body is so far away that only the biggest triangles can be told apart
  friend bool operator==(const MeshCoats&, const MeshCoats&) = default;
};
// Any thread, for the frames that are drawn from now on.
void show_as_mesh(MeshCoats ghost, MeshCoats items) noexcept;

}  // namespace sos::platform
