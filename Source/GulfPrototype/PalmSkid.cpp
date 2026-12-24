#include "PalmSkid.h"

#include "PalmCityState.h"
#include "PalmImpactFeedback.h"
#include "PalmTiny.h"
#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"

namespace PalmSkid
{
int32 GOn = 1;
FAutoConsoleVariableRef CVarOn(TEXT("palm.Ride.Skids"), GOn,
    TEXT("1 = a tyre that slides near the camera leaves rubber on the road and smokes; 0 = neither. Counts only while palm.Ride is 1."),
    FConsoleVariableDelegate::CreateLambda([](IConsoleVariable*) { if (GOn == 0) FPalmSkid::Sweep(); }), ECVF_Default);

constexpr int32 Puffs = 24, Kinds = 2;
constexpr int32 Strips[Kinds] = { 26, 12 };             // the black ones of a locked wheel, the grey ones of a hard stop
constexpr double Longest = 420., Wide = 14.;            // cm; Wide is half of it, and the picture does not fill its frame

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
    double Seen = -10.;
    float Owes = 0.f;
    bool bRoad = false;
};

struct FSkids
{
    TWeakObjectPtr<UWorld> World;
    TWeakObjectPtr<AActor> Holder;
    TWeakObjectPtr<UInstancedStaticMeshComponent> Cloud;
    TArray<TWeakObjectPtr<UDecalComponent>> Marks[Kinds];
    int32 Next[Kinds] = {};
    TMap<uint64, FLine> Lines;
    FPuff Puff[Puffs];
    TArray<FTransform> At;
    FRandomStream Dice{29};
    int32 NextPuff = 0, Laid = 0, Blown = 0;
    double Metres = 0.;
    uint64 Took = 0;
    int32 Frames = 0;
    bool bMade = false, bRuns = false;
};
FSkids Skids;

bool Make(UWorld* World)
{
    if (Skids.World.Get() != World) { Skids = FSkids(); Skids.World = World; }
    if (Skids.bMade) return Skids.Holder.IsValid();
    Skids.bMade = true;
    AActor* const Holder = PalmTinyHolder(*World);
    if (!Holder) return false;
    Skids.Holder = Holder;
    UMaterialInterface* const Smoke = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/HotelNew/M_HN_Dust.M_HN_Dust"));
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
    // The outline of a puddle again, as for the scorch of a blast: drawn out long it is a strip of rubber with worn ends.
    UMaterialInterface* const Of = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CityBeachStrip/Materials/Decals/Puddles/MI_RoadPuddle02.MI_RoadPuddle02"));
    const FLinearColor Tint[Kinds] = { FLinearColor(.011f, .011f, .012f), FLinearColor(.026f, .026f, .027f) };
    for (int32 K = 0; K < Kinds && Of; ++K)
    {
        UMaterialInstanceDynamic* const Rubber = UMaterialInstanceDynamic::Create(Of, Holder);
        Rubber->SetVectorParameterValue(TEXT("Albedo Color"), Tint[K]);
        Rubber->SetScalarParameterValue(TEXT("Roughness"), 4.f);
        for (int32 I = 0; I < Strips[K]; ++I)
        {
            UDecalComponent* const Strip = NewObject<UDecalComponent>(Holder, NAME_None, RF_Transient);
            Holder->AddInstanceComponent(Strip);
            Strip->DecalSize = FVector(7., 100., 100.);         // flat: it is not to climb up what stands on it
            Strip->SetFadeScreenSize(.002f);
            Strip->SetDecalMaterial(Rubber);
            Strip->SetVisibility(false);
            Strip->RegisterComponent();
            Skids.Marks[K].Add(Strip);
        }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_SKID start smoke=%d strips=%d"), Skids.Cloud.IsValid() ? 1 : 0, Skids.Marks[0].Num() + Skids.Marks[1].Num());
    return true;
}

void Lay(FLine& Line, const FVector& Normal)
{
    UDecalComponent* const Strip = Line.Strip.Get();
    if (!Strip) return;
    const FVector Way = Line.To - Line.From;
    const double Long = Way.Size();
    if (Long < 12.) return;
    Strip->SetWorldTransform(FTransform(FRotationMatrix::MakeFromXY(-Normal, Way).ToQuat(), (Line.From + Line.To) * .5, FVector(1., (Long * .6 + 8.) / 100., Wide / 100.)));
    if (!Strip->IsVisible()) Strip->SetVisibility(true);
}

/** The next strip begins where this one ends. */
void Begin(FLine& Line, const FVector& From, int32 Kind)
{
    Line.From = From; Line.Strip = nullptr;
    TArray<TWeakObjectPtr<UDecalComponent>>& Marks = Skids.Marks[Kind];
    if (!Marks.Num()) return;
    Line.Strip = Marks[Skids.Next[Kind]];
    Skids.Next[Kind] = (Skids.Next[Kind] + 1) % Marks.Num();
    for (auto& [Key, Other] : Skids.Lines) if (&Other != &Line && Other.Strip == Line.Strip) Other.Strip = nullptr;
    if (UDecalComponent* const Strip = Line.Strip.Get()) Strip->SetVisibility(false);           // the oldest one goes
    ++Skids.Laid;
}

bool IsRoad(const APawn& Car, const FVector& Ground)
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmSkid), true, &Car);
    Query.bReturnFaceIndex = true;
    FHitResult Hit;
    if (!Car.GetWorld()->LineTraceSingleByObjectType(Hit, Ground + FVector(0, 0, 14.), Ground - FVector(0, 0, 14.), FCollisionObjectQueryParams(ECC_WorldStatic), Query)) return true;        // it does stand on something
    const EPalmGround Kind = UPalmImpactFeedback::GroundOf(Hit);
    return Kind == EPalmGround::Asphalt || Kind == EPalmGround::Concrete;
}

