#include "PalmGrounding.h"

#include "PalmCityState.h"
#include "PalmMapBeachLook.h"
#include "PalmMapBeachWk.h"
#include "PalmRoster.h"
#include "PalmTiny.h"
#include "PalmVehicle.h"

#include "Components/CapsuleComponent.h"
#include "Components/DecalComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"

namespace
{
TAutoConsoleVariable<int32> CVarGrounding(TEXT("palm.Grounding"), 1, TEXT("1 = the ground is darker close to where a shoe or a tyre touches it, and under a car. 0 = as before."));
TAutoConsoleVariable<float> CVarGroundingBounce(TEXT("palm.Grounding.Bounce"), .15f, TEXT("The renderer lets light bounce out of every corner of a pale thing, up to this albedo: with its own .5 the feet of a chair on a pale pavement and the foot of a white wall had hardly any shade. Read when palm.Grounding comes on."));
TAutoConsoleVariable<float> CVarGroundingReach(TEXT("palm.Grounding.Reach"), .1f, TEXT("What stands before a wall darkens it, in the renderer's shade of the corners, when it is no farther from it than this part of the wall's own distance. With the renderer's .3 a palm ten metres before a wall forty metres away still did, and the pale wall was full of black specks. 0 = the renderer's own."));
TAutoConsoleVariable<float> CVarGroundingDeep(TEXT("palm.Grounding.Deep"), 1.f, TEXT("How dark: 1 as it was made, 0 to 1.3."));

constexpr int32 GroundWalkers = 11, GroundCars = 10;
constexpr double ShoeLong = 23., ShoeWide = 13., ShoeMid = 7.9;     // half the size of the patch, and how far before the ankle its middle is
constexpr double AnkleHigh = 8.3, BallHigh = 1.5;                   // over the sole of a shoe that stands
constexpr double PatchDeep = 9.;                                    // it reaches so far up and down: over a kerb it is on the one level or the other
float ReachWas = -1.f;                                              // the renderer's own number, while ours is set
}

/** The shade in the corners, which the renderer finds in the picture itself; it costs the same whatever the number is. */
void UPalmGrounding::Corners(bool bOurs)
{
    if (bOurs == (BounceWas >= 0.f)) return;       // asked in every frame: the number is looked for by its name only when it is to change
    static IConsoleVariable* const Most = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Lumen.ScreenProbeGather.ShortRangeAO.MaxMultibounceAlbedo"));
    if (!Most) return;
    if (bOurs) BounceWas = Most->GetFloat();
    Most->Set(bOurs ? FMath::Clamp(CVarGroundingBounce.GetValueOnGameThread(), 0.f, 1.f) : BounceWas, ECVF_SetByCode);
    if (!bOurs) BounceWas = -1.f;

    static IConsoleVariable* const Reach = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Lumen.ScreenProbeGather.ShortRangeAO.HorizonSearch.ForegroundSampleRejectDistanceFraction"));
    const float Wanted = CVarGroundingReach.GetValueOnGameThread();
    if (Reach && bOurs && Wanted > 0.f)
    {
        ReachWas = Reach->GetFloat();
        Reach->Set(FMath::Clamp(Wanted, .02f, 1.f), ECVF_SetByCode);
    }
    else if (Reach && !bOurs && ReachWas >= 0.f)
    {
        Reach->Set(ReachWas, ECVF_SetByCode);
        ReachWas = -1.f;
    }
}

void UPalmGrounding::Deinitialize()
{
    Corners(false);
    Super::Deinitialize();
}

void UPalmGrounding::Off()
{
    for (const TWeakObjectPtr<UPrimitiveComponent>& Each : Told)
        if (UPrimitiveComponent* const Part = Each.Get()) Part->SetReceivesDecals(true);
    Told.Reset();
    Clean.Reset();
    Walkers.Reset();
    Cars.Reset();
    Shoes.Reset();
    Floors.Reset();
    ShoeSkin = nullptr;
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    DeepShown = -1.f;
    bTried = false;
}

