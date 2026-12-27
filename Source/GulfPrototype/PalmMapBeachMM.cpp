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

const FLinearColor Cream(.99f, .92f, .72f, 1), Coral(.99f, .39f, .24f, 1), Dark(.018f, .034f, .046f, .86f);
const FLinearColor Ink(.012f, .020f, .028f, 1);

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
        Hud.DrawRect(B::KindColor[R.Kind], XA, YA, XB - XA, YB - YA);
        ++Drawn.Rects;
    };
    const auto Rows = [&](int32 From, int32 To) { for (int32 I = From; I < To; ++I) Row(B::Rects[I]); };
    Rows(0, B::GroundCount);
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
        for (int32 I = 1; I + 1 < Count; ++I) AddTri(Tris, P[0], P[I], P[I + 1], B::KindColor[L.Kind]);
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

void DrawArrow(UCanvas* Canvas, const FVector2D& At, const FVector2D& Forward, float Length, float EdgePx, const FLinearColor& FillColor = Coral)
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
            FCanvasTileItem Tile(FVector2D(At.X - Art->Half, At.Y - Art->Half), Texture->GetResource(), FVector2D(Art->Half * 2., Art->Half * 2.), Pass == 0 ? Ink : FillColor);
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
    AddTri(Tris, In + (Tip - In) * Grow, In + (Left - In) * Grow, In + (Right - In) * Grow, Ink);
    AddTri(Tris, Tip, Left, Right, FillColor);
    DrawTris(Canvas, Tris);
}

void DrawWord(AGulfHUD& Hud, UCanvas* Canvas, const FView& V, const B::FLabel& L, float Factor)
{
    const FVector2D P = V.PF(L.East, L.North);
    const float Scale = L.Size * Factor, Em = 21.33f * FMath::Max(.5f, Scale);
    const FLinearColor Color = L.Tone ? Ink : Cream;
    if (L.FromEast != L.East || L.FromNorth != L.North)
    {
        const FVector2D From = V.PF(L.FromEast, L.FromNorth);
        Hud.DrawLine(From.X, From.Y, P.X - .3f * Em, P.Y, FLinearColor(Ink.R, Ink.G, Ink.B, .75f), 1.f);
        Hud.DrawRect(Ink, FMath::RoundToInt(From.X) - 2, FMath::RoundToInt(From.Y) - 2, 4, 4);
    }
    if (FMath::Abs(L.Angle) < .5f)
    {
        Hud.Label(L.Name, P.X, P.Y - .67f * Em, Scale, Color, L.Align == 0);
        return;
    }

    Canvas->Canvas->PushRelativeTransform(FRotationMatrix(FRotator(0., -double(L.Angle), 0.)) * FTranslationMatrix(FVector(P.X, P.Y, 0.)));
    Hud.Label(L.Name, 0.f, -.67f * Em, Scale, Color, L.Align == 0);
    Canvas->Canvas->PopTransform();
}

// A mark that can be told from any ground by its dark rim: a square, or one that stands on its corner.
void DrawMark(UCanvas* Canvas, const FVector2D& At, double Half, double Rim, const FLinearColor& Color, bool bDiamond)
{
    TArray<FCanvasUVTri> Tris;
    for (const double R : {Half + Rim, Half})
    {
        const FVector2D Up = bDiamond ? FVector2D(0., -R) : FVector2D(-R, -R), Side(-Up.Y, Up.X);
        const FLinearColor& Tint = R > Half ? Ink : Color;
        AddTri(Tris, At + Up, At + Side, At - Up, Tint);
        AddTri(Tris, At + Up, At - Up, At - Side, Tint);
    }
    DrawTris(Canvas, Tris);
}

// The six cars and the store are less than a block apart. Resolve the
// special cars from live actors, including one that became the player's car.
struct FTideGuide
{
    static constexpr int32 Count = UE_ARRAY_COUNT(PalmCoachLine::Specials);
    const APalmVehicle* Cars[Count]{};

    void Note(const APalmVehicle& Car)
    {
        if (!Car.ActorHasTag(TEXT("Apex"))) return;
        for (int32 I = 0; I < Count; ++I)
            if (Car.ActorHasTag(FName(PalmCoachLine::Specials[I].Kit))) Cars[I] = &Car;
    }

