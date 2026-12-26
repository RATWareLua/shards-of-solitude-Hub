#pragma once
#include <cstdint>

// Layout of the engine (UE 5.6) for the game build with the stamp below. The addresses are verified at start
// (engine::attach); fields of game classes are not stored here, their offsets come from reflection.
namespace sos::engine::layout {

inline constexpr std::uint32_t kImageSize = 0x9D90000;
inline constexpr std::uint32_t kTimestamp = 0x0AB79024;

inline constexpr std::uintptr_t kObjectArrayRva = 0x92E62D0;
inline constexpr std::uintptr_t kNamePoolRva = 0x9202780;
inline constexpr std::uintptr_t kProcessEventRva = 0x15AB050;
inline constexpr std::uintptr_t kWorldRva = 0x9474620;

// The table of virtual functions of UGameViewportClient and its function PostRender.
inline constexpr std::uintptr_t kViewportTableRva = 0x7C30500;
inline constexpr std::uintptr_t kPostRenderIndex = 111;
inline constexpr std::uintptr_t kPostRenderRva = 0x3CFFA70;

// FCanvasTriangleItem: its table of virtual functions and the function that draws it.
inline constexpr std::uintptr_t kTriangleItemTableRva = 0x7BED890;
inline constexpr std::uintptr_t kTriangleItemDrawIndex = 3;
inline constexpr std::uintptr_t kTriangleItemDrawRva = 0x4390EE0;
inline constexpr std::uintptr_t kCanvasTarget = 0x2E0;     // UCanvas: the FCanvas behind it
inline constexpr std::uintptr_t kTextureResource = 0x120;  // UTexture: its FTexture for the game thread

inline constexpr std::uintptr_t kNameBlocks = 0x10;

inline constexpr std::uintptr_t kObjectCount = 0x14;
inline constexpr std::uint32_t kObjectsPerChunk = 0x10000;
inline constexpr std::uintptr_t kObjectItemSize = 0x18;
inline constexpr std::uintptr_t kObjectItemPointer = 0x00;

inline constexpr std::uintptr_t kObjectFlags = 0x08;
inline constexpr std::uintptr_t kObjectIndex = 0x0C;
inline constexpr std::uintptr_t kObjectClass = 0x10;
inline constexpr std::uintptr_t kObjectName = 0x18;
inline constexpr std::uintptr_t kObjectOuter = 0x20;

inline constexpr std::uintptr_t kStructSuper = 0x40;
inline constexpr std::uintptr_t kStructChildren = 0x48;
inline constexpr std::uintptr_t kStructProperties = 0x50;
inline constexpr std::uintptr_t kFieldNext = 0x28;  // UField::Next
inline constexpr std::uintptr_t kFunctionParmsSize = 0xB6;
inline constexpr std::uintptr_t kFunctionScript = 0x60;  // bytecode: TArray<uint8>
inline constexpr std::uintptr_t kClassDefaultObject = 0x110;

inline constexpr std::uintptr_t kPropertyClass = 0x08;
inline constexpr std::uintptr_t kFieldClassName = 0x00;
inline constexpr std::uintptr_t kPropertyNext = 0x18;
inline constexpr std::uintptr_t kPropertyName = 0x20;
inline constexpr std::uintptr_t kPropertyElementSize = 0x34;
inline constexpr std::uintptr_t kPropertyOffset = 0x44;
inline constexpr std::uintptr_t kPropertyExtra = 0x70;  // FBoolProperty: field size, byte offset, byte mask, field mask

inline constexpr std::uintptr_t kLevelActors = 0xA0;  // ULevel::Actors, not visible to reflection

// ARecastNavMesh keeps its mesh in a class without reflection: a back reference to the actor and a dtNavMesh.
inline constexpr std::uintptr_t kNavMeshCore = 0x788;
inline constexpr std::uintptr_t kNavMeshCoreOwner = 0x00;
inline constexpr std::uintptr_t kNavMeshCoreDetour = 0x08;
inline constexpr std::uintptr_t kDetourMaxTiles = 0x88;
inline constexpr std::uintptr_t kDetourTiles = 0xE8;
inline constexpr std::uintptr_t kDetourBits = 0xF0;  // of a reference: salt, tile, polygon
inline constexpr std::uintptr_t kDetourTileSize = 0xA8;

}  // namespace sos::engine::layout
