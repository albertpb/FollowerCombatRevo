# Follower Combat Revo

SKSE mod for Skyrim 1.6.1170. When you travel with several followers, it keeps only one
active during combat and hides the rest. They all come back when combat ends.

## Usage

Hold the wheel key (`G` by default), move the mouse towards a follower and release to
choose them. Right click closes the wheel without changing anything. On a gamepad, choose
with the right stick after assigning a button to `GamepadHotkey`.

Set `HideWhileSneaking=1` to also hide the inactive followers while you sneak. They come
back when you stand up, unless you are in combat.

The key, gamepad button, theme and sneak option are set in `SKSE/Plugins/FollowerCombatRevo.ini`.

## Requirements

- Skyrim 1.6.1170 and SKSE 2.2.6 or later
- [Magelight UI](https://github.com/Severause/MagelightUI) 1.12.1 or later (optional;
  without it, a simpler Scaleform wheel is used)

## Building

You need Visual Studio 2022 with C++, CMake 3.21+, Ninja and vcpkg, with `VCPKG_ROOT` set.
From an "x64 Native Tools" prompt:

```
git submodule update --init
cmake --preset release
cmake --build --preset release
```

The output goes to `build/release/dist`, laid out like the game's `Data` folder.

## Layout

- `plugin/`: plugin source
- `config/`: default INI
- `Magelight/`: wheel web page
- `extern/CommonLibSSE-NG`: dependency (submodule)

## Third-party components

- [CommonLibSSE-NG](https://github.com/CharmedBaryon/CommonLibSSE-NG): MIT
- Magelight UI headers: see `plugin/webbridge/vendor/MagelightUI/LICENSE`
- Sovngarde Light font, © 2016 mjorka: SIL OFL 1.1, see
  `Magelight/FollowerCombatRevo/views/wheel/OFL.txt`

## License

This mod's code is released under the [MIT](LICENSE) license. Third-party components keep
their own licenses.
