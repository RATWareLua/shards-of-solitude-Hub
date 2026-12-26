#include "platform/overlay.hh"

#include <windows.h>

#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>

#include <MinHook.h>
#include <imgui.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <format>
#include <memory>
#include <string_view>
#include <thread>
#include <utility>

#include "platform/coat_layer_hooks.hh"
#include "platform/code_hook.hh"
#include "platform/game_cursor.hh"
#include "platform/imgui_input.hh"
#include "platform/log.hh"
#include "platform/renderer_dx12.hh"
#include "platform/system_library.hh"

namespace sos::platform {
namespace {

using Microsoft::WRL::ComPtr;

using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
using Present1Fn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain1*, UINT, UINT, const DXGI_PRESENT_PARAMETERS*);
using ResizeFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);
using Resize1Fn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain3*, UINT, UINT, UINT, DXGI_FORMAT, UINT, const UINT*,
                                               IUnknown* const*);
using SetCursorPosFn = BOOL(WINAPI*)(int, int);
using ClipCursorFn = BOOL(WINAPI*)(const RECT*);

struct Originals {
  PresentFn present = nullptr;
  Present1Fn present1 = nullptr;
  ResizeFn resize = nullptr;
  Resize1Fn resize1 = nullptr;
  SetCursorPosFn set_cursor_pos = nullptr;
  ClipCursorFn clip_cursor = nullptr;
  GameCursor::Set set_cursor = nullptr;
};

// Where a swap chain keeps the queue it presents with. DXGI has no call for that, so the place is measured on a chain
// of our own, whose queue is known, and every pointer read from there is checked before it is used.
struct QueuePlace {
  std::size_t offset = 0;
  void* chain_table = nullptr;  // virtual tables of the classes the offset was measured for
  void* queue_table = nullptr;
};

// Hooked functions carry no context, so there is one overlay state per process.
struct State {
  Originals original;
  Overlay::Callbacks callbacks;
  HWND window = nullptr;
  GameCursor cursor;
  InputQueue input;  // the game thread writes, the render thread reads; only the renderer touches ImGui
  QueuePlace queue_place;
  RendererDx12 renderer;
  std::chrono::steady_clock::time_point last_frame;
  bool refused = false;  // the renderer cannot work with this game, the reason is in the log
  std::atomic<bool> menu_open = true;
  std::atomic<int> menu_key = 0;  // the first frame sets it
  std::atomic<bool> stopping = false;
  std::atomic<int> calls_inside = 0;
};
std::unique_ptr<State> g_state;

class InsideGuard {
 public:
  InsideGuard() { ++g_state->calls_inside; }
  ~InsideGuard() { --g_state->calls_inside; }
  InsideGuard(const InsideGuard&) = delete;
  InsideGuard& operator=(const InsideGuard&) = delete;
};

void* table_of(const void* object) { return *static_cast<void* const*>(object); }

// nullptr: this is not a chain of the measured class or there is no queue in that place.
ID3D12CommandQueue* queue_of(IDXGISwapChain* chain, const QueuePlace& place) {
  if (table_of(chain) != place.chain_table) return nullptr;
  void* const found = *reinterpret_cast<void**>(reinterpret_cast<std::byte*>(chain) + place.offset);
  if (found == nullptr || table_of(found) != place.queue_table) return nullptr;
  auto* const queue = static_cast<ID3D12CommandQueue*>(found);
  return queue->GetDesc().Type == D3D12_COMMAND_LIST_TYPE_DIRECT ? queue : nullptr;
}

bool create_renderer(State& state, IDXGISwapChain* chain) {
  DXGI_SWAP_CHAIN_DESC desc{};
  if (state.refused || FAILED(chain->GetDesc(&desc)) || desc.OutputWindow != state.window) return false;
  ID3D12CommandQueue* const queue = queue_of(chain, state.queue_place);
  if (queue == nullptr) log("the command queue of the game was not found in its swap chain");
  state.refused = queue == nullptr || !state.renderer.create(chain, queue);
  return !state.refused;
}

