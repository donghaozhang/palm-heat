#include "PalmSkid.h"

#include "PalmCityState.h"
#include "PalmImpactFeedback.h"
#include "PalmTiny.h"
#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TextureResource.h"
#include "TimerManager.h"

namespace PalmSkid
{
int32 GOn = 1;
FAutoConsoleVariableRef CVarOn(TEXT("palm.Ride.Skids"), GOn,
    TEXT("1 = a tyre that slides near the camera leaves rubber on the road and smokes; 0 = neither. Counts only while palm.Ride is 1."),
    FConsoleVariableDelegate::CreateLambda([](IConsoleVariable*) { if (GOn == 0) FPalmSkid::Sweep(); }), ECVF_Default);

int32 GSmoke = 1;
FAutoConsoleVariableRef CVarSmoke(TEXT("palm.Ride.Smoke"), GSmoke,
    TEXT("1 = a tyre that slides smokes thick and white, from pictures of real smoke; 0 = a thin haze, as before. Counts only while palm.Ride.Skids is 1."), ECVF_Default);

int32 GDust = 1;
FAutoConsoleVariableRef CVarDust(TEXT("palm.Ride.Dust"), GDust,
    TEXT("1 = on a dry beach the wheels of a near car throw up the sand; 0 = they do not, as before. Needs the thick smoke of palm.Ride.Smoke."), ECVF_Default);

constexpr int32 Puffs = 72, Thin = 24, Strips = 48;     // Thin: so many of them for the haze
constexpr int32 Across = 64, Along = 256;               // the picture of a strip, in dots
constexpr double Longest = 420., Wide = 14., Shows = 560.;              // cm: the longest strip, half as wide as its frame is, and how much road the picture shows before it comes again

struct FPuff
{
    FVector At = FVector::ZeroVector, V = FVector::ZeroVector;
    float Age = 2.f, Life = 1.f, Size = 0.f, Thick = 0.f, Seed = 0.f, Turn = 0.f;       // Age: 1 is the end
};

/** One wheel, from where it began to slide or last changed its way. */
struct FLine
{
    FVector From = FVector::ZeroVector, To = FVector::ZeroVector;
    TWeakObjectPtr<UDecalComponent> Strip;
    double Seen = -10., Run = 0.;               // Run: how far it had slid where this strip begins
    float Owes = 0.f, Slip = 0.f;
    bool bRoad = false;
};

struct FSkids
{
    TWeakObjectPtr<UWorld> World;
    TWeakObjectPtr<AActor> Holder;
    TWeakObjectPtr<UInstancedStaticMeshComponent> Cloud;
    TArray<TWeakObjectPtr<UDecalComponent>> Marks;
    TMap<uint64, FLine> Lines;
    TMap<uint64, float> Sand;                   // of each wheel on the beach: how much of the next puff it has thrown up already
    FPuff Puff[Puffs];
    TArray<FTransform> At;
    FRandomStream Dice{29};
    int32 Next = 0, NextPuff = 0, Laid = 0, Blown = 0;
    double Metres = 0., Held = -100.;
    uint64 Took = 0;
    int32 Frames = 0, Asked = 0;                // Asked: palm.Ride.Smoke as it was when the smoke got its skin
    bool bMade = false, bRuns = false, bThick = false;
};
FSkids Skids;

float Grain(int32 X, int32 Y)
{
    uint32 H = uint32(X) * 374761393u + uint32(Y) * 668265263u;
    H = (H ^ (H >> 13)) * 1274126177u;
    return float((H ^ (H >> 16)) & 1023u) / 1023.f;
}

/** Cloudy, 0 to 1. After so many cells of Y it comes again. */
float Blot(float X, float Y, int32 Again)
{
    const int32 IX = FMath::FloorToInt32(X), IY = FMath::FloorToInt32(Y), A = IY % Again, B = (IY + 1) % Again;
    const float FX = FMath::SmoothStep(0.f, 1.f, X - IX), FY = FMath::SmoothStep(0.f, 1.f, Y - IY);
    return FMath::Lerp(FMath::Lerp(Grain(IX, A), Grain(IX + 1, A), FX), FMath::Lerp(Grain(IX, B), Grain(IX + 1, B), FX), FY);
}

/**
 * How much rubber lies there, 0 to 1: most along the shoulders of the tyre, little in the grooves of its tread, and on the stones that stand out of the road before
 * what lies between them. bComes: the wheel begins to slide here, and the mark comes in slowly.
 */
float Rubber(int32 X, int32 Y, bool bComes)
{
    const float U = (X + .5f) / Across, V = (Y + .5f) / Along, Off = FMath::Abs(2.f * U - 1.f);
    const float Rim = .76f + .12f * (Blot(U < .5f ? 3.f : 11.f, V * 24.f, 24) - .5f);
    const float Tyre = 1.f - FMath::SmoothStep(Rim - .1f, Rim + .06f, Off);
    const float Groove = 1.f - FMath::SmoothStep(.05f, .16f, FMath::Abs(FMath::Frac(Off * 3.33f) - .5f));
    const float Press = Tyre * FMath::Lerp(.66f, 1.f, FMath::SmoothStep(.2f, .6f, Off)) * (.7f + .5f * Blot(U * 26.f + 40.f, V * 10.f, 10)) * (1.f - .5f * Groove) *
        (bComes ? FMath::SmoothStep(.02f, .13f, V) : 1.f);
    const float Stones = .55f * Grain(X + 200, Y) + .45f * Blot(X * .5f + 300.f, Y * .5f, Along / 2);
    return FMath::Clamp(Press * 1.35f - Stones * .8f, 0.f, 1.f);
}

/** A picture with all its smaller ones, so that it does not glitter from afar. Lengthwise it goes on where it began. */
UTexture2D* Picture(FIntPoint Size, bool bColour, TFunctionRef<FColor(int32, int32)> Dot)
{
    UTexture2D* const Made = UTexture2D::CreateTransient(Size.X, Size.Y, PF_B8G8R8A8);
    if (!Made || !Made->GetPlatformData() || Made->GetPlatformData()->Mips.Num() < 1) return nullptr;
    Made->SRGB = bColour;
    Made->NeverStream = true;
    Made->AddressX = TextureAddress::TA_Clamp;
    Made->AddressY = TextureAddress::TA_Wrap;
    TArray<FColor> Dots;
    Dots.Reserve(Size.X * Size.Y);
    for (int32 Y = 0; Y < Size.Y; ++Y) for (int32 X = 0; X < Size.X; ++X) Dots.Add(Dot(X, Y));
    for (int32 Level = 0;; ++Level)
    {
        if (Level > 0) Made->GetPlatformData()->Mips.Add(new FTexture2DMipMap(Size.X, Size.Y, 1));
        FTexture2DMipMap& Mip = Made->GetPlatformData()->Mips[Level];
        void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
        if (Level > 0) Data = Mip.BulkData.Realloc(Dots.Num() * sizeof(FColor));
        FMemory::Memcpy(Data, Dots.GetData(), Dots.Num() * sizeof(FColor));
        Mip.BulkData.Unlock();
        if (Size.X == 1 && Size.Y == 1) break;
        const FIntPoint Half(FMath::Max(1, Size.X / 2), FMath::Max(1, Size.Y / 2));
        TArray<FColor> Less;
        Less.Reserve(Half.X * Half.Y);
        for (int32 Y = 0; Y < Half.Y; ++Y)
            for (int32 X = 0; X < Half.X; ++X)
            {
                const int32 X0 = X * Size.X / Half.X, Y0 = Y * Size.Y / Half.Y, X1 = FMath::Min(X0 + 1, Size.X - 1), Y1 = FMath::Min(Y0 + 1, Size.Y - 1);
                int32 Sum = 2;
                for (const int32 At : { Y0 * Size.X + X0, Y0 * Size.X + X1, Y1 * Size.X + X0, Y1 * Size.X + X1 }) Sum += Dots[At].A;
                FColor One = Dots[Y0 * Size.X + X0];
                One.A = uint8(Sum / 4);
                Less.Add(One);
            }
        Dots = MoveTemp(Less); Size = Half;
    }
    Made->UpdateResource();
    return Made;
}

/** The thick smoke, or the haze when it is not wanted or not there. */
UMaterialInterface* Skin()
{
    Skids.Asked = GSmoke;
    UMaterialInterface* const Real = GSmoke != 0 ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmDetail/M_PalmTyreSmoke.M_PalmTyreSmoke")) : nullptr;
    Skids.bThick = Real != nullptr;
    if (GSmoke != 0 && !Real) UE_LOG(LogTemp, Display, TEXT("PALM_SKID no smoke material, the tyres leave the thin haze"));
    return Real ? Real : LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/HotelNew/M_HN_Dust.M_HN_Dust"));
}

bool Make(UWorld* World)
{
    if (Skids.World.Get() != World) { Skids = FSkids(); Skids.World = World; }
    if (Skids.bMade) return Skids.Holder.IsValid();
    Skids.bMade = true;
    AActor* const Holder = PalmTinyHolder(*World);
    if (!Holder) return false;
    Skids.Holder = Holder;
    UMaterialInterface* const Smoke = Skin();
    UStaticMesh* const Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    if (UInstancedStaticMeshComponent* const Cloud = Smoke && Plane ? PalmTinyMany(Holder, Plane, false, false) : nullptr)
    {
        Cloud->SetMaterial(0, Smoke);
        Cloud->SetNumCustomDataFloats(4);
        Skids.At.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(.001)), Puffs);
        Cloud->AddInstances(Skids.At, false, true);
        Cloud->SetVisibility(false);
        Cloud->RegisterComponent();
        Skids.Cloud = Cloud;
    }
    // Only how a puddle is laid on the road is taken from it. What is seen are pictures of our own, and dull ones: water shines, rubber does not.
    // Left the mark as it goes on, right how it comes. Its alpha goes to a half, because the material bends what is more (Ink).
    const uint64 Began = FPlatformTime::Cycles64();
    UMaterialInterface* const Of = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CityBeachStrip/Materials/Decals/Puddles/MI_RoadPuddle02.MI_RoadPuddle02"));
    UTexture2D* const Mark = Of ? Picture(FIntPoint(Across * 2, Along), true, [](int32 X, int32 Y) { return FColor(255, 255, 255, uint8(127.f * Rubber(X % Across, Y, X >= Across) + .5f)); }) : nullptr;
    UTexture2D* const Dull = Of ? Picture(FIntPoint(4, 4), false, [](int32, int32) { return FColor(220, 0, 255, 255); }) : nullptr;           // rough, no metal, open to the sky
    for (int32 I = 0; I < Strips && Mark && Dull; ++I)
    {
        UMaterialInstanceDynamic* const Look = UMaterialInstanceDynamic::Create(Of, Holder);
        Look->SetTextureParameterValue(TEXT("Base Color"), Mark);
        Look->SetTextureParameterValue(TEXT("RMA"), Dull);
        Look->SetVectorParameterValue(TEXT("Albedo Color"), FLinearColor(.016f, .016f, .017f));
        Look->SetScalarParameterValue(TEXT("Roughness"), 1.f);
        Look->SetScalarParameterValue(TEXT("Normal Intensity"), 0.f);
        Look->SetScalarParameterValue(TEXT("TileU"), -.5f);
        UDecalComponent* const Strip = NewObject<UDecalComponent>(Holder, NAME_None, RF_Transient);
        Holder->AddInstanceComponent(Strip);
        Strip->DecalSize = FVector(7., 100., 100.);         // flat: it is not to climb up what stands on it
        Strip->SetFadeScreenSize(.002f);
        Strip->SetDecalMaterial(Look);
        Strip->SetVisibility(false);
        Strip->RegisterComponent();
        Skids.Marks.Add(Strip);
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_SKID start smoke=%d strips=%d ms=%.1f"), !Skids.Cloud.IsValid() ? 0 : Skids.bThick ? 2 : 1, Skids.Marks.Num(), FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - Began));
    return true;
}

