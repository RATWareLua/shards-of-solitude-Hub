#pragma once
#include <algorithm>
#include <chrono>
#include <fstream>
#include <span>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "radar/door_leaf.hh"
#include "radar/doorways.hh"
#include "radar/navigator.hh"
#include "radar/photos.hh"
#include "sample_view.hh"

// A real level for the preview, written down from the memory of the game. Every line is one of
//   P x y z x y z ...            a polygon of the navigation mesh
//   L polygon edge from to target   a passage between two of them
//   O class x y z yaw            an object
//   D lock, then place, yaw and scale of the doorway and of its leaf, origin and extent of the leaf   a door; an object after it is the same door
// Next to it may lie meshes.txt with the pieces of the building: name, class, attached, place, rotation, scale, origin, extent.
class LevelFile {
 public:
  explicit LevelFile(const std::string& file) {
    std::ifstream input(file);
    std::string line;
    while (std::getline(input, line)) read(line);  // bound: the length of the file
    std::ifstream meshes(file.substr(0, file.find_last_of("/\\") + 1) + "meshes.txt");
    while (std::getline(meshes, line)) {  // bound: the length of the file
      std::istringstream words(line);
      std::string name;
      std::string type;
      int attached = 0;
      sos::radar::Placement at;
      words >> name >> type >> attached >> at.at.x >> at.at.y >> at.at.z >> at.pitch >> at.yaw >> at.roll >> at.scale.x >> at.scale.y >> at.scale.z >>
          at.origin.x >> at.origin.y >> at.origin.z >> at.extent.x >> at.extent.y >> at.extent.z;
      pieces_.push_back(sos::radar::piece_of(name, at));
    }
  }
  [[nodiscard]] bool empty() const { return mesh_.polygons.empty(); }

  [[nodiscard]] sos::ui::View view(sos::ui::View view) const {
    using namespace sos;
    std::vector<game::Point> landmarks;
    for (const game::Object& object : objects_) landmarks.push_back(object.at);
    view.state.objects = objects_;
    view.state.doors = doors_;
    view.state.player.at = player_;
    view.state.player.yaw = 60;
    for (const game::Object& object : objects_) {
      if (object.thing == game::Thing::kGhost) view.state.ghost.at = object.at;
    }
    const auto plan = std::make_shared<const radar::LevelPlan>(radar::make_plan(mesh_, landmarks, pieces_, doors_));
    view.plan = plan;
    view.floors = std::make_shared<const std::vector<radar::FloorMap>>(radar::paint_level(*plan, {}));
    view.routes.clear();
    return view;
  }

  [[nodiscard]] std::vector<sos::game::Barrier> barriers() const { return sos::radar::Doorways(mesh_).find(player_, doors_, objects_); }

  // As the hub finds them, only that the preview waits for the search.
  [[nodiscard]] std::vector<sos::radar::Route> routes_from(const sos::game::Point& player, std::span<const sos::radar::Navigator::Goal> goals) const {
    const auto grid = std::make_shared<const sos::radar::PathGrid>(mesh_);
    sos::radar::Navigator navigator;
    for (int i = 0; i < 100; ++i) {
      (void)navigator.step({.grid = grid, .player = player, .goals = goals, .doors = doors_}, {});
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return navigator.routes();
  }

 private:
  void read(const std::string& line) {
    using namespace sos;
    std::istringstream words(line);
    char kind = 0;
    words >> kind;
    if (kind == 'P') {
      radar::NavMesh::Polygon polygon;
      game::Point at;
      while (polygon.count < static_cast<int>(radar::NavMesh::kMaxCorners) && words >> at.x >> at.y >> at.z) polygon.corners[static_cast<std::size_t>(polygon.count++)] = at;
      mesh_.polygons.push_back(polygon);
    } else if (kind == 'L') {
      radar::NavMesh::Passage passage;
      words >> passage.polygon >> passage.edge >> passage.from >> passage.to >> passage.target;
      mesh_.passages.push_back(passage);
    } else if (kind == 'D') {
      int lock = 0;
      radar::Placement doorway;
      radar::Placement leaf;
      words >> lock;
      for (radar::Placement* part : {&doorway, &leaf}) words >> part->at.x >> part->at.y >> part->at.z >> part->yaw >> part->scale.x >> part->scale.y >> part->scale.z;
      words >> leaf.origin.x >> leaf.origin.y >> leaf.origin.z >> leaf.extent.x >> leaf.extent.y >> leaf.extent.z;
      game::Door door = radar::door_of(doorway, leaf);
      door.lock = static_cast<game::Lock>(lock);
      constexpr std::uint64_t kNoObject = 10'000;
      door.id = door.lock == game::Lock::kKey ? objects_.size() + 1 : kNoObject + doors_.size();
      doors_.push_back(door);
    } else if (kind == 'O') {
      std::string name;
      game::Point at;
      double yaw = 0;
      words >> name >> at.x >> at.y >> at.z >> yaw;
      if (name == "BP_FirstPersonCharacter_C") player_ = at;
      const auto info = std::ranges::find(game::kThingList, std::string_view(name), &game::ThingInfo::class_name);
      if (info != game::kThingList.end()) {
        const auto same = static_cast<int>(std::ranges::count(objects_, info->thing, &game::Object::thing));
        const bool picture = info->thing == game::Thing::kPicture;
        constexpr int kRight = 4;  // of the five pictures only one is correct
        objects_.push_back({objects_.size() + 1, info->thing, at, picture && same == 2, same == (picture ? kRight : 0) ? 1 : 0, picture ? same + 1 : 0});
      }
    }
  }

  sos::radar::NavMesh mesh_;
  std::vector<sos::radar::Piece> pieces_;
  std::vector<sos::game::Object> objects_;
  std::vector<sos::game::Door> doors_;
  sos::game::Point player_;
};