void begin_frame(State& state) {
  constexpr float kMinStep = 0.0001F;
  constexpr float kMaxStep = 0.1F;
  const auto now = std::chrono::steady_clock::now();
  const float step = std::chrono::duration<float>(now - std::exchange(state.last_frame, now)).count();
  ImGuiIO& io = ImGui::GetIO();
  io.DisplaySize = state.renderer.size();
  io.DeltaTime = std::clamp(step, kMinStep, kMaxStep);
  io.MouseDrawCursor = state.menu_open;
  feed_input(state.input, io, state.callbacks.on_key);
  // Mouse messages come through the game thread and lag behind this frame: the cursor would trail the hand.
  POINT mouse{};
  if (state.menu_open && GetCursorPos(&mouse) && ScreenToClient(state.window, &mouse)) {
    io.AddMousePosEvent(static_cast<float>(mouse.x), static_cast<float>(mouse.y));
  }
}

void draw_overlay(IDXGISwapChain* chain) {
  State& state = *g_state;
  if (state.stopping) return;
  state.callbacks.on_frame();
  if (!state.renderer.ready() && !create_renderer(state, chain)) return;
  if (!state.renderer.begin_frame()) return;
  begin_frame(state);
  ImGui::NewFrame();
  state.callbacks.on_draw();
  ImGui::Render();
  state.renderer.draw(ImGui::GetDrawData());
}

HRESULT STDMETHODCALLTYPE hooked_present(IDXGISwapChain* chain, UINT interval, UINT flags) {
  const InsideGuard inside;
  if ((flags & DXGI_PRESENT_TEST) == 0) draw_overlay(chain);
  return g_state->original.present(chain, interval, flags);
}

HRESULT STDMETHODCALLTYPE hooked_present1(IDXGISwapChain1* chain, UINT interval, UINT flags,
                                          const DXGI_PRESENT_PARAMETERS* parameters) {
  const InsideGuard inside;
  if ((flags & DXGI_PRESENT_TEST) == 0) draw_overlay(chain);
  return g_state->original.present1(chain, interval, flags, parameters);
}

// All references to the back buffers have to go before a resize, or ResizeBuffers fails.
HRESULT STDMETHODCALLTYPE hooked_resize(IDXGISwapChain* chain, UINT count, UINT width, UINT height, DXGI_FORMAT format,
                                        UINT flags) {
  const InsideGuard inside;
  // The engine resizes only when the frame queue is empty: Present is not running at that moment.
  g_state->renderer.release_targets();
  return g_state->original.resize(chain, count, width, height, format, flags);
}

HRESULT STDMETHODCALLTYPE hooked_resize1(IDXGISwapChain3* chain, UINT count, UINT width, UINT height, DXGI_FORMAT format,
                                         UINT flags, const UINT* nodes, IUnknown* const* queues) {
  const InsideGuard inside;
  g_state->renderer.release_targets();
  return g_state->original.resize1(chain, count, width, height, format, flags, nodes, queues);
}

// While the menu is open, the game must not centre the cursor or lock it in the window.
BOOL WINAPI hooked_set_cursor_pos(int x, int y) {
  const InsideGuard inside;
  return g_state->menu_open ? TRUE : g_state->original.set_cursor_pos(x, y);
}

BOOL WINAPI hooked_clip_cursor(const RECT* area) {
  const InsideGuard inside;
  return g_state->original.clip_cursor(g_state->menu_open ? nullptr : area);
}

// Scenes with a choice turn the game cursor on under the open menu too.
HCURSOR WINAPI hooked_set_cursor(HCURSOR wanted) {
  const InsideGuard inside;
  return g_state->cursor.request(wanted);
}

struct Targets {
  void* present = nullptr;
  void* present1 = nullptr;
  void* resize = nullptr;
  void* resize1 = nullptr;
  QueuePlace queue_place;
  ComPtr<ID3D12Device> device;
};

void* method(IUnknown* object, std::size_t index) { return (*reinterpret_cast<void***>(object))[index]; }

