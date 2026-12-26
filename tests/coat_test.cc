// What the coats of Miyuki and of the items are made of.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "check.hh"
#include "game/coat_numbers.hh"
#include "platform/coat_nets.hh"
#include "shaders/shader_math.hh"

using namespace sos::game;

namespace {

constexpr std::array kMaterials{Material::kSolid, Material::kGlass, Material::kMetal, Material::kVelvet, Material::kNeon, Material::kHologram, Material::kSmoke, Material::kMesh};

// A ball of 40 by 40 points in a coat: everything the shader answers.
struct Sample {
  std::vector<float> numbers;
  double cover = 0;  // in the middle of the ball
  float glow = 0;
};

Sample sample_of(Material material, sos::shaders::float3 color, float strength, float time = 1) {
  constexpr int kSide = 40;
  Sample sample;
  int inside = 0;
  for (int i = 0; i < kSide * kSide; ++i) {
    const float x = (static_cast<float>(i % kSide) + 0.5F) / kSide * 2 - 1;
    const float y = 1 - (static_cast<float>(i / kSide) + 0.5F) / kSide * 2;
    const float rest = 1 - x * x - y * y;
    if (rest <= 0) continue;
    const sos::shaders::float3 normal{x, y, std::sqrt(rest)};
    const sos::shaders::CoatLook look = sos::shaders::coat_look(static_cast<int>(material), color, strength, {normal, {0, 0, 1}, normal, 2.0F / kSide, i % 5 == 0 ? 1.0F : 0.0F, time});
    const sos::shaders::float3 screen = sos::shaders::coat_screen(look.color);
    sample.numbers.insert(sample.numbers.end(), {screen.x * look.opacity, screen.y * look.opacity, screen.z * look.opacity, look.opacity});
    sample.glow = std::max(sample.glow, look.glow);
    if (rest > 0.5F) {
      sample.cover += static_cast<double>(look.opacity);
      ++inside;
    }
  }
  sample.cover /= inside;
  return sample;
}

// The usual difference between two points of two samples.
double distance(const Sample& a, const Sample& b) {
  double sum = 0;
  for (std::size_t i = 0; i < a.numbers.size(); ++i) sum += static_cast<double>(std::abs(a.numbers[i] - b.numbers[i]));
  return sum / static_cast<double>(a.numbers.size());
}

constexpr sos::shaders::float3 kBlue{0.03F, 0.13F, 0.75F};
constexpr sos::shaders::float3 kRed{0.75F, 0.13F, 0.03F};

void every_material_is_its_own() {
  for (const Material material : kMaterials) {
    const Sample usual = sample_of(material, kBlue, 0.6F);
    CHECK(std::ranges::all_of(usual.numbers, [](float number) { return std::isfinite(number) && number >= 0 && number <= 1; }));
    for (const Material second : kMaterials) CHECK(second == material || distance(usual, sample_of(second, kBlue, 0.6F)) > 0.05);
    CHECK(distance(usual, sample_of(material, kRed, 0.6F)) > 0.03);
    CHECK(distance(sample_of(material, kBlue, 0.1F), sample_of(material, kBlue, 1)) > 0.02);
    for (const float strength : {0.0F, 1.0F}) {
      CHECK(std::ranges::all_of(sample_of(material, {0, 0, 0}, strength, 5000).numbers, [](float number) { return std::isfinite(number); }));
    }
  }
}

// Nothing is of one even colour, one looks through some of them, and some live.
void a_material_is_more_than_paint() {
  for (const Material material : kMaterials) {
    const Sample sample = sample_of(material, kBlue, 0.6F);
    float least = 1;
    float most = 0;
    for (std::size_t i = 2; i < sample.numbers.size(); i += 4) {
      least = std::min(least, sample.numbers[i]);
      most = std::max(most, sample.numbers[i]);
    }
    CHECK(most - least > 0.25F);
    const bool clear = material == Material::kGlass || material == Material::kHologram || material == Material::kSmoke || material == Material::kMesh;
    CHECK(clear == (sample.cover < 0.65));
    const bool alive = material == Material::kNeon || material == Material::kHologram || material == Material::kSmoke || material == Material::kMesh;
    CHECK(alive == (distance(sample, sample_of(material, kBlue, 0.6F, 2.3F)) > 0.004));
    CHECK((material == Material::kNeon) == (sample.glow > 0));
  }
  CHECK(distance(sample_of(Material::kNone, kBlue, 1), sample_of(Material::kNone, kRed, 0)) == 0);
}

// The shader takes the numbers apart in the same way.
void a_choice_gets_to_the_shader() {
  const auto material = [](float number) { return static_cast<Material>(static_cast<int>(number)); };
  const auto strength = [](float number) { return (number - std::floor(number)) * 2; };
  for (const std::uint32_t color : {0x000000U, 0x000001U, 0x3060E0U, 0xFFFFFEU, 0xFFFFFFU}) {
    for (const Material kind : kMaterials) {
      for (const float force : {0.0F, 0.35F, 1.0F}) {
        const Coats coats{.hidden = {.material = kind, .own_color = false, .color = color, .strength = force}, .visible = {.material = Material::kGlass, .own_color = true, .color = 0, .strength = 1 - force}};
        const Numbers numbers = numbers_of(coats, 0x123456);
        CHECK(static_cast<std::uint32_t>(numbers.z) == color && static_cast<std::uint32_t>(numbers.x) == 0x123456U);
        CHECK(material(numbers.w) == kind && material(numbers.y) == Material::kGlass);
        CHECK(std::abs(strength(numbers.w) - force) < 0.001F && std::abs(strength(numbers.y) - (1 - force)) < 0.001F);
      }
    }
  }
  CHECK(color_of({1, 0, 0}) == 0xFF0000 && color_of({5, 5, 5}) == 0xFFFFFF && color_of({}) == 0);
}

// Things wear a coat from the beginning, furniture and machines do not, and what is no thing cannot wear one.
void the_first_wardrobe() {
  const Wardrobe worn = default_wardrobe();
  const auto has = [&](Thing thing) { return worn[static_cast<std::size_t>(thing)]; };
  CHECK(has(Thing::kMedkit) && has(Thing::kCrowbar) && has(Thing::kOfferingFirst));
  CHECK(!has(Thing::kLocker) && !has(Thing::kGhost) && !has(Thing::kCircle));
}

// Some levels have classes of their own for what is the same thing.
void a_thing_may_have_two_names() {
  CHECK(thing_of("Monster_NBC_C") == Thing::kGhost && thing_of("Monster_NBC_FinalBoss_C") == Thing::kGhost);
  CHECK(thing_of("Monster_NBC_FakeClone_C") == Thing::kClone);
  CHECK(thing_of("BP_StunBulletPickUp_C") == Thing::kBullets && thing_of("BP_StunBulletPickUpInfinite_C") == Thing::kBullets);
  CHECK(!thing_of("BP_GhostHearthTP_C") && !thing_of("StaticMeshActor") && !thing_of(""));
}

// The lists of triangles that show a body as a mesh. A wrong number in them would make the graphics card read past the end.
void the_nets_fit_their_models() {
  const sos::platform::CoatNets all = sos::platform::nets_of_game();
  CHECK(all.nets.size() >= 60 && !all.corners.empty());
  const auto fits = [&](const sos::platform::CoatNet::Range& range) { return range.count % 3 == 0 && range.first <= all.corners.size() && range.count <= all.corners.size() - range.first; };
  bool ranges_fit = true;
  bool parts_fit = true;
  bool coarse_is_smaller = true;
  bool unique = true;
  bool ghost = false;
  std::uint32_t highest = 0;
  for (std::size_t i = 0; i < all.nets.size(); ++i) {
    const auto& net = all.nets[i];
    ranges_fit = ranges_fit && fits(net.fine) && fits(net.coarse);  // empty ones: what is inside of her face
    parts_fit = parts_fit && net.count % 3 == 0 && net.count <= net.all_corners && net.first <= net.all_corners - net.count;
    coarse_is_smaller = coarse_is_smaller && net.coarse.count <= net.fine.count && net.fine.count <= net.count;
    ghost = ghost || net.wearer == sos::platform::CoatWearer::kGhost;
    // The buffers of the engine are up to 15 bytes longer than the model needs: no other model may look the same then.
    constexpr std::uint32_t kLonger = 8;
    for (std::size_t other = 0; other < i; ++other) {
      const auto& same = all.nets[other];
      const std::uint32_t apart = std::max(net.all_corners, same.all_corners) - std::min(net.all_corners, same.all_corners);
      unique = unique && (net.first != same.first || net.count != same.count || apart >= kLonger);
    }
  }
  for (const std::uint32_t corner : all.corners) highest = std::max(highest, corner);
  CHECK(ranges_fit);
  CHECK(parts_fit);
  CHECK(coarse_is_smaller);
  CHECK(unique);
  CHECK(ghost);
  CHECK(highest < 75000);  // her most detailed model has 74368 vertices
}

}  // namespace

void test_coats() {
  the_nets_fit_their_models();
  every_material_is_its_own();
  a_material_is_more_than_paint();
  a_choice_gets_to_the_shader();
  the_first_wardrobe();
  a_thing_may_have_two_names();
}
