#include "platform/coat_layer.hh"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <format>
#include <memory>
#include <utility>
#include <vector>

#include "platform/coat_layer_hooks.hh"
#include "platform/code_hook.hh"
#include "platform/log.hh"

namespace sos::platform {
namespace {

using Microsoft::WRL::ComPtr;
using Clock = std::chrono::steady_clock;

using CreatePipelineFn = HRESULT(STDMETHODCALLTYPE*)(ID3D12Device2*, const D3D12_PIPELINE_STATE_STREAM_DESC*, REFIID, void**);
using CreateViewFn = void(STDMETHODCALLTYPE*)(ID3D12Device*, ID3D12Resource*, const D3D12_SHADER_RESOURCE_VIEW_DESC*, D3D12_CPU_DESCRIPTOR_HANDLE);
using SetPipelineFn = void(STDMETHODCALLTYPE*)(ID3D12GraphicsCommandList*, ID3D12PipelineState*);
using SetTargetsFn = void(STDMETHODCALLTYPE*)(ID3D12GraphicsCommandList*, UINT, const D3D12_CPU_DESCRIPTOR_HANDLE*, BOOL, const D3D12_CPU_DESCRIPTOR_HANDLE*);
using SetViewportsFn = void(STDMETHODCALLTYPE*)(ID3D12GraphicsCommandList*, UINT, const D3D12_VIEWPORT*);
using CloseFn = HRESULT(STDMETHODCALLTYPE*)(ID3D12GraphicsCommandList*);
using SetIndicesFn = void(STDMETHODCALLTYPE*)(ID3D12GraphicsCommandList*, const D3D12_INDEX_BUFFER_VIEW*);
using DrawFn = void(STDMETHODCALLTYPE*)(ID3D12GraphicsCommandList*, UINT, UINT, UINT, INT, UINT);

struct Originals {
  CreatePipelineFn create_pipeline = nullptr;
  CreateViewFn create_view = nullptr;
  SetPipelineFn set_pipeline = nullptr;
  SetTargetsFn set_targets = nullptr;
  SetViewportsFn set_viewports = nullptr;
  CloseFn close = nullptr;
  SetIndicesFn set_indices = nullptr;
  DrawFn draw = nullptr;
};

constexpr UINT kDepths = 2;  // the second one is for a coat that has another shape than the first

// Between two frames the colours wait as targets and the depth is ready to be written: so the lists that draw the bodies
// need no barriers and may be recorded at the same time.
struct Layer {
  LayerSize size;
  ComPtr<ID3D12Resource> colors;
  ComPtr<ID3D12Resource> depth;
  ComPtr<ID3D12DescriptorHeap> color_views;
  ComPtr<ID3D12DescriptorHeap> depth_views;
  UINT step = 0;
  UINT depth_step = 0;
  std::atomic<bool> fresh = true;  // nothing was cleared yet
  Clock::time_point retired;

  [[nodiscard]] D3D12_CPU_DESCRIPTOR_HANDLE color(UINT slice) const {
    return {color_views->GetCPUDescriptorHandleForHeapStart().ptr + static_cast<SIZE_T>(slice) * step};
  }
  [[nodiscard]] D3D12_CPU_DESCRIPTOR_HANDLE own_depth(UINT which) const {
    return {depth_views->GetCPUDescriptorHandleForHeapStart().ptr + static_cast<SIZE_T>(which) * depth_step};
  }
};

// What the game has told a command list. Only the thread that records the list touches it.
struct ListState {
  std::atomic<ID3D12GraphicsCommandList*> list = nullptr;
  std::array<D3D12_CPU_DESCRIPTOR_HANDLE, D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT> colors{};
  UINT color_count = 0;
  BOOL one_range = FALSE;
  D3D12_CPU_DESCRIPTOR_HANDLE depth{};
  bool has_depth = false;
  LayerSize view;
  CoatPart part = CoatPart::kNone;  // what stands in the place of the pipeline of the game right now
  const CoatPipeline* coat = nullptr;
  D3D12_INDEX_BUFFER_VIEW indices{};
  Layer* layer = nullptr;           // the one that is shown
};

constexpr std::size_t kLists = 1024;  // of command lists; the game uses the same few dozens again and again

// Hooked functions carry no context, so there is one state per process.
struct State {
  State(const CoatSigns& signs, CoatNets of_models) : nets(std::move(of_models)), pipelines(signs) {}