UMaterialInstanceDynamic* LookOf(const FLine& Line)
{
    const UDecalComponent* const Strip = Line.Strip.Get();
    return Strip ? Cast<UMaterialInstanceDynamic>(Strip->GetDecalMaterial()) : nullptr;
}

/** The harder it slides the more it leaves. The material covers a + a * (Opacity - a), and a is a half where the rubber lies thickest. */
void Ink(FLine& Line, float Slip)
{
    Line.Slip = Slip;
    if (UMaterialInstanceDynamic* const Look = LookOf(Line)) Look->SetScalarParameterValue(TEXT("Opacity"), 2.f * (FMath::Lerp(.1f, .9f, FMath::Min(1.f, Slip)) - .25f));
}

void Lay(FLine& Line, const FVector& Normal)
{
    UDecalComponent* const Strip = Line.Strip.Get();
    if (!Strip) return;
    const FVector Way = Line.To - Line.From;
    const double Long = Way.Size();
    if (Long < 12.) return;
    Strip->SetWorldTransform(FTransform(FRotationMatrix::MakeFromXY(-Normal, Way).ToQuat(), (Line.From + Line.To) * .5, FVector(1., (Long * .5 + .4) / 100., Wide / 100.)));
    // The strip grows with the car, but the picture lies still under it.
    if (UMaterialInstanceDynamic* const Look = LookOf(Line)) Look->SetScalarParameterValue(TEXT("TileV"), float((Long + .8) / Shows) - 1.f);
    if (!Strip->IsVisible()) Strip->SetVisibility(true);
}

