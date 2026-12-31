#include "PalmMapBeachMM.h"

#include "GulfCharacter.h"
#include "GulfHUD.h"
#include "PalmAction.h"
#include "PalmArmory.h"
#include "PalmCoachLine.h"
#include "PalmText.h"
#include "PalmController.h"
#include "PalmFare.h"
#include "PalmMap.h"
#include "PalmHotelLobby.h"
#include "PalmVehicle.h"
#include "CanvasItem.h"
#include "Fonts/CompositeFont.h"
#include "Misc/Paths.h"
#include "CanvasTypes.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "TextureResource.h"

#include "PalmMapBeach_MiniMap.inl"

CSV_DEFINE_CATEGORY(PalmMM, true);

namespace
{
namespace B = PalmMapBeach;

namespace Nav = PalmMapBeachMM::Style;

FLinearColor Shade(uint32 Hex, float A=1.f)
{
    FLinearColor Result=FLinearColor::FromSRGBColor(FColor(uint8(Hex>>16),uint8(Hex>>8),uint8(Hex)));
    Result.A=A;
    return Result;
}

const FLinearColor Ink=Shade(Nav::Type), Paper=FLinearColor::White, BlueInk=Shade(Nav::Route);
const FLinearColor Retail=Shade(0x7757bd), Muted=Shade(0x5e7386), Shadow=Shade(0x31455e,.14f);

FLinearColor Surface(uint8 Kind)
{
    switch (Kind)
    {
        case B::K_Sea: case B::K_Pool: return Shade(Nav::Water);
        case B::K_Beach: return Shade(Nav::Sand);
        case B::K_Park: return Shade(Nav::Park);
        case B::K_Path: return Shade(0xfffbeb);
        case B::K_Road: case B::K_Junction: return Paper;
        case B::K_Alley: return Shade(Nav::Alley);
        case B::K_Building: return Shade(0xd8dfe6);
        case B::K_Backdrop: return Shade(Nav::Block);
        case B::K_Plaza: case B::K_Terrace: return Shade(0xefe7de);
        case B::K_Pavement: return Shade(0xeceff1);
        default: return Shade(Nav::Land);
    }
}

// Thin, light halos on the map. Use the game's translation and Han fallback
// without the dark drop shadow used for captions over the world.
void MapText(UCanvas* Canvas, const FString& Value, float X, float Y, float Scale, FLinearColor Color, bool Center=false, bool Halo=false)
{
    static const auto Face=[]()
    {
        auto Font=MakeShared<FCompositeFont>(NAME_None,FPaths::EngineContentDir()/TEXT("Slate/Fonts/Roboto-Bold.ttf"),
            EFontHinting::Default,EFontLoadingPolicy::LazyLoad);
        PalmText::AddHan(*Font);
        return Font;
    }();
    FCanvasTextItem Item(FVector2D(X,Y),FText::FromString(PalmText::T(Value)),
                         FSlateFontInfo(Face,FMath::Max(7.f,14.f*Scale)),Color);
    Item.Font=GEngine->GetMediumFont();
    Item.bCentreX=Center;
    if (Halo) Item.EnableShadow(FLinearColor(1,1,1,.95f),FVector2D(1.,1.));
    Canvas->DrawItem(Item);
}

TAutoConsoleVariable<int32> CVarBeachMap(TEXT("palm.BeachMap"), 1,
    TEXT("The Beach City map's own mini map, big map (M), street and district names: 1 on, 0 off (the map is blank there, as the base track left it). Nothing of it runs on the old map."),
    ECVF_Default);

TAutoConsoleVariable<float> CVarBeachMapSpan(TEXT("palm.BeachMap.Span"), 320.f,
    TEXT("Metres the mini map shows across, around him (60 to the whole map); 0 = the whole map with a moving arrow, as the old island's mini map."),
    ECVF_Default);
TAutoConsoleVariable<int32> CVarBeachMapSound(TEXT("palm.BeachMap.Sound"), 1,
    TEXT("The Beach City map's districts choose the ambient loop and the sand steps (waves on the beach and the sea, the park, the alley, the city elsewhere): 1 on, 0 off (no ambient loop, concrete steps, as the base track left this map)."),
    ECVF_Default);
TAutoConsoleVariable<int32> CVarBeachMapSay(TEXT("palm.BeachMap.Say"), 0,
    TEXT("For tests: the next <n> frames write one line PALM_MM for each map that is drawn (where he is, what the window shows, where the arrow is drawn)."),
    ECVF_Default);

struct FView
{
    int32 X0 = 0, Y0 = 0, X1 = 0, Y1 = 0;
    float West = 0, East = 0, South = 0, North = 0;
    float K = 1;
    int32 OffE = 0, OffN = 0;
    int32 PX(float E) const { return X0 + FMath::RoundToInt(E * K) - OffE; }
    int32 PY(float N) const { return Y0 + OffN - FMath::RoundToInt(N * K); }
    FVector2D PF(float E, float N) const { return FVector2D(X0 + double(E) * K - OffE, Y0 + OffN - double(N) * K); }
};

FView MakeView(float X, float Y, float SizePx, float CentreE, float CentreN, float Span)
{
    FView V;
    const int32 Px = FMath::Max(8, FMath::RoundToInt(SizePx));
    V.X0 = FMath::RoundToInt(X);
    V.Y0 = FMath::RoundToInt(Y);
    V.X1 = V.X0 + Px;
    V.Y1 = V.Y0 + Px;
    const float Whole = FMath::Min(B::BoundsEast - B::BoundsWest, B::BoundsNorth - B::BoundsSouth);
    const float Shown = (Span <= 0.f || Span >= Whole) ? Whole : FMath::Max(Span, 60.f);
    V.K = Px / Shown;
    V.West = FMath::Clamp(CentreE - Shown * .5f, B::BoundsWest, B::BoundsEast - Shown);
    V.North = FMath::Clamp(CentreN + Shown * .5f, B::BoundsSouth + Shown, B::BoundsNorth);
    V.East = V.West + Shown;
    V.South = V.North - Shown;
    V.OffE = FMath::RoundToInt(V.West * V.K);
    V.OffN = FMath::RoundToInt(V.North * V.K);
    return V;
}

FView CityView(float W, float H)
{
    const float Size=FMath::Min(H*.84f,W*.62f);
    return MakeView((W-Size)*.5f,(H-Size)*.5f,Size,(B::BoundsWest+B::BoundsEast)*.5f,(B::BoundsSouth+B::BoundsNorth)*.5f,0.f);
}

struct FDrawn { int32 Rects = 0, Tris = 0; };

void AddTri(TArray<FCanvasUVTri>& Tris, const FVector2D& A, const FVector2D& Bq, const FVector2D& C, const FLinearColor& Color)
{
    FCanvasUVTri T;
    T.V0_Pos = A; T.V1_Pos = Bq; T.V2_Pos = C;
    T.V0_UV = T.V1_UV = T.V2_UV = FVector2D(.5, .5);
    T.V0_Color = T.V1_Color = T.V2_Color = Color;
    Tris.Add(T);
}

void DrawTris(UCanvas* Canvas, const TArray<FCanvasUVTri>& Tris)
{
    if (Tris.Num() == 0 || !Canvas) return;
    if (const FTexture* White = Canvas->DefaultTexture ? Canvas->DefaultTexture->GetResource() : nullptr)
    {
        FCanvasTriangleItem Item(Tris, White);
        Item.BlendMode = SE_BLEND_Translucent;
        Canvas->DrawItem(Item);
    }
}

int32 ClipToBox(FVector2D* P, int32 Count, const FView& V)
{
    FVector2D Q[16];
    for (int32 Edge = 0; Edge < 4 && Count > 0; ++Edge)
    {
        const auto Inside = [Edge, &V](const FVector2D& A) -> double
        {
            return Edge == 0 ? A.X - V.X0 : Edge == 1 ? V.X1 - A.X : Edge == 2 ? A.Y - V.Y0 : V.Y1 - A.Y;
        };
        int32 Made = 0;
        for (int32 I = 0; I < Count && Made < 15; ++I)
        {
            const FVector2D& A = P[I];
            const FVector2D& C = P[(I + 1) % Count];
            const double DA = Inside(A), DC = Inside(C);
            if (DA >= 0.) Q[Made++] = A;
            if ((DA >= 0.) != (DC >= 0.)) Q[Made++] = A + (C - A) * (DA / (DA - DC));
        }
        Count = Made;
        for (int32 I = 0; I < Count; ++I) P[I] = Q[I];
    }
    return Count;
}

void DrawTable(AGulfHUD& Hud, UCanvas* Canvas, const FView& V, uint8 Bit, FDrawn& Drawn)
{
    const auto Row = [&](const B::FRect& R)
    {
        if (!(R.Show & Bit) || R.E1 <= V.West || R.E0 >= V.East || R.N1 <= V.South || R.N0 >= V.North) return;
        const int32 XA = FMath::Max(V.PX(R.E0), V.X0), XB = FMath::Min(V.PX(R.E1), V.X1);
        const int32 YA = FMath::Max(V.PY(R.N1), V.Y0), YB = FMath::Min(V.PY(R.N0), V.Y1);
        if (XB <= XA || YB <= YA) return;
        Hud.DrawRect(Surface(R.Kind), XA, YA, XB - XA, YB - YA);
        ++Drawn.Rects;
    };
    const auto Rows = [&](int32 From, int32 To) { for (int32 I = From; I < To; ++I) Row(B::Rects[I]); };
    const auto StreetRow=[](uint8 Kind){return Kind==B::K_Road || Kind==B::K_Junction || Kind==B::K_Alley;};
    // Paint road edges first and then connect the white lanes over them.
    for (int32 I=0; I<B::GroundCount; ++I)
        if (!StreetRow(B::Rects[I].Kind)) Row(B::Rects[I]);
    const FLinearColor Border=Shade(Nav::Casing);
    const int32 Margin=V.K>1.5f ? 2 : 1;
    for (int32 I=0; I<B::GroundCount; ++I)
    {
        const auto& R=B::Rects[I];
        if (!StreetRow(R.Kind) || !(R.Show&Bit) || R.E1<=V.West || R.E0>=V.East || R.N1<=V.South || R.N0>=V.North) continue;
        const int32 X=FMath::Max(V.X0,V.PX(R.E0)-Margin), Y=FMath::Max(V.Y0,V.PY(R.N1)-Margin);
        const int32 X2=FMath::Min(V.X1,V.PX(R.E1)+Margin), Y2=FMath::Min(V.Y1,V.PY(R.N0)+Margin);
        if (X2>X && Y2>Y) Hud.DrawRect(Border,X,Y,X2-X,Y2-Y);
    }
    for (int32 I=0; I<B::GroundCount; ++I)
        if (StreetRow(B::Rects[I].Kind)) Row(B::Rects[I]);
    TArray<FCanvasUVTri> Tris;
    for (const B::FLine& L : B::Lines)
    {
        if (!(L.Show & Bit)) continue;
        const float Half = L.Width * .5f;
        if (FMath::Max(L.E0, L.E1) + Half <= V.West || FMath::Min(L.E0, L.E1) - Half >= V.East ||
            FMath::Max(L.N0, L.N1) + Half <= V.South || FMath::Min(L.N0, L.N1) - Half >= V.North) continue;
        const FVector2D A = V.PF(L.E0, L.N0), C = V.PF(L.E1, L.N1);
        FVector2D Along = C - A;
        if (!Along.Normalize()) continue;
        const FVector2D Side = FVector2D(-Along.Y, Along.X) * FMath::Max(.5, double(Half) * V.K);
        FVector2D P[16] = {A + Side, C + Side, C - Side, A - Side};
        const int32 Count = ClipToBox(P, 4, V);
        for (int32 I = 1; I + 1 < Count; ++I) AddTri(Tris, P[0], P[I], P[I + 1], Surface(L.Kind));
    }
    DrawTris(Canvas, Tris);
    Drawn.Tris += Tris.Num();
    Rows(B::GroundCount, B::RectCount);

    for (const UPalmHotelNew* House : { UPalmHotelNew::Of(&Hud), static_cast<UPalmHotelNew*>(UPalmHotelLobby::In(&Hud)) })
        if (House && House->Stands())
        {
            const FBox2D At = House->Outline();
            const FVector A(At.Min, 0.), C(At.Max, 0.);
            Row({ B::MapEast(A), FMath::Min(B::MapNorth(A), B::MapNorth(C)), B::MapEast(C), FMath::Max(B::MapNorth(A), B::MapNorth(C)), B::K_Building, B::ShowBig | B::ShowMini, -1 });
        }
}

void SpotDisc(UCanvas* Canvas, FVector2D P, double Radius, FLinearColor Color)
{
    TArray<FCanvasUVTri> Mesh;
    Mesh.Reserve(20);
    FVector2D Last=P+FVector2D(Radius,0);
    for (int32 I=1; I<=20; ++I)
    {
        const double A=I*(2.*UE_PI/20.);
        const FVector2D Next=P+FVector2D(FMath::Cos(A)*Radius,FMath::Sin(A)*Radius);
        AddTri(Mesh,P,Last,Next,Color);
        Last=Next;
    }
    DrawTris(Canvas,Mesh);
}

void PinMark(UCanvas* Canvas,FVector2D Tip,float S)
{
    const FVector2D Head=Tip-FVector2D(0,17*S);
    TArray<FCanvasUVTri> Mesh;
    const auto Red=Shade(Nav::Pin);
    AddTri(Mesh,Tip,Head+FVector2D(-9*S,4*S),Head+FVector2D(9*S,4*S),Red);
    DrawTris(Canvas,Mesh);
    SpotDisc(Canvas,Head,10*S,Red);
    SpotDisc(Canvas,Head,4*S,Shade(0xad231a));
}

void DrawJourney(UCanvas* Canvas,const FView& V,const PalmMapBeachMM::FGuidance& Trip,float S)
{
    const auto ToScreen=[&](FVector2D XY){return V.PF(XY.X*.01,-XY.Y*.01);};
    const auto Line=Trip.Line;
    TArray<FCanvasUVTri> Mesh;
    for (int32 Pass=0;Pass<2;++Pass)
    {
        const auto Tint=Pass ? BlueInk : Shade(Nav::Outline);
        for (int32 I=1;I<Line.Num();++I)
        {
            const FVector2D A=ToScreen(Line[I-1]), Bp=ToScreen(Line[I]);
            const auto Along=(Bp-A).GetSafeNormal();
            const auto Side=FVector2D(-Along.Y,Along.X)*((Pass ? 2.0 : 3.25)*S);
            const auto Cap=Along*S;
            FVector2D P[16]={A+Side-Cap,Bp+Side+Cap,Bp-Side+Cap,A-Side-Cap};
            const int32 Count=ClipToBox(P,4,V);
            for (int32 J=1;J+1<Count;++J) AddTri(Mesh,P[0],P[J],P[J+1],Tint);
        }
    }
    DrawTris(Canvas,Mesh);
    if (Trip.bStop)
    {
        const FVector2D End=ToScreen(FVector2D(Trip.Stop));
        if (End.X>=V.X0+10*S && End.X<=V.X1-10*S && End.Y>=V.Y0+27*S && End.Y<=V.Y1)
            PinMark(Canvas,End,S);
    }
}

struct FArrowArt
{
    float Length = 0.f, EdgePx = 0.f, Half = 0.f;
    TWeakObjectPtr<UTexture2D> Fill, Edge;
};

UTexture2D* CoverageTexture(int32 Side, const TArray<float>& Coverage)
{
    UTexture2D* Texture = UTexture2D::CreateTransient(Side, Side, PF_B8G8R8A8);
    if (!Texture || !Texture->GetPlatformData() || Texture->GetPlatformData()->Mips.Num() == 0) return nullptr;
    Texture->SRGB = false;
    Texture->Filter = TF_Bilinear;
    Texture->AddressX = TA_Clamp;
    Texture->AddressY = TA_Clamp;
    Texture->NeverStream = true;
    FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
    if (uint8* Data = static_cast<uint8*>(Mip.BulkData.Lock(LOCK_READ_WRITE)))
    {
        for (int32 I = 0; I < Side * Side; ++I)
        {
            Data[I * 4 + 0] = 255; Data[I * 4 + 1] = 255; Data[I * 4 + 2] = 255;
            Data[I * 4 + 3] = uint8(FMath::Clamp(Coverage[I], 0.f, 1.f) * 255.f + .5f);
        }
    }
    Mip.BulkData.Unlock();
    Texture->UpdateResource();
    Texture->AddToRoot();
    return Texture;
}

void TriangleCoverage(int32 Side, const FVector2D& A, const FVector2D& Bq, const FVector2D& C, TArray<float>& Out)
{
    Out.SetNumZeroed(Side * Side);
    const auto EdgeSide = [](const FVector2D& P, const FVector2D& Q, const FVector2D& R) { return (Q.X - P.X) * (R.Y - P.Y) - (Q.Y - P.Y) * (R.X - P.X); };
    const double Turn = EdgeSide(A, Bq, C) >= 0. ? 1. : -1.;
    for (int32 Y = 0; Y < Side; ++Y)
        for (int32 X = 0; X < Side; ++X)
        {
            int32 Hit = 0;
            for (int32 J = 0; J < 4; ++J)
                for (int32 I = 0; I < 4; ++I)
                {
                    const FVector2D P(X + (I + .5) * .25, Y + (J + .5) * .25);
                    if (EdgeSide(A, Bq, P) * Turn >= 0. && EdgeSide(Bq, C, P) * Turn >= 0. && EdgeSide(C, A, P) * Turn >= 0.) ++Hit;
                }
            Out[Y * Side + X] = Hit / 16.f;
        }
}

const FArrowArt* ArrowArt(float Length, float EdgePx)
{
    static FArrowArt Kept[4];
    static int32 Used = 0;
    for (int32 I = 0; I < Used; ++I)
        if (FMath::IsNearlyEqual(Kept[I].Length, Length, .01f) && FMath::IsNearlyEqual(Kept[I].EdgePx, EdgePx, .01f))
            return Kept[I].Fill.IsValid() && Kept[I].Edge.IsValid() ? &Kept[I] : nullptr;
    if (Used >= int32(UE_ARRAY_COUNT(Kept))) return nullptr;
    FArrowArt& Art = Kept[Used++];
    Art.Length = Length;
    Art.EdgePx = EdgePx;

    const double L = Length;
    const FVector2D Tip(0., -1.2 * L), Left(-.7 * L, .7 * L), Right(.7 * L, .7 * L);
    const double Base = (Right - Left).Size(), Leg = (Tip - Left).Size(), Around = Base + 2. * Leg;
    const FVector2D In = (Tip * Base + Left * Leg + Right * Leg) / Around;
    const double Radius = Base * (1.9 * L) / Around;
    const double Grow = Radius > 0. ? (Radius + EdgePx) / Radius : 1.;
    const FVector2D TipE = In + (Tip - In) * Grow, LeftE = In + (Left - In) * Grow, RightE = In + (Right - In) * Grow;
    Art.Half = FMath::CeilToFloat(float(FMath::Max(TipE.Size(), LeftE.Size())) + 1.5f);
    const int32 Side = FMath::Clamp(FMath::RoundToInt(Art.Half * 4.f), 16, 256);
    const double K = Side / (2. * Art.Half);
    const FVector2D Mid(Side * .5, Side * .5);
    TArray<float> Coverage;
    TriangleCoverage(Side, Mid + Tip * K, Mid + Left * K, Mid + Right * K, Coverage);
    Art.Fill = CoverageTexture(Side, Coverage);
    TriangleCoverage(Side, Mid + TipE * K, Mid + LeftE * K, Mid + RightE * K, Coverage);
    Art.Edge = CoverageTexture(Side, Coverage);
    UE_LOG(LogTemp, Display, TEXT("PALM_MM arrow art length=%.1f edge=%.1f square=%.0f px texture=%d px made=%d"), Length, EdgePx, Art.Half * 2.f, Side,
        Art.Fill.IsValid() && Art.Edge.IsValid() ? 1 : 0);
    return Art.Fill.IsValid() && Art.Edge.IsValid() ? &Art : nullptr;
}

void DrawArrow(UCanvas* Canvas, const FVector2D& At, const FVector2D& Forward, float Length, float EdgePx, const FLinearColor& FillColor = BlueInk)
{
    FVector2D F = Forward;
    if (!F.Normalize()) F = FVector2D(0., -1.);
    if (const FArrowArt* Art = ArrowArt(Length, EdgePx))
    {
        const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(F.X, -F.Y));
        for (int32 Pass = 0; Pass < 2; ++Pass)
        {
            UTexture2D* Texture = Pass == 0 ? Art->Edge.Get() : Art->Fill.Get();
            if (!Texture || !Texture->GetResource()) continue;
            FCanvasTileItem Tile(FVector2D(At.X - Art->Half, At.Y - Art->Half), Texture->GetResource(), FVector2D(Art->Half * 2., Art->Half * 2.), Pass == 0 ? Paper : FillColor);
            Tile.BlendMode = SE_BLEND_Translucent;
            Tile.Rotation = FRotator(0., Yaw, 0.);
            Tile.PivotPoint = FVector2D(.5, .5);
            Canvas->DrawItem(Tile);
        }
        return;
    }