bool UPalmGrounding::Make(UWorld& World)
{
    if (bTried) return false;
    bTried = true;
    UMaterialInterface* const Paint = FPackageName::DoesPackageExist(TEXT("/Game/PalmDetail/M_PalmContact"))
        ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmDetail/M_PalmContact.M_PalmContact")) : nullptr;
    if (!Paint)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_GROUNDING no material: people and cars touch the ground as before"));
        return false;
    }
    Holder = PalmTinyHolder(World);
    if (!Holder) return false;
    const auto Patch = [this](UMaterialInterface* Skin)
    {
        UDecalComponent* const Decal = NewObject<UDecalComponent>(Holder, NAME_None, RF_Transient);
        Holder->AddInstanceComponent(Decal);
        Decal->SetMobility(EComponentMobility::Movable);
        Decal->DecalSize = FVector(PatchDeep, 100., 100.);
        Decal->SortOrder = 3;           // over the puddles: under a car nothing mirrors
        Decal->SetFadeScreenSize(.003f);
        Decal->SetDecalMaterial(Skin);
        Decal->SetVisibility(false);
        Decal->RegisterComponent();
        return Decal;
    };
    ShoeSkin = UMaterialInstanceDynamic::Create(Paint, this);
    for (int32 I = 0; I < 2 * GroundWalkers; ++I) Shoes.Add(Patch(ShoeSkin));
    for (int32 I = 0; I < GroundCars; ++I) Floors.Add(Patch(UMaterialInstanceDynamic::Create(Paint, this)));
    Walkers.SetNum(GroundWalkers);
    Shown.Init(FVector4(0., 0., 0., -1.), 2 * GroundWalkers);
    Cars.SetNum(GroundCars);
    UE_LOG(LogTemp, Display, TEXT("PALM_GROUNDING on people=%d cars=%d"), GroundWalkers, GroundCars);
    return true;
}

/** The nearest before the camera. Whoever has patches keeps his place in the list, so that nobody else's come and go with him. */
void UPalmGrounding::PickPeople(const UWorld& World, const FVector& Eye, const FVector& Ahead, int32 Most)
{
    struct FNear { ACharacter* Who; double Far; };
    TArray<FNear, TInlineAllocator<64>> Near;
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(&World))
    {
        ACharacter* const Who = Each.Get();
        if (!Who || Who->IsHidden() || Who->GetAttachParentActor() || !Who->GetMesh()) continue;
        const FVector Way = Who->GetActorLocation() - Eye;
        const double Far = Way.Size();
        if (Far > 1900. || (Far > 350. && FVector::DotProduct(Way, Ahead) < 0.)) continue;
        Near.Add({ Who, Walkers.ContainsByPredicate([Who](const FWalker& One) { return One.Who == Who; }) ? Far * .85 : Far });
    }
    Near.Sort([](const FNear& A, const FNear& B) { return A.Far < B.Far; });
    if (Near.Num() > Most) Near.SetNum(Most);
    for (int32 I = 0; I < Walkers.Num(); ++I)
    {
        FWalker& One = Walkers[I];
        if (One.Who.IsValid() && Near.ContainsByPredicate([&One](const FNear& Each) { return One.Who == Each.Who; })) continue;
        One.Who = nullptr;
        for (int32 Foot = 0; Foot < 2; ++Foot) if (Shoes[I * 2 + Foot]->IsVisible()) Shoes[I * 2 + Foot]->SetVisibility(false);
    }
    static const FName Names[4] = { TEXT("foot_l"), TEXT("ball_l"), TEXT("foot_r"), TEXT("ball_r") };
    for (const FNear& Each : Near)
    {
        if (Walkers.ContainsByPredicate([&Each](const FWalker& One) { return One.Who == Each.Who; })) continue;
        FWalker* const Free = Walkers.FindByPredicate([](const FWalker& One) { return !One.Who.IsValid(); });
        if (!Free) break;
        Free->Who = Each.Who;
        Free->Age = 0.f;
        for (int32 Foot = 0; Foot < 2; ++Foot) Shown[UE_PTRDIFF_TO_INT32(Free - Walkers.GetData()) * 2 + Foot].W = -1.;
        for (int32 I = 0; I < 4; ++I) Free->Bones[I] = Each.Who->GetMesh()->GetBoneIndex(Names[I]);
        ++Assigned;
        if (Clean.Contains(Each.Who)) continue;
        // The patch lies on the ground and not on the shoe over it.
        Clean.RemoveAllSwap([](const TWeakObjectPtr<ACharacter>& Gone) { return !Gone.IsValid(); });
        Told.RemoveAllSwap([](const TWeakObjectPtr<UPrimitiveComponent>& Gone) { return !Gone.IsValid(); });
        Clean.Add(Each.Who);
        TInlineComponentArray<UPrimitiveComponent*> Parts(Each.Who);
        for (UPrimitiveComponent* const Part : Parts)
        {
            if (!Part->bReceivesDecals) continue;
            Part->SetReceivesDecals(false);
            Told.Add(Part);
        }
        break;      // the renderer takes all his parts in anew: one man at a time
    }
}

