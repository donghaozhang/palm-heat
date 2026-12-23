# Palm Heat

![Palm Heat on Ocean Drive with the purple Ronin](docs/palm-heat.png)

Palm Heat is a third-person driving and action game built in Unreal Engine. The 1.0.1 release was made with 5.8, the source here is for the 5.9 preview. On the Miami Beach strip, you can draw a police pursuit, take the wheel of the Ronin and drive through the lobby of the Lido Hotel. The car crumples on impact and leaves pieces of its bodywork behind.

## Install on Windows

[Download the Windows installer (x64, 372 MB)](https://github.com/david-higgsfield/palm-heat/releases/download/v1.0.1/Palm-Heat-Windows-Setup.exe)

Requires Windows 10 or 11 (64-bit), a DirectX 12 GPU with Shader Model 6 and 12 GB of free space. The game is already compiled.

1. Open `Palm-Heat-Windows-Setup.exe`. Press **Enter** to accept the suggested folder or enter a new one.
2. Setup downloads and verifies 9.48 GB of game data. If prompted, type **Y** and follow the instructions for the included Microsoft Visual C++ runtime.
3. Press **Enter** to play. You can also open **Palm Heat** from the desktop or Start menu.

For offline setup, save all six `Palm-Heat-Data-*.bin` files beside the installer. [Offline files and release notes](https://github.com/david-higgsfield/palm-heat/releases/tag/v1.0.1)

## Install on Mac

The standalone Mac edition includes the compiled game and the full city. It requires Apple M2 or newer and macOS 14 or newer. Download the DMG and all four numbered parts to one folder, open `Palm-Heat-Mac.dmg` and drag **Palm Heat** to Applications. [Download the Mac installer](https://github.com/david-higgsfield/palm-heat/releases/latest)

On an M4 Pro, version 1.0.1 crashed soon after the character started walking. [play.command](Tools/Mac/play.command) avoids that and runs at 28 to 29 fps, with a 30 fps cap that keeps frame times even. Make a new folder, move **Palm Heat** into a folder named `app` inside it instead of Applications, then get the launcher by running this in Terminal from the new folder. Always start the game with `play.command`. [Mac guide with every key, in Chinese](docs/mac.zh.md)

```bash
curl -fLO https://raw.githubusercontent.com/donghaozhang/palm-heat/main/Tools/Mac/play.command && chmod +x play.command
```

## Controls

| Input | Action |
| --- | --- |
| Enter / Esc | Start / pause |
| WASD + mouse | Move or drive and look around |
| Left Shift / Left Alt / C | Sprint / walk slowly / crouch |
| Space | Jump on foot or pull the handbrake in a car |
| F | Enter or leave a vehicle |
| Hold Tab, move the mouse, release Tab | Choose a weapon |
| 1 to 6 / Q | Weapons 1 to 6 / put the weapon away |
| Right mouse / left mouse / R | Aim / fire / reload |
| Z | Punch |
| G | Throw a grenade on foot or from a car |
| V / H | Change the view / sound the horn |
| L | Change the time of day |
| [ / ] | Previous / next character |
| M / F1 | Toggle the map / HUD |

[Build yourself (optional developer guide)](docs/build.md)

[Guide to the source code, in Chinese](docs/code.zh.md)