    const FVector2D Side(-F.Y, F.X);
    const double L = Length;
    const FVector2D Tip = At + F * (1.2 * L), Left = At - F * (.7 * L) - Side * (.7 * L), Right = At - F * (.7 * L) + Side * (.7 * L);
    const double Base = (Right - Left).Size(), Leg = (Tip - Left).Size(), Around = Base + 2. * Leg;
    const FVector2D In = (Tip * Base + Left * Leg + Right * Leg) / Around;
    const double Radius = Base * (1.9 * L) / Around;
    const double Grow = Radius > 0. ? (Radius + EdgePx) / Radius : 1.;
    TArray<FCanvasUVTri> Tris;
    AddTri(Tris, In + (Tip - In) * Grow, In + (Left - In) * Grow, In + (Right - In) * Grow, Paper);
    AddTri(Tris, Tip, Left, Right, FillColor);
    DrawTris(Canvas, Tris);
}

void DrawWord(AGulfHUD& Hud, UCanvas* Canvas, const FView& V, const B::FLabel& L, float Factor)
{
    const FVector2D P = V.PF(L.East, L.North);
    const float Scale = L.Size * Factor, Em = 21.33f * FMath::Max(.5f, Scale);
    const FLinearColor Color = L.Role==1 ? Shade(0x86552b) : L.Tone ? Ink : Shade(0x415c72);
    if (L.FromEast != L.East || L.FromNorth != L.North)
    {
        const FVector2D From = V.PF(L.FromEast, L.FromNorth);
        Hud.DrawLine(From.X, From.Y, P.X - .3f * Em, P.Y, Shade(0x8b7a68,.58f), 1.f);
        Hud.DrawRect(Ink, FMath::RoundToInt(From.X) - 2, FMath::RoundToInt(From.Y) - 2, 4, 4);
    }
    if (FMath::Abs(L.Angle) < .5f)
    {
        MapText(Canvas,L.Name, P.X, P.Y - .60f * Em, Scale, Color, L.Align == 0,true);
        return;
    }

    Canvas->Canvas->PushRelativeTransform(FRotationMatrix(FRotator(0., -double(L.Angle), 0.)) * FTranslationMatrix(FVector(P.X, P.Y, 0.)));
    MapText(Canvas,L.Name, 0.f, -.60f * Em, Scale, Color, L.Align == 0,true);
    Canvas->Canvas->PopTransform();
}