/** The next strip begins where this one ends, and the picture goes on in it. Run 0: the wheel has only just begun to slide. */
void Begin(FLine& Line, const FVector& From, float Slip, double Run)
{
    const bool bComes = Run <= 0.;
    Line.From = From; Line.Run = bComes ? .02 * Shows : Run; Line.Strip = nullptr;
    if (!Skids.Marks.Num()) return;
    Line.Strip = Skids.Marks[Skids.Next];
    Skids.Next = (Skids.Next + 1) % Skids.Marks.Num();
    for (auto& [Key, Other] : Skids.Lines) if (&Other != &Line && Other.Strip == Line.Strip) Other.Strip = nullptr;
    if (UDecalComponent* const Strip = Line.Strip.Get()) Strip->SetVisibility(false);           // the oldest one goes
    if (UMaterialInstanceDynamic* const Look = LookOf(Line))
    {
        Look->SetScalarParameterValue(TEXT("U Offset"), bComes ? .5f : 0.f);
        Look->SetScalarParameterValue(TEXT("V Offset"), float(FMath::Frac((Line.Run - .4) / Shows)));
    }
    Ink(Line, Slip);
    ++Skids.Laid;
}

EPalmGround Under(const APawn& Car, const FVector& Ground)
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmSkid), true, &Car);
    Query.bReturnFaceIndex = true;
    FHitResult Hit;
    if (!Car.GetWorld()->LineTraceSingleByObjectType(Hit, Ground + FVector(0, 0, 14.), Ground - FVector(0, 0, 14.), FCollisionObjectQueryParams(ECC_WorldStatic), Query)) return EPalmGround::Asphalt;        // it does stand on something
    return UPalmImpactFeedback::GroundOf(Hit);
}

