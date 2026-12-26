#pragma once
#include <windows.h>  // ix-lint: allow osapi — a private header of the platform layer, only its .cc files include it

#include <d3d12.h>
#include <wrl/client.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <span>

// The pipelines the game makes for the materials of the coats, and the ones the hub draws with instead of them.
namespace sos::platform {

enum class CoatPart : std::uint32_t {
  kNone,
  kBody,  // the body in both coats
  kOpen,  // where it is in the open
  kShow,  // the finished layer on the picture of the game
};

using ShaderDigest = std::array<std::uint8_t, 16>;  // of a compiled shader, it is in its header
// The pixel shaders by which the two materials are recognised. The layer is recognised by a way of mixing that nothing in
// the game uses: the picture under it is only made darker.
struct CoatSigns {
  ShaderDigest body;
  ShaderDigest open;
};
[[nodiscard]] CoatSigns signs_of_game();

// Which of the two coats of a body a pipeline draws.
enum class CoatSide : std::uint8_t { kBoth, kOpen, kHidden };
inline constexpr std::size_t kCoatSides = 3;

struct CoatPipeline {
  CoatPart part = CoatPart::kNone;
  std::array<ID3D12PipelineState*, kCoatSides> own{};  // nullptr: the graphics card could not make it

  // Only bodies have more than one.
  [[nodiscard]] ID3D12PipelineState* of(CoatSide side) const { return own[part == CoatPart::kBody ? static_cast<std::size_t>(side) : 0]; }
};

class CoatPipelines {
 public:
  explicit CoatPipelines(const CoatSigns& signs) : signs_(signs) {}

  // The game has made a pipeline out of this description. Any thread.
  void watch(std::span<const std::byte> description, ID3D12PipelineState* made);
  // nullptr: this one has nothing to do with the coats. Any thread; almost always only one look into a table. A pipeline of
  // a hub that was loaded before is found too: what it was made of is kept in it.
  [[nodiscard]] const CoatPipeline* find(ID3D12PipelineState* pipeline);
  // The graphics card the game draws with; nullptr until the first pipeline of the coats.
  [[nodiscard]] ID3D12Device* device() const { return device_.load(std::memory_order_acquire); }

 private:
  static constexpr std::size_t kMost = 64;
  static constexpr std::size_t kOthers = 4096;
  struct Entry {
    std::atomic<ID3D12PipelineState*> game = nullptr;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> kept;  // so that its address is not given to another one
    std::array<Microsoft::WRL::ComPtr<ID3D12PipelineState>, kCoatSides> own;
    CoatPipeline coat;
  };

  [[nodiscard]] std::atomic<ID3D12PipelineState*>& other(ID3D12PipelineState* pipeline);
  [[nodiscard]] const CoatPipeline* known(ID3D12PipelineState* pipeline) const;
  const CoatPipeline* add(ID3D12PipelineState* pipeline, std::span<const std::byte> recipe);

  CoatSigns signs_;
  std::array<Entry, kMost> entries_;
  std::atomic<std::size_t> count_ = 0;
  std::array<std::atomic<ID3D12PipelineState*>, kOthers> others_{};
  std::atomic<ID3D12Device*> device_ = nullptr;
  Microsoft::WRL::ComPtr<ID3D12Device> kept_device_;
  std::mutex adding_;
};

// What a pipeline is made of, as far as the coats need it.
struct PipelineParts {
  ID3D12RootSignature* root = nullptr;
  D3D12_SHADER_BYTECODE vertex{};
  D3D12_SHADER_BYTECODE pixel{};
  D3D12_INPUT_LAYOUT_DESC input{};
  D3D12_PRIMITIVE_TOPOLOGY_TYPE topology = D3D12_PRIMITIVE_TOPOLOGY_TYPE_UNDEFINED;
  D3D12_INDEX_BUFFER_STRIP_CUT_VALUE strip = D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_DISABLED;
  D3D12_BLEND_DESC blend{};
  D3D12_RT_FORMAT_ARRAY colors{};
  DXGI_FORMAT depth = DXGI_FORMAT_UNKNOWN;
};
// Reads the description made of parts (ID3D12Device2::CreatePipelineState). A part that is newer than this code ends it.
[[nodiscard]] PipelineParts take_apart(std::span<const std::byte> description);

}  // namespace sos::platform
