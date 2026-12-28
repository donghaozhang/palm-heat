#include "PalmTyreWake.h"

#include "PalmTiny.h"

#include "Components/DecalComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TextureResource.h"

namespace PalmTyreWake
{
constexpr double HalfWide = 22., Shows = 360.;      // cm: half of the strip, a tyre and the ridges beside it; how much road the picture shows before it comes again
constexpr float Dull = .66f;                        // of the band: as rough as a road that is only damp. Less, and one does not see it from behind the wheel
constexpr float Slick = .05f;                       // of the ridges: water

float Grain(int32 X, int32 Y)
{
    uint32 H = uint32(X) * 374761393u + uint32(Y) * 668265263u;
    H = (H ^ (H >> 13)) * 1274126177u;
    return float((H ^ (H >> 16)) & 1023u) / 1023.f;
}

/** Cloudy, 0 to 1. After so many cells of Y it comes again. */
float Blot(float X, float Y, int32 Again)
{
    const int32 IX = FMath::FloorToInt32(X), IY = FMath::FloorToInt32(Y), A = (IY % Again + Again) % Again, B = (A + 1) % Again;
    const float FX = FMath::SmoothStep(0.f, 1.f, X - IX), FY = FMath::SmoothStep(0.f, 1.f, Y - IY);
    return FMath::Lerp(FMath::Lerp(Grain(IX, A), Grain(IX + 1, A), FX), FMath::Lerp(Grain(IX, B), Grain(IX + 1, B), FX), FY);
}

/** Where the tyre has pressed the water aside, 0 to 1. Some stays in the grooves of its tread, and at the sides it comes back in uneven tongues. */
float Band(int32 X, int32 Y)
{
    const float U = (X + .5f) / FPalmTyreWake::Across, V = (Y + .5f) / FPalmTyreWake::Along, Off = FMath::Abs(2.f * U - 1.f), Side = U < .5f ? 0.f : 9.f;
    const float Rim = .53f + .09f * (Blot(3.f + Side, V * 20.f, 20) - .5f) + .05f * (Blot(31.f + Side, V * 60.f, 60) - .5f);
    const float Groove = 1.f - FMath::SmoothStep(.05f, .17f, FMath::Abs(FMath::Frac(Off * 4.6f + .1f) - .5f));
    return (1.f - FMath::SmoothStep(Rim - .15f, Rim + .06f, Off)) * (1.f - .32f * Groove) * (.80f + .20f * Blot(U * 14.f + 60.f, V * 30.f, 30));
}

/** How high the water stands beside it, cm. It is no kerb: it swells, thins out and wanders. */
float High(int32 X, int32 Y)
{
    const int32 Row = (Y + FPalmTyreWake::Along) % FPalmTyreWake::Along;
    const float U = (X + .5f) / FPalmTyreWake::Across, V = (Row + .5f) / FPalmTyreWake::Along, Off = FMath::Abs(2.f * U - 1.f), Side = U < .5f ? 0.f : 13.f;
    const float Middle = .68f + .07f * (Blot(103.f + Side, V * 16.f, 16) - .5f) + .03f * (Blot(131.f + Side, V * 52.f, 52) - .5f), Wide = .070f + .045f * Blot(151.f + Side, V * 24.f, 24);
    const float Much = .35f + .85f * Blot(171.f + Side, V * 12.f, 12);
    return Much * FMath::Exp(-FMath::Square((Off - Middle) / Wide)) + .10f * Blot(U * 30.f + 200.f, V * 90.f, 90) * FMath::SmoothStep(.5f, .62f, Off) * (1.f - FMath::SmoothStep(.78f, .92f, Off));
}

UTexture2D* Picture(TArray<FColor> Dots, bool bColour)
{
    FIntPoint Size(FPalmTyreWake::Across * 2, FPalmTyreWake::Along);
    UTexture2D* const Made = Dots.Num() == Size.X * Size.Y ? UTexture2D::CreateTransient(Size.X, Size.Y, PF_B8G8R8A8) : nullptr;
    if (!Made || !Made->GetPlatformData() || Made->GetPlatformData()->Mips.Num() < 1) return nullptr;
    Made->SRGB = bColour;
    Made->NeverStream = true;
    Made->AddressX = TextureAddress::TA_Clamp;
    Made->AddressY = TextureAddress::TA_Wrap;
    for (int32 Level = 0;; ++Level)
    {
        if (Level > 0) Made->GetPlatformData()->Mips.Add(new FTexture2DMipMap(Size.X, Size.Y, 1));
        FTexture2DMipMap& Mip = Made->GetPlatformData()->Mips[Level];
        void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
        if (Level > 0) Data = Mip.BulkData.Realloc(Dots.Num() * sizeof(FColor));
        FMemory::Memcpy(Data, Dots.GetData(), Dots.Num() * sizeof(FColor));
        Mip.BulkData.Unlock();
        if (Size.X <= 2 || Size.Y <= 2) break;          // the two pictures never run into one
        const FIntPoint Half = Size / 2;
        TArray<FColor> Less;
        Less.Reserve(Half.X * Half.Y);
        for (int32 Y = 0; Y < Half.Y; ++Y)
            for (int32 X = 0; X < Half.X; ++X)
            {
                FIntVector4 Sum(2, 2, 2, 2);
                for (int32 K = 0; K < 4; ++K) { const FColor& C = Dots[(Y * 2 + K / 2) * Size.X + X * 2 + K % 2]; Sum += FIntVector4(C.R, C.G, C.B, C.A); }
                Less.Add(FColor(uint8(Sum.X / 4), uint8(Sum.Y / 4), uint8(Sum.Z / 4), uint8(Sum.W / 4)));
            }
        Dots = MoveTemp(Less); Size = Half;
    }
    Made->UpdateResource();
    return Made;
}
}

