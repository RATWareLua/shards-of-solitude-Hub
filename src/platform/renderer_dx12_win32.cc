#include "platform/renderer_dx12.hh"

#include <backends/imgui_impl_dx12.h>

#include <algorithm>
#include <format>
#include <utility>

#include "ix_check.hpp"
#include "platform/log.hh"

namespace sos::platform {
namespace {

D3D12_RESOURCE_BARRIER transition(ID3D12Resource* resource, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
  D3D12_RESOURCE_BARRIER barrier{};
  barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
  barrier.Transition = {resource, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, from, to};
  return barrier;
}

}  // namespace

bool succeeded(HRESULT result, const char* step) {
  if (SUCCEEDED(result)) return true;
  log(std::format("{}: {:#010x}", step, static_cast<unsigned>(result)));
  return false;
}

bool RendererDx12::create(IDXGISwapChain* chain, ID3D12CommandQueue* queue) {
  DXGI_SWAP_CHAIN_DESC desc{};
  if (!succeeded(chain->GetDesc(&desc), "GetDesc") ||
      !succeeded(chain->QueryInterface(IID_PPV_ARGS(&chain_)), "IDXGISwapChain3") ||
      !succeeded(chain->GetDevice(IID_PPV_ARGS(&device_)), "GetDevice(ID3D12Device)") || !create_objects(queue) ||
      !start_backend(desc.BufferDesc.Format)) {
    destroy();
    return false;
  }
  log(std::format("the menu is ready: {}x{}, format {}, buffers {}", desc.BufferDesc.Width, desc.BufferDesc.Height,
                  static_cast<int>(desc.BufferDesc.Format), desc.BufferCount));
  return true;
}

bool RendererDx12::create_objects(ID3D12CommandQueue* queue) {
  queue_ = queue;
  D3D12_DESCRIPTOR_HEAP_DESC targets{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, kMaxBuffers, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
  D3D12_DESCRIPTOR_HEAP_DESC textures{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, kDescriptors,
                                      D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
  if (!succeeded(device_->CreateDescriptorHeap(&targets, IID_PPV_ARGS(&target_heap_)), "heap of targets") ||
      !succeeded(device_->CreateDescriptorHeap(&textures, IID_PPV_ARGS(&texture_heap_)), "heap of textures") ||
      !succeeded(device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_)), "CreateFence")) {
    return false;
  }
  for (Frame& frame : frames_) {
    if (!succeeded(device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&frame.allocator)),
                   "CreateCommandAllocator")) {
      return false;
    }
  }
  if (!succeeded(device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, frames_[0].allocator.Get(), nullptr,
                                            IID_PPV_ARGS(&list_)),
                 "CreateCommandList") ||
      !succeeded(list_->Close(), "Close")) {
    return false;
  }
  target_step_ = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
  texture_step_ = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
  event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
  return event_ != nullptr;
}

bool RendererDx12::start_backend(DXGI_FORMAT format) {
  ImGui_ImplDX12_InitInfo info;
  info.Device = device_.Get();
  info.CommandQueue = queue_.Get();
  info.NumFramesInFlight = static_cast<int>(kFrames);
  info.RTVFormat = format;
  info.UserData = this;
  info.SrvDescriptorHeap = texture_heap_.Get();
  info.SrvDescriptorAllocFn = &RendererDx12::allocate_descriptor;
  info.SrvDescriptorFreeFn = &RendererDx12::free_descriptor;
  ready_ = ImGui_ImplDX12_Init(&info);
  if (!ready_) log("the DirectX 12 backend of ImGui did not start");
  if (ready_) coat_sample_.create(device_.Get(), format);
  return ready_;
}

void RendererDx12::allocate_descriptor(ImGui_ImplDX12_InitInfo* info, D3D12_CPU_DESCRIPTOR_HANDLE* cpu,
                                       D3D12_GPU_DESCRIPTOR_HANDLE* gpu) {
  RendererDx12& self = *static_cast<RendererDx12*>(info->UserData);
  const auto free = std::ranges::find(self.taken_, false);
  IX_CHECK(free != self.taken_.end());
  const auto index = static_cast<std::size_t>(free - self.taken_.begin());
  *free = true;
  *cpu = self.texture_heap_->GetCPUDescriptorHandleForHeapStart();
  *gpu = self.texture_heap_->GetGPUDescriptorHandleForHeapStart();
  cpu->ptr += static_cast<SIZE_T>(index * self.texture_step_);
  gpu->ptr += static_cast<UINT64>(index * self.texture_step_);
}