bool IsRoad(const APawn& Car, const FVector& Ground)
{
    const EPalmGround Kind = Under(Car, Ground);
    return Kind == EPalmGround::Asphalt || Kind == EPalmGround::Concrete;
}

/** In a long slide there are not enough of them: the one that is nearly gone anyway starts again. */
FPuff& Oldest()
{
    int32 Next = 0;
    for (int32 I = 1; I < Puffs; ++I) if (Skids.Puff[I].Age > Skids.Puff[Next].Age) Next = I;
    return Skids.Puff[Next];
}

void Blow(const FVector& Ground, const FVector& Speed, float Slip, float Wet)
{
    FPuff& P = Skids.bThick ? Oldest() : Skids.Puff[Skids.NextPuff];
    Skids.NextPuff = (Skids.NextPuff + 1) % Thin;
    FRandomStream& Dice = Skids.Dice;
    if (Skids.bThick)
    {
        // It stays about where the tyre was, rolls out over the road and hangs there: only a little of it goes along with the car.
        const float Much = .55f + .45f * Slip;
        P.At = Ground + FVector(Dice.FRandRange(-14.f, 14.f), Dice.FRandRange(-14.f, 14.f), 16.);
        P.V = Speed * Dice.FRandRange(.08f, .26f) + FVector(Dice.FRandRange(-110.f, 110.f), Dice.FRandRange(-110.f, 110.f), Dice.FRandRange(25.f, 90.f)) * Much;
        P.Age = 0.f; P.Life = Dice.FRandRange(2.f, 3.6f) * Much; P.Size = 430.f * Dice.FRandRange(.75f, 1.2f) * Much;
        P.Thick = FMath::Lerp(.3f, .8f, Slip) * Dice.FRandRange(.8f, 1.1f) * (1.f - .85f * Wet); P.Seed = Dice.FRandRange(.002f, .998f);
        ++Skids.Blown;
        return;
    }
    P.At = Ground + FVector(Dice.FRandRange(-12.f, 12.f), Dice.FRandRange(-12.f, 12.f), 14.);
    P.V = Speed * Dice.FRandRange(.16f, .34f) + FVector(Dice.FRandRange(-55.f, 55.f), Dice.FRandRange(-55.f, 55.f), Dice.FRandRange(35.f, 85.f));
    P.Age = 0.f; P.Life = Dice.FRandRange(.8f, 1.5f); P.Size = Dice.FRandRange(150.f, 230.f) * (.6f + .4f * Slip);
    P.Thick = FMath::Lerp(.14f, .36f, Slip) * (1.f - .8f * Wet); P.Seed = Dice.FRand(); P.Turn = Dice.FRandRange(-40.f, 40.f);
    ++Skids.Blown;
}

