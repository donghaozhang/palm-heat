// Reuse the existing city atlas. One mesh for the architecture instead of an
// actor per grille, light strip, drawer, screw or letter. X here is right,
// Y is height and Z is out towards the street (FPalmModel::Put).
#include "PalmPegRest.h"
namespace TideShop
{
using Ink = EPalmInk;
constexpr int32 Lit = FPalmModel::Lamp;
constexpr double Door = -155.;
constexpr double Booth = 425.;
constexpr double PlateDepth = -1350.;
constexpr double Bull = 158.;

FVector Local(double R, double Up, double Out) { return FVector(Out,-R,Up); }
FVector Rack(int32 Row)
{
    if (Row>=PalmArmory::Annex)
    {
        const int32 Bay=Row-PalmArmory::Annex;
        return FVector(-642.,Bay<3?235.:166.,-181.-192.*(Bay%3));
    }
    if (Row == PalmArmory::Bean) return FVector(-198.,122.,-608.);
    if (Row == PalmArmory::Vest) return FVector(60.,157.,-706.);
    if (Row == PalmArmory::Grenade) return FVector(60.,225.,-712.);
    // Longest items stand alone with clear space around the muzzle.
    constexpr double Positions[] = {-564.,-351.,-138., -564.,-351.,-138.};
    return FVector(Positions[Row],Row < 3 ? 222. : 151.,-721.);
}

struct FFitout
{
    FPalmModel M;
    TArray<FBox> Blockers;
    void Solid(FVector C, FVector E, Ink Tone, float L = 1.f)
    {
        M.Box(C,E,Tone,L);
        Blockers.Emplace(FBox::BuildAABB(Local(C.X,C.Y,C.Z),FVector(E.Z,E.X,E.Y)));
    }
    // FPalmModel::Box leaves out the face towards the wall. Where one walks round
    // behind a fitting its hollow shows; this shuts it. Two triangles a time.
    void Shut(FVector C, FVector E, Ink Tone, float L = 1.f, int32 Slot = FPalmModel::Solid)
    {
        const double Out = C.Z - E.Z;
        M.Quad({C.X+E.X,C.Y+E.Y,Out},{C.X-E.X,C.Y+E.Y,Out},{C.X-E.X,C.Y-E.Y,Out},{C.X+E.X,C.Y-E.Y,Out},Tone,L,Slot);
    }
    void Band(FVector C, FVector E, Ink Tone)
    {
        M.Box(C,E,Tone,1.22f,Lit);
    }
    void Exterior()
    {
        M.bInside = false;
        // Continuous slab, broad walk from the existing promenade and a shallow threshold.
        Solid({0,-60,-390},{722,60,400},Ink::Steel);
        Solid({Booth,-60,-1120},{295,60,350},Ink::Steel);
        Solid({Door,-56,81},{214,54,72},Ink::Ash);
        Solid({Door,-57,377},{167,51,224},Ink::Bone);
        for (int32 Step = 0; Step < 3; ++Step)
        {
            const double H = -19. - Step * 13., D = 632. + Step * 62.;
            Solid({Door,H-45.,D},{167.,45.,31.},Ink::Ash);
            M.Floor(Door-166.,D-30.,Door+166.,D+30.,H+.28,PalmShopArt::Terrazzo,154.);
            M.Box({Door,H+.49,D+27.},{166.,.32,2.},Ink::Brass);
        }
        M.Floor(Door-165,154,Door+165,598,-5.7,PalmShopArt::Terrazzo,160.);
        M.Floor(Door-213,11,Door+213,151,-1.7,PalmShopArt::Terrazzo,155.);
        for (double Side : {-1.,1.})
        {
            M.Box({Door+Side*157.,-5.25,370.},{2.5,.36,215},Ink::Teal);
            // Anchored bollards outside the door protect the player-sized opening.
            for (const double D : {173.,475.})
            {
                const double R = Door + Side*138.;
                Solid({R,38,D},{8,44,8},Ink::Coal);
                Shut({R,38,D},{8,44,8},Ink::Coal);
                Band({R,71,D},{8.4,2.4,8.4},Ink::Warm);
                Shut({R,71,D},{8.4,2.4,8.4},Ink::Warm,1.22f,Lit);
                M.Box({R,81,D},{9,2,9},Ink::Steel);
                Shut({R,81,D},{9,2,9},Ink::Steel);
                M.Box({R,-4,D},{13,3,13},Ink::Slate);
            }
        }

        // Double skin of the main shop and the longer, narrower range building.
        for (const double R : {-705.,705.})
        {
            Solid({R,176,-388},{15,176,390},Ink::Cream);
            M.Box({R,34,-392},{17,34,387},Ink::Teal);
            M.Box({R,290,-388},{18,6,388},Ink::Coral);
        }
        Solid({0,346,-390},{725,16,400},Ink::Bone);
        Solid({-285,168,-765},{422,168,13},Ink::Slate);
        Solid({Booth,340,-1122},{296,12,358},Ink::Bone);
        Solid({Booth,168,-1460},{296,168,14},Ink::Coal);
        Solid({705,166,-1119},{15,166,346},Ink::Cream);
        Solid({145,166,-954},{14,166,510},Ink::Navy);
        for (const double R : {-548.,-90.,490.})
        {
            M.Box({R,363,-415},{135,7,209},Ink::Slate);
            for (int32 I=0; I<7; ++I) M.Box({R,372,-590.+I*57.},{130,3,24},Ink::Navy);
        }
        M.Box({0,367,-780},{724,10,10},Ink::Teal);
        // The two open display windows have solid kick walls and a grille.
        for (int32 K=0; K<2; ++K)
        {
            const double R = K ? 352. : -508.;
            const double Width = K ? 327. : 181.;
            Solid({R,52,-9},{Width,52,16},Ink::Teal);
            Shut({R,52,-9},{Width,52,16},Ink::Teal);
            M.Tiles(R-Width,7,R+Width,97,7.5,PalmShopArt::Subway,102.);
            M.Box({R,103,0},{Width+3,5,27},Ink::Coal);
            M.Box({R,109,0},{Width+3,1,27},Ink::Brass);
            Shut({R,103,0},{Width+3,5,27},Ink::Coal);
            Shut({R,109,0},{Width+3,1,27},Ink::Brass);
            const int32 Slats=K?21:12;
            for (int32 I=0; I<=Slats; ++I)
            {
                const double X = R + Width * (2. * I / Slats - 1.);
                M.Pipe({X,104,-9},{X,310,-9},2.05,Ink::Slate,1.f,7);
            }
            for (const double Up : {117.,224.,291.}) M.Box({R,Up,-10},{Width,2,2.2},Ink::Slate);
            // The grille also stops the camera and bodies. No invisible wall across the entry.
            Blockers.Emplace(FBox::BuildAABB(Local(R,200,-10),FVector(3.,Width,99.)));
            M.Box({R,246,-11},{Width,36,6},Ink::Teal);
            Shut({R,246,-11},{Width,36,6},Ink::Teal);
            TideNeon::Sign(M,K?TEXT("RANGE"):TEXT("OPEN"),{R,247,1},39.,Ink::Cold);
        }
        for (const double R : {-701.,-323.,14.,693.})
        {
            Solid({R,162,-3},{23,162,23},Ink::Cream);
            Shut({R,162,-3},{23,162,23},Ink::Cream);
            for (int32 J=0; J<3; ++J) M.Box({R + (J-1)*11.,165,21},{2,148,3},Ink::Aqua);
            M.Box({R,26,0},{27,26,25},Ink::Teal);
            Shut({R,26,0},{27,26,25.3},Ink::Teal);       // not in one plane with the kick wall
        }
        // Stepped cornice, cantilevered canopy and neon fascia.
        Solid({0,352,0},{725,56,24},Ink::Teal);
        Shut({0,352,0},{725,56,24},Ink::Teal);
        M.Box({0,354,25},{720,51,4},Ink::Navy);
        for (const double H : {304.,401.})
        {
            M.Box({0,H,29},{738,4,7},Ink::Brass);
            Band({0,H,37},{729,1.7,1.5},Ink::Coral);
        }
        M.Box({0,412,-8},{748,6,65},Ink::Bone);
        M.Box({0,422,-12},{738,5,62},Ink::Teal);
        M.Box({0,287,55},{739,7,94},Ink::Cream);
        Shut({0,287,55},{739,7,94},Ink::Cream);
        M.Box({0,281,134},{741,6,16},Ink::Teal);
        Shut({0,281,134},{741,6,16},Ink::Teal);
        Band({0,280,151},{734,2.1,1.1},Ink::Cold);
        for (int32 I=-4; I<=4; ++I)
        {
            M.Box({I*152.,277,93},{45,3,12},Ink::Slate);
            Band({I*152.,273,93},{43,1,10},Ink::Warm);
        }
        TideNeon::ShopName(M,{0,353,38},76.);
        for (const double Side : {-1.,1.})
        {
            const double C = Side*506.;
            for (const double R : {35.,21.,6.}) TideNeon::Circle(M,{C,353,36},R,3.1,Ink::Coral,true);
            for (const double H : {339.,353.,367.})
                Band({Side*625.,H,32},{64,2,2},Ink::Mint);
        }
        // Louvres on the flanks prevent the shell reading as a solid box at an oblique angle.
        for (double Side : {-1.,1.})
        {
            for (int32 I=0; I<7; ++I)
            {
                const double D = -85.-I*95.;
                M.Box({Side*722.,193,D},{4,64,41},Ink::Navy);
                for (int32 J=0; J<9; ++J) M.Box({Side*727.,137.+J*14.,D},{6,2,40},Ink::Steel);
            }
        }
    }