// The offset of the queue inside the chain; 0: not found.
std::size_t find_queue(const void* chain, const void* queue) {
  constexpr std::size_t kMaxObject = 0x400;
  MEMORY_BASIC_INFORMATION region{};
  if (VirtualQuery(chain, &region, sizeof(region)) == 0) return 0;
  const auto start = reinterpret_cast<std::uintptr_t>(chain);
  const auto readable = reinterpret_cast<std::uintptr_t>(region.BaseAddress) + region.RegionSize - start;
  const std::size_t end = std::min<std::size_t>(kMaxObject, readable);
  for (std::size_t offset = sizeof(void*); offset + sizeof(void*) <= end; offset += sizeof(void*)) {
    if (*reinterpret_cast<void* const*>(start + offset) == queue) return offset;
  }
  return 0;
}

// Method addresses come from a temporary swap chain: virtual tables are shared by the whole process.
bool find_targets(HWND window, Targets& out) {
  const auto create_device = system_function<PFN_D3D12_CREATE_DEVICE>(L"d3d12.dll", "D3D12CreateDevice");
  const auto create_factory = system_function<decltype(&CreateDXGIFactory1)>(L"dxgi.dll", "CreateDXGIFactory1");
  if (create_device == nullptr || create_factory == nullptr) return false;
  ComPtr<IDXGIFactory2> factory;
  ComPtr<ID3D12Device> device;
  ComPtr<ID3D12CommandQueue> queue;
  ComPtr<IDXGISwapChain1> chain;
  ComPtr<IDXGISwapChain3> chain3;
  D3D12_COMMAND_QUEUE_DESC queue_desc{};
  queue_desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
  DXGI_SWAP_CHAIN_DESC1 desc{};
  desc.Width = desc.Height = 8;
  desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  desc.BufferCount = 2;
  desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
  if (!succeeded(create_factory(IID_PPV_ARGS(&factory)), "CreateDXGIFactory1") ||
      !succeeded(create_device(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)), "D3D12CreateDevice") ||
      !succeeded(device->CreateCommandQueue(&queue_desc, IID_PPV_ARGS(&queue)), "CreateCommandQueue") ||
      !succeeded(factory->CreateSwapChainForHwnd(queue.Get(), window, &desc, nullptr, nullptr, &chain),
                 "CreateSwapChainForHwnd") ||
      !succeeded(chain.As(&chain3), "IDXGISwapChain3")) {
    return false;
  }
  const std::size_t offset = find_queue(chain3.Get(), queue.Get());
  if (offset == 0) log("a swap chain does not keep its command queue where it can be found");
  out = {method(chain3.Get(), 8), method(chain3.Get(), 22), method(chain3.Get(), 13), method(chain3.Get(), 39),
         {offset, table_of(chain3.Get()), table_of(queue.Get())}, device};
  return offset != 0;
}

bool find_targets(Targets& out) {
  const HWND window = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 8, 8, nullptr, nullptr, nullptr, nullptr);
  if (window == nullptr) return false;
  const bool found = find_targets(window, out);
  DestroyWindow(window);
  return found;
}

// The original is needed before the hook starts to work: the game may call SetCursor at any moment.
bool hook_cursor(State& state) {
  void* const target = reinterpret_cast<void*>(&SetCursor);
  MH_STATUS status = MH_CreateHook(target, reinterpret_cast<void*>(&hooked_set_cursor),
                                   reinterpret_cast<void**>(&state.original.set_cursor));
  state.cursor.use(state.original.set_cursor);
  if (status == MH_OK) status = MH_EnableHook(target);
  if (status != MH_OK) log(std::format("hook SetCursor: {}", MH_StatusToString(status)));
  return status == MH_OK;
}

}  // namespace