/** The wind behind the car takes the sand along and up. For the material a seed above 1 means sand. */
void Raise(const FVector& Ground, const FVector& Speed, float Much, float Wet)
{
    FPuff& P = Oldest();
    FRandomStream& Dice = Skids.Dice;
    const float Share = .5f + .5f * Much;
    P.At = Ground + FVector(Dice.FRandRange(-16.f, 16.f), Dice.FRandRange(-16.f, 16.f), 10.);
    P.V = Speed * Dice.FRandRange(.12f, .34f) + FVector(Dice.FRandRange(-120.f, 120.f), Dice.FRandRange(-120.f, 120.f), Dice.FRandRange(40.f, 150.f)) * Share;
    P.Age = 0.f; P.Life = Dice.FRandRange(1.8f, 3.4f) * Share; P.Size = 460.f * Dice.FRandRange(.75f, 1.2f) * Share;
    P.Thick = FMath::Lerp(.16f, .52f, Much) * Dice.FRandRange(.8f, 1.1f) * (1.f - Wet); P.Seed = 1.f + Dice.FRandRange(.002f, .998f);
    ++Skids.Blown;
}

/** The thick smoke, from the far puffs to the near ones. False when none is left. */
bool Draw(UInstancedStaticMeshComponent& Cloud, const FVector& Eye, float Light)
{
    TArray<TPair<double, int32>, TInlineAllocator<Puffs>> Order;
    for (int32 I = 0; I < Puffs; ++I) if (Skids.Puff[I].Age < 1.f) Order.Emplace(FVector::DistSquared(Eye, Skids.Puff[I].At), I);
    if (!Order.Num()) return false;
    Order.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key > B.Key; });
    for (int32 K = 0; K < Puffs; ++K)
    {
        FTransform& At = Skids.At[K];
        // Those that are not needed wait among the others: by the middle of them all the renderer tells what is in front of the cloud and what behind it.
        if (K >= Order.Num()) { At = FTransform(FQuat::Identity, Skids.At[0].GetLocation(), FVector(.001)); continue; }
        const FPuff& P = Skids.Puff[Order[K].Value];
        const float Clear = float(FMath::Clamp((FMath::Sqrt(Order[K].Key) - 220.) / 330., 0., 1.)), Seconds = P.Age * P.Life;
        const double Size = P.Size * FMath::Lerp(.2f, 1.f, FMath::Pow(P.Age, .55f));
        const FVector Middle = P.At + FVector(0., 0., .16 * Size);
        At = FTransform(FRotationMatrix::MakeFromZX((Eye - Middle).GetSafeNormal(), FVector::UpVector).ToQuat(), Middle, FVector(Size * .01, Size * .01, 1.));
        const float Data[4] = { P.Thick * Light * Clear * FMath::Min(1.f, Seconds * 9.f) * (1.f - P.Age), P.Age, P.Seed, Seconds * 14.f };
        Cloud.SetCustomData(K, MakeArrayView(Data, 4), false);
    }
    return true;
}

