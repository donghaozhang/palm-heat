# Sample tables

Thirteen tables of the beach city, `PalmMapBeach_*.inl`, are measured from a bought map, so the real ones are not in this repository. The files with those names here are samples: the right form, a few invented rows. The game compiles and starts with them, but the traffic has one made-up loop, nothing can be knocked over and the mini map is a placeholder. Without real rows the empty streets behind the front stay empty, nobody sits on the chairs or waits at a door, no town stands behind the walls and no window is lit in the far houses, and the gulls fly to the right of the picture.

If you own the map, put your own measurements under the same file names in `Source/GulfPrototype/Measured/`. Git ignores that folder, and the build looks there before it looks here.

UnrealBuildTool does not notice a new folder that holds only `.inl` files. After you create `Measured`, touch `GulfPrototype.Build.cs` once, or keep any `.h` file next to the tables.