  Originals original;
  CoatNets nets;
  ComPtr<ID3D12Resource> net_memory;  // made before the first layer, and without a layer nothing is drawn
  std::atomic<MeshCoats> ghost_mesh{};
  std::atomic<MeshCoats> item_mesh{};
  CoatPipelines pipelines;
  std::array<ListState, kLists> lists;
  std::atomic<Layer*> layer = nullptr;
  std::atomic<LayerSize> wanted{};
  std::vector<std::unique_ptr<Layer>> layers;  // the thread that makes them
};
std::unique_ptr<State> g_state;

ListState* state_of(ID3D12GraphicsCommandList* list) {
  constexpr std::uint64_t kSpread = 0x9E3779B97F4A7C15ULL;
  constexpr int kShift = 54;
  static_assert(kLists == 1ULL << (64 - kShift));
  const auto first = static_cast<std::size_t>(reinterpret_cast<std::uintptr_t>(list) * kSpread >> kShift);
  for (std::size_t i = 0; i < kLists; ++i) {
    ListState& state = g_state->lists[(first + i) % kLists];
    ID3D12GraphicsCommandList* there = state.list.load(std::memory_order_relaxed);
    if (there == list) return &state;
    if (there == nullptr && (state.list.compare_exchange_strong(there, list, std::memory_order_relaxed) || there == list)) return &state;
  }
  return nullptr;
}

void turn(ID3D12GraphicsCommandList* list, const Layer& layer, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
  D3D12_RESOURCE_BARRIER barrier{};
  barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
  barrier.Transition = {layer.colors.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, from, to};
  list->ResourceBarrier(1, &barrier);
}

void clear(ID3D12GraphicsCommandList* list, const Layer& layer) {
  constexpr float kNothing[4]{};
  for (UINT slice = 0; slice < kCoatSlices; ++slice) list->ClearRenderTargetView(layer.color(slice), kNothing, 0, nullptr);
  for (UINT i = 0; i < kDepths; ++i) list->ClearDepthStencilView(layer.own_depth(i), D3D12_CLEAR_FLAG_DEPTH, 0, 0, 0, nullptr);
}

void give_back_targets(ID3D12GraphicsCommandList* list, const ListState& state) {
  g_state->original.set_targets(list, state.color_count, state.color_count == 0 ? nullptr : state.colors.data(), state.one_range, state.has_depth ? &state.depth : nullptr);
}

// The bodies go into the layer. Without a layer of the right size they go nowhere.
void take_targets(ID3D12GraphicsCommandList* list, const ListState& state, UINT own_depth = 0) {
  const SetTargetsFn set_targets = g_state->original.set_targets;
  const Layer* const layer = g_state->layer.load(std::memory_order_acquire);
  if (layer == nullptr || layer->size != state.view) {
    if (state.view.width > 0) g_state->wanted.store(state.view, std::memory_order_relaxed);
    set_targets(list, 0, nullptr, FALSE, nullptr);
    return;
  }
  if (state.part == CoatPart::kBody) {
    const std::array colors{layer->color(0), layer->color(1), layer->color(2)};
    const D3D12_CPU_DESCRIPTOR_HANDLE depth = layer->own_depth(own_depth);
    set_targets(list, static_cast<UINT>(colors.size()), colors.data(), FALSE, &depth);
  } else {
    const D3D12_CPU_DESCRIPTOR_HANDLE marks = layer->color(kCoatSlices - 1);
    set_targets(list, state.has_depth ? 1U : 0U, &marks, FALSE, state.has_depth ? &state.depth : nullptr);
  }
}

bool draws_bodies(const ListState& state) { return state.part == CoatPart::kBody || state.part == CoatPart::kOpen; }

void leave(ID3D12GraphicsCommandList* list, ListState& state) {
  if (state.layer != nullptr) {
    turn(list, *state.layer, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    clear(list, *state.layer);
    state.layer = nullptr;
  }
  give_back_targets(list, state);
  state.part = CoatPart::kNone;
  state.coat = nullptr;
}

void enter(ID3D12GraphicsCommandList* list, ListState& state, const CoatPipeline& pipeline) {
  state.part = pipeline.part;
  if (pipeline.of(CoatSide::kBoth) == nullptr) {
    g_state->original.set_targets(list, 0, nullptr, FALSE, nullptr);
  } else if (draws_bodies(state)) {
    take_targets(list, state);
  } else if (Layer* const layer = g_state->layer.load(std::memory_order_acquire)) {
    state.layer = layer;
    if (layer->fresh.exchange(false)) clear(list, *layer);
    turn(list, *layer, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
  } else {
    g_state->original.set_targets(list, 0, nullptr, FALSE, nullptr);
  }
}

HRESULT STDMETHODCALLTYPE hooked_create_pipeline(ID3D12Device2* device, const D3D12_PIPELINE_STATE_STREAM_DESC* desc, REFIID type, void** out) {
  const HRESULT result = g_state->original.create_pipeline(device, desc, type, out);
  if (SUCCEEDED(result) && desc != nullptr && out != nullptr && *out != nullptr && type == __uuidof(ID3D12PipelineState)) {
    g_state->pipelines.watch({static_cast<const std::byte*>(desc->pPipelineStateSubobjectStream), desc->SizeInBytes}, static_cast<ID3D12PipelineState*>(*out));
  }
  return result;
}

void STDMETHODCALLTYPE hooked_create_view(ID3D12Device* device, ID3D12Resource* resource, const D3D12_SHADER_RESOURCE_VIEW_DESC* desc, D3D12_CPU_DESCRIPTOR_HANDLE place) {
  const Layer* const layer = g_state->layer.load(std::memory_order_acquire);
  if (layer != nullptr && resource != nullptr) {
    const D3D12_RESOURCE_DESC picture = resource->GetDesc();
    if (picture.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE2D && picture.Width == static_cast<UINT64>(kLayerKey.width) && picture.Height == static_cast<UINT>(kLayerKey.height)) {
      D3D12_SHADER_RESOURCE_VIEW_DESC all{};
      all.Format = kCoatFormat;
      all.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DARRAY;
      all.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
      all.Texture2DArray = {0, 1, 0, kCoatSlices, 0, 0};
      g_state->original.create_view(device, layer->colors.Get(), &all, place);
      return;
    }
  }
  g_state->original.create_view(device, resource, desc, place);
}

void STDMETHODCALLTYPE hooked_set_pipeline(ID3D12GraphicsCommandList* list, ID3D12PipelineState* pipeline) {
  const CoatPipeline* const coat = g_state->pipelines.find(pipeline);
  ListState* const state = state_of(list);
  if (state != nullptr && (coat != nullptr || state->part != CoatPart::kNone)) {
    const CoatPart next = coat == nullptr ? CoatPart::kNone : coat->part;
    if (next != state->part) {
      if (state->part != CoatPart::kNone) leave(list, *state);
      if (coat != nullptr) enter(list, *state, *coat);
    }
    state->coat = coat;
    if (coat != nullptr && coat->of(CoatSide::kBoth) != nullptr) pipeline = coat->of(CoatSide::kBoth);
  }
  g_state->original.set_pipeline(list, pipeline);
}

void STDMETHODCALLTYPE hooked_set_targets(ID3D12GraphicsCommandList* list, UINT count, const D3D12_CPU_DESCRIPTOR_HANDLE* colors, BOOL one_range, const D3D12_CPU_DESCRIPTOR_HANDLE* depth) {
  g_state->original.set_targets(list, count, colors, one_range, depth);
  ListState* const state = state_of(list);
  if (state == nullptr) return;
  state->color_count = colors == nullptr ? 0 : std::min<UINT>(count, D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT);
  state->one_range = one_range;
  std::copy_n(colors, one_range != FALSE ? std::min(state->color_count, 1U) : state->color_count, state->colors.begin());
  state->has_depth = depth != nullptr;
  if (depth != nullptr) state->depth = *depth;
  if (draws_bodies(*state)) take_targets(list, *state);
}

void STDMETHODCALLTYPE hooked_set_viewports(ID3D12GraphicsCommandList* list, UINT count, const D3D12_VIEWPORT* views) {
  g_state->original.set_viewports(list, count, views);
  ListState* const state = count == 0 || views == nullptr ? nullptr : state_of(list);
  if (state == nullptr) return;
  state->view = {static_cast<int>(views->TopLeftX + views->Width), static_cast<int>(views->TopLeftY + views->Height)};
  if (draws_bodies(*state)) take_targets(list, *state);
}

HRESULT STDMETHODCALLTYPE hooked_close(ID3D12GraphicsCommandList* list) {
  if (ListState* const state = state_of(list)) {
    if (state->part != CoatPart::kNone) leave(list, *state);
    state->color_count = 0;
    state->has_depth = false;
    state->view = {};
    state->indices = {};
  }
  return g_state->original.close(list);
}

void STDMETHODCALLTYPE hooked_set_indices(ID3D12GraphicsCommandList* list, const D3D12_INDEX_BUFFER_VIEW* indices) {
  g_state->original.set_indices(list, indices);
  if (ListState* const state = state_of(list)) state->indices = indices == nullptr ? D3D12_INDEX_BUFFER_VIEW{} : *indices;
}

// What is drawn with bigger triangles, and for which coats.
struct NetDraw {
  const CoatNet* net = nullptr;  // nullptr: nothing changes
  MeshCoats coats;
};

NetDraw net_of(const ListState& state, UINT count, UINT first) {
  if (state.coat == nullptr || !draws_bodies(state) || state.indices.SizeInBytes == 0) return {};
  // The engine rounds the size of its buffers up to 16 bytes.
  constexpr UINT kRounding = 16;
  const UINT corner_size = state.indices.Format == DXGI_FORMAT_R32_UINT ? 4 : 2;
  const auto same_size = [&](const CoatNet& net) {
    const UINT size = net.all_corners * corner_size;
    return state.indices.SizeInBytes >= size && state.indices.SizeInBytes - size < kRounding;
  };
  const auto found = std::ranges::find_if(g_state->nets.nets, [&](const CoatNet& net) { return net.count == count && net.first == first && same_size(net); });
  if (found == g_state->nets.nets.end()) return {};
  const MeshCoats coats = (found->wearer == CoatWearer::kGhost ? g_state->ghost_mesh : g_state->item_mesh).load(std::memory_order_relaxed);
  if ((!coats.open && !coats.hidden) || g_state->layer.load(std::memory_order_acquire) == nullptr || g_state->net_memory == nullptr) return {};
  return {.net = &*found, .coats = coats};
}

void draw_only(ID3D12GraphicsCommandList* list, const ListState& state, CoatSide side, UINT own_depth) {
  if (state.part != CoatPart::kBody) return;
  if (ID3D12PipelineState* const own = state.coat->of(side)) g_state->original.set_pipeline(list, own);
  take_targets(list, state, own_depth);
}

void STDMETHODCALLTYPE hooked_draw(ID3D12GraphicsCommandList* list, UINT count, UINT instances, UINT first, INT base, UINT first_instance) {
  const Originals& original = g_state->original;
  const ListState* const state = state_of(list);
  const NetDraw found = state == nullptr ? NetDraw{} : net_of(*state, count, first);
  if (found.net == nullptr) {
    original.draw(list, count, instances, first, base, first_instance);
    return;
  }
  // Only one of the coats is a mesh: the other one keeps the fine shape, and each of them has a depth of its own.
  const bool apart = found.coats.open != found.coats.hidden;
  if (apart) {
    draw_only(list, *state, found.coats.open ? CoatSide::kHidden : CoatSide::kOpen, 0);
    original.draw(list, count, instances, first, base, first_instance);
    draw_only(list, *state, found.coats.open ? CoatSide::kOpen : CoatSide::kHidden, 1);
  }
  if (const CoatNet::Range range = found.coats.distant ? found.net->coarse : found.net->fine; range.count > 0) {
    const D3D12_INDEX_BUFFER_VIEW net{g_state->net_memory->GetGPUVirtualAddress(), static_cast<UINT>(g_state->nets.corners.size() * sizeof(std::uint32_t)), DXGI_FORMAT_R32_UINT};
    original.set_indices(list, &net);
    original.draw(list, range.count, instances, range.first, base, first_instance);
    original.set_indices(list, &state->indices);
  }
  if (apart) draw_only(list, *state, CoatSide::kBoth, 0);
}

void* method(IUnknown* object, std::size_t index) { return (*reinterpret_cast<void***>(object))[index]; }

ComPtr<ID3D12Resource> make_target(ID3D12Device* device, LayerSize size, UINT16 slices, DXGI_FORMAT format, D3D12_RESOURCE_FLAGS flags, D3D12_RESOURCE_STATES state) {
  D3D12_HEAP_PROPERTIES place{};
  place.Type = D3D12_HEAP_TYPE_DEFAULT;
  const D3D12_RESOURCE_DESC desc{D3D12_RESOURCE_DIMENSION_TEXTURE2D, 0, static_cast<UINT64>(size.width), static_cast<UINT>(size.height), slices, 1, format, {1, 0}, D3D12_TEXTURE_LAYOUT_UNKNOWN, flags};
  D3D12_CLEAR_VALUE clear{};
  clear.Format = format;
  ComPtr<ID3D12Resource> made;
  const HRESULT result = device->CreateCommittedResource(&place, D3D12_HEAP_FLAG_NONE, &desc, state, &clear, IID_PPV_ARGS(&made));
  if (FAILED(result)) log(std::format("the coats: a target of {}x{}: {:#010x}", size.width, size.height, static_cast<unsigned>(result)));
  return made;
}

std::unique_ptr<Layer> make_layer(ID3D12Device* device, LayerSize size) {
  auto layer = std::make_unique<Layer>();
  layer->size = size;
  layer->colors = make_target(device, size, kCoatSlices, kCoatFormat, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_RENDER_TARGET);
  layer->depth = make_target(device, size, kDepths, kCoatDepthFormat, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL, D3D12_RESOURCE_STATE_DEPTH_WRITE);
  const D3D12_DESCRIPTOR_HEAP_DESC colors{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, kCoatSlices, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
  const D3D12_DESCRIPTOR_HEAP_DESC depths{D3D12_DESCRIPTOR_HEAP_TYPE_DSV, kDepths, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
  if (layer->colors == nullptr || layer->depth == nullptr || FAILED(device->CreateDescriptorHeap(&colors, IID_PPV_ARGS(&layer->color_views))) ||
      FAILED(device->CreateDescriptorHeap(&depths, IID_PPV_ARGS(&layer->depth_views)))) {
    return nullptr;
  }
  layer->step = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
  for (UINT slice = 0; slice < kCoatSlices; ++slice) {
    D3D12_RENDER_TARGET_VIEW_DESC view{};
    view.Format = kCoatFormat;
    view.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2DARRAY;
    view.Texture2DArray = {0, slice, 1, 0};
    device->CreateRenderTargetView(layer->colors.Get(), &view, layer->color(slice));
  }
  layer->depth_step = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
  for (UINT i = 0; i < kDepths; ++i) {
    D3D12_DEPTH_STENCIL_VIEW_DESC view{};
    view.Format = kCoatDepthFormat;
    view.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2DARRAY;
    view.Texture2DArray = {0, i, 1};
    device->CreateDepthStencilView(layer->depth.Get(), &view, layer->own_depth(i));
  }
  return layer;
}

// The graphics card reads them from here: a few thousand triangles in a frame are not worth a copy in its own memory.
ComPtr<ID3D12Resource> make_net_memory(ID3D12Device* device, std::span<const std::uint32_t> corners) {
  D3D12_HEAP_PROPERTIES place{};
  place.Type = D3D12_HEAP_TYPE_UPLOAD;
  const D3D12_RESOURCE_DESC desc{D3D12_RESOURCE_DIMENSION_BUFFER, 0, corners.size_bytes(), 1, 1, 1, DXGI_FORMAT_UNKNOWN, {1, 0}, D3D12_TEXTURE_LAYOUT_ROW_MAJOR, D3D12_RESOURCE_FLAG_NONE};
  constexpr D3D12_RANGE kNotRead{0, 0};
  ComPtr<ID3D12Resource> made;
  void* memory = nullptr;
  if (corners.empty() || FAILED(device->CreateCommittedResource(&place, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&made))) || FAILED(made->Map(0, &kNotRead, &memory))) {
    log("ERROR: the coats: no memory for the nets");
    return nullptr;
  }
  std::memcpy(memory, corners.data(), corners.size_bytes());
  made->Unmap(0, nullptr);
  return made;
}

}  // namespace

bool hook_coat_layer(ID3D12Device* device, const CoatSigns& signs, CoatNets nets) {
  ComPtr<ID3D12Device2> newer;
  ComPtr<ID3D12CommandAllocator> allocator;
  ComPtr<ID3D12GraphicsCommandList> list;
  if (FAILED(device->QueryInterface(IID_PPV_ARGS(&newer))) || FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))) ||
      FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr, IID_PPV_ARGS(&list)))) {
    return false;
  }
  (void)list->Close();
  g_state = std::make_unique<State>(signs, std::move(nets));
  Originals& original = g_state->original;
  // The places of the methods in the tables of ID3D12Device2 and ID3D12GraphicsCommandList.
  return hook<CreatePipelineFn>("CreatePipelineState", method(newer.Get(), 47), hooked_create_pipeline, original.create_pipeline) &&
         hook<CreateViewFn>("CreateShaderResourceView", method(newer.Get(), 18), hooked_create_view, original.create_view) &&
         hook<CloseFn>("Close", method(list.Get(), 9), hooked_close, original.close) &&
         hook<SetViewportsFn>("RSSetViewports", method(list.Get(), 21), hooked_set_viewports, original.set_viewports) &&
         hook<DrawFn>("DrawIndexedInstanced", method(list.Get(), 13), hooked_draw, original.draw) &&
         hook<SetIndicesFn>("IASetIndexBuffer", method(list.Get(), 43), hooked_set_indices, original.set_indices) &&
         hook<SetPipelineFn>("SetPipelineState", method(list.Get(), 25), hooked_set_pipeline, original.set_pipeline) &&
         hook<SetTargetsFn>("OMSetRenderTargets", method(list.Get(), 46), hooked_set_targets, original.set_targets);
}

