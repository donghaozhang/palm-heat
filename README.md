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

## New in this source

The source in this repository is newer than the 1.0.1 downloads. What follows is not in them: you have to [build it yourself](docs/build.md), and the city map is bought and not included. Nearly everything has a console switch, `palm.…`, that puts the old behaviour back.

- **[Calima R](docs/calima.zh.md).** Use `-PalmPlay -PalmCalimaStart` to start beside the copper-coloured, centre-seat car. Press **F** to get in. Its doors, steering wheel, wheels and brake callipers move independently. The car adapts Eric Chadwick’s [Car Concept](Resources/PalmDetail/Arcade/Calima.txt), © 2024 Darmstadt Graphics Group GmbH, under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
- **[Shop lounge](docs/pier-interior.zh.md).** Use `-PalmPlay -PalmLoungeStart` to start at the window facing two leather chairs and a wooden table. You can walk between them. They are fixed props with collision. The [Poly Haven material guide](docs/coast-surfaces.zh.md) lists the scanned surfaces used on the promenade and at the indoor range.
- **Palm Park.** Press **M** to find the orange diamond for [幻想起点 自由之路](docs/club.zh.md). The shop has nine items and three practice lanes. Outside, hit the [Mantis 07 exhibit](docs/mantis.zh.md) with the yardlong beans to split the hull. Press **F** to reset it once the pieces settle. The map also shows the Solano LM, Cinder R and Sable 88 near the starting point.
- **Time and weather.** A day passes in about 26 minutes, from a low golden sun through sunset and night to the morning, with showers and wet roads. **L** goes on to the next light in four seconds, without a black screen.
- **He plays by himself.** Press **F8** and the hero walks, drives, gives lifts, gets into trouble and hides from the police, while a director picks the camera angles. He begins with things on foot, and where the traffic hardly moves he goes round it, takes a side street, or gets out and walks. Any key for walking, driving or shooting gives him back to you.
- **Film camera.** Press **K** at the wheel: the camera cuts between angles and you keep driving. Leave the controls alone for about 50 seconds and it films him and his street until you touch something.
- **Films.** **F9** saves the last seconds as a video. Crashes, blasts and chases are saved by themselves. Mac only.
- **Street life.** People sit in the cafes, play the guitar and get out of the way of cars. They go in and out of the doors, and there are people far down the street, too. Drivers stop at red lights, get out to look at a dent and run from a gun. Cabs let passengers out and pick up others who wave.
- **Police.** Officers come from several sides, take cover, call to each other and search when they lose you.
- **The city at night.** Lit and dark windows, moving neon, strings of lights, search lights, boats, and music at the doors.
- **Blasts.** A white-hot fireball, black smoke with sparks in it, and flames that burn on for a while. People and officers who are hurt by one but not killed are thrown to the ground.
- **Hands and feet.** A shoe stays where it was put down. He leans back to stop, takes real steps to turn, and puts a hand on the wall or the car that is in his way. He gets in by the nearest door, left or right, with his hand on the handle, and steps over the sill.
- **Blows and falls.** A blow pushes a man from the side it comes from. He staggers, catches himself or goes down, and gets up over his hands. Passers-by do the same, and shout.
- **How cars drive.** The nose dives under the brakes, the body leans in the bends, and the wheels climb a kerb one by one. On a wet road the grip goes, spray follows the wheels, and tracks stay behind.
- **What a crash leaves.** What was hit is what is dented: a nose round a tree, a flank along a wall. Glass cracks before it breaks, and each knock is heard when it is seen.
- **Faces and clothes.** Brows, eyes, teeth and beards that stand a close look, a face for pain, fear and strain, and leather, wool and cotton that look like themselves.
- **Picture quality.** Three levels in the settings: Saver, Balanced and Sharp. The sharpness follows the frame times. A Mac begins with Balanced, which allows up to 60 fps; other computers draw the full picture until you choose a level.

## Controls

| Input | Action |
| --- | --- |
| Enter / Esc | Start / pause |
| WASD + mouse | Move or drive and look around |
| Left Shift / Left Alt / C | Sprint / walk slowly / crouch |
| Space | Jump on foot or pull the handbrake in a car |
| F | Enter or leave a vehicle. At the shop counter, browse or equip the selected item and leave. |
| 1 to 6 / G / Z / N at the counter | Select a gun, grenade, vest or bundle of yardlong beans |
| E / Q at the counter | Buy or close the shop menu |
| N on foot | Draw or put away the beans after purchase. Left-click to try them on the red bag outside. |
| Hold Tab, move the mouse, release Tab | Choose a weapon |
| 1 to 6 / Q | Weapons 1 to 6 / put the weapon away |
| Right mouse / left mouse / R | Aim / fire / reload |
| Z | Punch |
| G | Throw a grenade on foot or from a car |
| V / H | Change the view / sound the horn |
| L | Change the time of day |
| K | Film camera while driving (newer than 1.0.1) |
| F8 / F9 | Let him play by himself / save a film (newer than 1.0.1) |
| [ / ] | Previous / next character |
| M / F1 | Toggle the map / HUD |

[Build yourself (optional developer guide)](docs/build.md)

[Guide to the source code, in Chinese](docs/code.zh.md)
