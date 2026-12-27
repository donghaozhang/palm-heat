# Palm Heat supercar fittings

The game reads up to six little-endian `.phc` files from `Resources/PalmDetail`. They contain original fittings, seam curves and baked vehicle-space geometry. The three measured shells, interiors and cooked materials are supplied separately with the game. No editor, Python or loose reference model is required to play a staged build.

## Check or rebuild

Run the following from the repository root with Python 3 and NumPy. The checks also run without the Unreal content.

```sh
python3 -B Tools/Vehicles/coach.py verify
python3 -B Tools/Vehicles/test_coach.py
```

To refit, export the three reference meshes to a private reference directory. Use the names `Scythe.npz`, `Meteora.npz` and `Vespera.npz`. The two arrays used per file are `vertices` (N × 3 finite XYZ positions) and `triangles` (M × 3 zero-based integer indices). Use the LOD0 shell and both doors in the closed pose, transformed to the car frame. Exclude moving wheels. Coordinates are centimetres, X forward, Y right, Z up. The pivot and scale must match the car. Unreal's imported body and doors face backwards in their component frames. Rotate those points 180 degrees about Z **before** adding each bind translation. Export measured coordinates as float32 for repeatable results.

```sh
python3 -B Tools/Vehicles/coach.py fit --reference "$REFERENCE" --out "$CANDIDATES"
python3 -B Tools/Vehicles/coach.py verify --out "$CANDIDATES"
```

Pass `--model` with the short name of a single kit (Scythe, Meteora, Vespera, Solano, Cinder or Sable) to isolate it. The fitter samples mounting surfaces and emits new geometry. It does not copy the source triangles. Check the candidate on the correct vehicle before replacing a staged file. For Meteora, the fitter checks that all engine and support vertices have at least 2 cm of vertical clearance below the reference cover. This measures the closed, undented shell. The Mac application signature covers loose resources. Re-sign a new application after swapping parts.

## What moves

| Car | Fixed fittings | Moving parts |
| --- | --- | --- |
| Scythe | Splitter, cooling channels, heat shields and exhaust | Three linked sections clear the fixed vertical fins and pivot around X −215, Z 105.7. Braking above 32 km/h can request the full 32° stroke. A smaller setting follows cruise speed. |
| Meteora | Under-glass ten-runner intake and cam covers, braced bulkhead, machined fuel cap, rear buttresses, round optics and four exhaust tips | Handles, mirrors and glass trim travel with each door. The rear lip stays fixed. |
| Vespera | Rear engine cover, quarter vanes, window gaskets and lamp surrounds | The two lamp trays turn 19.7° around X 153, Z 65.36. In normal play they open after boarding and close on exit. |
| Solano LM | Blue endurance body on the Meteora chassis, paired stripes, door roundels, fixed high wing and a white ten-spoke wheel | Mirrors and race numbers stay attached to the opening doors. |
| Cinder R | Red sprint body on the Scythe chassis, roof scoop, dorsal fin, bronze swept wheels and side vanes | Retains the pivot and active air brake of Scythe. |
| Sable 88 | Violet wedge on the Vespera chassis, fixed rectangular lights, turbine wheels, rear slats and a low spoiler | The sunset stripes travel with the doors and line up again when closed. The lamp housings are fixed. |

These are visual components. Vehicle forces, collision boxes and door pivots come from the driving system. Brake and headlight indications follow vehicle state. Impact displacement is shared with the opaque fittings using the panel's four local deformation parameters. Additive lamp guides have no such vertex deformation. Their damaged state is handled separately.

## Data contract

