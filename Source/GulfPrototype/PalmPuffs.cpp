#include "PalmPuffs.h"

#include "PalmCityState.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Math/RotationMatrix.h"

namespace
{
int32 GPuffs = 1;
FAutoConsoleVariableRef CVarPuffs(TEXT("palm.Puffs"), GPuffs,
    TEXT("1 = crashes and blasts leave steam, dust and smoke with a lit and a dark side; 0 = none of it, and the blasts have their old smoke."), ECVF_Default);

const FVector PuffWind(26., -15., 0.);

float PuffStep(float T)
{
    T = FMath::Clamp(T, 0.f, 1.f);
    return T * T * (3.f - 2.f * T);
}
FTransform PuffHidden(const FVector& At) { return FTransform(FQuat::Identity, At, FVector(.001)); }
}

UPalmPuffs* UPalmPuffs::In(const UObject* Context)
{
    const UWorld* World = Context ? Context->GetWorld() : nullptr;
    UPalmPuffs* Self = World && GPuffs ? World->GetSubsystem<UPalmPuffs>() : nullptr;
    return Self && Self->Cards.IsValid() ? Self : nullptr;
}

void UPalmPuffs::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    if (World.GetNetMode() == NM_DedicatedServer) return;
    UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    UMaterialInterface* Skin = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/HotelNew/M_HN_Dust.M_HN_Dust"));
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    AActor* Holder = Plane && Skin ? World.SpawnActor<AActor>(Params) : nullptr;
    if (Holder)
    {
        auto* Part = NewObject<UInstancedStaticMeshComponent>(Holder, NAME_None, RF_Transient);
        Holder->SetRootComponent(Part);
        Holder->AddInstanceComponent(Part);
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetStaticMesh(Plane);
        Part->SetMaterial(0, Skin);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCanEverAffectNavigation(false);
        Part->SetCastShadow(false);
        Part->SetVisibleInRayTracing(false);
        Part->SetNumCustomDataFloats(4);
        TArray<FTransform> All;
        All.Init(PuffHidden(FVector::ZeroVector), Capacity);
        Part->AddInstances(All, false, true);
        Part->SetVisibility(false);
        Part->RegisterComponent();
        Cards = Part;
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_PUFFS ready=%d on=%d room=%d"), Cards.IsValid() ? 1 : 0, GPuffs, Capacity);
}

void UPalmPuffs::Add(const FPalmPuff& Puff)
{
    if (Flakes.Num() >= Capacity)
    {
        // The one nearest to its end makes room.
        int32 Oldest = 0;
        for (int32 I = 1; I < Flakes.Num(); ++I)
            if (Flakes[I].Time * Flakes[Oldest].Life > Flakes[Oldest].Time * Flakes[I].Life) Oldest = I;
        Flakes.RemoveAtSwap(Oldest, EAllowShrinking::No);
    }
    FFlake& F = Flakes.AddDefaulted_GetRef();
    static_cast<FPalmPuff&>(F) = Puff;
    F.Time = -Puff.Delay;
    F.Seed = Rng.FRand();
    F.Roll = Rng.FRandRange(-UE_PI, UE_PI);
    F.Spin = Rng.FRandRange(-.3f, .3f);
}

