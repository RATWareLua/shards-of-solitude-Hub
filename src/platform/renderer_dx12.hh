#pragma once
#include <windows.h>  // ix-lint: allow osapi — a private header of the platform layer, only its .cc files include it

#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>

#include <imgui.h>

#include <array>
#include <cstdint>
#include <vector>

#include "platform/coat_sample.hh"

struct ImGui_ImplDX12_InitInfo;

namespace sos::platform {

// Draws the ImGui picture into the back buffer of the game, on the command queue the game presents with.
// Everything is called from the thread that calls Present.
class RendererDx12 {
 public:
  RendererDx12() = default;
  ~RendererDx12() { destroy(); }
  RendererDx12(const RendererDx12&) = delete;
  RendererDx12& operator=(const RendererDx12&) = delete;

  // false: the reason is in the log, and nothing is left behind.
  [[nodiscard]] bool create(IDXGISwapChain* chain, ID3D12CommandQueue* queue);
  [[nodiscard]] bool ready() const noexcept { return ready_; }
  // false: the back buffers are not available now, skip this frame.
  [[nodiscard]] bool begin_frame();
  void draw(ImDrawData* data);
  [[nodiscard]] ImVec2 size() const noexcept { return size_; }

  // All references to the back buffers have to go before a resize, or ResizeBuffers fails.
  void release_targets();
  void destroy();

 private:
  static constexpr UINT kFrames = 3;        // command allocators in flight
  static constexpr UINT kDescriptors = 32;  // textures of ImGui: the fonts and the map
  static constexpr UINT kMaxBuffers = 16;   // DXGI_MAX_SWAP_CHAIN_BUFFERS

  struct Frame {
    Microsoft::WRL::ComPtr<ID3D12CommandAllocator> allocator;
    std::uint64_t fence = 0;  // the value the queue signals when the GPU is done with the allocator
  };

  [[nodiscard]] bool create_objects(ID3D12CommandQueue* queue);
  [[nodiscard]] bool start_backend(DXGI_FORMAT format);
  [[nodiscard]] bool create_targets();
  [[nodiscard]] bool wait_for(std::uint64_t value);
  static void allocate_descriptor(ImGui_ImplDX12_InitInfo* info, D3D12_CPU_DESCRIPTOR_HANDLE* cpu,
                                  D3D12_GPU_DESCRIPTOR_HANDLE* gpu);
  static void free_descriptor(ImGui_ImplDX12_InitInfo* info, D3D12_CPU_DESCRIPTOR_HANDLE cpu,
                              D3D12_GPU_DESCRIPTOR_HANDLE gpu);

  Microsoft::WRL::ComPtr<IDXGISwapChain3> chain_;
  Microsoft::WRL::ComPtr<ID3D12Device> device_;
  Microsoft::WRL::ComPtr<ID3D12CommandQueue> queue_;
  Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> target_heap_;
  Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> texture_heap_;
  Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> list_;
  Microsoft::WRL::ComPtr<ID3D12Fence> fence_;
  std::vector<Microsoft::WRL::ComPtr<ID3D12Resource>> targets_;
  CoatSample coat_sample_;
  std::array<Frame, kFrames> frames_{};
  std::array<bool, kDescriptors> taken_{};
  HANDLE event_ = nullptr;
  std::uint64_t signalled_ = 0;
  std::uint64_t frame_number_ = 0;
  UINT target_step_ = 0;
  UINT texture_step_ = 0;
  ImVec2 size_{};
  bool ready_ = false;
};

// Writes "step: 0x887a0005" into the log if the call failed.
[[nodiscard]] bool succeeded(HRESULT result, const char* step);

}  // namespace sos::platform
