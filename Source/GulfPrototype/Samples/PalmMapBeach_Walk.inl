// SAMPLE TABLE. The real table is measured from the bought map 'Beach City' and is not part of this repository.
// Every number and name below is a placeholder in the right form; put your own measurement of the map you own in ../Measured, under the same file name.
#if !defined(PALM_WALK_SPOT) && !defined(PALM_WALK_STRIP) && !defined(PALM_WALK_TERRACE) && !defined(PALM_WALK_STARTROW)
#define PALM_WALK_SPOT(Kind, X, Y, Z, Yaw) {Kind, X, Y, Z, Yaw},
#define PALM_WALK_INL_OWN_SPOT
#endif
#ifndef PALM_WALK_SPOT
#define PALM_WALK_SPOT(Kind, X, Y, Z, Yaw)
#define PALM_WALK_INL_OWN_SPOT
#endif
#ifndef PALM_WALK_STRIP
#define PALM_WALK_STRIP(Id, Tier, X0, Y0, Z0, X1, Y1, Z1, Half, Clear, Dip)
#define PALM_WALK_INL_OWN_STRIP
#endif
#ifndef PALM_WALK_TERRACE
#define PALM_WALK_TERRACE(Id, X0, Y0, X1, Y1, Z, Tables, Chairs)
#define PALM_WALK_INL_OWN_TERRACE
#endif
#ifndef PALM_WALK_STARTROW
#define PALM_WALK_STARTROW(I, X, Y, Z, Yaw)
#define PALM_WALK_INL_OWN_STARTROW
#endif
PALM_WALK_SPOT(2, 0.0f, 0.0f, 0.0f, 0.0f)
PALM_WALK_STRIP(0, 0, 0.0f, 0.0f, 0.0f, 1000.0f, 0.0f, 0.0f, 100.0f, 100.0f, 0.0f)
PALM_WALK_TERRACE(0, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0)
PALM_WALK_STARTROW(0, 0.0f, 0.0f, 0.0f, 0.0f)
#ifdef PALM_WALK_INL_OWN_SPOT
#undef PALM_WALK_SPOT
#undef PALM_WALK_INL_OWN_SPOT
#endif
#ifdef PALM_WALK_INL_OWN_STRIP
#undef PALM_WALK_STRIP
#undef PALM_WALK_INL_OWN_STRIP
#endif
#ifdef PALM_WALK_INL_OWN_TERRACE
#undef PALM_WALK_TERRACE
#undef PALM_WALK_INL_OWN_TERRACE
#endif
#ifdef PALM_WALK_INL_OWN_STARTROW
#undef PALM_WALK_STARTROW
#undef PALM_WALK_INL_OWN_STARTROW
#endif