void Tick(TWeakObjectPtr<UWorld> In)
{
    UWorld* const World = In.Get();
    if (!World || Skids.World.Get() != World) return;
    const uint64 Began = FPlatformTime::Cycles64();
    Skids.bRuns = false;
    UInstancedStaticMeshComponent* const Cloud = Skids.Cloud.Get();
    if (!Cloud) return;
    const float Dt = FMath::Min(World->GetDeltaSeconds(), .1f);
    const APlayerController* const PC = World->GetFirstPlayerController();
    const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
    const float Light = FMath::Lerp(1.f, .75f, PalmCity::Dark(World));
    const bool bThick = Skids.bThick;
    bool bAny = false;
    for (int32 I = 0; I < Puffs; ++I)
    {
        FPuff& P = Skids.Puff[I];
        FTransform& At = Skids.At[I];
        P.Age += Dt / P.Life;
        if (P.Age >= 1.f || GOn == 0) { P.Age = 2.f; At.SetScale3D(FVector(.001)); continue; }
        P.V -= P.V * FMath::Min(1.f, (bThick ? 2.4f : 1.9f) * Dt);
        P.V.Z += (bThick ? 14. : 26.) * Dt;
        P.At += P.V * Dt;
        if (bThick) continue;
        bAny = true;
        // Not a wall of white when the camera goes through it.
        const float Clear = float(FMath::Clamp((FVector::Dist(Eye, P.At) - 220.) / 330., 0., 1.));
        const float Thick = P.Thick * Light * Clear * FMath::Min(1.f, P.Age * 9.f) * FMath::Square(1.f - P.Age);
        if (Thick < .004f) { At.SetScale3D(FVector(.001)); continue; }
        const double Size = P.Size * FMath::Lerp(.28f, 1.f, FMath::Pow(P.Age, .6f)) / 100.;
        const FVector ToEye = (Eye - P.At).GetSafeNormal();
        At = FTransform(FRotationMatrix::MakeFromZX(ToEye, FVector::UpVector.RotateAngleAxis(P.Seed * 360.f + P.Age * P.Turn, ToEye)).ToQuat(), P.At, FVector(Size, Size, 1.));
        const float Data[4] = { Thick * 2.2f, P.Age * .55f, P.Seed, 0.f };
        Cloud->SetCustomData(I, MakeArrayView(Data, 4), false);
    }
    if (bThick) bAny = Draw(*Cloud, Eye, Light);
    if (Cloud->IsVisible() != bAny) Cloud->SetVisibility(bAny);
    if (bAny)
    {
        Cloud->BatchUpdateInstancesTransforms(0, Skids.At, true, false, false);
        Skids.bRuns = true;
        World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateStatic(&Tick, In));
    }
    Skids.Took += FPlatformTime::Cycles64() - Began; ++Skids.Frames;
    if (bAny) return;
    UE_LOG(LogTemp, Display, TEXT("PALM_SKID slid strips=%d metres=%.1f puffs=%d frames=%d ms_per_frame=%.3f"), Skids.Laid, Skids.Metres, Skids.Blown, Skids.Frames,
        FPlatformTime::ToMilliseconds64(Skids.Took) / FMath::Max(1, Skids.Frames));
    Skids.Laid = Skids.Blown = Skids.Frames = 0; Skids.Metres = 0.; Skids.Took = 0;
}

/** The smoke and the dust move by themselves from now on, until the last of it is gone. */
void Run(UWorld* World)
{
    if (Skids.bRuns || !Skids.Cloud.IsValid()) return;
    Skids.bRuns = true;
    World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateStatic(&Tick, TWeakObjectPtr<UWorld>(World)));
}

/** The switch may have been turned since the last time, and the pictures are to be there while they are seen. */
void Dress(double Now)
{
    if (UInstancedStaticMeshComponent* const Cloud = Skids.Cloud.Get(); Cloud && Skids.Asked != GSmoke)
    {
        for (FPuff& P : Skids.Puff) P.Age = 2.f;
        for (FTransform& At : Skids.At) At.SetScale3D(FVector(.001));
        Cloud->SetMaterial(0, Skin());
    }
    if (!Skids.bThick || Now - Skids.Held <= 6.) return;
    // They are asked for as if one of them filled the whole puff, and that would leave them coarse.
    if (UMaterialInterface* const Real = Skids.Cloud.IsValid() ? Skids.Cloud->GetMaterial(0) : nullptr) Real->SetForceMipLevelsToBeResident(false, false, 12.f);
    Skids.Held = Now;
}

void Dust(const APawn& Car, int32 Corner, const FVector& Ground, const FVector& Speed, float Much, float Dt)
{
    UWorld* const World = Car.GetWorld();
    if (GOn == 0 || GDust == 0 || Dt <= 0.f || !World || !Make(World)) return;
    const uint64 Began = FPlatformTime::Cycles64();
    const FPalmCityState& City = PalmCity::Now(World);
    Dress(World->GetTimeSeconds());
    if (!Skids.bThick || City.Wet > .35f) return;
    float& Owes = Skids.Sand.FindOrAdd((uint64(Car.GetUniqueID()) << 2) | uint64(Corner & 3), .7f);
    Owes += Dt * FMath::Lerp(4.f, 13.f, Much) * (City.Late > .2f ? .5f : 1.f);
    for (; Owes >= 1.f; Owes -= 1.f) Raise(Ground, Speed, Much, City.Wet);
    if (Skids.Sand.Num() > 32) Skids.Sand.Reset();
    Skids.Took += FPlatformTime::Cycles64() - Began;
    Run(World);
}