// Keep pickups diamond-shaped. Vehicles and places have circular map badges.
void DrawMark(UCanvas* Canvas, const FVector2D& At, double Half, double Rim, const FLinearColor& Color, bool bDiamond)
{
    TArray<FCanvasUVTri> Tris;
    if (!bDiamond)
    {
        if (Rim>0.) SpotDisc(Canvas,At,Half+Rim,Paper);
        SpotDisc(Canvas,At,Half,Color);
        return;
    }
    for (const double R : {Half + Rim, Half})
    {
        const FVector2D Up = bDiamond ? FVector2D(0., -R) : FVector2D(-R, -R), Side(-Up.Y, Up.X);
        const FLinearColor& Tint = R > Half ? Paper : Color;
        AddTri(Tris, At + Up, At + Side, At - Up, Tint);
        AddTri(Tris, At + Up, At - Up, At - Side, Tint);
    }
    DrawTris(Canvas, Tris);
}

void DrawPlaces(AGulfHUD& Hud, UCanvas* Canvas, float W, float H, const APalmController& PC, const APawn& Player,
                const FView& V, int32 Row)
{
    const auto& List=PC.MapPlaces();
    if (List.IsEmpty()) return;
    const PalmPlaces::FLayout Card(W,H,List.Num());
    const float K=Card.Scale, End=Card.First+List.Num()*Card.Row, Width=Card.Width;
    if (K<=0) return;
    const bool Zh=PalmText::Chinese(), Pad=PC.UsesPad();
    const auto Rect=[&](float X,float Y,float A,float D,FLinearColor Fill)
    { Hud.DrawRect(Fill,Card.X+X*K,Card.Y+Y*K,A*K,D*K); };
    const auto Text=[&](const FString& Value,float X,float Y,float Size,FLinearColor Colour,bool Centre=false)
    { MapText(Canvas,Value,Card.X+X*K,Card.Y+Y*K,Size*K,Colour,Centre); };
    const bool Driving=List.ContainsByPredicate([](const PalmPlaces::FPlace& P){return P.DriveMetres>=0;});
    const bool Focus=List.IsValidIndex(Row);
    const bool EV=Player.ActorHasTag(TEXT("PalmEV"));
    const auto Teal=Shade(Nav::Sign), Gold=Shade(0xb57300);
    Rect(0,4,Width,End+104,Shadow);
    Rect(0,0,Width,End+104,Paper);
    Rect(0,0,Width,4,Focus ? BlueInk : Teal);
    Text(Zh?TEXT("常用目的地"):TEXT("Destinations"),16,13,1.18f,Ink);
    Rect(248,12,49,28,Shade(0xe6f0ff));
    Text(Pad ? TEXT("R1") : TEXT("Tab"),272,14,.84f,BlueInk,true);
    const TCHAR* Units=Driving ? (Zh ? TEXT("行车里程") : TEXT("By road")) :
                                 (Zh ? TEXT("直线距离") : TEXT("Direct distance"));
    const TCHAR* Hint=Focus ? (Zh ? TEXT("上下选择") : TEXT("Up / down")) :
                              (Zh ? TEXT("选择目的地") : TEXT("Choose a stop"));
    Text(FString::Printf(TEXT("%s   ·   %s"),Hint,Units),16,50,.74f,Muted);
    for (int32 I=0; I<List.Num(); ++I)
    {
        const auto& Place=List[I];
        const float Y=Card.First+I*Card.Row, Mid=Y+Card.Row*.5f;
        const FLinearColor Tint=Shade(Place.Colour);
        if (Row==I)
        {
            Rect(0,Y,Width,Card.Row,Shade(0xe5f0ff));
            Rect(0,Y,3,Card.Row,BlueInk);
            const FVector2D P=V.PF(B::MapEast(Place.At),B::MapNorth(Place.At));
            SpotDisc(Canvas,P,23*K,Shade(Place.Colour,.22f));
            DrawMark(Canvas,P,10*K,2*K,Tint,false);
            if (Place.DriveMetres<0) PinMark(Canvas,P,1.17f*K);
        }
        else Rect(16,Y,Width-32,.8f,Shade(0xe6ebef));
        const FVector2D Dot(Card.X+20*K,Card.Y+Mid*K);
        DrawMark(Canvas,Dot,6*K,1.1*K,Tint,false);
        const bool Shop=Place.Id==TEXT("armory");
        Text(Place.Label,35,Shop?Y+4:Mid-12,Shop?.79f:.88f,Row==I?BlueInk:Ink);
        if (Shop)
        {
            const int32 Price=PalmArmory::Stock[PalmArmory::Bean].Price;
            Text(FString::Printf(TEXT("%s  $%d"),Zh?TEXT("武器店   ·   豆橛子"):TEXT("Armory   /   Yardlong"),Price),35,Y+25,.65f,Muted);
        }
        const int32 M=Driving ? Place.DriveMetres : FMath::RoundToInt32(FVector::Dist2D(Player.GetActorLocation(),Place.At)*.01);
        const FString Distance=M>=0 ? FString::Printf(TEXT("%d m"),M) : FString(TEXT("--"));
        Text(Distance,242,Mid-10,M>=1000?.65f:.75f,Row==I ? BlueInk : Muted,true);
        // Draw a bookmark using primitives. The installed faces vary by platform.
        const auto Flag=Place.Saved?Gold:Shade(0x99aabd);
        Rect(286,Mid-7,11,2,Flag);
        for (float X : {286.f,295.f}) Rect(X,Mid-7,2,15,Flag);
        if (Place.Saved) Rect(287,Mid-6,9,10,Gold);
        for (int J=0; J<4; ++J)
        {
            Rect(287+J,Mid+6-J,2,2,Flag);
            Rect(294-J,Mid+6-J,2,2,Flag);
        }
    }
    Rect(12,End+9,142,42,Focus ? BlueInk : Shade(0xe6f0ff));
    Rect(158,End+9,142,42,EV && Focus ? Teal : Shade(0xe4f3ef));
    const bool Walk=Focus && List[Row].bOfferWalk;
    const TCHAR* Confirm=Pad ? (Zh ? TEXT("×  导航"):TEXT("×  Route")) : (Zh ? TEXT("回车  导航"):TEXT("Enter  Route"));
    if (Walk) Confirm=Pad ? (Zh ? TEXT("×  步行"):TEXT("×  Walk")) : (Zh ? TEXT("回车  步行"):TEXT("Enter  Walk"));
    Text(Confirm,
        83,End+19,.81f,Focus?Paper:BlueInk,true);
    Text(EV ? (Pad ? (Zh?TEXT("L1  辅助驾驶"):TEXT("L1  Pilot")) : (Zh?TEXT("Y  辅助驾驶"):TEXT("Y  Pilot"))) :
              (Zh ? TEXT("上车后可用") : TEXT("EV only")),229,End+19,.76f,EV&&Focus?Paper:Teal,true);
    Text(Pad ? (Zh ? TEXT("□  收藏    R1  切换地图 / 列表") : TEXT("Square  Save    R1  Map / list")) :
               (Zh ? TEXT("F  收藏    Tab  切换地图 / 列表") : TEXT("F  Save    Tab  Map / list")),156,End+67,.75f,Muted,true);
}

