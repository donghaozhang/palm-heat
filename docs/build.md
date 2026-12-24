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

`-PalmPlaytest=tour` plays a script of [Tools/Playtest](../Tools/Playtest): it walks, drives, shoots, takes pictures, measures frame times and quits. [PalmPlaytest.cpp](../Source/GulfPrototype/PalmPlaytest.cpp) lists the steps a script can have. With `early` as its first step a script does not wait until the city stands, `shotui` takes a picture with everything the interface draws, and `film NAME` … `film` puts a film of what lies between into the same folder; the title picture of the start only shows in a playtest with `-PalmCover=1`. Pictures and `results.json` go to `Saved/Playtest/tour`. The game does not pause itself during a playtest when another program is in front. A script that presses the development keys (K, B, 7 and so on) needs `-PalmDevKeys`. With Unreal 5.9, `-AgentMode` keeps the window off the screen:

```sh
UnrealEditor "$PWD/GulfPrototype.uproject" -game -AgentMode -nosound -windowed -ResX=1920 -ResY=1080 -PalmPlaytest=tour
```

`-PalmAuto=1`, or F8 in the game, lets the hero play by himself: he strolls, takes a car, gives lifts and gets into trouble. He does two things on foot before he looks for a car; to send him to one at once, run `palm.Auto.Do cruise`, or `palm.Auto.Do fares` to see him give lifts. If he already sits in a car, use `palm.Auto.Do drive`: the other two make him get out first. In a traffic jam he goes round it, turns off into a side street, or gets out and walks. With `palm.Auto.Patience 0` he does neither: a car can come first, and in a jam he waits. With `palm.Auto.Fidget 1` he presses keys at random as well, which finds what no script thinks of. The game keeps the last seconds in memory and writes a small film into `Saved/Clips` when there is a crash, a blast or a chase, when he gets stuck, and when you press F9. `-PalmClips=0` turns that off. In a playtest it is off unless you give `-PalmClips=1`. With `-NonRealtimeAudio` in place of `-nosound` the films have sound, and the loudspeaker stays silent. For a film that runs evenly on any machine, add `-UseFixedTimeStep -FPS=60` and let the script run `palm.Clips.Rate 60`: every frame is a sixtieth of a second then, however long it takes to draw, so you can turn the quality up as far as you like.

On a Mac the quality chosen in the settings decides how the picture is drawn: Balanced at first, up to 60 frames a second, and the sharpness goes up and down with the frame times. A playtest and the profiles for stills keep the fixed numbers of [DefaultDeviceProfiles.ini](../Config/DefaultDeviceProfiles.ini), unless you give `-PalmQuality=1` (Saver), `2` (Balanced) or `3` (Sharp). `-DP=MacFull` draws everything as the release ships it. On other computers the game draws at full resolution with a long view distance, as the release does; for a slower one, add `"-ExecCmds=r.ScreenPercentage 60, r.ViewDistanceScale 1"`.

`-PalmNight=1` loads the lighting level on which the presets build their scenes. With `-PalmLookPreset=RefDay`, the default, the clock takes over: the game begins under a low golden sun and the hours go by from there, except in a playtest, where they stand still until the script runs `palm.Weather.Clock 1`. The clock leaves `BlueDay`, `CloudDay` and `Night` alone. `palm.Weather 0` turns it off and shows `RefDay` itself.
