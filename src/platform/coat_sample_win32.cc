#include "platform/coat_sample.hh"

#include <backends/imgui_impl_dx12.h>

#include <array>

#include "platform/renderer_dx12.hh"
#include "platform/system_library.hh"
#include "shaders/coat_quad.hh"
#include "shaders/compiled.hh"

namespace sos::platform {
namespace {

using Microsoft::WRL::ComPtr;

// A callback of ImGui carries only its data, so the one that is ready is kept here. Only the thread that presents touches it.
CoatSample* g_ready = nullptr;

ComPtr<ID3D12RootSignature> make_root(ID3D12Device* device) {
  const D3D12_DESCRIPTOR_RANGE texture{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0, 0, 0};
  std::array<D3D12_ROOT_PARAMETER, 2> parameters{};
  parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
  parameters[0].Constants = {0, 0, shaders::kCoatQuadNumbers};
  parameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
  parameters[1].DescriptorTable = {1, &texture};
  D3D12_STATIC_SAMPLER_DESC smooth{};
  smooth.Filter = D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT;
  smooth.AddressU = smooth.AddressV = smooth.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
  smooth.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
  const D3D12_ROOT_SIGNATURE_DESC desc{static_cast<UINT>(parameters.size()), parameters.data(), 1, &smooth, D3D12_ROOT_SIGNATURE_FLAG_NONE};
  const auto serialize = system_function<decltype(&D3D12SerializeRootSignature)>(L"d3d12.dll", "D3D12SerializeRootSignature");
  ComPtr<ID3DBlob> bytes;
  ComPtr<ID3D12RootSignature> root;
  if (serialize == nullptr || !succeeded(serialize(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &bytes, nullptr), "the sample of the coats: the root signature") ||
      !succeeded(device->CreateRootSignature(0, bytes->GetBufferPointer(), bytes->GetBufferSize(), IID_PPV_ARGS(&root)), "the sample of the coats: CreateRootSignature")) {
    return nullptr;
  }
  return root;
}

}  // namespace

void CoatSample::create(ID3D12Device* device, DXGI_FORMAT target) {
  root_ = make_root(device);
  if (root_ == nullptr) return;
  D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
  desc.pRootSignature = root_.Get();
  desc.VS = {shaders::kCoatSampleCorners, sizeof(shaders::kCoatSampleCorners)};
  desc.PS = {shaders::kCoatSample, sizeof(shaders::kCoatSample)};
  D3D12_RENDER_TARGET_BLEND_DESC& blend = desc.BlendState.RenderTarget[0];
  blend = {TRUE, FALSE, D3D12_BLEND_ONE, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, D3D12_BLEND_ONE, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, D3D12_LOGIC_OP_NOOP, D3D12_COLOR_WRITE_ENABLE_ALL};
  desc.SampleMask = UINT_MAX;
  desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
  desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
  desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
  desc.NumRenderTargets = 1;
  desc.RTVFormats[0] = target;
  desc.SampleDesc.Count = 1;
  if (succeeded(device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pipeline_)), "the sample of the coats: the pipeline")) g_ready = this;
}

void CoatSample::destroy() {
  if (g_ready == this) g_ready = nullptr;
  pipeline_.Reset();
  root_.Reset();
}

void CoatSample::paint(const ImDrawList*, const ImDrawCmd* command) {
  const auto* const state = static_cast<const ImGui_ImplDX12_RenderState*>(ImGui::GetPlatformIO().Renderer_RenderState);
  if (g_ready == nullptr || state == nullptr || command->UserCallbackData == nullptr) return;
  ID3D12GraphicsCommandList* const list = state->CommandList;
  const ImVec4& clip = command->ClipRect;
  const D3D12_RECT part{static_cast<LONG>(clip.x), static_cast<LONG>(clip.y), static_cast<LONG>(clip.z), static_cast<LONG>(clip.w)};
  if (part.right <= part.left || part.bottom <= part.top) return;
  list->SetGraphicsRootSignature(g_ready->root_.Get());
  list->SetPipelineState(g_ready->pipeline_.Get());
  list->SetGraphicsRoot32BitConstants(0, shaders::kCoatQuadNumbers, command->UserCallbackData, 0);
  list->SetGraphicsRootDescriptorTable(1, D3D12_GPU_DESCRIPTOR_HANDLE{command->GetTexID()});
  list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
  list->RSSetScissorRects(1, &part);
  list->DrawInstanced(4, 1, 0, 0);
}

}  // namespace sos::platform