void RendererDx12::free_descriptor(ImGui_ImplDX12_InitInfo* info, D3D12_CPU_DESCRIPTOR_HANDLE cpu,
                                   D3D12_GPU_DESCRIPTOR_HANDLE) {
  RendererDx12& self = *static_cast<RendererDx12*>(info->UserData);
  const SIZE_T start = self.texture_heap_->GetCPUDescriptorHandleForHeapStart().ptr;
  const auto index = static_cast<std::size_t>((cpu.ptr - start) / self.texture_step_);
  IX_CHECK(index < kDescriptors);
  self.taken_[index] = false;
}

bool RendererDx12::create_targets() {
  DXGI_SWAP_CHAIN_DESC desc{};
  if (FAILED(chain_->GetDesc(&desc)) || desc.BufferCount == 0 || desc.BufferCount > kMaxBuffers) return false;
  std::vector<Microsoft::WRL::ComPtr<ID3D12Resource>> targets(desc.BufferCount);
  D3D12_CPU_DESCRIPTOR_HANDLE view = target_heap_->GetCPUDescriptorHandleForHeapStart();
  for (UINT i = 0; i < desc.BufferCount; ++i) {
    if (FAILED(chain_->GetBuffer(i, IID_PPV_ARGS(&targets[i])))) return false;
    device_->CreateRenderTargetView(targets[i].Get(), nullptr, view);
    view.ptr += target_step_;
  }
  const D3D12_RESOURCE_DESC picture = targets.front()->GetDesc();
  size_ = {static_cast<float>(picture.Width), static_cast<float>(picture.Height)};
  targets_ = std::move(targets);
  return true;
}

bool RendererDx12::wait_for(std::uint64_t value) {
  constexpr DWORD kTimeoutMs = 1000;
  if (fence_ == nullptr || fence_->GetCompletedValue() >= value) return true;
  if (FAILED(fence_->SetEventOnCompletion(value, event_))) return false;
  return WaitForSingleObject(event_, kTimeoutMs) == WAIT_OBJECT_0;
}

bool RendererDx12::begin_frame() {
  if (targets_.empty() && !create_targets()) return false;
  if (!wait_for(frames_[frame_number_ % kFrames].fence)) return false;
  ImGui_ImplDX12_NewFrame();
  return true;
}

void RendererDx12::draw(ImDrawData* data) {
  Frame& frame = frames_[frame_number_ % kFrames];
  const UINT index = chain_->GetCurrentBackBufferIndex();
  if (index >= targets_.size() || FAILED(frame.allocator->Reset()) || FAILED(list_->Reset(frame.allocator.Get(), nullptr))) return;
  ID3D12Resource* const target = targets_[index].Get();
  D3D12_CPU_DESCRIPTOR_HANDLE view = target_heap_->GetCPUDescriptorHandleForHeapStart();
  view.ptr += static_cast<SIZE_T>(index) * target_step_;

  const auto begin = transition(target, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
  const auto end = transition(target, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
  ID3D12DescriptorHeap* const heaps[] = {texture_heap_.Get()};
  list_->ResourceBarrier(1, &begin);
  list_->OMSetRenderTargets(1, &view, FALSE, nullptr);
  list_->SetDescriptorHeaps(1, heaps);
  ImGui_ImplDX12_RenderDrawData(data, list_.Get());
  list_->ResourceBarrier(1, &end);
  ++frame_number_;  // the backend has moved to its next buffers too
  if (FAILED(list_->Close())) return;
  ID3D12CommandList* const lists[] = {list_.Get()};
  queue_->ExecuteCommandLists(1, lists);
  frame.fence = ++signalled_;
  (void)succeeded(queue_->Signal(fence_.Get(), frame.fence), "Signal");
}

void RendererDx12::release_targets() {
  if (targets_.empty()) return;
  if (!wait_for(signalled_)) log("the GPU did not finish the frame of the menu in time");
  targets_.clear();
}

void RendererDx12::destroy() {
  if (fence_ != nullptr && !wait_for(signalled_)) log("the GPU did not finish the last frame of the menu in time");
  coat_sample_.destroy();
  if (std::exchange(ready_, false)) ImGui_ImplDX12_Shutdown();
  targets_.clear();
  list_.Reset();
  frames_ = {};
  fence_.Reset();
  texture_heap_.Reset();
  target_heap_.Reset();
  queue_.Reset();
  device_.Reset();
  chain_.Reset();
  if (event_ != nullptr) CloseHandle(std::exchange(event_, nullptr));
  taken_ = {};
  signalled_ = 0;
  frame_number_ = 0;
}

}  // namespace sos::platform