const APawn* PawnOf(AGulfHUD& Hud)
{
    const APlayerController* PC = Hud.GetOwningPlayerController();
    return PC ? PC->GetPawn() : nullptr;
}

bool Saying()
{
    return CVarBeachMapSay.GetValueOnGameThread() > 0;
}

void Said()
{

    CVarBeachMapSay->Set(FMath::Max(0, CVarBeachMapSay.GetValueOnGameThread() - 1), ECVF_SetByConsole);
}
}

void PalmPlaces::Read(const APawn& Pawn, TArray<FPlace>& Out)
{
    Out.Reset();
    const UWorld* World=Pawn.GetWorld();
    if (!World) return;
    if (auto* Store=FPalmArmory::Find(World))
        Out.Add({TEXT("armory"),FPalmArmory::Brand,Store->Entrance(),0x7952c7});
    const auto& Map=PalmMap::Of(World);
    Out.Add({TEXT("clinic"),TEXT("Clinic"),Map.Clinic,0xe94235});
    Out.Add({TEXT("police"),TEXT("Police station"),Map.Police,0x4250aa});
    for (const auto& P : PalmMapBeach::Places)
        if (P.Name && (FCString::Stricmp(P.Name,TEXT("HOTEL SOLANA"))==0 || FCString::Stricmp(P.Name,TEXT("OCEAN DRIVE"))==0))
            Out.Add({P.Name,P.Name,FVector(P.East*100.,-P.North*100.,0.),0x008977});
    for (const auto& Variant : PalmCoachLine::Specials)
        for (TActorIterator<APalmVehicle> It(World); It; ++It)
            if (*It!=&Pawn && !It->IsHidden() && It->ActorHasTag(TEXT("Apex")) && It->ActorHasTag(FName(Variant.Kit)))
            {
                Out.Add({Variant.Kit,Variant.Badge,It->GetActorLocation(),0x1874cc});
                break;
            }
}