/** As wide and as long as the car, dark where its own wheels stand. Its frame lies on the road, so the patch hangs on that and costs nothing while it drives. */
bool UPalmGrounding::PutUnder(APalmVehicle& Car, int32 Place)
{
    USceneComponent* const Root = Car.GetRootComponent();
    UMaterialInstanceDynamic* const Skin = Cast<UMaterialInstanceDynamic>(Floors[Place]->GetDecalMaterial());
    if (!Root || !Skin) return false;
    double Front = 0., Rear = 0., Side = 0., Under = -65.;
    int32 Wheels = 0;
    TInlineComponentArray<UStaticMeshComponent*> Parts(&Car);
    for (const UStaticMeshComponent* const Part : Parts)
    {
        if (!Part->GetName().StartsWith(TEXT("Wheel_"))) continue;
        const FVector At = Part->GetRelativeLocation();
        Front = FMath::Max(Front, At.X);
        Rear = FMath::Min(Rear, At.X);
        Side = FMath::Max(Side, FMath::Abs(At.Y));
        if (const USceneComponent* const Frame = Part->GetAttachParent(); Frame && Frame->GetAttachParent() == Root) Under = Frame->GetRelativeLocation().Z;
        ++Wheels;
    }
    if (Wheels < 2 || Front < 20. || Rear > -20.) return false;
    const bool bBike = Car.GetVehicleKind() == EPalmVehicleKind::Bike;
    const FVector Half = Car.GetHullExtentOld() * (.5 / .43);       // that one is a little less than the car
    const double Long = Half.X + 14., Wide = bBike ? 34. : Half.Y + 17.;
    const auto Say = [Skin](const TCHAR* Name, double Value) { Skin->SetScalarParameterValue(Name, float(Value)); };
    Say(TEXT("Car"), 1.);
    Say(TEXT("Deep"), (bBike ? .7 : .86) * FMath::Clamp(CVarGroundingDeep.GetValueOnGameThread(), 0.f, 1.3f));
    Say(TEXT("EdgeAcross"), bBike ? 0. : (Half.Y - 16.) / Wide);
    Say(TEXT("EdgeAlong"), (Half.X - 26.) / Long);
    Say(TEXT("TyreAcross"), Side / Wide);
    Say(TEXT("TyreAlong"), (Front - Rear) * .5 / Long);
    Say(TEXT("TyreWide"), 15. / Wide);
    Say(TEXT("TyreLong"), 19. / Long);
    UDecalComponent* const Patch = Floors[Place];
    Patch->AttachToComponent(Root, FAttachmentTransformRules::KeepRelativeTransform);
    Patch->SetRelativeTransform(FTransform(FRotationMatrix::MakeFromXY(-FVector::UpVector, FVector::ForwardVector).ToQuat(), FVector((Front + Rear) * .5, 0., Under), FVector(1., Long / 100., Wide / 100.)));
    Patch->SetVisibility(true);
    return true;
}

