// A small stand-in for the game draws a body that is half behind a wall, on the software graphics card of Windows, and the
// hub puts its coats on it.
#include "platform/coat_layer.hh"

#include <dxgi1_4.h>
#include <wrl/client.h>

#include <MinHook.h>

#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <optional>
#include <string_view>

#include "check.hh"
#include "console.hh"
#include "platform/coat_layer_hooks.hh"
#include "platform/system_library.hh"

namespace sos::platform {
void log(std::string_view line) { std::printf("%.*s\n", static_cast<int>(line.size()), line.data()); }
}  // namespace sos::platform

namespace shaders {
#include "compiled/test_body_ps.hh"
#include "compiled/test_body_vs.hh"
#include "compiled/test_canvas_ps.hh"
#include "compiled/test_canvas_vs.hh"
#include "compiled/test_open_ps.hh"
#include "compiled/test_open_vs.hh"
#include "compiled/test_solid_ps.hh"
#include "compiled/test_solid_vs.hh"
}  // namespace shaders

namespace {

using Microsoft::WRL::ComPtr;
using sos::platform::kLayerKey;
using sos::platform::LayerSize;
using sos::platform::MeshCoats;

constexpr UINT kSide = 64;
constexpr DXGI_FORMAT kDepthFormat = DXGI_FORMAT_D32_FLOAT_S8X24_UINT;
constexpr DXGI_FORMAT kColorFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
constexpr UINT kViewSize = 170 * 16;
constexpr UINT kMaterialAt = 4096;
constexpr UINT kBodyAt = 8192;
constexpr UINT kCornersAt = 12288;
constexpr UINT kIndicesAt = 14336;
constexpr UINT kPatchSize = 16384;

#pragma warning(push)
#pragma warning(disable : 4324)  // Direct3D asks for the padding
template <typename T, D3D12_PIPELINE_STATE_SUBOBJECT_TYPE Type>
struct alignas(void*) Part {
  D3D12_PIPELINE_STATE_SUBOBJECT_TYPE type = Type;
  T value{};
};
#pragma warning(pop)

template <std::size_t N>
D3D12_SHADER_BYTECODE code(const unsigned char (&shader)[N]) { return {shader, N}; }

sos::platform::ShaderDigest digest_of(const unsigned char* shader) {
  sos::platform::ShaderDigest digest{};
  std::memcpy(digest.data(), shader + 4, digest.size());
  return digest;
}
sos::platform::CoatSigns test_signs() { return {.body = digest_of(shaders::kGame_body_ps), .open = digest_of(shaders::kGame_open_ps)}; }

// Everything here is a square of two triangles. As a net each of them stands alone: on the middle row the first one covers
// the left half of the square and the second one the right half.
constexpr std::array<std::uint16_t, 6> kSquare{0, 1, 2, 3, 4, 5};
constexpr UINT kIndexBytes = 16;  // the engine rounds its buffers up, and so the view is longer than the square
constexpr std::array<sos::platform::CoatNet, 1> kTestNets{{{6, 0, 6, sos::platform::CoatWearer::kGhost, {3, 3}, {6, 3}}}};
sos::platform::CoatNets test_nets() { return {.nets = kTestNets, .corners = {0, 0, 0, 0, 1, 2, 3, 4, 5}}; }

struct Box {
  float left = -1;
  float right = 1;
  float depth = 0;  // 1 is the near end
  float turned = 0;
  std::array<float, 4> color{1, 1, 1, 1};
};
constexpr Box kScreen{};

class Game {
 public:
  [[nodiscard]] bool start() {
    const auto create_device = sos::platform::system_function<PFN_D3D12_CREATE_DEVICE>(L"d3d12.dll", "D3D12CreateDevice");
    const auto create_factory = sos::platform::system_function<decltype(&CreateDXGIFactory1)>(L"dxgi.dll", "CreateDXGIFactory1");
    ComPtr<IDXGIFactory4> factory;
    ComPtr<IDXGIAdapter> software;
    D3D12_COMMAND_QUEUE_DESC queue{};
    return create_device != nullptr && create_factory != nullptr && SUCCEEDED(create_factory(IID_PPV_ARGS(&factory))) && SUCCEEDED(factory->EnumWarpAdapter(IID_PPV_ARGS(&software))) &&
           SUCCEEDED(create_device(software.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device_))) && SUCCEEDED(device_.As(&device2_)) &&
           SUCCEEDED(device_->CreateCommandQueue(&queue, IID_PPV_ARGS(&queue_))) && SUCCEEDED(device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator_))) &&
           SUCCEEDED(device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator_.Get(), nullptr, IID_PPV_ARGS(&list_))) && SUCCEEDED(list_->Close()) &&
           SUCCEEDED(device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_))) && create_targets() && create_roots() && fill_buffer();
  }
  [[nodiscard]] ID3D12Device* device() const { return device_.Get(); }

  void create_pipelines() {
    solid_ = pipeline(body_root_.Get(), code(shaders::kGame_solid_vs), code(shaders::kGame_solid_ps), D3D12_BLEND_ONE, D3D12_BLEND_ZERO, true);
    body_ = pipeline(body_root_.Get(), code(shaders::kGame_body_vs), code(shaders::kGame_body_ps), D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_INV_SRC_ALPHA, false);
    open_ = pipeline(body_root_.Get(), code(shaders::kGame_open_vs), code(shaders::kGame_open_ps), D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_INV_SRC_ALPHA, false);
    canvas_ = pipeline(canvas_root_.Get(), code(shaders::kGame_canvas_vs), code(shaders::kGame_canvas_ps), D3D12_BLEND_ZERO, D3D12_BLEND_INV_SRC_ALPHA, false);
  }
  // The game makes the texture that stands for the layer.
  void create_key() {
    key_ = texture(kLayerKey.width, kLayerKey.height, kColorFormat, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    device_->CreateShaderResourceView(key_.Get(), nullptr, views_->GetCPUDescriptorHandleForHeapStart());
  }
  void forget_key() { key_.Reset(); }
  // The two coats: colour, then material and half the strength; see coat_body_ps.hlsl.
  void dress(std::array<float, 4> coats) {
    std::array<float, 8> numbers{coats[0], coats[1], coats[2], 0, 0, 0, 0, coats[3]};
    std::memcpy(memory_ + kMaterialAt + 3 * 16, numbers.data(), sizeof(numbers));
  }

  // One frame: a wall before the left half, a body in the middle, the canvas, and a plate that comes after everything.
  // Returns one pixel of the middle row at every eighth, as 0xBBGGRR.
  [[nodiscard]] std::array<std::uint32_t, 8> frame() {
    CHECK(SUCCEEDED(allocator_->Reset()) && SUCCEEDED(list_->Reset(allocator_.Get(), nullptr)));
    const auto color = colors_->GetCPUDescriptorHandleForHeapStart();
    const auto depth = depths_->GetCPUDescriptorHandleForHeapStart();
    const D3D12_VIEWPORT view{0, 0, kSide, kSide, 0, 1};
    const D3D12_RECT all{0, 0, kSide, kSide};
    constexpr float kBlack[4]{};
    const D3D12_VERTEX_BUFFER_VIEW corners{buffer_->GetGPUVirtualAddress() + kCornersAt, 6 * 12, 12};
    list_->RSSetViewports(1, &view);
    list_->RSSetScissorRects(1, &all);
    list_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    const D3D12_INDEX_BUFFER_VIEW indices{buffer_->GetGPUVirtualAddress() + kIndicesAt, kIndexBytes, DXGI_FORMAT_R16_UINT};
    list_->IASetVertexBuffers(0, 1, &corners);
    list_->IASetIndexBuffer(&indices);
    list_->OMSetRenderTargets(1, &color, FALSE, &depth);
    list_->ClearRenderTargetView(color, kBlack, 0, nullptr);
    list_->ClearDepthStencilView(depth, D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL, 0, 0, 0, nullptr);
    list_->SetGraphicsRootSignature(body_root_.Get());
    list_->SetGraphicsRootConstantBufferView(0, buffer_->GetGPUVirtualAddress());
    list_->SetGraphicsRootConstantBufferView(2, buffer_->GetGPUVirtualAddress() + kMaterialAt);
    list_->SetGraphicsRootShaderResourceView(3, buffer_->GetGPUVirtualAddress() + kBodyAt);
    draw(solid_.Get(), {.left = -1, .right = 0, .depth = 0.8F, .color = {0, 0, 1, 1}});
    draw(solid_.Get(), {.left = -0.5F, .right = 0.5F, .depth = 0.4F, .color = {0, 0, 0, 1}});
    draw(body_.Get(), {.left = -0.5F, .right = 0.5F, .depth = 0.4F});
    list_->OMSetRenderTargets(1, &color, FALSE, &depth);  // the game may set its targets after its pipeline
    draw(body_.Get(), {.left = -0.5F, .right = 0.5F, .depth = 0.3F, .turned = 40});  // the far side comes later and must not be seen
    draw(open_.Get(), {.left = -0.5F, .right = 0.5F, .depth = 0.4F});
    list_->SetGraphicsRootSignature(canvas_root_.Get());
    ID3D12DescriptorHeap* const heap = views_.Get();
    list_->SetDescriptorHeaps(1, &heap);
    list_->SetGraphicsRootDescriptorTable(1, views_->GetGPUDescriptorHandleForHeapStart());
    if (key_ != nullptr) draw(canvas_.Get(), kScreen);
    list_->SetGraphicsRootSignature(body_root_.Get());
    draw(solid_.Get(), {.left = 0.75F, .right = 1, .depth = 0.9F, .color = {1, 1, 1, 1}});
    return read();
  }

 private:
  void draw(ID3D12PipelineState* pipeline, const Box& box) {
    list_->SetPipelineState(pipeline);
    list_->SetGraphicsRoot32BitConstants(pipeline == canvas_.Get() ? 0 : 1, 8, &box, 0);
    list_->DrawIndexedInstanced(6, 1, 0, 0, 0);
  }
  [[nodiscard]] std::array<std::uint32_t, 8> read() {
    std::array<std::uint32_t, 8> result{};
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Transition = {color_.Get(), 0, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE};
    list_->ResourceBarrier(1, &barrier);
    D3D12_TEXTURE_COPY_LOCATION from{color_.Get(), D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}};
    D3D12_TEXTURE_COPY_LOCATION to{copy_.Get(), D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, {}};
    to.PlacedFootprint.Footprint = {kColorFormat, kSide, kSide, 1, kSide * 4};
    list_->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
    std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
    list_->ResourceBarrier(1, &barrier);
    if (FAILED(list_->Close())) return result;
    ID3D12CommandList* const lists[]{list_.Get()};
    queue_->ExecuteCommandLists(1, lists);
    const void* pixels = nullptr;
    ++frames_;
    if (FAILED(queue_->Signal(fence_.Get(), frames_)) || FAILED(fence_->SetEventOnCompletion(frames_, nullptr)) || FAILED(copy_->Map(0, nullptr, const_cast<void**>(&pixels)))) return result;
    for (UINT i = 0; i < result.size(); ++i) result[i] = static_cast<const std::uint32_t*>(pixels)[kSide / 2 * kSide + kSide / 16 + i * kSide / 8] & 0xFFFFFFU;
    copy_->Unmap(0, nullptr);
    CHECK(device_->GetDeviceRemovedReason() == S_OK);
    return result;
  }

  [[nodiscard]] ComPtr<ID3D12PipelineState> pipeline(ID3D12RootSignature* root, D3D12_SHADER_BYTECODE vertex, D3D12_SHADER_BYTECODE pixel, D3D12_BLEND from, D3D12_BLEND to, bool solid) const {
    struct {
      Part<ID3D12RootSignature*, D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_ROOT_SIGNATURE> root;
      Part<D3D12_INPUT_LAYOUT_DESC, D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_INPUT_LAYOUT> input;
      Part<D3D12_PRIMITIVE_TOPOLOGY_TYPE, D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_PRIMITIVE_TOPOLOGY> topology;
      Part<D3D12_SHADER_BYTECODE, D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_VS> vertex;
      Part<D3D12_SHADER_BYTECODE, D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_PS> pixel;
      Part<D3D12_BLEND_DESC, D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_BLEND> blend;
      Part<UINT, D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_SAMPLE_MASK> mask;
      Part<D3D12_RASTERIZER_DESC, D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_RASTERIZER> rasterizer;
      Part<D3D12_DEPTH_STENCIL_DESC1, D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DEPTH_STENCIL1> depth;
      Part<D3D12_RT_FORMAT_ARRAY, D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_RENDER_TARGET_FORMATS> colors;
      Part<DXGI_FORMAT, D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DEPTH_STENCIL_FORMAT> depth_format;
    } parts;
    const D3D12_INPUT_ELEMENT_DESC corner{"ATTRIBUTE", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0};
    parts.root.value = root;
    parts.input.value = {&corner, 1};
    parts.topology.value = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    parts.vertex.value = vertex;
    parts.pixel.value = pixel;
    parts.blend.value.RenderTarget[0] = {TRUE, FALSE, from, to, D3D12_BLEND_OP_ADD, D3D12_BLEND_ZERO, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, D3D12_LOGIC_OP_NOOP, D3D12_COLOR_WRITE_ENABLE_ALL};
    parts.mask.value = UINT_MAX;
    parts.rasterizer.value.FillMode = D3D12_FILL_MODE_SOLID;
    parts.rasterizer.value.CullMode = D3D12_CULL_MODE_NONE;
    parts.depth.value.DepthEnable = solid ? TRUE : FALSE;
    parts.depth.value.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
    parts.depth.value.DepthFunc = D3D12_COMPARISON_FUNC_GREATER_EQUAL;
    parts.colors.value = {{kColorFormat}, 1};
    parts.depth_format.value = kDepthFormat;
    const D3D12_PIPELINE_STATE_STREAM_DESC stream{sizeof(parts), &parts};
    ComPtr<ID3D12PipelineState> result;
    CHECK(SUCCEEDED(device2_->CreatePipelineState(&stream, IID_PPV_ARGS(&result))));
    return result;
  }

  [[nodiscard]] ComPtr<ID3D12Resource> texture(int width, int height, DXGI_FORMAT format, D3D12_RESOURCE_FLAGS flags, D3D12_RESOURCE_STATES state) const {
    D3D12_HEAP_PROPERTIES place{};
    place.Type = D3D12_HEAP_TYPE_DEFAULT;
    const D3D12_RESOURCE_DESC desc{D3D12_RESOURCE_DIMENSION_TEXTURE2D, 0, static_cast<UINT64>(width), static_cast<UINT>(height), 1, 1, format, {1, 0}, D3D12_TEXTURE_LAYOUT_UNKNOWN, flags};
    ComPtr<ID3D12Resource> result;
    CHECK(SUCCEEDED(device_->CreateCommittedResource(&place, D3D12_HEAP_FLAG_NONE, &desc, state, nullptr, IID_PPV_ARGS(&result))));
    return result;
  }
  [[nodiscard]] ComPtr<ID3D12Resource> memory(D3D12_HEAP_TYPE type, UINT size, D3D12_RESOURCE_STATES state) const {
    D3D12_HEAP_PROPERTIES place{};
    place.Type = type;
    const D3D12_RESOURCE_DESC desc{D3D12_RESOURCE_DIMENSION_BUFFER, 0, size, 1, 1, 1, DXGI_FORMAT_UNKNOWN, {1, 0}, D3D12_TEXTURE_LAYOUT_ROW_MAJOR, D3D12_RESOURCE_FLAG_NONE};
    ComPtr<ID3D12Resource> result;
    CHECK(SUCCEEDED(device_->CreateCommittedResource(&place, D3D12_HEAP_FLAG_NONE, &desc, state, nullptr, IID_PPV_ARGS(&result))));
    return result;
  }
  [[nodiscard]] bool create_targets() {
    D3D12_DESCRIPTOR_HEAP_DESC heap{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
    if (FAILED(device_->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&colors_)))) return false;
    heap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
    if (FAILED(device_->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&depths_)))) return false;
    heap = {D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 1, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
    if (FAILED(device_->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&views_)))) return false;
    color_ = texture(kSide, kSide, kColorFormat, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_RENDER_TARGET);
    depth_ = texture(kSide, kSide, kDepthFormat, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    copy_ = memory(D3D12_HEAP_TYPE_READBACK, kSide * kSide * 4, D3D12_RESOURCE_STATE_COPY_DEST);
    buffer_ = memory(D3D12_HEAP_TYPE_UPLOAD, kPatchSize, D3D12_RESOURCE_STATE_GENERIC_READ);
    if (color_ == nullptr || depth_ == nullptr || copy_ == nullptr || buffer_ == nullptr) return false;
    device_->CreateRenderTargetView(color_.Get(), nullptr, colors_->GetCPUDescriptorHandleForHeapStart());
    device_->CreateDepthStencilView(depth_.Get(), nullptr, depths_->GetCPUDescriptorHandleForHeapStart());
    return true;
  }
  [[nodiscard]] ComPtr<ID3D12RootSignature> root(const D3D12_ROOT_SIGNATURE_DESC& desc) const {
    const auto serialize = sos::platform::system_function<PFN_D3D12_SERIALIZE_ROOT_SIGNATURE>(L"d3d12.dll", "D3D12SerializeRootSignature");
    ComPtr<ID3DBlob> blob;
    ComPtr<ID3D12RootSignature> result;
    CHECK(serialize != nullptr && SUCCEEDED(serialize(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, nullptr)) &&
          SUCCEEDED(device_->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&result))));
    return result;
  }
  [[nodiscard]] bool create_roots() {
    std::array<D3D12_ROOT_PARAMETER, 4> body{};
    body[0].ParameterType = body[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    body[2].Descriptor.ShaderRegister = 2;
    body[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    body[1].Constants = {1, 0, 8};
    body[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
    body_root_ = root({static_cast<UINT>(body.size()), body.data(), 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT});
    const D3D12_DESCRIPTOR_RANGE pictures{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0, 0, 0};
    std::array<D3D12_ROOT_PARAMETER, 2> canvas{};
    canvas[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    canvas[0].Constants = {1, 0, 8};
    canvas[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    canvas[1].DescriptorTable = {1, &pictures};
    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    canvas_root_ = root({static_cast<UINT>(canvas.size()), canvas.data(), 1, &sampler, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT});
    return body_root_ != nullptr && canvas_root_ != nullptr;
  }
  [[nodiscard]] bool fill_buffer() {
    void* memory = nullptr;
    if (FAILED(buffer_->Map(0, nullptr, &memory))) return false;
    memory_ = static_cast<std::byte*>(memory);
    std::memset(memory_, 0, kPatchSize);
    const std::array<float, 4> right{1, 0, 0, 0};
    const std::array<float, 4> half_size{0, 0, 0, 40};
    const std::array<float, 18> corners{0, 0, 0, 0, 1, 0, 1, 1, 0, 0, 0, 0, 1, 1, 0, 1, 0, 0};
    std::memcpy(memory_ + 16 * 16, right.data(), sizeof(right));
    for (const std::size_t row : {17, 26, 27}) std::memcpy(memory_ + kBodyAt + row * 16, half_size.data(), sizeof(half_size));
    std::memcpy(memory_ + kCornersAt, corners.data(), sizeof(corners));
    std::memcpy(memory_ + kIndicesAt, kSquare.data(), sizeof(kSquare));
    return true;
  }

  ComPtr<ID3D12Device> device_;
  ComPtr<ID3D12Device2> device2_;
  ComPtr<ID3D12CommandQueue> queue_;
  ComPtr<ID3D12CommandAllocator> allocator_;
  ComPtr<ID3D12GraphicsCommandList> list_;
  ComPtr<ID3D12Fence> fence_;
  ComPtr<ID3D12DescriptorHeap> colors_;
  ComPtr<ID3D12DescriptorHeap> depths_;
  ComPtr<ID3D12DescriptorHeap> views_;
  ComPtr<ID3D12Resource> color_;
  ComPtr<ID3D12Resource> depth_;
  ComPtr<ID3D12Resource> copy_;
  ComPtr<ID3D12Resource> buffer_;
  ComPtr<ID3D12Resource> key_;
  ComPtr<ID3D12RootSignature> body_root_;
  ComPtr<ID3D12RootSignature> canvas_root_;
  ComPtr<ID3D12PipelineState> solid_;
  ComPtr<ID3D12PipelineState> body_;
  ComPtr<ID3D12PipelineState> open_;
  ComPtr<ID3D12PipelineState> canvas_;
  std::byte* memory_ = nullptr;
  UINT64 frames_ = 0;
};
static_assert(kViewSize < kMaterialAt);

int shade(std::uint32_t pixel, int channel) { return static_cast<int>(pixel >> channel * 8 & 0xFFU); }
constexpr std::uint32_t kWall = 0xFF0000;  // blue
constexpr std::uint32_t kPlate = 0xFFFFFF;
constexpr std::uint32_t kRed = 0xFF0000;  // of the coats: the other way round
constexpr std::uint32_t kGreen = 0x00FF00;
constexpr float kPaintFull = 1.4999F;  // paint, the strength is 1

// Behind the wall the body is red, in the open it is green, and nothing else has changed.
void check_coats(const std::array<std::uint32_t, 8>& pixels) {
  CHECK(pixels[0] == kWall && pixels[1] == kWall);
  for (const std::size_t i : {2, 3}) CHECK(shade(pixels[i], 0) > 90 && shade(pixels[i], 1) < 70 && shade(pixels[i], 2) < 70);
  for (const std::size_t i : {4, 5}) CHECK(shade(pixels[i], 1) > 90 && shade(pixels[i], 0) < 70 && shade(pixels[i], 2) < 70);
  CHECK(pixels[6] == 0);
  CHECK(pixels[7] == kPlate);
  CHECK(pixels[2] == pixels[3] && pixels[4] == pixels[5]);  // the far side, which is turned, would be lit in another way
}

// Behind the wall is the left half of the body, in the open the right one: so each coat is seen on one half only.
void check_nets(Game& game, const std::array<std::uint32_t, 8>& whole) {
  const auto frame = [&](MeshCoats ghost, MeshCoats items = {}) {
    sos::platform::show_as_mesh(ghost, items);
    const auto pixels = game.frame();
    CHECK(pixels[0] == kWall && pixels[1] == kWall && pixels[6] == 0 && pixels[7] == kPlate);  // the draws of the game itself stay whole
    return pixels;
  };
  const auto hidden_is = [&](const std::array<std::uint32_t, 8>& pixels, bool there) { return pixels[2] == (there ? whole[2] : kWall) && pixels[3] == pixels[2]; };
  const auto open_is = [&](const std::array<std::uint32_t, 8>& pixels, bool there) { return pixels[4] == (there ? whole[4] : 0) && pixels[5] == pixels[4]; };

  const auto left = frame({.open = true, .hidden = true});
  CHECK(hidden_is(left, true) && open_is(left, false));
  const auto right = frame({.open = true, .hidden = true, .distant = true});
  CHECK(hidden_is(right, false) && open_is(right, true));
  // Only one of the coats is a mesh: the other one keeps the whole body.
  const auto open_left = frame({.open = true});
  CHECK(hidden_is(open_left, true) && open_is(open_left, false));
  const auto hidden_right = frame({.hidden = true, .distant = true});
  CHECK(hidden_is(hidden_right, false) && open_is(hidden_right, true));
  CHECK(frame({.open = true, .distant = true}) == whole && frame({.hidden = true}) == whole);
  CHECK(frame({}, {.open = true, .hidden = true}) == whole);  // that was for the items
  CHECK(frame({}) == whole);
}

void a_body_wears_its_coats() {
  Game game;
  if (!game.start()) {
    CHECK(!"the software graphics card did not start");
    return;
  }
  CHECK(MH_Initialize() == MH_OK && sos::platform::hook_coat_layer(game.device(), test_signs(), test_nets()));
  game.create_pipelines();
  game.create_key();
  game.dress({static_cast<float>(kGreen), kPaintFull, static_cast<float>(kRed), kPaintFull});
  CHECK(!sos::platform::coat_layer_wanted());

  // No layer yet: the bodies are not drawn at all, but the hub learns the size.
  const auto pixels = game.frame();
  CHECK(pixels[2] == kWall && pixels[4] == 0 && pixels[7] == kPlate);
  CHECK(sos::platform::coat_layer_wanted() == LayerSize(kSide, kSide));
  CHECK(sos::platform::make_coat_layer({kSide, kSide}) && !sos::platform::coat_layer_wanted());
  game.create_key();
  (void)game.frame();  // the first one is empty: a new layer has to be cleared
  const auto first = game.frame();
  check_coats(first);
  CHECK(game.frame() == first);  // nothing of a frame is left in the next one
  check_nets(game, first);

  // The hub is unloaded and loaded again; the game has made its pipelines long ago and will not make them once more.
  CHECK(MH_Uninitialize() == MH_OK);
  game.forget_key();
  sos::platform::drop_coat_layer();
  CHECK(MH_Initialize() == MH_OK && sos::platform::hook_coat_layer(game.device(), test_signs(), test_nets()));
  (void)game.frame();
  const auto wanted = sos::platform::coat_layer_wanted();
  CHECK(wanted && sos::platform::make_coat_layer(*wanted));
  game.create_key();
  (void)game.frame();
  CHECK(game.frame() == first);
  CHECK(MH_Uninitialize() == MH_OK);
  sos::platform::drop_coat_layer();
}

}  // namespace

int main() {
  report_to_console();
  a_body_wears_its_coats();
  std::printf(g_failures == 0 ? "coat layer ok\n" : "failures: %d\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
