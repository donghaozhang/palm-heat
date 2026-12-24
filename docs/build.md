# Build yourself

This guide is for developers working with the original Unreal project. [Install the compiled game](../README.md#install-on-windows)

## Package a Windows release

Run the [Windows release builder](https://github.com/david-higgsfield/palm-heat/releases/download/v1.0.1/Palm-Heat-Windows-Builder.exe) beside the original `Game` folder. The build PC needs Unreal Engine 5.8 and about 100 GB free. The builder checks the Microsoft C++ tools and Windows SDK and creates the player package in `1.0.1\Installer`.

[Download the developer ZIP with the English guide](https://github.com/david-higgsfield/palm-heat/releases/download/v1.0.1/Palm-Heat-Windows-Builder.zip)

## Run in Unreal Editor

1. Install Unreal Engine 5.9 Preview 1 with its C++ build tools.
2. Open `GulfPrototype.uproject` and build the `GulfPrototypeEditor` target in Development. The editor opens the Beach City map by default. That map is bought and is not in the repository; without it the editor starts with an empty level.
3. To play the Beach City scene with the daytime lighting, traffic, police and destructible hotel, run this command from the project directory in a POSIX shell with `UnrealEditor` on your path.

```sh
UnrealEditor "$PWD/GulfPrototype.uproject" -game -culture=en
```

With `-game`, and in a packaged build, the game module puts the switches of the 1.0.1 release on its own command line. They are in `GReleaseSwitches`, in [GulfPrototype.cpp](../Source/GulfPrototype/GulfPrototype.cpp). A switch that you give yourself wins: `-PalmTrafficCount=20` drives 20 cars instead of 80. `-PalmBare` leaves them all off. Play In Editor and commandlets do not get them.

### Let it play by itself

`-PalmPlaytest=tour` plays a script of [Tools/Playtest](../Tools/Playtest): it walks, drives, shoots, takes pictures, measures frame times and quits. [PalmPlaytest.cpp](../Source/GulfPrototype/PalmPlaytest.cpp) lists the steps a script can have. With `early` as its first step a script does not wait until the city stands, and `shotui` takes a picture with everything the interface draws; the title picture of the start only shows in a playtest with `-PalmCover=1`. Pictures and `results.json` go to `Saved/Playtest/tour`. The game does not pause itself during a playtest when another program is in front. A script that presses the development keys (K, B, 7 and so on) needs `-PalmDevKeys`. With Unreal 5.9, `-AgentMode` keeps the window off the screen:

```sh
UnrealEditor "$PWD/GulfPrototype.uproject" -game -AgentMode -nosound -windowed -ResX=1920 -ResY=1080 -PalmPlaytest=tour
```

The release draws at full resolution with a long view distance. For a slower computer, add `"-ExecCmds=r.ScreenPercentage 60, r.ViewDistanceScale 1"`.

`-PalmNight=1` loads the lighting level on which the presets build their scenes: `-PalmLookPreset=RefDay` (the default), `BlueDay`, `CloudDay` or `Night`.