void drop_coat_layer() { g_state.reset(); }

std::optional<LayerSize> coat_layer_wanted() noexcept {
  if (g_state == nullptr) return {};
  const LayerSize wanted = g_state->wanted.load(std::memory_order_relaxed);
  const Layer* const layer = g_state->layer.load(std::memory_order_relaxed);
  if (wanted.width <= 0 || wanted.height <= 0 || (layer != nullptr && layer->size == wanted)) return {};
  return wanted;
}

void show_as_mesh(MeshCoats ghost, MeshCoats items) noexcept {
  if (g_state == nullptr) return;
  g_state->ghost_mesh.store(ghost, std::memory_order_relaxed);
  g_state->item_mesh.store(items, std::memory_order_relaxed);
}

bool has_coat_layer() noexcept { return g_state != nullptr && g_state->layer.load(std::memory_order_relaxed) != nullptr; }

bool make_coat_layer(LayerSize size) {
  constexpr auto kInUse = std::chrono::seconds(3);  // frames that are on their way still need the layer of before
  ID3D12Device* const device = g_state == nullptr ? nullptr : g_state->pipelines.device();
  if (device == nullptr) return false;
  // Without a layer nobody reads the nets yet.
  if (!has_coat_layer() && g_state->net_memory == nullptr) g_state->net_memory = make_net_memory(device, g_state->nets.corners);
  std::unique_ptr<Layer> layer = make_layer(device, size);
  if (layer == nullptr) return false;
  const auto now = Clock::now();
  std::erase_if(g_state->layers, [&](const auto& old) { return old->retired != Clock::time_point{} && now - old->retired > kInUse; });
  if (Layer* const before = g_state->layer.exchange(layer.get(), std::memory_order_acq_rel)) before->retired = now;
  g_state->layers.push_back(std::move(layer));
  log(std::format("the coats: a layer of {}x{}", size.width, size.height));
  return true;
}

}  // namespace sos::platform