void FPalmTyreWake::Paint(FPictures& Out)
{
    using namespace PalmTyreWake;
    const int32 Wide = Across * 2;
    TArray<float> Tall;
    Tall.SetNumUninitialized(Across * Along);
    for (int32 I = 0; I < Tall.Num(); ++I) Tall[I] = High(I % Across, I / Across);
    const auto At = [&Tall](int32 X, int32 Y) { return Tall[((Y + Along) % Along) * Across + FMath::Clamp(X, 0, Across - 1)]; };
    Out.Band.SetNumUninitialized(Wide * Along); Out.Water.SetNumUninitialized(Wide * Along); Out.Slopes.SetNumUninitialized(Wide * Along);
    for (int32 Y = 0; Y < Along; ++Y)
        for (int32 X = 0; X < Wide; ++X)
        {
            const int32 In = X % Across, I = Y * Wide + X;
            const float Comes = X < Across ? 1.f : FMath::SmoothStep(.02f, .16f, (Y + .5f) / Along), Is = At(In, Y);
            const uint8 Open = uint8(255.f * FMath::Clamp(Comes * Band(In, Y), 0.f, 1.f) + .5f);
            Out.Band[I] = FColor(Open, Open, Open, Open);
            // Water has next to no colour of its own. Where it is whipped up a few bubbles are left, and they show the ridge by day, when there is no lamp to catch.
            const float Bubbles = FMath::SmoothStep(.62f, .95f, .55f * Grain(In + 400, Y) + .45f * Blot(In * .4f + 300.f, Y * .4f, 103)) * FMath::SmoothStep(.35f, .9f, Is);
            const uint8 Grey = uint8(66.f + 96.f * Bubbles);
            Out.Water[I] = FColor(Grey, uint8(Grey + 2), uint8(Grey + 5), uint8(235.f * Comes * FMath::SmoothStep(.10f, .42f, Is)));
            constexpr float PerDot = float(2. * HalfWide / Across), PerRow = float(Shows / Along), Steep = 1.7f;
            const FVector3f N = FVector3f(-Steep * (At(In + 1, Y) - At(In - 1, Y)) / (2.f * PerDot), -Steep * (At(In, Y + 1) - At(In, Y - 1)) / (2.f * PerRow), 1.f).GetSafeNormal();
            Out.Slopes[I] = FColor(uint8(127.5f + 127.f * N.X), uint8(127.5f + 127.f * N.Y), uint8(127.5f + 127.f * N.Z), 255);
        }
}

