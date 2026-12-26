#pragma once
#include <cstddef>
#include <vector>

#include "engine/object.hh"
#include "radar/building.hh"

namespace sos::game {

// Collects the static meshes the level is built of. There are about ten thousand, so they are read in portions.
// Game thread only.
class BuildingReader {
 public:
  void start(engine::Address world);
  // true: everything has been read.
  bool step();
  [[nodiscard]] std::vector<radar::Piece> take() { return std::move(pieces_); }

 private:
  std::vector<engine::Handle> actors_;
  std::size_t next_ = 0;
  std::vector<radar::Piece> pieces_;
};

}  // namespace sos::game
