#include "platform/coat_pipelines.hh"

#include <algorithm>
#include <cstring>
#include <format>
#include <string_view>
#include <vector>

#include "platform/coat_layer_hooks.hh"
#include "platform/log.hh"
#include "shaders/compiled.hh"

namespace sos::platform {
namespace {

using Microsoft::WRL::ComPtr;
using PartType = D3D12_PIPELINE_STATE_SUBOBJECT_TYPE;

// {5B0C2D3E-71A4-4C0B-9A55-6E1D3F80C2A1}: what a pipeline of the game was made of. {…A2}: its root signature.
constexpr GUID kRecipeKey{0x5b0c2d3e, 0x71a4, 0x4c0b, {0x9a, 0x55, 0x6e, 0x1d, 0x3f, 0x80, 0xc2, 0xa1}};
constexpr GUID kRootKey{0x5b0c2d3e, 0x71a4, 0x4c0b, {0x9a, 0x55, 0x6e, 0x1d, 0x3f, 0x80, 0xc2, 0xa2}};

// Kept inside the pipeline: this, the inputs, the vertex shader.
struct Recipe {
  std::uint32_t version = kVersion;
  CoatPart part = CoatPart::kNone;
  D3D12_PRIMITIVE_TOPOLOGY_TYPE topology = D3D12_PRIMITIVE_TOPOLOGY_TYPE_UNDEFINED;
  D3D12_INDEX_BUFFER_STRIP_CUT_VALUE strip = D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_DISABLED;
  DXGI_FORMAT color = DXGI_FORMAT_UNKNOWN;
  DXGI_FORMAT depth = DXGI_FORMAT_UNKNOWN;
  std::uint32_t inputs = 0;
  std::uint32_t vertex_size = 0;