* Header fields are four-byte magic, model index, CRC32 of all bytes from offset 12, and number of signed 16-bit seam words. Model order is Scythe, Meteora, Vespera, Solano, Cinder, Sable. The first three indices are unchanged. Seam records give a projection, point count and XY pairs at 0.1 cm precision.
* Fixed body, driver door, passenger door, and front/rear light guides come first. Scythe, Vespera and Cinder add an articulated part. PHK3 appends a lower-detail fixed body. The reader can also load PHK1 for a fixed assembly and PHK2 for a moving one.
* Each part starts with three uint32 counts for vertices, first section indices and second section indices. Each vertex takes 17 bytes. Position is three int16 components in 0.01 cm units, followed by three signed normalized int16 normals and five bytes of colour, roughness and metallic. Each section is a sequence of uint16 triangle indices.
* At bake time identical packed vertices share indices only inside one material section. The street level samples existing rails with a 0.19 cm chord tolerance. The two levels share material slots. Only the fixed body switches at a projected screen size of 0.20. Thin moving parts and guides keep their full meshes. The reported triangle and section counts describe a close shot and exclude the original shell and wheels.
* Failed size, checksum, model, bounds or index checks suppress that car's fittings. `-PalmFactorySupers` bypasses the original three kits for diagnosis and omits the secondary row. The independent wheel upgrade remains active.

## Beach club

The second row shares the cockpit, glass, door hinges, impact shell and tire centres of three existing cars. Each variant has its own kit, wheels, badge and handling values in `PalmCoachLine.h`. Vehicle tags distinguish the variants from the base models on the road. Steering clearance tests use all the triangles in both levels, at neutral suspension height. Check moving suspension and damaged cars in game separately.

The same curb as the starter car has the new vehicles. If a bay is busy or the ground is unsuitable, the fleet checks the next one. A missing kit, missing body pieces or an explicit parked vehicle cap can reduce the lineup. Use `-NoTideCars` for the original row alone. In a scripted run, `-PalmTideReference` keeps the same parking positions and steering angles but fits the base cars for matched photographs. The switch has no effect outside a playtest.

## In-game checks

Use a Development build with the project content available. The game accepts an absolute script path in `-PalmPlaytest`. Run the scripts in separate sessions and point them at different output folders.

```sh
"$GAME" -AgentMode -nosound -windowed -ResX=1920 -ResY=1080 \
  -PalmClips=1 -UseFixedTimeStep -FPS=30 -DP=MacFull -FixedSeed -PalmTrafficCount=0 \
  -PalmPlaytest="$PWD/Tools/Playtest/coach-ignition.txt" \
  -PalmPlaytestOut="$CAPTURE" -PalmPlaytestQuit=3
```

* `palm.Coach.Trace 1` reports changes in deployment and brake state and checks paint/trim damage parameters on impact. `PALM_COACH load`, `mesh` and `fitted` report each step of registration.
* `palm.Coach.LOD 0` uses screen size. Set it to 1 to inspect close detail or 2 to examine the street version. Restore 0 afterwards.
* `palm.Coach.Pods 1` holds Vespera's housings up for static photography. Restore 0 to test normal ignition. It does not turn on a parked car's beams.
* `palm.Wheels.Status` reports the separate wheel styles. `palm.CarCoat`, `palm.CarBody` and `palm.CarShape` control existing body features.

The scripts in `Tools/Playtest` use the original beach-strip parking lineup. Run each with the same flags in a fresh session. Check the `PALM_PLAYTEST done` marker and inspect the movies. The scripted time is independent of render time.

| Script | What to inspect |
| --- | --- |
| `coach-showcase.txt` | Front, flank and rear of all three parked cars, plus a wet-road pass. The lamp trays are held open for this shoot. |
| `coach-deck.txt` | Overhead paths at the carbon canopy, engine glass, intake runners and rear slats. |
| `coach-ignition.txt` | In two views, board Vespera, confirm that light is gated on full extension and exit to close both pods. |
| `coach-airbrake.txt` | Drive Scythe into two brake applications. Compare travel, speed and brake telemetry to the wing. |
| `coach-impact.txt` | Contact the next parked car and reverse away. Inspect the dent and the `matched` count. |
| `coach-lod.txt` | Inspect nine positions with high-detail, low-detail and automatic meshes. |

Fixed-timestep captures show motion and fit. Profile real-time frame rates separately with normal traffic and audio.