bool FPalmTyreWake::Hang(UWorld& World, const FPictures& Of)
{
    using namespace PalmTyreWake;
    UMaterialInterface* const Lane = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmDetail/M_PalmLane.M_PalmLane"), nullptr, LOAD_NoWarn | LOAD_Quiet);
    UMaterialInterface* const Raised = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/Ground/Materials/M_PG_DecalCNR.M_PG_DecalCNR"), nullptr, LOAD_NoWarn | LOAD_Quiet);
    AActor* const Holder = Lane ? PalmTinyHolder(World) : nullptr;
    UTexture2D* const Mark = Holder ? Picture(Of.Band, false) : nullptr;
    if (!Mark) return false;
    UTexture2D* const Water = Raised ? Picture(Of.Water, true) : nullptr;
    UTexture2D* const Slopes = Raised ? Picture(Of.Slopes, false) : nullptr;
    bRidges = Water && Slopes;
    Strips.SetNum(Most);
    for (FStrip& Strip : Strips)
        for (int32 Part = 0; Part < (bRidges ? 2 : 1); ++Part)
        {
            UMaterialInstanceDynamic* const Look = UMaterialInstanceDynamic::Create(Part ? Raised : Lane, Holder);
            if (Part) { Look->SetTextureParameterValue(TEXT("Albedo"), Water); Look->SetTextureParameterValue(TEXT("Normals"), Slopes); }
            else Look->SetTextureParameterValue(TEXT("Mark"), Mark);
            Look->SetScalarParameterValue(TEXT("Roughness"), Part ? Slick : Dull);
            Look->SetScalarParameterValue(TEXT("Strength"), 0.f);
            UDecalComponent* const Decal = NewObject<UDecalComponent>(Holder, NAME_None, RF_Transient);
            Holder->AddInstanceComponent(Decal);
            Decal->DecalSize = FVector(7., 100., 100.);     // flat, for it is not to climb up what stands on the road
            Decal->SortOrder = 6 + Part;                    // over the water of the rain
            Decal->SetFadeScreenSize(.002f);
            Decal->SetDecalMaterial(Look);
            Decal->SetVisibility(false);
            Decal->RegisterComponent();
            Strip.Decal[Part] = Decal; Strip.Look[Part] = Look;
        }
    return true;
}

void FPalmTyreWake::Hide(FStrip& Strip)
{
    for (const TWeakObjectPtr<UDecalComponent>& Decal : Strip.Decal) if (Decal.IsValid() && Decal->IsVisible()) Decal->SetVisibility(false);
    Strip.bOpen = false; Strip.Wheel = 0; Strip.Shown = -1.f;
}

void FPalmTyreWake::Sweep()
{
    for (FStrip& Strip : Strips) if (Strip.bOpen) Hide(Strip);
    Lines.Reset();
    Open = 0;
}

/** One that has closed, or else the one that has the least of its time left. */
int32 FPalmTyreWake::Take(bool bHis) const
{
    int32 Best = INDEX_NONE, Used = 0;
    for (int32 I = 0; I < Strips.Num(); ++I)
    {
        const FStrip& Strip = Strips[I];
        if (Strip.bOpen && !Strip.bHis) ++Used;
        if (Best == INDEX_NONE || (Strips[Best].bOpen && (!Strip.bOpen || Strip.Gone > Strips[Best].Gone))) Best = I;
    }
    if (!bHis && Best != INDEX_NONE && (Used >= Theirs || Strips[Best].bOpen)) return INDEX_NONE;
    return Best;
}

void FPalmTyreWake::Lay(FStrip& Strip) const
{
    const FVector Way = Strip.To - Strip.From;
    const double Long = Way.Size();
    if (Long < 12.) return;
    // While it closes it grows narrow, and the ridges come together.
    const double Wide = PalmTyreWake::HalfWide * FMath::Lerp(.62, 1., double(FMath::Clamp(Strip.Shown, 0.f, 1.f)));
    const FTransform At(FRotationMatrix::MakeFromXY(-Strip.Up, Way).ToQuat(), (Strip.From + Strip.To) * .5, FVector(1., (Long * .5 + .4) / 100., Wide / 100.));
    for (int32 Part = 0; Part < 2; ++Part)
    {
        UDecalComponent* const Decal = Strip.Decal[Part].Get();
        const bool bShows = (Part ? Strip.Ridge : Strip.Track) > .03f;
        if (!Decal) continue;
        if (bShows) Decal->SetWorldTransform(At);
        if (Decal->IsVisible() != bShows) Decal->SetVisibility(bShows);
    }
}

void FPalmTyreWake::Dress(FStrip& Strip, float Is) const
{
    Strip.Shown = Is;
    if (UMaterialInstanceDynamic* const Look = Strip.Look[0].Get()) Look->SetScalarParameterValue(TEXT("Strength"), .95f * Strip.Track * Is);
    if (UMaterialInstanceDynamic* const Look = Strip.Look[1].Get()) Look->SetScalarParameterValue(TEXT("Strength"), Strip.Ridge * Is * FMath::Sqrt(Is));       // the ridges sink first
}