std::string Overlay::start(void* window, Callbacks callbacks) {
  Targets targets;
  if (!find_targets(targets)) return "the functions of DirectX 12 were not found";
  g_state = std::make_unique<State>();
  g_state->window = static_cast<HWND>(window);
  g_state->callbacks = std::move(callbacks);
  g_state->queue_place = targets.queue_place;
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  g_state->callbacks.on_setup();
  if (MH_Initialize() != MH_OK) return "MinHook did not start";
  running_ = true;
  Originals& original = g_state->original;
  const bool hooked =
      hook<PresentFn>("Present", targets.present, hooked_present, original.present) &&
      hook<Present1Fn>("Present1", targets.present1, hooked_present1, original.present1) &&
      hook<ResizeFn>("ResizeBuffers", targets.resize, hooked_resize, original.resize) &&
      hook<Resize1Fn>("ResizeBuffers1", targets.resize1, hooked_resize1, original.resize1) &&
      hook<SetCursorPosFn>("SetCursorPos", reinterpret_cast<void*>(&SetCursorPos), hooked_set_cursor_pos,
                           original.set_cursor_pos) &&
      hook<ClipCursorFn>("ClipCursor", reinterpret_cast<void*>(&ClipCursor), hooked_clip_cursor, original.clip_cursor) &&
      hook_cursor(*g_state);
  if (!hook_coat_layer(targets.device.Get(), signs_of_game(), nets_of_game())) log("ERROR: there will be no coats on the bodies");
  return hooked ? std::string{} : "the hook was not installed";
}

void Overlay::stop() {
  if (!std::exchange(running_, false)) return;
  g_state->stopping = true;
  MH_DisableHook(MH_ALL_HOOKS);
  constexpr int kMaxWaits = 500;
  for (int i = 0; i < kMaxWaits && g_state->calls_inside > 0; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  // A call may have decreased the counter already and still not have returned from our code.
  std::this_thread::sleep_for(std::chrono::milliseconds(200));
  MH_Uninitialize();
  g_state->renderer.destroy();  // waits for the graphics card, so the layer is free too
  drop_coat_layer();
  ImGui::DestroyContext();
  g_state.reset();
}

void Overlay::paint_coat(const ImDrawList* list, const ImDrawCmd* command) { CoatSample::paint(list, command); }

bool Overlay::is_menu_open() noexcept { return g_state != nullptr && g_state->menu_open; }

void Overlay::set_menu_key(int key) noexcept { g_state->menu_key = key; }

void Overlay::close_menu() {
  if (g_state == nullptr) return;
  g_state->menu_open = false;
  g_state->cursor.show();
}

bool Overlay::handle_input(unsigned message, unsigned long long w, long long l) {
  if (g_state == nullptr || g_state->stopping) return false;
  State& state = *g_state;
  constexpr long long kWasDown = 1LL << 30;
  // Windows sends F10 as a system key.
  if (w == VK_F10 && message == WM_SYSKEYDOWN) message = WM_KEYDOWN;
  if (const int key = state.menu_key; message == WM_KEYDOWN && key != 0 && static_cast<int>(w) == key) {
    if ((l & kWasDown) == 0) {
      state.menu_open = !state.menu_open;
      if (state.menu_open) {
        ClipCursor(nullptr);
        state.cursor.hide();
      } else {
        state.cursor.show();
      }
    }
    return true;
  }
  if (!state.menu_open) return false;
  const bool over_game = message == WM_SETCURSOR && LOWORD(l) == HTCLIENT;
  if (over_game || !state.cursor.hidden()) state.cursor.hide();
  if (over_game) return true;
  push_input(state.input, message, w, l);
  const bool mouse = message >= WM_MOUSEFIRST && message <= WM_MOUSELAST;
  const bool keyboard = message >= WM_KEYFIRST && message <= WM_KEYLAST;
  // Key releases go to the game, so that its movement does not get stuck.
  const bool release = message == WM_KEYUP || message == WM_SYSKEYUP;
  const bool system = message == WM_SYSKEYDOWN || message == WM_SYSCHAR;  // Alt+F4, Alt+Tab
  return message == WM_INPUT || mouse || (keyboard && !release && !system);
}

}  // namespace sos::platform
