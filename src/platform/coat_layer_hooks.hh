#pragma once
#include "platform/coat_nets.hh"
#include "platform/coat_pipelines.hh"

namespace sos::platform {

inline constexpr UINT kCoatSlices = 4;  // the coat in the open, the one behind walls, notes for the end, where it is in the open
inline constexpr DXGI_FORMAT kCoatFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
inline constexpr DXGI_FORMAT kCoatDepthFormat = DXGI_FORMAT_D32_FLOAT;

// MinHook has to be started. `device` only shows where the functions are.
[[nodiscard]] bool hook_coat_layer(ID3D12Device* device, const CoatSigns& signs, CoatNets nets);
// After the hooks are off and the graphics card has finished the frames with the layer.
void drop_coat_layer();

}  // namespace sos::platform