  static constexpr std::uint32_t kVersion = 1;
};
struct StoredInput {
  char name[28]{};
  UINT index = 0;
  DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
  UINT slot = 0;
  UINT offset = 0;
  D3D12_INPUT_CLASSIFICATION kind = D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA;
  UINT step = 0;
};
constexpr UINT kMostInputs = D3D12_IA_VERTEX_INPUT_STRUCTURE_ELEMENT_COUNT;

// Sizes of the parts without their type and the padding.
struct PartShape {
  std::size_t size = 0;
  std::size_t alignment = 0;
};
template <typename T>
constexpr PartShape shape_of_type{sizeof(T), alignof(T)};

PartShape shape_of(PartType type) {
  switch (type) {
    case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_ROOT_SIGNATURE: return shape_of_type<ID3D12RootSignature*>;
    case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_VS:
    case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_PS:
    case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DS:
    case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_HS:
    case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_GS:
    case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_CS:
    case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_AS:
    case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_MS: return shape_of_type<D3D12_SHADER_BYTECODE>;
    case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_STREAM_OUTPUT: return shape_of_type<D3D12_STREAM_OUTPUT_DESC>;
    case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_BLEND: return shape_of_type<D3D12_BLEND_DESC>;
    case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_SAMPLE_MASK:
    case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_NODE_MASK: return shape_of_type<UINT>;
    case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_RASTERIZER: return shape_of_type<D3D12_RASTERIZER_DESC>;
    case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DEPTH_STENCIL: return shape_of_type<D3D12_DEPTH_STENCIL_DESC>;
    case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DEPTH_STENCIL1: return shape_of_type<D3D12_DEPTH_STENCIL_DESC1>;
    case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_INPUT_LAYOUT: return shape_of_type<D3D12_INPUT_LAYOUT_DESC>;
    case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_IB_STRIP_CUT_VALUE: return shape_of_type<D3D12_INDEX_BUFFER_STRIP_CUT_VALUE>;
    case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_PRIMITIVE_TOPOLOGY: return shape_of_type<D3D12_PRIMITIVE_TOPOLOGY_TYPE>;
    case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_RENDER_TARGET_FORMATS: return shape_of_type<D3D12_RT_FORMAT_ARRAY>;
    case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DEPTH_STENCIL_FORMAT: return shape_of_type<DXGI_FORMAT>;
    case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_SAMPLE_DESC: return shape_of_type<DXGI_SAMPLE_DESC>;
    case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_CACHED_PSO: return shape_of_type<D3D12_CACHED_PIPELINE_STATE>;
    case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_FLAGS: return shape_of_type<D3D12_PIPELINE_STATE_FLAGS>;
    case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_VIEW_INSTANCING: return shape_of_type<D3D12_VIEW_INSTANCING_DESC>;
    default: return {};  // newer than this code: the rest of the description cannot be read
  }
}

constexpr std::size_t up_to(std::size_t value, std::size_t alignment) { return (value + alignment - 1) / alignment * alignment; }

bool is_made_with(const D3D12_SHADER_BYTECODE& shader, const ShaderDigest& digest) {
  constexpr std::size_t kDigestAt = 4;
  return shader.pShaderBytecode != nullptr && shader.BytecodeLength > kDigestAt + digest.size() &&
         std::memcmp(static_cast<const std::byte*>(shader.pShaderBytecode) + kDigestAt, digest.data(), digest.size()) == 0;
}

bool only_darkens(const PipelineParts& parts) {
  const D3D12_RENDER_TARGET_BLEND_DESC& blend = parts.blend.RenderTarget[0];
  return parts.colors.NumRenderTargets == 1 && blend.BlendEnable != FALSE && blend.SrcBlend == D3D12_BLEND_ZERO && blend.DestBlend == D3D12_BLEND_INV_SRC_ALPHA &&
         blend.BlendOp == D3D12_BLEND_OP_ADD;
}

CoatPart part_of(const PipelineParts& parts, const CoatSigns& signs) {
  if (is_made_with(parts.pixel, signs.body)) return CoatPart::kBody;
  if (is_made_with(parts.pixel, signs.open)) return CoatPart::kOpen;
  return only_darkens(parts) ? CoatPart::kShow : CoatPart::kNone;
}

template <typename T>
void append(std::vector<std::byte>& bytes, const T* values, std::size_t count) {
  const auto* const first = reinterpret_cast<const std::byte*>(values);
  bytes.insert(bytes.end(), first, first + sizeof(T) * count);
}

// Empty: it has something the coats do not know.
std::vector<std::byte> recipe_of(const PipelineParts& parts, CoatPart part) {
  if (parts.root == nullptr || parts.vertex.pShaderBytecode == nullptr || parts.input.NumElements > kMostInputs) return {};
  std::array<StoredInput, kMostInputs> inputs{};
  for (UINT i = 0; i < parts.input.NumElements; ++i) {
    const D3D12_INPUT_ELEMENT_DESC& input = parts.input.pInputElementDescs[i];
    const std::string_view name = input.SemanticName;
    if (name.size() >= sizeof(StoredInput::name)) return {};
    inputs[i] = {.index = input.SemanticIndex, .format = input.Format, .slot = input.InputSlot, .offset = input.AlignedByteOffset, .kind = input.InputSlotClass, .step = input.InstanceDataStepRate};
    std::ranges::copy(name, inputs[i].name);
  }
  const Recipe recipe{.part = part,
                      .topology = parts.topology,
                      .strip = parts.strip,
                      .color = parts.colors.RTFormats[0],
                      .depth = parts.depth,
                      .inputs = parts.input.NumElements,
                      .vertex_size = static_cast<std::uint32_t>(parts.vertex.BytecodeLength)};
  std::vector<std::byte> bytes;
  append(bytes, &recipe, 1);
  append(bytes, inputs.data(), recipe.inputs);
  append(bytes, static_cast<const std::byte*>(parts.vertex.pShaderBytecode), recipe.vertex_size);
  return bytes;
}

bool knows_triangles(ID3D12Device* device) {
  D3D12_FEATURE_DATA_D3D12_OPTIONS3 options{};
  return SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS3, &options, sizeof(options))) && options.BarycentricsSupported != FALSE;
}

void describe_body(D3D12_GRAPHICS_PIPELINE_STATE_DESC& desc, bool wire, CoatSide side) {
  desc.PS = wire ? D3D12_SHADER_BYTECODE{shaders::kCoatBodyWire, sizeof(shaders::kCoatBodyWire)} : D3D12_SHADER_BYTECODE{shaders::kCoatBody, sizeof(shaders::kCoatBody)};
  desc.NumRenderTargets = kCoatSlices - 1;
  std::fill_n(desc.RTVFormats, desc.NumRenderTargets, kCoatFormat);
  desc.DSVFormat = kCoatDepthFormat;
  desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;  // of its own depth: the nearest side of the body is seen
  if (side == CoatSide::kBoth) return;
  // The other coat comes from another draw. In the notes both have a glow of their own: red for the open, green for the hidden one.
  constexpr int kShift = D3D12_COLOR_WRITE_ENABLE_BLUE | D3D12_COLOR_WRITE_ENABLE_ALPHA;
  const bool open = side == CoatSide::kOpen;
  desc.BlendState.IndependentBlendEnable = TRUE;
  desc.BlendState.RenderTarget[open ? 1 : 0].RenderTargetWriteMask = 0;
  desc.BlendState.RenderTarget[2].RenderTargetWriteMask = static_cast<UINT8>(kShift | (open ? D3D12_COLOR_WRITE_ENABLE_RED : D3D12_COLOR_WRITE_ENABLE_GREEN));
}

