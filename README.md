
# Shards of Solitude ESP

Simple internal ESP for Shards of Solitude (SoS) for game version 1.2.2.

> ⚠️ Rough release. No active maintenance planned.
## Features
- Ghost ESP
- Item ESP
- Door ESP
- Plates & Paintings ESP
- Traps ESP
- Individual tracers & colors per ESP target
- Box & corner box styles
- Ritual hints
- No configs. Lol.

## Not working one
- Projectiles ESP (don't know wtf is BP_MonsterProjectile_C)
## Dependencies

Download and drop it to vendor dir

- [ImGui 1.92.8](https://github.com/ocornut/imgui/releases/tag/v1.92.8)
- [MinHook 1.3.4](https://github.com/TsudaKageyu/minhook/releases/tag/v1.3.4)

Expected vendor structure:
```
vendor/
├── imgui-1.92.8/
└── minhook-1.3.4/
```
## Compilation

Before starting, install Visual Studio 2022+ (MSVC v143, C++17) and CMake 3.15+

**Simply via .bat:**
```cmd
build.bat
```
**CMD:**
```cmd
cmake -S . -B build -A x64 && cmake --build build --config Release
```
**or PowerShell:**
```ps1
cmake -S . -B build -A x64; if ($LASTEXITCODE -eq 0) { cmake --build build --config Release }
```
## Usage

> Supports manual map and LoadLibrary injection
1. Download [PreCompiled](https://github.com/RATWareLua/shards-of-solitude-ESP/releases/download/PreCompiled/sos_internal.dll) or compile from [Source](https://github.com/RATWareLua/shards-of-solitude-ESP/archive/refs/tags/PreCompiled.zip) cheat sample
2. Launch any injector
3. Inject .dll into "Project_Exorcism-Win64-Shipping.exe"
4. Press Insert to open menu (On some laptops and keyboards you need to press Fn + Del)
5. If needed cheat can be unloaded via pressing END button


## Authors

For any cheat questions you can DM me in Telegram
- [@AssemblerLua](https://t.me/AssemblerLua)