void Blow(const FVector& Ground, const FVector& Speed, float Slip, float Wet)
{
    FPuff& P = Skids.Puff[Skids.NextPuff];
    Skids.NextPuff = (Skids.NextPuff + 1) % Puffs;
    FRandomStream& Dice = Skids.Dice;
    P.At = Ground + FVector(Dice.FRandRange(-12.f, 12.f), Dice.FRandRange(-12.f, 12.f), 14.);
    P.V = Speed * Dice.FRandRange(.16f, .34f) + FVector(Dice.FRandRange(-55.f, 55.f), Dice.FRandRange(-55.f, 55.f), Dice.FRandRange(35.f, 85.f));
    P.Age = 0.f; P.Life = Dice.FRandRange(.8f, 1.5f); P.Size = Dice.FRandRange(150.f, 230.f) * (.6f + .4f * Slip);
    P.Thick = FMath::Lerp(.14f, .36f, Slip) * (1.f - .8f * Wet); P.Seed = Dice.FRand(); P.Turn = Dice.FRandRange(-40.f, 40.f);
    ++Skids.Blown;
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
    bool bAny = false;
    for (int32 I = 0; I < Puffs; ++I)
    {
        FPuff& P = Skids.Puff[I];
        FTransform& At = Skids.At[I];
        P.Age += Dt / P.Life;
        if (P.Age >= 1.f || GOn == 0) { P.Age = 2.f; At.SetScale3D(FVector(.001)); continue; }
        bAny = true;
        P.V -= P.V * FMath::Min(1.f, 1.9f * Dt);
        P.V.Z += 26. * Dt;
        P.At += P.V * Dt;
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

void Slide(const APawn& Car, int32 Corner, const FVector& Ground, const FVector& Normal, const FVector& Speed, float Slip, float Dt)
{
    UWorld* const World = Car.GetWorld();
    if (GOn == 0 || Slip < .08f || Dt <= 0.f || !World || !Make(World)) return;
    const uint64 Began = FPlatformTime::Cycles64();
    const double Now = World->GetTimeSeconds();
    const FPalmCityState& City = PalmCity::Now(World);
    if (Skids.Lines.Num() > 32) Skids.Lines.Reset();
    FLine& Line = Skids.Lines.FindOrAdd((uint64(Car.GetUniqueID()) << 2) | uint64(Corner & 3));
    const int32 Kind = Slip > .55f ? 0 : 1;
    const bool bNew = Now - Line.Seen > .12 || FVector::DistSquared(Line.To, Ground) > FMath::Square(Speed.Size() * Dt + 60.);
    if (bNew) { Line.bRoad = IsRoad(Car, Ground); Line.To = Ground; Line.Owes = .7f; }
    Line.Seen = Now;
    if (Line.bRoad)
    {
        const FVector Was = Line.To, Went = Ground - Was;
        Line.To = Ground;
        if (City.Wet < .35f)
        {
            if (bNew) Begin(Line, Ground, Kind);
            else if (const FVector Way = Was - Line.From; Way.SizeSquared() > 3600. &&
                (Way.SizeSquared() > Longest * Longest || (Went.SizeSquared() > 4. && FVector::DotProduct(Way.GetSafeNormal(), Went.GetSafeNormal()) < .9962)))      // five degrees off its way
            {
                Line.bRoad = IsRoad(Car, Ground);
                Begin(Line, Was, Kind);
            }
            Lay(Line, Normal);
        }
        Skids.Metres += Went.Size() * .01;
        Line.Owes += Dt * FMath::Lerp(6.f, 15.f, Slip) * (City.Late > .2f ? .5f : 1.f);
        for (; Line.Owes >= 1.f; Line.Owes -= 1.f) Blow(Ground, Speed, Slip, City.Wet);
    }
    Skids.Took += FPlatformTime::Cycles64() - Began;
    if (Skids.bRuns || !Skids.Cloud.IsValid()) return;
    Skids.bRuns = true;
    World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateStatic(&Tick, TWeakObjectPtr<UWorld>(World)));
}
}

void FPalmSkid::Ready(UWorld* World)
{
    if (PalmSkid::GOn != 0 && World) PalmSkid::Make(World);
}

void FPalmSkid::Sweep()
{
    for (auto& Marks : PalmSkid::Skids.Marks)
        for (const TWeakObjectPtr<UDecalComponent>& Each : Marks)
            if (UDecalComponent* const Strip = Each.Get()) Strip->SetVisibility(false);
    PalmSkid::Skids.Lines.Reset();
}

void FPalmSkid::Wheel(const APawn& Car, int32 Corner, const FVector& Ground, const FVector& Normal, const FVector& Speed, float Slip, float Dt)
{
    PalmSkid::Slide(Car, Corner, Ground, Normal, Speed, Slip, Dt);
}
