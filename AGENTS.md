# AGENTS.md

Guide for agents working in this repo. See [README.md](README.md) for usage and
requirements.

## What it is

SKSE plugin (C++23, CommonLibSSE-NG) for Skyrim 1.6.1170. With two or more followers, it
keeps one active during combat, hides the rest and restores them afterwards. A wheel lets
the player choose the active one.

## Language

Everything in the repo is in English: code, comments, logs, in-game messages, docs and
commit messages. Talk to the user in the language they write in.

## Building

From a Visual Studio 2022 "x64 Native Tools" prompt:

```
git submodule update --init
cmake --preset release
cmake --build --preset release
```

- `vcvars64.bat` points `VCPKG_ROOT` at Visual Studio's own vcpkg. To use another one, set
  the variable again after running it.
- The build uses `/W4 /WX`: every warning is an error.
- There are no automated tests. A successful build does not show that the mod works, so
  always say what still needs testing in game.

`build/release/dist` mirrors the `Data` folder and may be linked into a mod manager:

- Building can update the installed mod. Linking fails while the game has the DLL open.
- The INI in `dist` may hold the user's settings. CMake does not overwrite an existing one,
  so add new options there too, without touching the current values.

## Where things are

| Path | Contents |
|---|---|
| `plugin/Plugin.cpp` | Configuration, Scaleform wheel and the `Controller` class (combat, input, saving) |
| `plugin/webbridge/WebWheel.cpp` | Bridge to Magelight UI |
| `plugin/PCH.h` | Precompiled header; provides the `sv` literals that CommonLib's generated code needs |
| `Magelight/FollowerCombatRevo/views/wheel/` | Wheel page and its themes |
| `config/FollowerCombatRevo.ini` | Default INI |

Do not edit `extern/CommonLibSSE-NG` (submodule) or `plugin/webbridge/vendor` (unmodified
copy; its version is in `UPSTREAM`).

## Rules to preserve

**Never leave a follower hidden.** This is the worst possible failure.
- `Suspend` stores the original state and `Restore` puts it back. Any path that removes a
  follower from `_followers` or ends combat must go through `Restore` first.
- Hidden followers are written to the cosave and recovered on load.
- `Tick` checks for the end of combat every second. Do not rely on a final
  `TESCombatEvent`: it can arrive before `IsInCombat()` updates.

**Sneaking.** `HideWhileSneaking` reuses combat mode, so `_combatMode` means "the inactive
followers are hidden", not that there is a fight.

**Threads.** `Controller` state has no locks and is only touched on the game thread.
- From another thread or inside a combat event, use `SKSE::GetTaskInterface()->AddTask`.
- Deferred combat tasks carry the value of `_generation` and do nothing if it has changed.

**Followers.** `IsFollower` tells whether an actor is one; `IsWithPlayer` tells whether they
are travelling with the player (it excludes those waiting or far away, mounts and summons).
Use the latter to decide whom to manage. Do not apply it to followers already hidden: they
are far below the map.

**Controls.** Every `LockControls` must be followed by an `UnlockControls`, including when
the game pauses or loads.

**Both wheels must match.** Sector 0 starts at the top and sectors advance clockwise. If you
change that geometry, change it in `SelectDirection`, `DrawWheelUI` and `wheel.js`.

**Cosave.** If you change a record's format, raise its version and keep reading the old one.

## Style

- Follow `.clang-format` and `.editorconfig` (tabs in C++).
- When you add an option or change usage, update the default INI and the README.

## Debugging

The log is `Documents\My Games\Skyrim Special Edition\SKSE\FollowerCombatRevo.log`. It is
overwritten every time the game starts.

## Licenses

The code is MIT. The `Sovngarde Light.ttf` font is SIL OFL 1.1 and must always be
distributed together with `OFL.txt`.