FVector2D PalmMapBeachMM::WorldToCursor(float W, float H, FVector2D World)
{
    const FView V=CityView(W,H);
    return ((V.PF(World.X*.01,-World.Y*.01)-FVector2D(V.X0,V.Y0))/(V.X1-V.X0)).ClampAxes(0.,1.);
}

FVector2D PalmMapBeachMM::CursorToWorld(float W, float H, FVector2D Cursor)
{
    const FView V=CityView(W,H);
    return (Cursor*(V.X1-V.X0)+FVector2D(V.OffE,-V.OffN))*(100./V.K);
}

bool PalmMapBeachMM::PointerToCursor(float W, float H, FVector2D Pointer, FVector2D& Cursor)
{
    const FView V=CityView(W,H);
    if (Pointer.X<V.X0 || Pointer.Y<V.Y0 || Pointer.X>=V.X1 || Pointer.Y>=V.Y1) return false;
    Cursor=(Pointer-FVector2D(V.X0,V.Y0))/(V.X1-V.X0);
    return true;
}

bool PalmMapBeachMM::On(const UObject* WorldContext)
{
    const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
    if (!World || !PalmMap::Of(World).bBeachMaps) return false;
    static TWeakObjectPtr<const UWorld> Told;
    if (Told.Get() != World)
    {
        Told = World;
        int32 Mini = 0, Big = 0;
        for (const B::FRect& R : B::Rects) { if (R.Show & B::ShowMini) ++Mini; if (R.Show & B::ShowBig) ++Big; }
        UE_LOG(LogTemp, Display, TEXT("PALM_MM start map=%s state=%s rects=%d (coarse %d, detailed %d) lines=%d streets=%d zones=%d places=%d bounds=(E %.0f..%.0f, N %.0f..%.0f) frame=(East=+X, North=-Y) span=%.0f"),
            *World->GetMapName(), CVarBeachMap.GetValueOnGameThread() != 0 ? TEXT("on") : TEXT("off"), B::RectCount, Mini, Big, B::LineCount,
            int32(UE_ARRAY_COUNT(B::Streets)), int32(UE_ARRAY_COUNT(B::Zones)), int32(UE_ARRAY_COUNT(B::Places)),
            B::BoundsWest, B::BoundsEast, B::BoundsSouth, B::BoundsNorth, CVarBeachMapSpan.GetValueOnGameThread());
    }
    return CVarBeachMap.GetValueOnGameThread() != 0;
}

FString PalmMapBeachMM::District(const FVector& World)
{
    return B::District(B::MapEast(World), B::MapNorth(World));
}

FString PalmMapBeachMM::Street(const FVector& World)
{
    const TCHAR* Name = B::Street(B::MapEast(World), B::MapNorth(World));
    return Name ? FString(Name) : FString();
}

FString PalmMapBeachMM::PlaceName(const FVector& World)
{
    if (B::RectCount == 1) return FString();        // the sample table: its one street and district are placeholders
    const FString OnStreet = Street(World);
    return OnStreet.IsEmpty() ? District(World) : OnStreet;
}

FString PalmMapBeachMM::PlaceNameHere(const UWorld* World, const FVector& At)
{
    static TWeakObjectPtr<const UWorld> For;
    static FVector Last(FVector::ZeroVector);
    static FString Name;
    if (For.Get() != World || FVector::DistSquared2D(Last, At) > FMath::Square(50.))
    {
        For = World;
        Last = At;
        FString Now = PlaceName(At);
        if (Now != Name)
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_MM name \"%s\" at world=(%.0f,%.0f) map=(E %.1f, N %.1f) street=\"%s\" district=\"%s\""), *Now, At.X, At.Y,
                B::MapEast(At), B::MapNorth(At), *Street(At), *District(At));
            Name = MoveTemp(Now);
        }
    }
    return Name;
}

FString PalmMapBeachMM::SoundDistrict(const FVector& World)
{
    static FString Last(TEXT("?"));
    FString Now = CVarBeachMapSound.GetValueOnGameThread() != 0 ? District(World) : FString();
    if (Now != Last)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_MM sound district=\"%s\" at world=(%.0f,%.0f) map=(E %.1f, N %.1f)"), *Now, World.X, World.Y, B::MapEast(World), B::MapNorth(World));
        Last = Now;
    }
    return Now;
}

