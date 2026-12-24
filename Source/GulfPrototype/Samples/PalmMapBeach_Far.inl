// SAMPLE TABLE. The real table names houses and a paint of the bought map 'Beach City' and is not part of this repository.
// Put your own under the same file name in ../Measured. This one has no rows: nothing is added behind the walls, and the windows of the far houses stay dark.
//   PALM_FAR_ROOM(Path)        the paint of a window with a lit room behind the glass
//   PALM_FAR_HOUSE(Mesh, X, Y, Z, Yaw, Size)       one more of the map's own far houses, where the map ends; cm and degrees
//   PALM_FAR_WINDOW(Mesh, X, Y, Z, Yaw, Wide, High, Kind)      a window on the walls of such a house, in the mesh's own space: its middle, which way it looks,
//                              how large it is, and 0 a room, 1 a small one, 2 a shop, 3 a door. All windows of a mesh stand together.
#ifndef PALM_FAR_ROOM
#define PALM_FAR_ROOM(Path)
#endif
#ifndef PALM_FAR_HOUSE
#define PALM_FAR_HOUSE(Mesh, X, Y, Z, Yaw, Size)
#endif
#ifndef PALM_FAR_WINDOW
#define PALM_FAR_WINDOW(Mesh, X, Y, Z, Yaw, Wide, High, Kind)
#endif
#undef PALM_FAR_ROOM
#undef PALM_FAR_HOUSE
#undef PALM_FAR_WINDOW