void describe_open(D3D12_GRAPHICS_PIPELINE_STATE_DESC& desc, DXGI_FORMAT depth) {
  desc.PS = {shaders::kCoatOpen, sizeof(shaders::kCoatOpen)};
  desc.NumRenderTargets = 1;
  desc.RTVFormats[0] = kCoatFormat;
  desc.DSVFormat = depth;
}

void describe_show(D3D12_GRAPHICS_PIPELINE_STATE_DESC& desc, const Recipe& recipe) {
  desc.PS = {shaders::kCoatShow, sizeof(shaders::kCoatShow)};
  desc.BlendState.RenderTarget[0].BlendEnable = TRUE;
  desc.BlendState.RenderTarget[0].DestBlend = desc.BlendState.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
  desc.NumRenderTargets = 1;
  desc.RTVFormats[0] = recipe.color;
  desc.DSVFormat = recipe.depth;
  desc.DepthStencilState = {};
}

ComPtr<ID3D12PipelineState> build(ID3D12Device* device, ID3D12RootSignature* root, std::span<const std::byte> bytes, CoatSide side, CoatPart& part) {
  Recipe recipe;
  if (bytes.size() < sizeof(recipe)) return {};
  std::memcpy(&recipe, bytes.data(), sizeof(recipe));
  if (recipe.version != Recipe::kVersion || recipe.inputs > kMostInputs || bytes.size() != sizeof(recipe) + recipe.inputs * sizeof(StoredInput) + recipe.vertex_size) return {};
  part = recipe.part;
  std::array<StoredInput, kMostInputs> stored{};
  std::memcpy(stored.data(), bytes.data() + sizeof(recipe), recipe.inputs * sizeof(StoredInput));
  std::array<D3D12_INPUT_ELEMENT_DESC, kMostInputs> inputs{};
  std::ranges::transform(stored, inputs.begin(), [](const StoredInput& input) { return D3D12_INPUT_ELEMENT_DESC{input.name, input.index, input.format, input.slot, input.offset, input.kind, input.step}; });

  D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
  desc.pRootSignature = root;
  desc.VS = {bytes.data() + bytes.size() - recipe.vertex_size, recipe.vertex_size};
  desc.InputLayout = {inputs.data(), recipe.inputs};
  desc.PrimitiveTopologyType = recipe.topology;
  desc.IBStripCutValue = recipe.strip;
  desc.SampleMask = UINT_MAX;
  desc.SampleDesc.Count = 1;
  desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
  desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
  desc.RasterizerState.DepthClipEnable = TRUE;
  desc.DepthStencilState.DepthEnable = TRUE;
  desc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_GREATER_EQUAL;  // in this engine the near end of the depth is 1
  for (D3D12_RENDER_TARGET_BLEND_DESC& target : desc.BlendState.RenderTarget) {
    target = {FALSE, FALSE, D3D12_BLEND_ONE, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD, D3D12_BLEND_ONE, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD, D3D12_LOGIC_OP_NOOP, D3D12_COLOR_WRITE_ENABLE_ALL};
  }
  switch (part) {
    case CoatPart::kBody: describe_body(desc, knows_triangles(device), side); break;
    case CoatPart::kOpen: describe_open(desc, recipe.depth); break;
    case CoatPart::kShow: describe_show(desc, recipe); break;
    default: return {};
  }
  ComPtr<ID3D12PipelineState> made;
  const HRESULT result = device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&made));
  if (side == CoatSide::kBoth || FAILED(result)) log(std::format("the coats: pipeline {}.{}: {:#010x}", static_cast<int>(part), static_cast<int>(side), static_cast<unsigned>(result)));
  return made;
}

}  // namespace

CoatSigns signs_of_game() {
  return {.body = {0x38, 0x9c, 0x20, 0x74, 0x59, 0x3a, 0xce, 0x07, 0xec, 0x86, 0x57, 0xcd, 0x2c, 0x0c, 0xc0, 0xf4},   // MI_Unlit_Blend_DS
          .open = {0x9d, 0x63, 0xd4, 0x76, 0x97, 0x5a, 0xab, 0xd5, 0x96, 0x81, 0x36, 0x92, 0x5e, 0x20, 0x4a, 0x3a}};  // MI_Unlit_Blend
}