void Slide(const APawn& Car, int32 Corner, const FVector& Ground, const FVector& Normal, const FVector& Speed, float Slip, float Dt, float Smokes)
{
    UWorld* const World = Car.GetWorld();
    if (GOn == 0 || Slip < .08f || Dt <= 0.f || !World || !Make(World)) return;
    const uint64 Began = FPlatformTime::Cycles64();
    const double Now = World->GetTimeSeconds();
    const FPalmCityState& City = PalmCity::Now(World);
    if (Skids.Lines.Num() > 32) Skids.Lines.Reset();
    FLine& Line = Skids.Lines.FindOrAdd((uint64(Car.GetUniqueID()) << 2) | uint64(Corner & 3));
    const bool bNew = Now - Line.Seen > .12 || FVector::DistSquared(Line.To, Ground) > FMath::Square(Speed.Size() * Dt + 60.);         // on sand To stays where it is, so before long it looks again
    if (bNew) { Line.bRoad = IsRoad(Car, Ground); Line.From = Line.To = Ground; Line.Owes = .7f; }
    Line.Seen = Now;
    if (Line.bRoad)
    {
        const FVector Was = Line.To, Went = Ground - Was;
        Line.To = Ground;
        if (City.Wet < .35f)
        {
            const FVector Way = Was - Line.From;
            if (bNew) Begin(Line, Ground, Slip, 0.);
            else if (Way.SizeSquared() < 3600.) { if (Slip > Line.Slip) Ink(Line, Slip); }
            else if (Way.SizeSquared() > Longest * Longest || FMath::Abs(Slip - Line.Slip) > .3f ||
                (Went.SizeSquared() > 4. && FVector::DotProduct(Way.GetSafeNormal(), Went.GetSafeNormal()) < .9935))             // six and a half degrees off its way
            {
                Line.bRoad = IsRoad(Car, Ground);
                if (Line.bRoad) Begin(Line, Was, Slip, Line.Run + Way.Size());
                else Line.Strip = nullptr;              // here the asphalt ends, and the mark with it
            }
            Lay(Line, Normal);
        }
        Skids.Metres += Went.Size() * .01;
        Dress(Now);
        const float Heat = Skids.bThick ? Slip * Smokes : Slip;
        Line.Owes += Dt * (Skids.bThick ? FMath::Lerp(5.f, 20.f, Heat) : FMath::Lerp(6.f, 15.f, Heat)) * (City.Late > .2f ? .5f : 1.f);
        for (; Line.Owes >= 1.f; Line.Owes -= 1.f) Blow(Ground, Speed, Heat, City.Wet);
    }
    Skids.Took += FPlatformTime::Cycles64() - Began;
    Run(World);
}
}

void FPalmSkid::Ready(UWorld* World)
{
    if (PalmSkid::GOn != 0 && World) PalmSkid::Make(World);
}

void FPalmSkid::Sweep()
{
    for (const TWeakObjectPtr<UDecalComponent>& Each : PalmSkid::Skids.Marks)
        if (UDecalComponent* const Strip = Each.Get()) Strip->SetVisibility(false);
    PalmSkid::Skids.Lines.Reset();
}

bool FPalmSkid::IsSand(const APawn& Car, const FVector& Ground)
{
    return PalmSkid::GOn != 0 && PalmSkid::GDust != 0 && PalmSkid::Under(Car, Ground) == EPalmGround::Sand;
}

void FPalmSkid::Dust(const APawn& Car, int32 Corner, const FVector& Ground, const FVector& Speed, float Much, float Dt)
{
    PalmSkid::Dust(Car, Corner, Ground, Speed, Much, Dt);
}

void FPalmSkid::Wheel(const APawn& Car, int32 Corner, const FVector& Ground, const FVector& Normal, const FVector& Speed, float Slip, float Dt, float Smokes)
{
    PalmSkid::Slide(Car, Corner, Ground, Normal, Speed, Slip, Dt, Smokes);
}