void UPalmPuffs::Blast(const FVector& At, float Size)
{
    const float Thrift = PalmCity::Now(this).Late > .2f ? .6f : 1.f;
    FHitResult Ground;
    const bool bGround = GetWorld()->LineTraceSingleByObjectType(Ground, At + FVector(0., 0., 30.), At - FVector(0., 0., 1.4 * Size), FCollisionObjectQueryParams(ECC_WorldStatic));
    const float Floor = bGround ? float(Ground.ImpactPoint.Z) : -1.e7f;
    const int32 Body = NewCloud(), Skirt = NewCloud();
    // The body: thrown out in lobes behind the fire, black within, and then it climbs and thins out.
    const int32 Many = FMath::RoundToInt(34.f * Thrift);
    FVector Lobe = FVector::UpVector;
    for (int32 I = 0; I < Many; ++I)
    {
        if (I % 4 == 0)
        {
            const float A = 2.f * UE_PI * (I / 4 + Rng.FRand() * .7f) / FMath::Max(1, Many / 4);
            Lobe = FVector(FMath::Cos(A), FMath::Sin(A), Rng.FRandRange(.25f, 1.5f)).GetSafeNormal();
        }
        FPalmPuff P;
        P.Cloud = Body;
        P.At = At + (Lobe * Rng.FRandRange(.18f, .55f) + FVector(Rng.VRand()) * .16f) * Size;
        P.V = (Lobe * Rng.FRandRange(1.1f, 2.5f) + FVector(Rng.VRand()) * .5f) * Size;
        P.Width = Size * Rng.FRandRange(.42f, .78f);
        P.Grow = Size * Rng.FRandRange(.55f, .95f);
        P.Aspect = Rng.FRandRange(.72f, 1.05f);
        P.Life = Rng.FRandRange(2.6f, 6.4f);
        P.Opacity = Rng.FRandRange(.62f, .95f);
        P.Dark = Rng.FRandRange(.62f, .92f);
        P.DarkTo = Rng.FRandRange(.24f, .5f);
        P.Shade = .42f;
        P.Rise = Rng.FRandRange(.32f, .85f) * FMath::Min(Size, 420.f);
        P.Drag = Rng.FRandRange(3.4f, 5.f);
        P.Floor = Floor;
        P.Delay = Rng.FRandRange(.05f, .22f);
        Add(P);
    }
    // The skirt: pale dust that runs over the ground.
    const int32 Low = bGround ? FMath::RoundToInt(16.f * Thrift) : 0;
    for (int32 I = 0; I < Low; ++I)
    {
        const float A = 2.f * UE_PI * (I + Rng.FRandRange(-.4f, .4f)) / Low;
        const FVector Out(FMath::Cos(A), FMath::Sin(A), 0.);
        FPalmPuff P;
        P.Cloud = Skirt;
        P.At = FVector(At.X, At.Y, FMath::Max(double(Floor), At.Z - Size * .4) + 12.) + Out * (Size * Rng.FRandRange(.25f, .6f));
        P.V = Out * (Size * Rng.FRandRange(2.6f, 4.6f)) + FVector(0., 0., Size * Rng.FRandRange(.1f, .3f));
        P.Width = Size * Rng.FRandRange(.34f, .6f);
        P.Grow = Size * Rng.FRandRange(.5f, .9f);
        P.Aspect = Rng.FRandRange(.42f, .62f);
        P.Life = Rng.FRandRange(1.3f, 2.7f);
        P.Opacity = Rng.FRandRange(.3f, .55f);
        P.Dark = Rng.FRandRange(.1f, .4f);
        P.DarkTo = P.Dark * .6f;
        P.Shade = .24f;
        P.Rise = Rng.FRandRange(4.f, 26.f);
        P.Drag = 4.6f;
        P.Floor = Floor;
        Add(P);
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_PUFFS blast at=%s size=%.0f body=%d skirt=%d sun=%s live=%d"), *At.ToCompactString(), Size, Many, Low, *ToSun.ToCompactString(), Flakes.Num());
}

void UPalmPuffs::Sun()
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now - SunAt < 2.) return;
    SunAt = Now;
    // By night there is nothing but the glow of the sky, and that comes from above.
    ToSun = FVector::UpVector;
    float Best = .05f;
    for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
        if (const auto* Light = Cast<UDirectionalLightComponent>(It->GetLightComponent()); Light && Light->IsVisible() && Light->Intensity > Best)
        {
            Best = Light->Intensity;
            ToSun = (-Light->GetDirection() + FVector(0., 0., .35)).GetSafeNormal();
        }
}