void UPalmGrounding::PickCars(const UWorld& World, const FVector& Eye, const FVector& Ahead, int32 Most)
{
    struct FNear { APalmVehicle* Car; double Far; };
    TArray<FNear, TInlineAllocator<64>> Near;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(&World))
    {
        APalmVehicle* const Car = Each.Get();
        if (!Car || Car->IsHidden() || (Car->GetVehicleKind() != EPalmVehicleKind::Car && Car->GetVehicleKind() != EPalmVehicleKind::Bike) || Car->GetActorUpVector().Z < .8) continue;
        const FVector Way = Car->GetActorLocation() - Eye;
        const double Far = Way.Size();
        if (Far > 5000. || (Far > 700. && FVector::DotProduct(Way, Ahead) < 0.)) continue;
        Near.Add({ Car, Cars.Contains(Car) ? Far * .85 : Far });
    }
    Near.Sort([](const FNear& A, const FNear& B) { return A.Far < B.Far; });
    if (Near.Num() > Most) Near.SetNum(Most);
    for (int32 I = 0; I < Cars.Num(); ++I)
    {
        if (Cars[I].IsValid() && Near.ContainsByPredicate([this, I](const FNear& Each) { return Cars[I] == Each.Car; })) continue;
        Cars[I] = nullptr;
        if (!Floors[I]->IsVisible()) continue;
        Floors[I]->SetVisibility(false);
        Floors[I]->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
    }
    int32 New = 0;
    for (const FNear& Each : Near)
    {
        if (Cars.Contains(Each.Car)) continue;
        const int32 Free = Cars.IndexOfByPredicate([](const TWeakObjectPtr<APalmVehicle>& One) { return !One.IsValid(); });
        if (Free == INDEX_NONE || ++New > 3) break;
        Cars[Free] = Each.Car;
        PutUnder(*Each.Car, Free);
        ++Assigned;
    }
}

/** Under each shoe that stands or nearly does. It shrinks as the shoe is lifted and is gone at seven centimetres: a dark spot with nothing on it is worse than none. */
void UPalmGrounding::Step(int32 Place)
{
    const FWalker& One = Walkers[Place];
    const ACharacter* const Who = One.Who.Get();
    const USkeletalMeshComponent* const Mesh = Who && !Who->IsHidden() ? Who->GetMesh() : nullptr;
    double Floor = 0.;
    if (Mesh)
    {
        const double Capsule = Who->GetActorLocation().Z - Who->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        const UCharacterMovementComponent* const Moves = Who->GetCharacterMovement();
        Floor = Moves && Moves->CurrentFloor.bBlockingHit ? Moves->CurrentFloor.HitResult.ImpactPoint.Z : Capsule;
        if (FMath::Abs(Floor - Capsule) > 12.) Floor = Capsule;        // an old one: he does not walk now
    }
    for (int32 Foot = 0; Foot < 2; ++Foot)
    {
        UDecalComponent* const Patch = Shoes[Place * 2 + Foot];
        const int32 Ankle = One.Bones[Foot * 2], Ball = One.Bones[Foot * 2 + 1];
        double Share = 0.;
        if (Mesh && Ankle != INDEX_NONE && Ball != INDEX_NONE)
        {
            const FVector Heel = Mesh->GetBoneTransform(Ankle).GetLocation(), Toes = Mesh->GetBoneTransform(Ball).GetLocation();
            const double Sole = FMath::Min(Heel.Z - AnkleHigh, Toes.Z - BallHigh), Lift = Sole - Floor;
            Share = Lift < -14. ? 0. : (1. - FMath::Clamp((Lift - 2.5) / 5., 0., 1.)) * One.Age;
            if (Share > .12)
            {
                const FVector Way = (Toes - Heel).GetSafeNormal2D(.01, Who->GetActorForwardVector());
                const FVector At(Heel.X + Way.X * ShoeMid, Heel.Y + Way.Y * ShoeMid, Lift < 2.5 ? Sole : Floor);
                // A shoe that stands still asks nothing of the renderer.
                FVector4& Lies = Shown[Place * 2 + Foot];
                if (FVector::DistSquared(At, FVector(Lies)) > .04 || FMath::Abs(Share - Lies.W) > .02) Patch->SetWorldTransform(FTransform(FRotationMatrix::MakeFromXY(-FVector::UpVector, Way).ToQuat(), At, FVector(1., Share * ShoeLong / 100., Share * ShoeWide / 100.))), Lies = FVector4(At, Share);
            }
        }
        const bool bShow = Share > .12;
        if (Patch->GetVisibleFlag() != bShow) Patch->SetVisibility(bShow);
    }
}