    void SalesFloor()
    {
        M.bInside = false;
        M.Floor(-686.,-759.,687.,8.,.22,PalmShopArt::Terrazzo,190.);
        M.Box({Door,.7,-69},{128,.43,59},Ink::Slate);
        for (int32 I=0; I<13; ++I) M.Box({Door,1.21,-120.+8.*I},{124,.22,1.7},Ink::Coal);
        M.Box({-274.,.58,-447.},{388.,.28,90.},Ink::Navy);
        for (const double Z : {-532.,-361.}) M.Box({-274.,1.,Z},{385.,.25,1.6},Ink::Gold);
        for (int32 I=0; I<20; ++I)
        {
            const double R=-651.+40.*I;
            M.Box({R,325,-395},{4.5,5.5,366},Ink::Walnut);
        }
        for (double D : {-150.,-390.,-610.})
        {
            M.Box({-265,312,D},{397,4,10},Ink::Coal);
            Shut({-265,312,D},{397,4,10},Ink::Coal);
            for (double R : {-545.,-265.,15.}) Band({R,306,D},{116,2,3},Ink::Warm);
        }
        M.Tiles(-684.,70.,125.,312.,-751.,PalmShopArt::Pegs,120.);
        M.Box({-277,292,-744},{400,25,5},Ink::Navy);
        TideNeon::ShopName(M,{-277,291,-730},38.);
        for (double X : {-670.,-460.,-246.,-29.,123.})
            M.Box({X,177,-738},{3,93,9},Ink::Walnut);
        for (double Up : {118.,188.,262.})
        {
            M.Box({-275,Up,-734},{400,2.4,17},Ink::Wood);
            Band({-275,Up-3,-717},{397,.75,.75},Ink::Warm);
        }
        for (int32 I=0; I<=PalmArmory::Vest; ++I)
        {
            const FVector C=Rack(I);
            // The six silhouettes have different balance points. Rubber
            // sleeves sit under the display meshes, clear of the sight line.
            auto Peg = [&](double R, double Up)
            {
                const double X = C.X + R, Y = C.Y + Up;
                M.Box({X,Y,-746.},{1.9,2.3,2.8},Ink::Brass);
                M.Pipe({X,Y,-744.},{X,Y,-714.},.85,Ink::Coal,1.f,7);
                M.Box({X,Y+.54,-714.},{.93,1.37,.87},Ink::Brass);
            };
            switch (I)
            {
            case 0: Peg(-9.,-12.3); Peg(10.,3.4); break;
            case 1: Peg(-13.,-10.8); Peg(10.,3.0); break;
            case 2: Peg(-32.,-3.3); Peg(24.,2.9); break;
            case 3: Peg(-35.,-2.4); Peg(23.,2.7); break;
            case 4: Peg(-39.,-5.2); Peg(30.,1.7); break;
            case 5: Peg(-31.,-.9); Peg(28.,-.7); break;
            case PalmArmory::Grenade:
                for (double X : {-28.,0.,28.}) Peg(X,6.);
                break;
            case PalmArmory::Vest: Peg(-13.,20.); Peg(13.,20.); break;
            }
            // The last bay is narrower. Its badge used to share the post at
            // X=-29, obscuring G and Z from both the door and the counter.
            const double KeyX = C.X - (I >= PalmArmory::Grenade ? 63. : 85.);
            M.Box({KeyX,C.Y+16.,-741.},{10,11,4},Ink::Navy);
            M.Box({KeyX,C.Y+5.5,-736.5},{10,.5,.6},Ink::Brass);
            const TCHAR* Keys[]={TEXT("1"),TEXT("2"),TEXT("3"),TEXT("4"),TEXT("5"),TEXT("6"),TEXT("G"),TEXT("Z")};
            TideNeon::Sign(M,Keys[I],{KeyX,C.Y+16.,-735.},14.,Ink::Cream,true,.056);
        }
        // Cash desk with recessed fronts, brushed-metal kick and drawer pulls.
        Solid({-268,48,-601},{393,48,46},Ink::Walnut);
        M.Box({-268,99,-598},{402,4,52},Ink::Coal);
        M.Box({-268,104,-598},{401,1.15,51},Ink::Wood);
        M.Box({-268,10,-551},{393,9,4},Ink::Steel);
        Band({-268,91,-550},{394,1.4,2},Ink::Warm);
        for (int32 I=0; I<13; ++I)
        {
            const double R=-627.+I*60.;
            M.Box({R,54,-554},{28,32,1.5},Ink::Teal);
            M.Box({R,75,-551},{12,1,2.5},Ink::Brass);
            M.Box({R,35,-551},{19,1,2.5},Ink::Navy);
        }
        // The produce has its own felt-lined counter tray, clear of the
        // firearm row and viewed from above when selected.
        const FVector Tray=Rack(PalmArmory::Bean);
        M.Box({Tray.X,108.,Tray.Z},{70.,2.5,28.},Ink::Wood);
        M.Box({Tray.X,111.,Tray.Z},{68.,.52,26.},Ink::Coal);
        // Inlaid brass, a stitched rim and two cloth saddles under the pods.
        // The key is inset from the left edge so the buy menu cannot crop it.
        for (double Side : {-1.,1.})
        {
            M.Box({Tray.X+Side*69.,113.,Tray.Z},{1.5,4.,28.},Ink::Brass);
            M.Box({Tray.X,113.,Tray.Z+27.*Side},{69.,4.,1.},Ink::Walnut);
            M.Box({Tray.X,117.1,Tray.Z+27.*Side},{68.,.12,.29},Ink::Brass,1.28f);
            M.Box({Tray.X+Side*61.,111.61,Tray.Z},{.18,.08,20.},Ink::Brass,.69f);
            for (int32 I=-19; I<=19; ++I)
                M.Box({Tray.X+3.1*I,111.61,Tray.Z+Side*19.9},{.94,.08,.19},Ink::Brass,.74f);
            for (double End : {-1.,1.})
                M.Blob({Tray.X+Side*69.,117.,Tray.Z+End*22.8},{.91,.38,.91},8,3,Ink::Gold);
            const double R=Tray.X+Side*27.;
            const double H=Side<0. ? 118. : 119.;
            M.Box({R,114.,Tray.Z},{3.1,2.65,15.4},Ink::Walnut);
            M.Box({R,H-1.28,Tray.Z},{2.96,1.28,15.2},Ink::Wine);
            for (double End : {-1.,1.})
            {
                M.Box({R,H-.15,Tray.Z+End*14.4},{3.13,1.37,1.13},Ink::Brass);
                M.Box({R,H-.04,Tray.Z+End*14.4},{2.42,1.48,.63},Ink::Walnut);
            }
        }
        const FVector Key(Tray.X-38.,120.,Tray.Z+27.);
        M.Box(Key,{9.1,10.,2.},Ink::Brass);
        M.Box(Key+FVector(0.,0.,2.1),{8.43,9.34,.35},Ink::Teal);
        TideNeon::Sign(M,TEXT("N"),Key+FVector(0.,0.,3.15),12.,Ink::Cream,true,.058);
        // A recessed service return along the left wall keeps the clerk out
        // of every inspection camera and the aisle to the practice bays.
        Solid({-480,48,-371},{36,48,183},Ink::Walnut);
        Solid({-600,48,-226},{84,48,38},Ink::Teal);
        Shut({-600,48,-226},{84,48,38},Ink::Teal);
        M.Box({-480,99,-371},{42,4,183},Ink::Coal);
        M.Box({-480,104,-371},{41,1.15,183},Ink::Wood);
        M.Box({-601,99,-226},{79,4,44},Ink::Coal);
        M.Box({-601,104,-226},{80,1.15,43},Ink::Wood);
        Shut({-601,99,-226},{79,4,44},Ink::Coal);
        Shut({-601,104,-226},{80,1.15,43},Ink::Wood);
        Band({-440.,91.,-371.},{2,1.4,181},Ink::Warm);
        Band({-562.,91.,-185.},{122,1.4,2},Ink::Warm);
        for (int32 I=0; I<6; ++I)
        {
            const double D = -220. - I*60.;
            M.Box({-443.,54,D},{1.5,32,28},Ink::Teal);
            M.Box({-440.,75,D},{2.5,1,12},Ink::Brass);
            M.Box({-440.,35,D},{2.5,1,19},Ink::Navy);
        }
        M.Origin={-476.,0.,-347.}; M.Yaw=90.;
        M.Box({0,110,0},{27,5,20},Ink::Steel);
        M.Box({0,121,11},{24,9,9},Ink::Coal);
        Shut({0,110,0},{27,5,20},Ink::Steel);
        Shut({0,121,11},{24,9,9},Ink::Coal);
        // Recessed customer display, status LED, till drawer and receipt slot.
        M.Box({0,123,20.5},{20,5,.65},Ink::Navy);
        TideNeon::Sign(M,TEXT("OPEN"),{0,123,21.6},5.7,Ink::Mint,true,.058);
        Band({16.8,123,21.5},{.92,.7,.4},Ink::Mint);
        M.Box({0,110,20.6},{24,3.6,.8},Ink::Coal);
        M.Box({0,110,21.6},{7.5,.64,.5},Ink::Brass);
        M.Box({-13,130.6,11},{7,.66,2.4},Ink::Slate);
        M.Box({-13,134.5,11},{5.6,3.5,.36},Ink::Bone);
        for (int32 I=0; I<3; ++I) M.Box({-13,133.+I*1.5,11.43},{4.-I*.55,.19,.11},Ink::Slate);
        for (int32 C=0; C<7; ++C)
            for (int32 J=0; J<3; ++J) M.Box({-15.+C*5.,116.,-15.+J*5.},{1.9,1,1.9},C==6 ? Ink::Orange : Ink::Bone);
        M.Box({-79.,106.,0.},{22,.9,14},Ink::Bone);
        M.Box({-79.,107.,-8.},{17,.3,2},Ink::Teal);
        for (int32 I=0; I<3; ++I) M.Box({-78.,107.,-2.+I*5.},{15,.3,.55},Ink::Slate);
        M.Origin=FVector::ZeroVector; M.Yaw=0.;
        // Dark timber slats break up the interior side wall.
        for (int32 I=0; I<37; ++I)
        {
            const FVector Slat(-686.,156.,-25.-I*20.);
            M.Box(Slat,{5.,150,4.},Ink::Wood);
            Shut(Slat,{5.,150,4.},Ink::Wood);
        }
        // The return wall is a separate bay, using the existing gap
        // behind the register. No stock intersects the clerk's aisle.
        M.Origin={-675.,0.,-373.}; M.Yaw=90.;
        M.Box({0,203,-1.},{302.,104.,4.},Ink::Navy);
        M.Tiles(-292.,125.,292.,268.,3.45,PalmShopArt::Pegs,116.);
        for (const double H : {127.,200.,270.})
        {
            M.Box({0.,H,10.},{298.,1.74,8.},Ink::Walnut);
            Band({0.,H-1.7,18.},{294.,.77,.74},Ink::Warm);
        }
        TideNeon::Sign(M,TEXT("PIER   /   02"),{0.,288.,6.},19.,Ink::Mint);
        for (double X : {-293.,-96.,96.,293.})
            M.Box({X,200.,6.},{1.65,72.,2.8},Ink::Brass);
        const TCHAR* Signs[]={TEXT("7"),TEXT("8"),TEXT("9"),TEXT("0"),TEXT("-"),TEXT("J")};
        for (int32 K=0;K<6;++K)
        {
            const FVector Item=Rack(K+PalmArmory::Annex);
            const double X=-Item.Z-373., H=Item.Y;
            const double Rest=K==4 || K==5 ? 14. : K==1 ? 21. : 33.;
            const int32 Row=K+PalmArmory::Annex;
            const int32 Slot=Row==PalmArmory::Blade?PalmArmory::Guns:PalmArmory::SlotOf(Row);
            TArray<FVector2f> Outline;
            PalmPierArms::Profile(Slot,Outline);
            for (double Side : {-1.,1.})
            {
                const double R=X+Side*Rest;
                const auto Seat=PalmPegRest::Measure(Outline.GetData(),Outline.Num(),PalmPegRest::Width[K],Side*Rest);
                const double At=H-(Seat.Valid()?Seat.Depth:7.);
                M.Box({R,At,6.},{2.,2.6,1.6},Ink::Steel);
                M.Pipe({R,At,6.},{R,At,43.},.72,Ink::Coal,1.f,9);
                M.Pipe({R,At,22.},{R,At,43.},PalmPegRest::Pad,Ink::Black,1.16f,12);
                M.Pipe({R,At,43.},{R,At+2.91,43.},.79,Ink::Brass,1.f,8);
                M.Blob({R,At+2.92,43.},{.81,.46,.81},7,4,Ink::Brass);
                UE_LOG(LogTemp,Display,TEXT("PALM_BAYS seat row=%d side=%.0f fit=%d down=%.3f"),
                    Row,Side,int32(Seat.Valid()),H-At);
            }
            const FVector Label(X-77.,H+15.,10.);
            M.Box(Label,{10.,11.,3.},Ink::Teal);
            TideNeon::Sign(M,Signs[K],Label+FVector(0.,0.,3.7),13.,Ink::Cream,true,.057);
        }
        M.Origin=FVector::ZeroVector; M.Yaw=0.;
    }
};
}
