# Follower Combat Revo

Mod SKSE para Skyrim 1.6.1170. Con varios followers, deja solo uno activo durante el
combate y oculta a los demás. Cuando el combate termina, reaparecen todos.

## Uso

Mantén pulsada la tecla de la rueda (`G` por defecto), mueve el ratón hacia un follower
y suelta para elegirlo. El clic derecho cierra la rueda sin cambiar nada. Con mando se
elige con el stick derecho, tras asignar un botón en `GamepadHotkey`.

La tecla, el botón del mando y el tema se cambian en
`SKSE/Plugins/FollowerCombatRevo.ini`.

## Requisitos

- Skyrim 1.6.1170 y SKSE 2.2.6 o superior
- [Magelight UI](https://github.com/Severause/MagelightUI) 1.12.1 o superior (opcional;
  sin él se usa una rueda Scaleform más sencilla)

## Compilar

Hace falta Visual Studio 2022 con C++, CMake 3.21+, Ninja y vcpkg, con `VCPKG_ROOT`
definido. Desde una consola "x64 Native Tools":

```
git submodule update --init
cmake --preset release
cmake --build --preset release
```

El resultado queda en `build/release/dist`, con la misma estructura que la carpeta
`Data` del juego.

## Estructura

- `plugin/`: código del plugin
- `config/`: INI por defecto
- `Magelight/`: página web de la rueda
- `extern/CommonLibSSE-NG`: dependencia (submódulo)

## Componentes de terceros

- [CommonLibSSE-NG](https://github.com/CharmedBaryon/CommonLibSSE-NG): MIT
- Cabeceras de Magelight UI: ver `plugin/webbridge/vendor/MagelightUI/LICENSE`
- Fuente Sovngarde Light, © 2016 mjorka: SIL OFL 1.1, ver
  `Magelight/FollowerCombatRevo/views/wheel/OFL.txt`

## Licencia

El código de este mod se publica bajo la licencia [MIT](LICENSE). Los componentes de
terceros conservan sus propias licencias.