void FPalmTyreWake::Roll(uint64 Wheel, const FVector& Ground, const FVector& Up, const FVector& Moves, float Track, float Ridge, float Closes, bool bHis, double Now, float Dt, TFunctionRef<bool()> IsRoad)
{
    if (!Strips.Num() || Dt <= 0.f) return;
    if (Lines.Num() > 96) for (auto It = Lines.CreateIterator(); It; ++It) if (Now - It.Value().Seen > 1.) It.RemoveCurrent();
    FLine& Line = Lines.FindOrAdd(Wheel);
    const double Fast = Moves.Size();
    const bool bNew = Now - Line.Seen > .12 || FVector::DistSquared(Line.To, Ground) > FMath::Square(Fast * Dt + 60.);        // it has been in the air, or it was set down somewhere else
    if (bNew) { Line.From = Line.To = Ground; Line.Run = 0.; Line.Strip = INDEX_NONE; }
    const FVector Was = Line.To, Went = Ground - Was, Way = Was - Line.From;
    Line.Seen = Now; Line.To = Ground;
    FStrip* Strip = Strips.IsValidIndex(Line.Strip) && Strips[Line.Strip].Wheel == Wheel ? &Strips[Line.Strip] : nullptr;
    // A strip is straight, and the water closes over all of it at once: so it ends after half a second, where the wheel turns off, and where the water gets deeper.
    const double Longest = FMath::Clamp(Fast * .42, 110., 620.), Run = Way.SizeSquared();
    const bool bOver = bNew || Run > FMath::Square(Longest) || (Run > 2500. && Went.SizeSquared() > 4. && FVector::DotProduct(Way.GetSafeNormal(), Went.GetSafeNormal()) < .9935)
        || (Strip && Run > 6400. && (FMath::Abs(Strip->Closes - Closes) > .35f || FMath::Abs(Strip->Ridge - Ridge) > .22f || FMath::Abs(Strip->Track - Track) > .22f));
    if (bOver)
    {
        if (!bNew) Line.Run += FMath::Sqrt(Run);
        Line.From = Was; Line.Strip = INDEX_NONE; Strip = nullptr;
        const int32 Next = (Track > .03f || Ridge > .03f) && IsRoad() ? Take(bHis) : INDEX_NONE;
        if (Next != INDEX_NONE)
        {
            Strip = &Strips[Next];
            Hide(*Strip);
            const bool bComes = Line.Run <= 0.;
            if (bComes) Line.Run = .02 * PalmTyreWake::Shows;
            Strip->From = Was; Strip->Up = Up; Strip->Wheel = Wheel; Strip->Gone = 0.f; Strip->bOpen = true; Strip->bHis = bHis;
            Strip->Track = Track; Strip->Ridge = bRidges ? Ridge : 0.f; Strip->Closes = Closes;
            for (const TWeakObjectPtr<UMaterialInstanceDynamic>& Look : Strip->Look)
                if (Look.IsValid()) Look->SetVectorParameterValue(TEXT("UVOffset"), FLinearColor(bComes ? .5f : 0.f, float(FMath::Frac((Line.Run - .4) / PalmTyreWake::Shows)), 0.f, 0.f));
            Dress(*Strip, 1.f);
            Line.Strip = Next;
            ++Laid;
        }
        else if (!bNew) Line.Run = 0.;          // the next one begins anew
    }
    if (!Strip) return;
    Strip->To = Ground; Strip->Seen = Now;
    // The strip grows with the car, but the picture lies still under it.
    const float Rows = float((FVector::Dist(Strip->From, Ground) + .8) / PalmTyreWake::Shows);
    for (const TWeakObjectPtr<UMaterialInstanceDynamic>& Look : Strip->Look) if (Look.IsValid()) Look->SetVectorParameterValue(TEXT("UVScale"), FLinearColor(.5f, Rows, 0.f, 0.f));
    Lay(*Strip);
}

void FPalmTyreWake::Close(double Now, float Dt)
{
    // When nearly all of them lie there, the water comes a little sooner, so that nobody sees one go.
    const float Haste = 1.f + .8f * FMath::SmoothStep(.75f, 1.f, float(Open) / Most);
    Open = 0;
    for (FStrip& Strip : Strips)
    {
        if (!Strip.bOpen) continue;
        if (Now - Strip.Seen > .05) Strip.Gone += Dt * Haste / Strip.Closes;
        if (Strip.Gone >= 1.f) { Hide(Strip); continue; }
        ++Open;
        const float Is = 1.f - FMath::SmoothStep(.06f, 1.f, Strip.Gone);
        if (FMath::Abs(Is - Strip.Shown) < .035f) continue;         // in steps nobody sees: each of them makes the renderer look at the material again
        Dress(Strip, Is);
        Lay(Strip);
    }
}