void UPalmGrounding::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Corners(CVarGrounding.GetValueOnGameThread() != 0);
    if (CVarGrounding.GetValueOnGameThread() == 0)
    {
        if (Holder)
        {
            Off();
            UE_LOG(LogTemp, Display, TEXT("PALM_GROUNDING off"));
        }
        bTried = false;
        return;
    }
    UWorld* const World = GetWorld();
    const APlayerController* const PC = World->GetFirstPlayerController();
    FVector Eye;
    FRotator Looking;
    float Fov = 80.f;
    if (!PC || !PalmBeachWalk::View(*PC, Eye, Looking, Fov) || (!Holder && !Make(*World))) return;

    // Bright sun looks into every corner: the patch under a shoe is only half as dark then.
    FPalmSkyPaint Sky;
    const float Sun = FPalmBeachLook::SkyPaint(World, Sky) ? FMath::SmoothStep(4.f, 24.f, Sky.SunUp) * (1.f - PalmCity::Now(World).Cloud) : 0.f;
    const float Deep = FMath::Lerp(.8f, .5f, Sun) * FMath::Clamp(CVarGroundingDeep.GetValueOnGameThread(), 0.f, 1.3f);
    if (ShoeSkin && FMath::Abs(Deep - DeepShown) > .03f)
    {
        DeepShown = Deep;
        ShoeSkin->SetScalarParameterValue(TEXT("Deep"), Deep);
    }
    Slow = FMath::Clamp(Slow + (PalmCity::Now(World).Late > .2f ? DeltaSeconds : -.25f * DeltaSeconds), 0.f, 4.f);
    const double Now = World->GetTimeSeconds();
    if (Now >= NextLook)
    {
        NextLook = Now + .12;
        PickPeople(*World, Eye, Looking.Vector(), Slow > 2.f ? 4 : GroundWalkers);
        PickCars(*World, Eye, Looking.Vector(), Slow > 2.f ? 5 : GroundCars);
    }
    for (int32 I = 0; I < Walkers.Num(); ++I)
    {
        if (!Walkers[I].Who.IsValid() && !Shoes[I * 2]->GetVisibleFlag() && !Shoes[I * 2 + 1]->GetVisibleFlag()) continue;
        Walkers[I].Age = FMath::Min(Walkers[I].Age + DeltaSeconds * 4.f, 1.f);         // a patch grows in a quarter of a second and does not pop up
        Step(I);
    }

    if (Now >= NextLine)
    {
        NextLine = Now + 20.;
        UE_LOG(LogTemp, Display, TEXT("PALM_GROUNDING %s"), *Status());
    }
}

FString UPalmGrounding::Status() const
{
    int32 People = 0, Under = 0, Drawn = 0;
    for (const FWalker& One : Walkers) People += One.Who.IsValid();
    for (const TWeakObjectPtr<APalmVehicle>& One : Cars) Under += One.IsValid();
    for (const UDecalComponent* const Patch : Shoes) Drawn += Patch && Patch->GetVisibleFlag();
    return FString::Printf(TEXT("t=%.0f people=%d shoes=%d cars=%d deep=%.2f assigned=%d"), GetWorld()->GetTimeSeconds(), People, Drawn, Under, DeepShown, Assigned);
}

static FAutoConsoleCommandWithWorld GPalmGroundingStatus(TEXT("palm.Grounding.Status"), TEXT("Whose shoes and which cars have the darker ground under them."),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
    {
        if (const UPalmGrounding* const Self = World ? World->GetSubsystem<UPalmGrounding>() : nullptr) UE_LOG(LogTemp, Display, TEXT("PALM_GROUNDING status %s"), *Self->Status());
    }));
