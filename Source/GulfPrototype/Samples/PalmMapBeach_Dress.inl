// SAMPLE TABLE. The real table names lanes and pieces of the bought map 'Beach City' and is not part of this repository.
// Put your own under the same file name in ../Measured. This one has no rows: the empty streets stay empty, and the gulls fly on the right of the picture.
//   PALM_DRESS_LANE(Lane, Style)   both sides of the streets to furnish, by the lane's number; Style 0 shops, 1 mostly trees
//   PALM_DRESS_PART(Role, Path)    a mesh or a material of the map; what each role is stands in PalmWestEnd.cpp,
//                                  and for 22 in PalmNightWindows.cpp, for 30 and 31 in PalmCafeLights.cpp
//   PALM_DRESS_SHOP(X, Y, Yaw, Over)   a shop front on a wall of the map: its middle, which way it looks, how far the wall above stands out (-1: no sign)
//   PALM_DRESS_SHORE(X, Z)         where the water begins and how high it stands, cm
#ifndef PALM_DRESS_LANE
#define PALM_DRESS_LANE(Lane, Style)
#endif
#ifndef PALM_DRESS_PART
#define PALM_DRESS_PART(Role, Path)
#endif
#ifndef PALM_DRESS_SHOP
#define PALM_DRESS_SHOP(X, Y, Yaw, Over)
#endif
#ifndef PALM_DRESS_SHORE
#define PALM_DRESS_SHORE(X, Z)
#endif
#undef PALM_DRESS_LANE
#undef PALM_DRESS_PART
#undef PALM_DRESS_SHOP
#undef PALM_DRESS_SHORE