    void Draw(AGulfHUD& Hud, UCanvas* Canvas, float Space, float Left, float Top, float Side,
        const FPalmArmory* Store, const APawn* Player) const
    {
        // No extra pass for narrow screens, old maps or a disabled store.
        if (!Store || !Player || Space < Side * .32f) return;
        const float Scale = FMath::Min(Side * .46f, Space * .87f) / 266.f;
        const float X = Left + (Space - 266.f * Scale) * .5f;
        const float Y = Top + (Side - 485.f * Scale) * .5f;
        const bool Zh = PalmText::Chinese();
        const FVector Here = Player->GetActorLocation(), Gate = Store->Entrance();
        const FLinearColor White(.97f,.97f,.94f), Hint(.54f,.69f,.71f), Orange(1.f,.18f,.045f);
        const FLinearColor Tints[] = {{.07f,.49f,1.f},{1.f,.09f,.055f},{.80f,.19f,1.f}};
        static_assert(UE_ARRAY_COUNT(Tints) == Count);

        auto Rect = [&](float L, float T, float Width, float Height, FLinearColor Colour)
        {
            Hud.DrawRect(Colour,X+L*Scale,Y+T*Scale,Width*Scale,Height*Scale);
        };
        auto Text = [&](const FString& Value, float L, float T, float Size, FLinearColor Colour, bool Center = false)
        {
            Hud.Label(Value,X+L*Scale,Y+T*Scale,Size*Scale,Colour,Center);
        };
        Rect(0,0,266,485,Ink);
        Rect(0,0,266,3,Orange);
        Text(Zh ? TEXT("海滨街区") : TEXT("BEACH STRIP"),14,11,1.12f,White);
        Text(Zh ? TEXT("局部地图") : TEXT("CLOSE UP"),219,15,.77f,Hint,true);

        const FVector Focus = Gate + FVector(-1600.,2560.,0.);
        const FView V = MakeView(X+10*Scale,Y+48*Scale,246*Scale,B::MapEast(Focus),B::MapNorth(Focus),94.f);
        FDrawn Extra;
        DrawTable(Hud,Canvas,V,B::ShowBig,Extra);
        const auto Point = [&](const FVector& P)
        {
            return FVector2D(V.PX(B::MapEast(P)),V.PY(B::MapNorth(P)));
        };
        const auto Inside = [&](const FVector2D& P)
        {
            return P.X > V.X0+8*Scale && P.X < V.X1-8*Scale && P.Y > V.Y0+8*Scale && P.Y < V.Y1-8*Scale;
        };
        const auto Entry = [&](const FVector& P, FLinearColor Colour, const TCHAR* Title, int32 Index)
        {
            const FVector2D Mark = Point(P);
            if (Inside(Mark)) DrawMark(Canvas,Mark,7.*Scale,1.9*Scale,Colour,Index == 0);
            const float Row = 313.f + 35.f * Index;
            DrawMark(Canvas,FVector2D(X+21.f*Scale,Y+(Row+10.f)*Scale),5.6*Scale,0.,Colour,Index == 0);
            Text(Title,38,Row,Index ? .94f : .79f,White);
            const int32 Metres = FMath::RoundToInt(FVector::Dist2D(P,Here)/100.);
            Text(FString::Printf(TEXT("%d m"),Metres),220,Row,.96f,Hint,true);
        };
        Entry(Gate,Orange,FPalmArmory::Brand,0);
        int32 Listed = 1;
        for (int32 I = 0; I < Count; ++I)
            if (Cars[I]) Entry(Cars[I]->GetActorLocation(),Tints[I],PalmCoachLine::Specials[I].Badge,Listed++);
        const FVector2D Me = Point(Here);
        if (Inside(Me))
        {
            const FVector Aim = Player->GetActorForwardVector();
            DrawArrow(Canvas,Me,FVector2D(B::DirEast(Aim),-B::DirNorth(Aim)),6.6f*Scale,1.65f*Scale);
        }
        Rect(13,451,240,1,FLinearColor(.08f,.13f,.17f));
        Text(Zh ? TEXT("距你所在位置的直线距离") : TEXT("STRAIGHT-LINE DISTANCE"),13,458,.74f,Hint);
    }
};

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
    Hud.DrawRect(Dark, V.X0 - 4 * S, V.Y0 - 4 * S, (V.X1 - V.X0) + 8 * S, (V.Y1 - V.Y0) + 8 * S);
    DrawTable(Hud, Canvas, V, V.K >= .3f ? B::ShowBig : B::ShowMini, Drawn);
    if (const auto* Store = FPalmArmory::Find(Hud.GetWorld()))
    {
        const FVector Door = Store->Entrance();
        const FVector2D P(V.PX(B::MapEast(Door)), V.PY(B::MapNorth(Door)));
        if (P.X >= V.X0 + 5 && P.X <= V.X1 - 5 && P.Y >= V.Y0 + 5 && P.Y <= V.Y1 - 5)
            DrawMark(Canvas, P, 5. * S, 1.2 * S, FLinearColor(1.f,.16f,.05f,1.f), true);
    }
    FVector2D Mark(FMath::Clamp(V.PX(E), V.X0 + 5, V.X1 - 5), FMath::Clamp(V.PY(N), V.Y0 + 5, V.Y1 - 5));
    if (Pawn) DrawArrow(Canvas, Mark, FVector2D(B::DirEast(Facing), -B::DirNorth(Facing)), 6.f * S, 1.6f * S);
    const FString Name = PalmMapBeachMM::PlaceNameHere(Hud.GetWorld(), At);
    Hud.Label(Name, Left, Top - 29 * S, 1.03f * S, Cream);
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
    Hud.DrawRect(Dark, 0, 0, W, H);

    const float Top = H * .12f, Size = H * .74f;
    Hud.Label(TEXT("MIAMI BEACH"), W * .5f, Top - 56 * S, 2.f * S, Cream, true);
    const FView V = MakeView((W - Size) * .5f, Top, Size, (B::BoundsWest + B::BoundsEast) * .5f, (B::BoundsSouth + B::BoundsNorth) * .5f, 0.f);
    FDrawn Drawn;
    DrawTable(Hud, Canvas, V, B::ShowBig, Drawn);
    const UWorld* const World = Hud.GetWorld();
    const APalmController* const PC = Cast<APalmController>(Hud.GetOwningPlayerController());
    const AGulfCharacter* const Hero = PC ? PC->GetHero() : nullptr;
    const FLinearColor Pale(Cream.R, Cream.G, Cream.B, .5f), White(.95f, .95f, .93f, 1), Mint(.42f, .86f, .72f, 1), Amber(1.f, .57f, .05f, 1);
    const FLinearColor Red(.9f, .06f, .09f, 1), Blue(.1f, .32f, .95f, 1);
    const bool bSirens = Hero && Hero->GetWantedLevel() > 0 && FMath::Fmod(World->GetRealTimeSeconds(), .8) < .4;

    // What can be on it. The legend shows the same marks.
    const auto Car = [&](const FVector2D& P) { DrawMark(Canvas, P, 2.5 * S, 0., Pale, false); };
    const auto Patrol = [&](const FVector2D& P) { DrawMark(Canvas, P, 4. * S, 1.5 * S, bSirens ? Red : Blue, false); };
    const auto OwnCar = [&](const FVector2D& P) { DrawMark(Canvas, P, 9. * S, 2.5 * S, Mint, true); };
    const auto Lift = [&](const FVector2D& P) { DrawMark(Canvas, P, 9. * S, 2.5 * S, Amber, true); };
    const auto Clinic = [&](const FVector2D& P)
    {
        DrawMark(Canvas, P, 8. * S, 2. * S, White, false);
        Hud.DrawRect(Red, P.X - 5.5f * S, P.Y - 1.8f * S, 11.f * S, 3.6f * S);
        Hud.DrawRect(Red, P.X - 1.8f * S, P.Y - 5.5f * S, 3.6f * S, 11.f * S);
    };
    const auto Station = [&](const FVector2D& P)
    {
        DrawMark(Canvas, P, 8. * S, 2. * S, Blue, false);
        DrawMark(Canvas, P, 4.5 * S, 0., White, true);
    };
    const auto Item = [&](const FVector2D& P, FName Kind)
    {
        DrawMark(Canvas, P, 5. * S, 1.5 * S, Kind == TEXT("medkit") ? FLinearColor(1.f, .07f, .11f, 1) : Kind == TEXT("vest") ? FLinearColor(1.f, .64f, .05f, 1) :
            Kind == TEXT("cash") ? FLinearColor(.1f, .69f, .26f, 1) : White, true);
    };
    const auto Spot = [&](const FVector& P)
    {
        return FVector2D(FMath::Clamp(V.PX(B::MapEast(P)), V.X0 + 6, V.X1 - 6), FMath::Clamp(V.PY(B::MapNorth(P)), V.Y0 + 6, V.Y1 - 6));
    };

    FTideGuide Guide;
    int32 Cars = 0, Cops = 0, Items = 0;
    TArray<FVector2D, TInlineAllocator<16>> Patrols;
    for (TActorIterator<APalmVehicle> It(World); It; ++It)
    {
        if (It->IsHidden()) continue;
        Guide.Note(**It);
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
        DrawMark(Canvas, P, 11. * S, 0., FLinearColor(.03f,.05f,.08f), true);
        DrawMark(Canvas, P, 9. * S, 2.5 * S, FLinearColor(1.f,.16f,.05f), true);
        DrawMark(Canvas, P, 2. * S, 0., White, false);
    };
    if (Store) Armory(Spot(Store->Entrance()));
    Clinic(Spot(Places.Clinic));
    Station(Spot(Places.Police));
    FVector Asked = FVector::ZeroVector;
    bool bPerson = false;
    const UPalmFare* const Fares = UPalmFare::Of(World);
    const bool bLift = Fares && Fares->Mark(Asked, bPerson);
    if (bLift) Lift(Spot(Asked));
    const APawn* const Pawn = PawnOf(Hud);
    const bool bOwn = Own && !Own->IsHidden() && Own != Pawn;
    if (bOwn) OwnCar(Spot(Own->GetActorLocation()));
    FVector At = FVector::ZeroVector;
    FVector2D Mark = FVector2D::ZeroVector;
    if (Pawn)
    {
        At = Pawn->GetActorLocation();
        const FVector Facing = Pawn->GetActorForwardVector();
        Mark = Spot(At);
        DrawArrow(Canvas, Mark, FVector2D(B::DirEast(Facing), -B::DirNorth(Facing)), 8.f * S, 2.f * S);
    }

    {
        const float NX = V.X1 - 30 * S, NY = V.Y0 + 16 * S;
        DrawArrow(Canvas, FVector2D(NX, NY + 9 * S), FVector2D(0., -1.), 6.f * S, 1.6f * S, Cream);
        Hud.Label(TEXT("N"), NX, NY + 13 * S, .8f * LS, Cream, true);
        const int32 Bar = FMath::RoundToInt(100.f * V.K), BX = V.X1 - FMath::RoundToInt(22 * S) - Bar, BY = V.Y1 - FMath::RoundToInt(20 * S);
        Hud.DrawRect(Cream, BX, BY, Bar, 2);
        Hud.DrawRect(Cream, BX, BY - 4, 2, 6);
        Hud.DrawRect(Cream, BX + Bar - 2, BY - 4, 2, 6);
        Hud.Label(TEXT("100 M"), BX + Bar * .5f, BY - 6 - 1.03f * 21.33f * .62f * LS, .62f * LS, Cream, true);
    }
    {
        const float LX = V.X0 - 170 * S;
        float LY = V.Y0 + 20 * S;
        const auto Row = [&](const TCHAR* Word, TFunctionRef<void(const FVector2D&)> Draw, float Scale = 1.1f)
        {
            Draw(FVector2D(LX, LY));
            Hud.Label(Word, LX + 22 * S, LY - 12.7f * Scale * S, Scale * S, Cream);
            LY += 34 * S;
        };
        Row(TEXT("You"), [&](const FVector2D& P) { DrawArrow(Canvas, P, FVector2D(0., -1.), 8.f * S, 2.f * S); });
        if (bOwn) Row(TEXT("Your car"), OwnCar);
        if (bLift) Row(bPerson ? TEXT("Wants a lift") : TEXT("Your passenger's stop"), Lift);
        if (Store) Row(FPalmArmory::Brand, Armory, .75f);
        Row(TEXT("Clinic"), Clinic);
        Row(TEXT("Police station"), Station);
        Row(TEXT("Police car"), Patrol);
        Row(TEXT("Other cars"), Car);
        Row(TEXT("First-aid kit"), [&](const FVector2D& P) { Item(P, TEXT("medkit")); });
        Row(TEXT("Body armor"), [&](const FVector2D& P) { Item(P, TEXT("vest")); });
        Row(TEXT("Money"), [&](const FVector2D& P) { Item(P, TEXT("cash")); });
        Row(TEXT("Ammo"), [&](const FVector2D& P) { Item(P, TEXT("ammo")); });
    }
    Guide.Draw(Hud, Canvas, W - V.X1, V.X1, Top, Size, Store, Pawn);
    Hud.Label(TEXT("M   /   CLOSE MAP"), W * .5f, Top + Size + 12 * S, S, Cream, true);
    if (Saying())
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_MM big world=(%.0f,%.0f) map=(E %.1f, N %.1f) window=(E %.1f..%.1f, N %.1f..%.1f) px_per_m=%.3f box=(%d,%d,%d,%d) arrow=(%.0f,%.0f) rects=%d tris=%d names=%d cars=%d police=%d items=%d own=%d lift=%d canvas=(%.0f,%.0f)"),
            At.X, At.Y, B::MapEast(At), B::MapNorth(At), V.West, V.East, V.South, V.North, V.K, V.X0, V.Y0, V.X1, V.Y1, Mark.X, Mark.Y,
            Drawn.Rects, Drawn.Tris, Names, Cars, Cops, Items, bOwn ? 1 : 0, bLift ? 1 : 0, W, H);
        Said();
    }
}
