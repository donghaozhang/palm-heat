# Palm Heat

![Palm Heat on Ocean Drive with the purple Ronin](docs/palm-heat.png)

Palm Heat is a third-person driving and action game built in Unreal Engine 5.8. On the Miami Beach strip, you can draw a police pursuit, take the wheel of the Ronin and drive through the lobby of the Lido Hotel. The car crumples on impact and leaves pieces of its bodywork behind.

## Install on Windows

[Download the Windows installer (x64, 372 MB)](https://github.com/david-higgsfield/palm-heat/releases/download/v1.0.1/Palm-Heat-Windows-Setup.exe)

Requires Windows 10 or 11 (64-bit), a DirectX 12 GPU with Shader Model 6 and 12 GB of free space. The game is already compiled.

1. Open `Palm-Heat-Windows-Setup.exe`. Press **Enter** to accept the suggested folder or enter a new one.
2. Setup downloads and verifies 9.48 GB of game data. If prompted, type **Y** and follow the instructions for the included Microsoft Visual C++ runtime.
3. Press **Enter** to play. You can also open **Palm Heat** from the desktop or Start menu.

For offline setup, save all six `Palm-Heat-Data-*.bin` files beside the installer. [Offline files and release notes](https://github.com/david-higgsfield/palm-heat/releases/tag/v1.0.1)

## Install on Mac

The standalone Mac edition includes the compiled game and the full city. It requires Apple M2 or newer and macOS 14 or newer. Download the DMG and all four numbered parts to one folder, open `Palm-Heat-Mac.dmg` and drag **Palm Heat** to Applications. [Download the Mac installer](https://github.com/david-higgsfield/palm-heat/releases/latest)

On an M4 Pro, version 1.0.1 crashed soon after the character started walking. Starting it with [play.command](Tools/Mac/play.command) avoids that and holds 30 fps. [Mac guide with every key, in Chinese](docs/mac.zh.md)

## Controls

| Input | Action |
| --- | --- |
| Enter / Esc | Start / pause |
| WASD + mouse | Move or drive and look around |
| Left Shift / C | Sprint / crouch |
| Space | Jump on foot or brake in a car |
| F | Enter or leave a vehicle |
| Hold Tab, move the mouse, release Tab | Choose a weapon |
| Right mouse / left mouse / R | Aim / fire / reload |
| G | Throw a grenade on foot or from a car |
| M / F1 | Toggle the map / HUD |

[Build yourself (optional developer guide)](docs/build.md)
