#pragma once

// Places for the promenade additions, not a list of packages or assets.
// X is the *new* glazing plane, Y the centre. Each unit has to find a backing
// wall in the running world before it can contribute light, geometry or bodies.
namespace PalmBoardwalk
{
enum class EFit { Window, Returns, Arcade, Lobby, Band, Patio };
struct FLease
{
    int X, Y, Z, Width;
    int Name, Look;  // PalmFrontArt::Board / PalmFrontShapes scheme
    EFit Fit;
    bool DoorRight;
};

inline constexpr FLease Row[] = {
    // At the pavement cafes all the tables and seating belong to the original
    // street. Only dress the fascia. No new pavement obstacles at either end.
    {-1633, 2950, 50, 754, 24, 1, EFit::Patio, false},
    {-1282, 12150, 50, 686, 16, 2, EFit::Patio, true},
    {-1480, 25650, 50, 382, 27, 5, EFit::Window, false},
    {-1682, 27150, 50, 1100, 23, 4, EFit::Band, false},
    // The hotel on the approach to the changeover. Keep the original
    // garden and curved corners. Nothing new below the awnings opens here.
    {-1620, 30284, 50, 398, 13, 7, EFit::Window, true},
    {-1220, 30984, 50, 390, 13, 7, EFit::Window, false},
    {-1220, 31584, 50, 790, 22, 1, EFit::Returns, false},
    {-1220, 32283, 50, 604, 4, 6, EFit::Returns, true},
    // Leave the actual recess of each arcade empty. The next four bays
    // have independent signs, thresholds and deep shop windows.
    {-1166, 33670, 0, 384, 0, 8, EFit::Lobby, false},
    {-1177, 34242, 0, 720, 2, 0, EFit::Window, true},
    {-1177, 35020, 0, 828, 5, 1, EFit::Window, true},
    {-1177, 35724, 0, 556, 14, 7, EFit::Window, false},
    {-1177, 36204, 0, 380, 27, 5, EFit::Window, false},
    {-1180, 36798, 0, 704, 18, 8, EFit::Arcade, true},
    {-1180, 37548, 0, 704, 22, 8, EFit::Arcade, true},
    {-1166, 38170, 0, 382, 0, 8, EFit::Lobby, true}
};
inline constexpr int Count = int(sizeof(Row) / sizeof(Row[0]));

// Survey of the east-facing hotel windows on this side of the avenue.
// These are world positions. The glazing at the blue hotel steps in by
// 40 cm per floor, independently of the ground-floor arcade or lobby.
struct FUpper
{
    int Tenant, X, Y, Z, Width, Height;
};
inline constexpr FUpper Rooms[] = {
    {5,-1232,30883,708,214,163}, {6,-1232,31283,708,214,163},
    {6,-1232,31683,708,214,163}, {7,-1232,32083,708,214,163},
    {5,-1232,30883,1058,214,163}, {6,-1232,31283,1058,214,163},
    {6,-1232,31683,1058,214,163}, {7,-1232,32083,1058,214,163},
    {8,-1078,33870,618,383,183}, {10,-1078,35170,618,383,183},
    {12,-1078,36270,618,383,183}, {14,-1078,37570,618,383,183},
    {9,-1118,34370,968,383,183}, {11,-1118,35670,968,383,183},
    {13,-1118,36770,968,383,183}, {15,-1118,38070,968,383,183},
    {8,-1158,33670,1318,383,183}, {10,-1158,34870,1318,383,183},
    {12,-1158,36070,1318,383,183}, {14,-1158,37470,1318,383,183},
    // Standard rooms fit two or three 100 cm mullion bays. Keep a few
    // dark sections at the stairs and ends. The 8.5 cm margins let the
    // existing white uprights meet the new returns without coincident faces.
    {9,-1078,34320,618,283,183}, {10,-1078,34720,618,283,183},
    {11,-1078,35620,618,283,183}, {11,-1078,35970,618,183,183},
    {13,-1078,36720,618,283,183}, {13,-1078,37020,618,283,183},
    {15,-1078,38020,618,283,183},
    {8,-1118,33720,968,283,183}, {9,-1118,33970,968,183,183},
    {10,-1118,34820,968,283,183}, {10,-1118,35220,968,283,183},
    {12,-1118,36120,968,283,183}, {12,-1118,36370,968,183,183},
    {14,-1118,37220,968,283,183}, {14,-1118,37620,968,283,183},
    {9,-1158,34120,1318,283,183}, {9,-1158,34470,1318,183,183},
    {10,-1158,35320,1318,283,183}, {11,-1158,35620,1318,283,183},
    {13,-1158,36520,1318,283,183}, {13,-1158,36920,1318,283,183},
    {15,-1158,38020,1318,283,183}
};
inline constexpr int RoomCount=int(sizeof(Rooms)/sizeof(Rooms[0]));
constexpr bool FloorsFit()
{
    for (int I=0; I<RoomCount; ++I)
    {
        const FUpper& A=Rooms[I];
        if (A.Tenant>=8)
        {
            if (A.Z!=618 && A.Z!=968 && A.Z!=1318) return false;
            if (A.X!=-1078-40*((A.Z-618)/350) || A.Height!=183) return false;
            if ((A.Width+17)%100 || (A.Y-(A.Width+17)/2-70)%100) return false;
        }
        if (A.Tenant<0 || A.Tenant>=Count || A.Width<90 || A.Height<85) return false;
        const FLease& Ground=Row[A.Tenant];
        if (A.Z-A.Height/2<Ground.Z+385 || A.X<Ground.X-35 || A.X>Ground.X+130) return false;
        if (A.Y<Ground.Y-Ground.Width/2-28 || A.Y>Ground.Y+Ground.Width/2+28) return false;
        for (int J=0; J<I; ++J)
        {
            const FUpper& B=Rooms[J];
            if ((A.Z-B.Z)*2>=A.Height+B.Height+16 || (B.Z-A.Z)*2>=A.Height+B.Height+16) continue;
            if ((A.Y-B.Y)*2<A.Width+B.Width+32 && (B.Y-A.Y)*2<A.Width+B.Width+32) return false;
        }
    }
    return true;
}
static_assert(FloorsFit(), "Check the upper rooms against their original floor, glass and tenant");

constexpr bool FramesFit()
{
    for (int I = 0; I < Count; ++I)
    {
        const FLease& Spot = Row[I];
        if (Spot.Width < 360 || Spot.Name < 0 || Spot.Name >= 28 || Spot.Look < 0 || Spot.Look >= 10) return false;
        for (int J = 0; J < I; ++J)
            if (Spot.X == Row[J].X && 2 * (Spot.Y - Row[J].Y) < Spot.Width + Row[J].Width) return false;
    }
    return true;
}
static_assert(FramesFit(), "Two businesses share the same piece of pavement");
}