void UPalmPuffs::Tick(float Dt)
{
    UInstancedStaticMeshComponent* Part = Cards.Get();
    if (!Part || (Flakes.Num() == 0 && Shown == 0)) return;
    if (!GPuffs) Flakes.Reset();
    const auto* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
    const FVector Eye = Cam ? Cam->GetCameraLocation() : FVector::ZeroVector;
    if (Flakes.Num()) Sun();

    struct FHeart { FVector Sum = FVector::ZeroVector; double Spread = 0.; int32 Count = 0; };
    TMap<int32, FHeart, TInlineSetAllocator<16>> Hearts;
    for (int32 I = Flakes.Num() - 1; I >= 0; --I)
    {
        FFlake& F = Flakes[I];
        F.Time += Dt;
        if (F.Time >= F.Life) { Flakes.RemoveAtSwap(I, EAllowShrinking::No); continue; }
        if (F.Time <= 0.f) continue;
        F.Roll += F.Spin * Dt;
        const float Phase = F.Seed * 43.f + F.Time * (1.3f + F.Seed);
        const float Curl = 10.f + .12f * F.Width;
        const FVector Way = PuffWind * FMath::Min(1.f, F.Time) + FVector(FMath::Cos(Phase) * Curl, FMath::Sin(Phase * 1.17f) * Curl, F.Rise + .4f * Curl * FMath::Sin(Phase));
        const FVector Next = Way + (F.V - Way) * double(FMath::Exp(-F.Drag * Dt));
        F.At += (F.V + Next) * (.5 * Dt);
        F.V = Next;
        const double Lowest = F.Floor + .3 * F.Width * F.Aspect;
        if (F.At.Z < Lowest) { F.At.Z = Lowest; F.V.Z = FMath::Max(0., F.V.Z); }
        FHeart& H = Hearts.FindOrAdd(F.Cloud);
        H.Sum += F.At; ++H.Count;
    }
    for (const FFlake& F : Flakes)
        if (FHeart* H = Hearts.Find(F.Cloud); H && F.Time > 0.f) H->Spread += FVector::Dist(F.At, H->Sum / H->Count) / H->Count;

    Order.Reset();
    for (int32 I = 0; I < Flakes.Num(); ++I)
    {
        Flakes[I].Away = FVector::DistSquared(Flakes[I].At, Eye);
        if (Flakes[I].Time > 0.f) Order.Add(I);
    }
    Order.Sort([this](int32 A, int32 B) { return Flakes[A].Away == Flakes[B].Away ? A < B : Flakes[A].Away > Flakes[B].Away; });

    const int32 Live = Order.Num(), Touched = FMath::Max(Live, Shown);
    Places.SetNum(Touched, EAllowShrinking::No);
    for (int32 I = 0; I < Live; ++I)
    {
        const FFlake& F = Flakes[Order[I]];
        const float Age = F.Time / F.Life;
        FVector To = (Eye - F.At).GetSafeNormal();
        if (To.IsNearlyZero()) To = FVector::UpVector;
        const FQuat Facing = FRotationMatrix::MakeFromZY(To, FVector::UpVector).ToQuat() * FQuat(FVector::UpVector, F.Aspect < .65f || F.Aspect > 1.3f ? F.Roll * .05f : F.Roll);
        const double Wide = (F.Width + F.Grow * (1.f - FMath::Exp(-1.6f * F.Time)) / .8f) / 100.;
        Places[I] = FTransform(Facing, F.At, FVector(Wide, Wide * F.Aspect, 1.));

        float Dark = FMath::Lerp(F.Dark, F.DarkTo, PuffStep(Age));
        if (const FHeart* H = Hearts.Find(F.Cloud); H && H->Count > 1)
        {
            const FVector Side = (F.At - H->Sum / H->Count) / FMath::Max(H->Spread, 20.);
            Dark -= F.Shade * float(FMath::Clamp(FVector::DotProduct(Side, ToSun), -1.1, 1.1));
        }
        // A flake that is wider than it is far away thins out, or a cloud that one stands in would black out the picture.
        const float Clear = PuffStep(float((FMath::Sqrt(F.Away) / (100. * Wide) - .25) / .65));
        // The material wears a flake away as it ages. A young one is so full that it reaches the rim of its card, and there it would show a straight edge.
        const float Data[] = { F.Opacity * Clear * PuffStep(F.Time / FMath::Min(.14f, .2f * F.Life)) * PuffStep((1.f - Age) / .7f), .3f + .7f * Age, F.Seed, FMath::Clamp(Dark, -.75f, 1.08f) };
        Part->SetCustomData(I, MakeArrayView(Data), false);
    }
    for (int32 I = Live; I < Touched; ++I)
    {
        Places[I] = PuffHidden(Live ? Places[0].GetLocation() : Eye);
        Part->SetCustomDataValue(I, 0, 0.f, false);
    }
    if (Touched) Part->BatchUpdateInstancesTransforms(0, Places, true, false, true);        // places, numbers and bounds go to the renderer by themselves
    if ((Live > 0) != (Shown > 0)) Part->SetVisibility(Live > 0);
    Shown = Live;
}
