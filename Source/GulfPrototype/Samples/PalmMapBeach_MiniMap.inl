// SAMPLE TABLE. The real table is measured from the bought map 'Beach City' and is not part of this repository.
// Every number and name below is a placeholder in the right form; put your own measurement of the map you own in ../Measured, under the same file name.
#pragma once

namespace PalmMapBeach
{

static inline float MapEast(const FVector& World)  { return (1.f*float(World.X) + 0.f*float(World.Y)) * 0.01f; }
static inline float MapNorth(const FVector& World) { return (0.f*float(World.X) + -1.f*float(World.Y)) * 0.01f; }

static inline float DirEast(const FVector& Dir)  { return 1.f*float(Dir.X) + 0.f*float(Dir.Y); }
static inline float DirNorth(const FVector& Dir) { return 0.f*float(Dir.X) + -1.f*float(Dir.Y); }

constexpr float BoundsWest = -500.f, BoundsEast = 500.f, BoundsSouth = -500.f, BoundsNorth = 500.f;

constexpr float StartEast = 0.f, StartNorth = 0.f, FirstStretchSouth = -100.f, FirstStretchNorth = 100.f;

enum EKind : uint8 { K_Sea, K_Land, K_Beach, K_Park, K_Path, K_Plaza, K_Backdrop, K_Road, K_Junction, K_Alley, K_Pavement, K_Terrace, K_Building, K_Pool, KindCount };

static const FLinearColor KindColor[KindCount] = {
    FLinearColor(0.025f, 0.150f, 0.180f, 1.f),
    FLinearColor(0.210f, 0.300f, 0.250f, 1.f),
    FLinearColor(0.770f, 0.660f, 0.430f, 1.f),
    FLinearColor(0.240f, 0.440f, 0.220f, 1.f),
    FLinearColor(0.720f, 0.700f, 0.620f, 1.f),
    FLinearColor(0.280f, 0.360f, 0.310f, 1.f),
    FLinearColor(0.150f, 0.210f, 0.200f, 1.f),
    FLinearColor(0.800f, 0.840f, 0.750f, 1.f),
    FLinearColor(0.800f, 0.840f, 0.750f, 1.f),
    FLinearColor(0.620f, 0.660f, 0.590f, 1.f),
    FLinearColor(0.520f, 0.570f, 0.500f, 1.f),
    FLinearColor(0.340f, 0.390f, 0.320f, 1.f),
    FLinearColor(0.085f, 0.125f, 0.135f, 1.f),
    FLinearColor(0.420f, 0.860f, 0.720f, 1.f),
};
enum : uint8 { ShowMini = 1, ShowBig = 2 };

static const TCHAR* const Landmarks[] = { TEXT("HOTEL CORALINA"), TEXT("SEAGLASS"), TEXT("MARISOL"), TEXT("HOTEL LAGUNA"), TEXT("HOTEL EVENTIDE"), TEXT("HOTEL PALMERA"), TEXT("HOTEL SOLANA"), TEXT("ALCAZAR") };

struct FRect { float E0, N0, E1, N1; uint8 Kind; uint8 Show; int16 Landmark; };
constexpr int32 GroundCount = 1;
static const FRect Rects[] = {
    { -100.f, -100.f, 100.f, 100.f, K_Land, ShowMini | ShowBig, -1 },
};
constexpr int32 RectCount = 1;

struct FLine { float E0, N0, E1, N1; float Width; uint8 Kind; uint8 Show; };
static const FLine Lines[] = {
    { -100.f, 0.f, 100.f, 0.f, 10.f, K_Road, ShowMini | ShowBig },
};
constexpr int32 LineCount = 1;

constexpr float SeaSurfaceZ = -500.f;
struct FShore { float N0, N1, WaterEast; };
static const FShore Shore[] = {
    { -500.f, 500.f, 200.f },
};
struct FPark { float N0, N1, WestE, EastE; };
static const FPark Park[] = {
    { -100.f, 100.f, 50.f, 80.f },
};

static inline float WaterEast(float N)
{
    const int32 Count = UE_ARRAY_COUNT(Shore);
    const int32 I = FMath::Clamp(int32(FMath::FloorToFloat((N - Shore[0].N0) / (Shore[0].N1 - Shore[0].N0))), 0, Count - 1);
    return Shore[I].WaterEast;
}

static const TCHAR* const StreetNames[] = { TEXT("WASHINGTON AVENUE"), TEXT("COLLINS AVENUE"), TEXT("OCEAN DRIVE"), TEXT("5TH STREET"), TEXT("8TH STREET"), TEXT("11TH STREET"), TEXT("14TH STREET"), TEXT("OCEAN COURT"), TEXT("LINCOLN ROAD") };

struct FStreet { float E0, N0, E1, N1; float Half; float Reach; uint8 Name; };
static const FStreet Streets[] = {
    { -100.f, 0.f, 100.f, 0.f, 5.f, 12.f, 0 },
};

static inline const TCHAR* Street(float E, float N)
{
    for (const FStreet& S : Streets)
    {
        const float DE = S.E1 - S.E0, DN = S.N1 - S.N0, LL = DE*DE + DN*DN;
        const float T = LL > 0.f ? FMath::Clamp(((E - S.E0)*DE + (N - S.N0)*DN) / LL, 0.f, 1.f) : 0.f;
        const float QE = S.E0 + T*DE - E, QN = S.N0 + T*DN - N;
        if (QE*QE + QN*QN <= FMath::Square(S.Reach)) return StreetNames[S.Name];
    }
    return nullptr;
}

struct FZone { float E0, N0, E1, N1; const TCHAR* Name; };
static const FZone Zones[] = {
    { -100.f, -100.f, 100.f, 100.f, TEXT("DISTRICT") },
};

static inline bool Built(float E, float N)
{
    for (const FRect& R : Rects)
        if (R.Kind >= K_Plaza && (R.Show & ShowBig) && E >= R.E0 && E < R.E1 && N >= R.N0 && N < R.N1) return true;
    for (const FLine& L : Lines)
    {
        const float DE = L.E1 - L.E0, DN = L.N1 - L.N0, LL = DE*DE + DN*DN;
        const float T = LL > 0.f ? FMath::Clamp(((E - L.E0)*DE + (N - L.N0)*DN) / LL, 0.f, 1.f) : 0.f;
        const float QE = L.E0 + T*DE - E, QN = L.N0 + T*DN - N;
        if (QE*QE + QN*QN <= FMath::Square(L.Width * 0.5f)) return true;
    }
    return false;
}
static inline const TCHAR* District(float E, float N)
{
    if (E >= WaterEast(N)) return TEXT("ATLANTIC OCEAN");
    if (E >= 14.f && !Built(E, N))
    {
        for (const FPark& P : Park) if (N >= P.N0 && N < P.N1) { if (E >= P.WestE && E < P.EastE) return TEXT("PALM PARK"); break; }
        return TEXT("SOUTH BEACH");
    }
    for (const FZone& Z : Zones) if (E >= Z.E0 && E < Z.E1 && N >= Z.N0 && N < Z.N1) return Z.Name;
    return TEXT("");
}

struct FPlace { float East, North; const TCHAR* Name; uint8 Role; };
static const FPlace Places[] = {
    { 0.f, 0.f, TEXT("PLACE"), 0 },
};

struct FLabel { float East, North, Angle, Size; uint8 Align, Tone, Role; float FromEast, FromNorth; const TCHAR* Name; };
static const FLabel Labels[] = {
    { 0.f, 0.f, 0.f, 12.f, 0, 0, 0, 0.f, 0.f, TEXT("PLACE") },
};
constexpr int32 LabelCount = 1;
}
