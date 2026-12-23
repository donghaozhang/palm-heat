// SAMPLE TABLE. The real table is measured from the bought map 'Beach City' and is not part of this repository.
// Every number and name below is a placeholder in the right form; put your own measurement of the map you own in ../Measured, under the same file name.
#ifndef PALM_MAP_BEACH_LANES_INL
#define PALM_MAP_BEACH_LANES_INL
namespace PalmMapBeach
{
	struct FLane
	{
		int id; float ax, az, bx, bz;
		const char* street; float speedLimit;
		float width;
		float kerbRoom;
		float stopBack;
		int junctionA, junctionB;
		int next[4]; int nextCount; int nextRing;
		int uturn;
		unsigned char zone; bool ring, entry, exit, heavy;
	};
	struct FJunction { int id; float x, z; unsigned char kind; int arms; float reach; bool signal; };
	struct FCircuit
	{
		const char* name; bool rect; float South, North, West, East;
		int cornerFirst, cornerCount, laneFirst, laneCount;
		unsigned long long laneMask; float lengthM; bool heavy, core;
	};
	struct FRoadRect { float X, Y, yawDeg, halfLength, halfWidth; };

	inline constexpr int LaneCount = 2, LaneCountLoops = 2, LaneCountRing = 2, LaneMaxNext = 4;
	inline constexpr int JunctionCount = 2, CircuitCount = 1, CircuitCountCore = 1, RoadRectCount = 1;
	inline constexpr float LaneOffsetM = 2.5f, RoadSurfaceZCm = 0.0f, KerbHeightCm = 15.f;

	inline constexpr float StartX = 0.0f, StartZ = 0.0f, StartYawDeg = 0.0f;

	inline constexpr FLane Lanes[LaneCount] = {
		{ 0, -100.0f, -2.5f, 100.0f, -2.5f, "STREET", 11.111f, 5.0f, 5.0f, 0.0f, 0, 1, { 1, 0, 0, 0 }, 1, 1, 1, 0, true, false, false, true },
		{ 1, 100.0f, 2.5f, -100.0f, 2.5f, "STREET", 11.111f, 5.0f, 5.0f, 0.0f, 1, 0, { 0, 0, 0, 0 }, 1, 1, 0, 0, true, false, false, true },
	};
	inline constexpr FJunction Junctions[JunctionCount] = {
		{ 0, -110.0f, 0.0f, 0, 1, 10.0f, true },
		{ 1, 110.0f, 0.0f, 0, 1, 10.0f, false },
	};
	inline constexpr int SignalJunctionCount = 1;
	inline constexpr int SignalJunctions[1] = { 0 };

	inline constexpr FCircuit Circuits[CircuitCount] = {
		{ "A", true, -100.0f, 100.0f, -2.5f, 2.5f, 0, 4, 0, 2, 3ull, 410.0f, true, true },
	};
	inline constexpr float CircuitCorners[4][2] = {
		{ -250.0f, -10000.0f }, { -250.0f, 10000.0f }, { 250.0f, 10000.0f }, { 250.0f, -10000.0f },
	};
	inline constexpr int CircuitLanes[2] = { 0, 1 };

	inline constexpr FRoadRect RoadRects[RoadRectCount] = {
		{ 0.0f, 0.0f, 90.0f, 10000.0f, 500.0f },
	};
}
#endif