void PalmMapBeachMM::DrawMini(AGulfHUD& Hud, UCanvas* Canvas, float W, float H, float S)
{
    CSV_SCOPED_TIMING_STAT(PalmMM, DrawMini);
    const APawn* Pawn = PawnOf(Hud);
    if (!Canvas || !Canvas->Canvas) return;

    const float Edge = 21 * S, Size = 136 * S, Left = W - Edge - Size, Top = H - Edge - Size;

    static FVector LastAt(FVector::ZeroVector), LastFacing(FVector::ForwardVector);
    if (Pawn) { LastAt = Pawn->GetActorLocation(); LastFacing = Pawn->GetActorForwardVector(); }
    const FVector At = LastAt, Facing = LastFacing;
    const float E = B::MapEast(At), N = B::MapNorth(At);
    const float Span = CVarBeachMapSpan.GetValueOnGameThread();
    const FView V = MakeView(Left, Top, Size, E, N, Span);
    FDrawn Drawn;
    Hud.DrawRect(Paper, V.X0 - 4 * S, V.Y0 - 4 * S, (V.X1 - V.X0) + 8 * S, (V.Y1 - V.Y0) + 8 * S);
    DrawTable(Hud, Canvas, V, V.K >= .3f ? B::ShowBig : B::ShowMini, Drawn);
    const auto Trip=Guidance(Pawn,PalmText::Chinese());
    DrawJourney(Canvas,V,Trip,S);
    if (const auto* Store = FPalmArmory::Find(Hud.GetWorld()))
    {
        const FVector Door = Store->Entrance();
        const FVector2D P(V.PX(B::MapEast(Door)), V.PY(B::MapNorth(Door)));
        if (P.X >= V.X0 + 5 && P.X <= V.X1 - 5 && P.Y >= V.Y0 + 5 && P.Y <= V.Y1 - 5)
            DrawMark(Canvas, P, 5. * S, 1.2 * S, Retail, true);
    }
    FVector2D Mark(FMath::Clamp(V.PX(E), V.X0 + 5, V.X1 - 5), FMath::Clamp(V.PY(N), V.Y0 + 5, V.Y1 - 5));
    if (Pawn) DrawArrow(Canvas, Mark, FVector2D(B::DirEast(Facing), -B::DirNorth(Facing)), 6.f * S, 1.6f * S);
    const FString Name = PalmMapBeachMM::PlaceNameHere(Hud.GetWorld(), At);
    Hud.DrawRect(Trip.Road ? Shade(Nav::Sign) : Paper,Left-4*S,Top-31*S,Size+8*S,29*S);
    MapText(Canvas,Trip.Instruction ? FString(Trip.Instruction) : Trip.Road ? FString(Trip.Road) : Name, Left+4*S, Top-27*S, .87f*S,Trip.Road ? Paper : Ink);
    if (Saying())
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_MM mini world=(%.0f,%.0f) yaw=%.1f map=(E %.1f, N %.1f) name=\"%s\" window=(E %.1f..%.1f, N %.1f..%.1f) span=%.0f px_per_m=%.3f box=(%d,%d,%d,%d) arrow=(%.0f,%.0f) arrow_dir=(%.2f,%.2f) rects=%d tris=%d canvas=(%.0f,%.0f)"),
            At.X, At.Y, Pawn ? Pawn->GetActorRotation().Yaw : 0., E, N, *Name, V.West, V.East, V.South, V.North, V.East - V.West, V.K, V.X0, V.Y0, V.X1, V.Y1,
            Mark.X, Mark.Y, B::DirEast(Facing), -B::DirNorth(Facing), Drawn.Rects, Drawn.Tris, W, H);
        Said();
    }
}

