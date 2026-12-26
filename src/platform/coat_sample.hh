#pragma once
#include <windows.h>  // ix-lint: allow osapi — a private header of the platform layer, only its .cc files include it

#include <d3d12.h>
#include <wrl/client.h>

#include <imgui.h>

namespace sos::platform {

// Draws the sample of the coats in the menu with the same shader text as the bodies in the game.
class CoatSample {
 public:
  // Without it the menu has no sample, nothing else changes; the reason is in the log.
  void create(ID3D12Device* device, DXGI_FORMAT target);
  void destroy();
  // For ImDrawList::AddCallback with a shaders::CoatQuad; the texture of the command has the relief.
  static void paint(const ImDrawList* list, const ImDrawCmd* command);

 private:
  Microsoft::WRL::ComPtr<ID3D12RootSignature> root_;
  Microsoft::WRL::ComPtr<ID3D12PipelineState> pipeline_;
};

}  // namespace sos::platform