PipelineParts take_apart(std::span<const std::byte> description) {
  constexpr int kMostParts = 64;
  PipelineParts parts;
  std::size_t at = 0;
  for (int i = 0; i < kMostParts && at + sizeof(PartType) <= description.size(); ++i) {
    PartType type{};
    std::memcpy(&type, description.data() + at, sizeof(type));
    const PartShape shape = shape_of(type);
    if (shape.size == 0) break;
    const std::size_t inner = up_to(at + sizeof(PartType), shape.alignment);
    if (inner + shape.size > description.size()) break;
    const auto read = [&](auto& value) { std::memcpy(&value, description.data() + inner, sizeof(value)); };
    switch (type) {
      case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_ROOT_SIGNATURE: read(parts.root); break;
      case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_VS: read(parts.vertex); break;
      case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_PS: read(parts.pixel); break;
      case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_INPUT_LAYOUT: read(parts.input); break;
      case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_PRIMITIVE_TOPOLOGY: read(parts.topology); break;
      case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_IB_STRIP_CUT_VALUE: read(parts.strip); break;
      case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_BLEND: read(parts.blend); break;
      case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_RENDER_TARGET_FORMATS: read(parts.colors); break;
      case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DEPTH_STENCIL_FORMAT: read(parts.depth); break;
      default: break;
    }
    at = up_to(inner + shape.size, sizeof(void*));
  }
  return parts;
}

std::atomic<ID3D12PipelineState*>& CoatPipelines::other(ID3D12PipelineState* pipeline) {
  constexpr std::uint64_t kSpread = 0x9E3779B97F4A7C15ULL;
  constexpr int kShift = 52;  // the upper 12 bits: kOthers places
  static_assert(kOthers == 1ULL << (64 - kShift));
  return others_[static_cast<std::size_t>(reinterpret_cast<std::uintptr_t>(pipeline) * kSpread >> kShift)];
}

const CoatPipeline* CoatPipelines::known(ID3D12PipelineState* pipeline) const {
  const std::size_t count = count_.load(std::memory_order_acquire);
  for (std::size_t i = 0; i < count; ++i) {
    if (entries_[i].game.load(std::memory_order_relaxed) == pipeline) return &entries_[i].coat;
  }
  return nullptr;
}

const CoatPipeline* CoatPipelines::add(ID3D12PipelineState* pipeline, std::span<const std::byte> recipe) {
  const std::scoped_lock lock(adding_);
  if (const CoatPipeline* const there = known(pipeline)) return there;
  const std::size_t place = count_.load(std::memory_order_relaxed);
  if (place == kMost) return nullptr;
  ComPtr<ID3D12Device> device;
  ComPtr<ID3D12RootSignature> root;
  UINT size = sizeof(ID3D12RootSignature*);
  if (FAILED(pipeline->GetDevice(IID_PPV_ARGS(&device))) || FAILED(pipeline->GetPrivateData(kRootKey, &size, root.GetAddressOf()))) return nullptr;
  Entry& entry = entries_[place];
  for (const CoatSide side : {CoatSide::kBoth, CoatSide::kOpen, CoatSide::kHidden}) {
    const auto i = static_cast<std::size_t>(side);
    entry.own[i] = build(device.Get(), root.Get(), recipe, side, entry.coat.part);
    entry.coat.own[i] = entry.own[i].Get();
    if (entry.coat.part != CoatPart::kBody) break;
  }
  if (entry.coat.part == CoatPart::kNone) return nullptr;
  entry.kept = pipeline;
  entry.game = pipeline;
  if (kept_device_ == nullptr) {
    kept_device_ = device;
    device_.store(device.Get(), std::memory_order_release);
  }
  count_.store(place + 1, std::memory_order_release);
  return &entry.coat;
}

void CoatPipelines::watch(std::span<const std::byte> description, ID3D12PipelineState* made) {
  const PipelineParts parts = take_apart(description);
  const CoatPart part = part_of(parts, signs_);
  if (part == CoatPart::kNone) return;
  std::atomic<ID3D12PipelineState*>& place = other(made);
  if (place == made) place = nullptr;  // the address of one that is gone
  const std::vector<std::byte> recipe = recipe_of(parts, part);
  if (recipe.empty() || FAILED(made->SetPrivateDataInterface(kRootKey, parts.root)) || FAILED(made->SetPrivateData(kRecipeKey, static_cast<UINT>(recipe.size()), recipe.data()))) {
    log("the coats: a pipeline of the game is not like the known ones");
    return;
  }
  add(made, recipe);
}

const CoatPipeline* CoatPipelines::find(ID3D12PipelineState* pipeline) {
  std::atomic<ID3D12PipelineState*>& place = other(pipeline);
  if (pipeline == nullptr || place.load(std::memory_order_relaxed) == pipeline) return nullptr;
  if (const CoatPipeline* const there = known(pipeline)) return there;
  UINT size = 0;
  if (SUCCEEDED(pipeline->GetPrivateData(kRecipeKey, &size, nullptr)) && size > 0) {
    std::vector<std::byte> recipe(size);
    if (SUCCEEDED(pipeline->GetPrivateData(kRecipeKey, &size, recipe.data()))) {
      if (const CoatPipeline* const added = add(pipeline, recipe)) return added;
    }
  }
  place.store(pipeline, std::memory_order_relaxed);
  return nullptr;
}

}  // namespace sos::platform