void PalmMapBeachMM::DrawBig(AGulfHUD& Hud, UCanvas* Canvas, float W, float H, float S, const APalmVehicle* Own)
{
    CSV_SCOPED_TIMING_STAT(PalmMM, DrawBig);
    if (!Canvas || !Canvas->Canvas) return;
    const bool Zh=PalmText::Chinese();
    const APawn* const Pawn=PawnOf(Hud);
    auto Trip=Guidance(Pawn,Zh);
    const float Size=FMath::Min(H*.84f,W*.62f);
    const float Top=(H-Size)*.5f;
    const FView V=CityView(W,H);
    Hud.DrawRect(Shade(0xeff3f7,.98f),0,0,W,H);
    Hud.DrawRect(Shadow,V.X0-6*S,V.Y0-3*S,Size+12*S,Size+13*S);
    Hud.DrawRect(Paper,V.X0-6*S,V.Y0-6*S,Size+12*S,Size+12*S);
    MapText(Canvas,TEXT("MIAMI BEACH"),W*.5f,Top*.5f-21*S,1.58f*S,Ink,true);
    FDrawn Drawn;
    DrawTable(Hud, Canvas, V, B::ShowBig, Drawn);
    const UWorld* const World = Hud.GetWorld();
    const APalmController* const PC = Cast<APalmController>(Hud.GetOwningPlayerController());
    const AGulfCharacter* const Hero = PC ? PC->GetHero() : nullptr;
    // Only replace the local drawing data. Browsing or cancelling a preview
    // must leave the player controller's trip and the live pilot untouched.
    int32 Selected=PC ? PC->MapSelection() : INDEX_NONE;
    if (PC && Selected==INDEX_NONE && !PC->UsesPad() && !PC->CursorVisible())
    {
        float X,Y;
        bool Save,Assist;
        if (PC->GetMousePosition(X,Y))
        {
            const int32 Hover=PalmPlaces::FLayout(W,H,PC->MapPlaces().Num()).Hit(X,Y,Save,Assist);
            if (PC->MapPlaces().IsValidIndex(Hover)) Selected=Hover;
        }
    }
    const auto* Preview=PC && PC->MapPlaces().IsValidIndex(Selected) && PC->MapPlaces()[Selected].DriveMetres>=0
        ? &PC->MapPlaces()[Selected] : nullptr;
    if (Preview)
    {
        Trip=FGuidance();
        Trip.Line=MakeConstArrayView(Preview->DriveLine);
        Trip.bStop=true;
        Trip.Stop=Preview->Parking;
    }
    const FLinearColor Pale=Shade(0x697d91,.65f), White=Paper, Mint=Shade(0x008571), Amber=Shade(0xd97500);
    const FLinearColor Red=Shade(Nav::Pin), Blue=Shade(0x414eaa);
    const bool bSirens = Hero && Hero->GetWantedLevel() > 0 && FMath::Fmod(World->GetRealTimeSeconds(), .8) < .4;

    // What can be on it. The legend shows the same marks.
    const auto Car = [&](const FVector2D& P) { Hud.DrawRect(Pale,P.X-1.6*S,P.Y-1.6*S,3.2*S,3.2*S); };
    const auto Patrol = [&](const FVector2D& P) { DrawMark(Canvas, P, 4. * S, 1.5 * S, bSirens ? Red : Blue, false); };
    const auto OwnCar = [&](const FVector2D& P) { DrawMark(Canvas, P, 7. * S, 2.0 * S, Mint, false); };
    const auto Lift = [&](const FVector2D& P) { DrawMark(Canvas, P, 7. * S, 2.0 * S, Amber, true); };
    const auto Clinic = [&](const FVector2D& P)
    {
        DrawMark(Canvas, P, 8. * S, 2. * S, Red, false);
        Hud.DrawRect(White, P.X - 5.5f * S, P.Y - 1.8f * S, 11.f * S, 3.6f * S);
        Hud.DrawRect(White, P.X - 1.8f * S, P.Y - 5.5f * S, 3.6f * S, 11.f * S);
    };
    const auto Station = [&](const FVector2D& P)
    {
        DrawMark(Canvas, P, 8. * S, 2. * S, Blue, false);
        DrawMark(Canvas, P, 4.5 * S, 0., White, true);
    };
    const auto Item = [&](const FVector2D& P, FName Kind)
    {
        DrawMark(Canvas, P, 5. * S, 1.5 * S, Kind == TEXT("medkit") ? FLinearColor(1.f, .07f, .11f, 1) : Kind == TEXT("vest") ? FLinearColor(1.f, .64f, .05f, 1) :
            Kind == TEXT("cash") ? Shade(0x149552) : Shade(0x546b83), true);
    };
    const auto Spot = [&](const FVector& P)
    {
        return FVector2D(FMath::Clamp(V.PX(B::MapEast(P)), V.X0 + 6, V.X1 - 6), FMath::Clamp(V.PY(B::MapNorth(P)), V.Y0 + 6, V.Y1 - 6));
    };

    int32 Cars = 0, Cops = 0, Items = 0;
    TArray<FVector2D, TInlineAllocator<16>> Patrols;
    for (TActorIterator<APalmVehicle> It(World); It; ++It)
    {
        if (It->IsHidden()) continue;
        if (*It == Own) continue;
        const FVector P = It->GetActorLocation();
        const int32 X = V.PX(B::MapEast(P)), Y = V.PY(B::MapNorth(P));
        if (X <= V.X0 + 2 || X >= V.X1 - 2 || Y <= V.Y0 + 2 || Y >= V.Y1 - 2) continue;
        ++Cars;
        if (It->GetDisplayName().Contains(TEXT("Police"))) Patrols.Emplace(X, Y);
        else Car(FVector2D(X, Y));
    }
    for (const FVector2D& P : Patrols) { Patrol(P); ++Cops; }
    for (TActorIterator<APalmPickup> It(World); It; ++It)
        if (!It->IsHidden()) { Item(Spot(It->GetActorLocation()), It->GetItem()); ++Items; }
    const float LS = FMath::Clamp(Size / 600.f, .65f, 1.2f * FMath::Max(1.f, S));
    int32 Names = 0;
    for (const B::FLabel& Word : B::Labels)
    {
        if (!Word.Name || !Word.Name[0]) continue;
        DrawWord(Hud, Canvas, V, Word, LS);
        ++Names;
    }
    const FPalmMapRecord& Places = PalmMap::Of(World);
    const FPalmArmory* Store = FPalmArmory::Find(World);
    const auto Armory = [&](const FVector2D& P)
    {
        DrawMark(Canvas,P,9.*S,1.8*S,Retail,false);
        Hud.DrawRect(Paper,P.X-4.5*S,P.Y-2*S,9*S,6*S);
        Hud.DrawRect(Paper,P.X-2.5*S,P.Y-5*S,5*S,4*S);
        Hud.DrawRect(Retail,P.X-1.25*S,P.Y-4*S,2.5*S,2*S);
    };
    if (Store) Armory(Spot(Store->Entrance()));
    Clinic(Spot(Places.Clinic));
    Station(Spot(Places.Police));
    FVector Asked = FVector::ZeroVector;
    bool bPerson = false;
    const UPalmFare* const Fares = UPalmFare::Of(World);
    const bool bLift = Fares && Fares->Mark(Asked, bPerson);
    if (bLift) Lift(Spot(Asked));
    const bool bOwn = Own && !Own->IsHidden() && Own != Pawn;
    if (bOwn) OwnCar(Spot(Own->GetActorLocation()));
    DrawJourney(Canvas,V,Trip,S);
    FVector At = FVector::ZeroVector;
    FVector2D Mark = FVector2D::ZeroVector;
    if (Pawn)
    {
        At = Pawn->GetActorLocation();
        const FVector Facing = Pawn->GetActorForwardVector();
        Mark = Spot(At);
        SpotDisc(Canvas,Mark,16*S,Shade(Nav::Route,.23f));
        DrawArrow(Canvas,Mark,FVector2D(B::DirEast(Facing),-B::DirNorth(Facing)),8.f*S,2.f*S);
    }

    {
        const FVector2D North(V.X1-28*S,V.Y0+30*S);
        SpotDisc(Canvas,North+FVector2D(0,2*S),20*S,Shadow);
        SpotDisc(Canvas,North,20*S,Paper);
        DrawArrow(Canvas,North,FVector2D(0.,-1.),9.f*S,1.5f*S,Red);
        MapText(Canvas,TEXT("N"),North.X,North.Y+21*S,.83f*S,Ink,true,true);
        const int32 Bar=FMath::RoundToInt(100.f*V.K), BX=V.X1-FMath::RoundToInt(23*S)-Bar, BY=V.Y1-FMath::RoundToInt(19*S);
        Hud.DrawRect(Ink,BX,BY,Bar,2);
        Hud.DrawRect(Ink,BX,BY-4,2,6);
        Hud.DrawRect(Ink,BX+Bar-2,BY-4,2,6);
        MapText(Canvas,TEXT("100 M"),BX+Bar*.5f,BY-5-20*S,.76f*S,Ink,true,true);
    }
    // A live trip summary and a matching key. Fit both side panels to the
    // free gutters, independently of map scale and window aspect ratio.
    {
        const float K=FMath::Min3(S,Size/590.f,V.X0/286.f);
        const float Width=248*K, Left=(V.X0-Width)*.5f, LX=Left+23*K;
        const float Y=Top+(Size-545*K)*.5f;
        const auto Name=Pawn ? PlaceNameHere(World,At) : FString();
        Hud.DrawRect(Shadow,Left,Y+3*K,Width,545*K);
        Hud.DrawRect(Paper,Left,Y,Width,545*K);
        Hud.DrawRect(Shade(Nav::Sign),Left,Y,Width,89*K);
        const FString Caption = Preview ? (Zh ? TEXT("路线预览") : TEXT("Route preview")) :
            Trip.bArrived ? (Zh ? TEXT("已抵达") : TEXT("Arrived")) :
            Trip.bWalkOnly ? (Zh ? TEXT("步行导航") : TEXT("On foot")) :
            Trip.Road ? (Zh ? TEXT("正在导航") : TEXT("Navigation")) : (Zh ? TEXT("当前位置") : TEXT("Your location"));
        MapText(Canvas,Caption,Left+17*K,Y+10*K,.84f*K,Shade(0xc2f1e1));
        const FString Destination=Trip.Instruction ? PlaceName(Trip.Stop) : FString();
        const bool Custom=Trip.Road && Trip.Instruction && FCString::Strcmp(Trip.Road,Zh ? TEXT("地图选点") : TEXT("MAP PIN"))!=0;
        const FString Title=Preview ? Preview->Label : Custom ? FString(Trip.Road) : !Destination.IsEmpty() ? Destination : Trip.Road ? FString(Trip.Road) : Name;
        const float NameSize=Title.Len()>17 ? .82f : Title.Len()>12 ? 1.0f : 1.18f;
        MapText(Canvas,Title,Left+17*K,Y+37*K,NameSize*K,Paper);
        float LY=Y+116*K;
        const auto Row=[&](const TCHAR* Word,TFunctionRef<void(const FVector2D&)> Draw,float Factor=1.f)
        {
            Draw(FVector2D(LX,LY));
            MapText(Canvas,Word,LX+22*K,LY-11.7f*Factor*K,Factor*K,Ink);
            LY+=30*K;
        };
        Row(TEXT("You"),[&](const FVector2D& P){DrawArrow(Canvas,P,FVector2D(0.,-1.),8.f*K,1.6f*K);});
        const TCHAR* Pin=Preview ? (Zh ? TEXT("停车点") : TEXT("Parking stop")) :
                                   (Zh ? TEXT("导航终点") : TEXT("Destination"));
        if (Trip.bStop) Row(Pin,[&](const FVector2D& P){PinMark(Canvas,P+FVector2D(0,10*K),.85f*K);});
        if (Preview)
        {
            Row(Zh ? TEXT("目的地") : TEXT("Destination"),[&](const FVector2D& P)
                { DrawMark(Canvas,P,7*K,1.5*K,Shade(Preview->Colour),false); });
            const int32 Walk=FMath::RoundToInt32(FVector::Dist2D(Preview->At,Trip.Stop)*.01);
            const int32 Direct=FMath::RoundToInt32(FVector::Dist2D(Preview->At,At)*.01);
            const auto& Line=Preview->DriveLine;
            const FVector2D Heading=(Line.Last()-Line[FMath::Max(0,Line.Num()-10)]).GetSafeNormal();
            const bool Across=FVector2D::CrossProduct(Heading,FVector2D(Preview->At-Trip.Stop)) < -550.;
            const auto Info=[&](const FString& Word,float Offset,float Scale,FLinearColor Colour)
                { MapText(Canvas,Word,Left+17*K,Y+Offset*K,Scale*K,Colour); };
            Hud.DrawRect(Shade(Nav::Block),Left+14*K,Y+209*K,Width-28*K,1.5*K);
            Info(Zh ? TEXT("驾车到停车点") : TEXT("Drive to stop"),226,.83f,Muted);
            Info(Zh ? FString::Printf(TEXT("%d 米"),Preview->DriveMetres) : FString::Printf(TEXT("%d m"),Preview->DriveMetres),254,1.55f,BlueInk);
            Info(Zh ? TEXT("下车后步行约") : TEXT("Walk about"),320,.83f,Muted);
            Info(Zh ? FString::Printf(TEXT("%d 米"),Walk) : FString::Printf(TEXT("%d m"),Walk),348,1.4f,Mint);
            Info(Zh ? TEXT("按直线距离估算") : TEXT("Straight-line estimate"),396,.72f,Muted);
            Hud.DrawRect(Shade(Nav::Block),Left+14*K,Y+439*K,Width-28*K,1.5*K);
            if (Preview->bOfferWalk || (Direct<=30 && Preview->DriveMetres>Direct+100))
            {
                Info(Zh ? FString::Printf(TEXT("距你仅 %d 米"),Direct) : FString::Printf(TEXT("Only %d m away"),Direct),456,.89f,Mint);
                Info(Preview->bOfferWalk ? (Zh ? TEXT("可直接选步行") : TEXT("Choose Walk")) :
                      (Zh ? TEXT("建议直接步行") : TEXT("Consider walking")),494,.85f,Ink);
            }
            else
            {
                Info(Across ? (Zh ? TEXT("目的地在对街") : TEXT("Across the road")) :
                              (Zh ? TEXT("下车后前往目的地") : TEXT("Walk from the stop")),456,.89f,Ink);
                Info(Zh ? TEXT("请留意来往车辆") : TEXT("Watch for traffic"),494,.78f,Muted);
            }
        }
        else
        {
            if (bOwn) Row(TEXT("Your car"),OwnCar);
            if (bLift) Row(bPerson ? TEXT("Wants a lift") : TEXT("Your passenger's stop"),Lift,.85f);
            if (Store) Row(FPalmArmory::Brand,Armory,.80f);
            Row(TEXT("Clinic"),Clinic);
            Row(TEXT("Police station"),Station);
            Row(TEXT("Police car"),Patrol);
            Row(TEXT("Other cars"),Car);
            Row(TEXT("First-aid kit"),[&](const FVector2D& P){Item(P,TEXT("medkit"));});
            Row(TEXT("Body armor"),[&](const FVector2D& P){Item(P,TEXT("vest"));});
            Row(TEXT("Money"),[&](const FVector2D& P){Item(P,TEXT("cash"));});
            Row(TEXT("Ammo"),[&](const FVector2D& P){Item(P,TEXT("ammo"));});
            Hud.DrawRect(Shade(Nav::Block),Left+14*K,Y+500*K,Width-28*K,1.5*K);
            const int32 Metres=FMath::RoundToInt32(FVector::Dist2D(At,Trip.Stop)*.01);
            const FString Footer=Trip.bWalkOnly ?
                (Zh ? FString::Printf(TEXT("直线距离   %d 米"),Trip.Metres) : FString::Printf(TEXT("Direct   %d m"),Trip.Metres)) :
                Trip.Metres>=0 ?
                (Zh ? FString::Printf(TEXT("沿路剩余   %d 米"),Trip.Metres) : FString::Printf(TEXT("Route   %d m"),Trip.Metres)) :
                Trip.Instruction ? FString(Trip.Instruction) : Trip.bStop ?
                (Zh ? FString::Printf(TEXT("直线距离   %d 米"),Metres) : FString::Printf(TEXT("Direct distance   %d m"),Metres)) :
                (Zh ? TEXT("海滨街区   ·   道路地图") : TEXT("Beach Strip   /   Streets"));
            MapText(Canvas,Footer,Left+15*K,Y+510*K,.82f*K,Muted);
        }
    }
    if (PC && Pawn) DrawPlaces(Hud,Canvas,W,H,*PC,*Pawn,V,Selected);
    if (PC && PC->CursorVisible() && PC->MapSelection()==INDEX_NONE)
    {
        const FVector2D Aim=FVector2D(V.X0,V.Y0)+PC->MapCursor()*(V.X1-V.X0);
        const auto Point=CursorToWorld(W,H,PC->MapCursor());
        const auto Label=PlaceName(FVector(Point,0.));
        const auto Accent=PC->MapRejected() ? Red : BlueInk;
        // Leave a hole in the sight so that the destination and narrow
        // parallel streets are still legible at the moment of confirmation.
        for (int Pass=0; Pass<2; ++Pass)
        {
            const float R=(Pass ? 1.3f : 2.7f)*S;
            for (const int Sign : {-1,1})
            {
                const float D=(Sign>0 ? 6 : -18)*S;
                Hud.DrawRect(Pass ? Accent : Paper,Aim.X+D,Aim.Y-R,12*S,2*R);
                Hud.DrawRect(Pass ? Accent : Paper,Aim.X-R,Aim.Y+D,2*R,12*S);
            }
        }
        const bool AtPin=Trip.bStop && (Aim-V.PF(Trip.Stop.X*.01,-Trip.Stop.Y*.01)).Size()<29*S;
        if (!AtPin && !Label.IsEmpty() && !PC->MapRejected() && (Aim-Mark).Size()>25*S)
        {
            const float Width=FMath::Min(Size*.82f,FMath::Clamp(38.f+Label.Len()*8.7f,108.f,274.f)*S);
            const float X=FMath::Clamp(float(Aim.X),V.X0+Width*.5f,V.X1-Width*.5f);
            const float Y=Aim.Y<V.Y0+62*S ? Aim.Y+24*S : Aim.Y-53*S;
            Hud.DrawRect(Shadow,X-Width*.5f,Y+3*S,Width,29*S);
            Hud.DrawRect(BlueInk,X-Width*.5f,Y,Width,29*S);
            MapText(Canvas,Label,X,Y+4*S,.82f*S,Paper,true);
        }
    }
    const bool Pad=PC && PC->UsesPad();
    const bool Reject=PC && PC->MapRejected();
    const TCHAR* Tips=Reject ?
        (Zh ? TEXT("附近没有可到达的路边，请靠近街道再选") : TEXT("No accessible stop here. Pick a point closer to a road.")) :
        Pawn && Pawn->ActorHasTag(TEXT("PalmEV")) && !Preview ?
            (Pad ? (Zh ? TEXT("左摇杆  选点     ×  导航     L1  驾车     △  清除     ○  返回") :
                         TEXT("Left stick  Move     ×  Navigate     L1  Drive     △  Clear     ○  Back")) :
                   (Zh ? TEXT("左键  导航     Y  驾车     右键  清除     方向键  微调     M  返回") :
                         TEXT("Click to navigate     Y to drive     Right click to clear     Arrows to move     M to close"))) :
        Preview && Preview->bOfferWalk ?
            (Pad ? (Zh ? TEXT("×  步行     L1  驾车     ○  返回") : TEXT("×  Walk     L1  Drive     ○  Back")) :
                   (Zh ? TEXT("回车  步行     Y  驾车     M  返回") : TEXT("Enter  Walk     Y  Drive     M  Back"))) :
        Pad ? (Zh ? TEXT("左摇杆  选点     ×  导航     △  清除     ○  返回") :
                    TEXT("Left stick  Move     ×  Navigate     △  Clear     ○  Back")) :
              (Zh ? TEXT("左键  导航     右键  清除     方向键  微调     回车  确认     M  返回") :
                    TEXT("Click to navigate     Right click to clear     Arrows to move     Enter to set     M to close"));
    MapText(Canvas,Tips,W*.5f,Top+Size+14*S,FMath::Min(.95f*S,W/1000.f),Reject ? Red : Ink,true);
    if (Saying())
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_MM big world=(%.0f,%.0f) map=(E %.1f, N %.1f) window=(E %.1f..%.1f, N %.1f..%.1f) px_per_m=%.3f box=(%d,%d,%d,%d) arrow=(%.0f,%.0f) rects=%d tris=%d names=%d cars=%d police=%d items=%d own=%d lift=%d canvas=(%.0f,%.0f)"),
            At.X, At.Y, B::MapEast(At), B::MapNorth(At), V.West, V.East, V.South, V.North, V.K, V.X0, V.Y0, V.X1, V.Y1, Mark.X, Mark.Y,
            Drawn.Rects, Drawn.Tris, Names, Cars, Cops, Items, bOwn ? 1 : 0, bLift ? 1 : 0, W, H);
        Said();
    }
}
