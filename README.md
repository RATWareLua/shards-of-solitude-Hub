# SoSHub

An in-game companion menu for the single-player horror game **Shards Of Solitude**: a plan for each of its seven endings,
a map with routes, a radar, marks and materials that show Miyuki and items through walls, jumps to items, and cheats.
It is a DLL that draws its menu over the game with Dear ImGui and DirectX 12, in the colours of the level you are on.

The menu speaks English, Ukrainian and Swiss German. It starts in the language of Windows and can be switched in the
settings.

![Endings](docs/endings.jpg)

| Map with routes | Miyuki behind walls and in plain sight |
| --- | --- |
| ![Map](docs/map.jpg) | ![Sight](docs/sight.jpg) |

## What it does

- **Plan**: choose an ending and see what can be done now, what has to wait and why. The hub also tells on which
  difficulty the ending can be reached.
- **Circle and lock**: the name and the date of death for the ritual, the right picture and the code of the padlock.
- **Map**: the whole level from above with its floors, stairs, doors, traps and items, and routes to what the plan needs.
- **Radar**: a small map in a corner of the screen, square or round.
- **Jumps**: "Go there" in the plan, or a right click on the map, puts you beside an item. One button takes you back.
- **Sight**: marks with distances, a way drawn on the floor, and eight materials for Miyuki and for items, chosen
  separately for behind walls and in plain sight.
- **Cheats**: immortality, endless stamina and ammo, flying through walls, speed, and a peaceful Miyuki who walks beside
  you like a friend.
- **Levels**: start any difficulty, and see whether the run is still clean for the achievements.

There are no spoiler covers: answers, codes and endings are shown openly.

## Use

1. Download `SoSHub.dll` from the [latest release](https://github.com/RATWareLua/shards-of-solitude-Hub/releases/latest).
2. Start the game.
3. Load the DLL into `Project_Exorcism-Win64-Shipping.exe` with any injector. Both `LoadLibrary` and manual mapping work:
   the DLL imports only `kernel32` and `user32` and has no TLS, SEH or C++ exceptions.
4. Press **Insert** to open and close the menu. Another key can be chosen in the settings.
5. To remove the hub from the running game, use **Settings → Menu → Unload the hub**.

The hub is written for game version **1.4.0** (Steam build 26258460). It checks the build at start; with another one it
does nothing and says why in its log.

The settings, the cheats you left on, the photos of the maps and the log are kept in `Documents\SoSHub`. If Windows does
not let the game write there, the hub uses `%LOCALAPPDATA%\SoSHub`.

Good to know:

- On the first visit to a level the hub photographs it for the map. This takes a while and is done once per level.
- Jumps are refused where the game would break: into and out of the trials, and to the heart in the final fight.
- Peaceful Miyuki does not work in the final fight.
- Starting a level from the menu changes what "Continue" opens in the main menu of the game, as a normal start does.

## Build

You need Windows, Visual Studio 2022 or newer with the C++ workload, a Windows SDK (for `dxc`), and CMake 3.25 or newer
with Ninja; both come with Visual Studio. ImGui and MinHook are in `vendor/`, there is nothing to download.

```bat
.\build.cmd
ctest --test-dir build -j 3
```

The first line makes `build\SoSHub.dll` and the tests, the second one runs them. `.\build.cmd ui_preview` builds a tool
that draws every page of the menu into pictures without the game, see `tests\ui_preview.cc`.

## Translations

All texts are in `locales/`, one `key = text` per line, and `en.txt` is the reference. The build stops when a language
lacks a key, has an unknown one or changes the values inside `{}`. In the code a text is `tr("some.key")`, and a wrong
key does not compile.

To add a language:

1. Copy `locales/en.txt` and translate it. Take the names of things from the game itself where it has your language.
2. Add the file to `locale_files` in `CMakeLists.txt`.
3. Add the language to `src/i18n/language.hh`, in the same order.

## Layout

| Folder | What is inside |
| --- | --- |
| `src/story` | the endings and the plan: plain logic, no Windows and no engine |
| `src/radar` | the floors, walls, doors and routes of the map: plain logic too |
| `src/engine` | reading Unreal Engine 5.6 objects through reflection |
| `src/game` | the state of the game, cheats, jumps, photos for the map |
| `src/ui` | the menu, the radar and the marks |
| `src/shaders` | the materials for Miyuki and items |
| `src/platform` | everything that calls Windows and Direct3D |
| `src/app` | the hub itself: puts the parts together |
| `src/i18n`, `tools` | texts, and the tool that turns `locales/` into tables |

The first version of this repository, a simple ESP for game version 1.2.2, is still available under the tag
[`PreCompiled`](https://github.com/RATWareLua/shards-of-solitude-ESP/releases/tag/PreCompiled).

## Author

Questions about the hub: [@AssemblerLua](https://t.me/AssemblerLua) in Telegram.

## License

The code of SoSHub is under the [BSD 3-Clause License](LICENSE). It includes:

- [Dear ImGui](https://github.com/ocornut/imgui) 1.93.1, MIT, `vendor/imgui/LICENSE.txt`
- [MinHook](https://github.com/TsudaKageyu/minhook) 1.3.4, BSD 2-Clause, `vendor/minhook/LICENSE.txt`
- Amatic SC, Sofia Sans Condensed and Yuji Boku, SIL Open Font License 1.1, `licenses/`

This is an unofficial fan project, not affiliated with the developers of the game. The game and its names belong to their
owners. So do the pictures of items, levels and Miyuki in the menu (`src/ui/art_generated.cc`, `docs/`) and the
simplified nets of her models (`src/platform/coat_nets_generated.cc`): they come from the game, and the license above does
not cover them.
