#include "PalmFarThrift.h"

#include "PalmEngineSetting.h"
#include "PalmPed.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"

namespace
{
TAutoConsoleVariable<int32> CVarFar(TEXT("palm.Far.Thrift"), 1,
    TEXT("1 = what stands far away costs less (palm.Far.People, Shade, Wind, Steps), 0 = all as before. Followed while playing."), ECVF_Default);
TAutoConsoleVariable<float> CVarFarPeople(TEXT("palm.Far.People"), 12.f,
    TEXT("People farther from the camera than so many metres wear a form one step coarser; a long lens brings them nearer. 0 = as before."), ECVF_Default);
TAutoConsoleVariable<float> CVarFarShade(TEXT("palm.Far.Shade"), 25.f,
    TEXT("Shadows of palms sway only as near to the camera as so many metres, the others stand still. 0 = all sway, as before."), ECVF_Default);
TAutoConsoleVariable<int32> CVarFarWind(TEXT("palm.Far.Wind"), 1,
    TEXT("1 = palms and hedges beyond the reach of the wind are drawn as what stands still, 0 = as what moves, as before."), ECVF_Default);
TAutoConsoleVariable<float> CVarFarSteps(TEXT("palm.Far.Steps"), 1.5f,
    TEXT("How many times sooner palms, hedges and cars go over to their coarser forms: 1.5 = at two thirds of the usual distance. 0 = as before."), ECVF_Default);

constexpr int32 Slices = 8;             // the leaves are looked at an eighth a frame
constexpr int32 MostChanges = 4;        // a frame: each is given to the renderer anew
constexpr int32 Tall = 3000;            // what the wind moves no farther than this is a hedge: its shadow lies under it

// With this the engine lets no shadow sway that has a distance beyond which the wind stops. What has none is not asked.
FPalmEngineSetting Sway{TEXT("r.Shadow.Virtual.Clipmap.WPODisableDistance.LodBias")};
// Shadows that were kept are drawn anew when that changes; the engine leaves them, and then the still ones are missing.
FPalmEngineSetting Anew{TEXT("r.Shadow.Virtual.Clipmap.WPODisableDistance.InvalidateOnScaleChange")};
FPalmEngineSetting Steps{TEXT("r.StaticMeshLODDistanceScale")};

float ViewScale()
{
    static const IConsoleVariable* const Variable = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ViewDistanceScale"));
    return Variable ? FMath::Max(Variable->GetFloat(), 1.f) : 1.f;
}
}

void UPalmFarThrift::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    for (ULevel* const Level : InWorld.GetLevels()) Fresh.Add(Level);
    Added = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &UPalmFarThrift::LevelAdded);
}

void UPalmFarThrift::Deinitialize()
{
    FWorldDelegates::LevelAddedToWorld.Remove(Added);
    // What was written to the renderer does not outlive the world.
    Sway.Put(nullptr);
    Anew.Put(nullptr);
    Steps.Put(nullptr);
    Leaves.Empty();
    Fresh.Empty();
    Super::Deinitialize();
}

void UPalmFarThrift::LevelAdded(ULevel* Level, UWorld* World)
{
    if (!Level || World != GetWorld()) return;
    Fresh.Add(Level);
    Settle = 1.f;           // the wind's distances are set by somebody else, who has to have been there
    NextWord = 3.f;
}

bool UPalmFarThrift::Gather()
{
    const double Until = FPlatformTime::Seconds() + .0004;
    while (!Fresh.IsEmpty() && FPlatformTime::Seconds() < Until)
    {
        const ULevel* const Level = Fresh.Pop().Get();
        if (!Level) continue;
        for (const AActor* const Actor : Level->Actors)
            if (Actor) Actor->ForEachComponent<UStaticMeshComponent>(false, [this](UStaticMeshComponent* Part)
            {
                const UStaticMesh* const Mesh = Part->WorldPositionOffsetDisableDistance > 0 && Part->bEvaluateWorldPositionOffset ? Part->GetStaticMesh() : nullptr;
                if (!Mesh || Mesh->HasValidNaniteData()) return;
                FLeaf& Leaf = Leaves.AddDefaulted_GetRef();
                Leaf.Part = Part;
                Leaf.Own = Part->WorldPositionOffsetDisableDistance;
            });
    }
    return !Fresh.IsEmpty();
}

bool UPalmFarThrift::Look(FLeaf& Leaf, const FVector& Eye, float Shade, bool bWind) const
{
    UStaticMeshComponent* const Part = Leaf.Part.Get();
    if (!Part || !Part->IsRegistered()) return false;
    if (const int32 Has = Part->WorldPositionOffsetDisableDistance; Has != (Leaf.bNear ? 0 : Leaf.Own))
    {
        // Somebody has set another distance for all of them.
        Leaf.Own = Has;
        Leaf.bNear = false;
    }
    const FBoxSphereBounds& Bounds = Part->Bounds;
    const double Away = FMath::Sqrt(FBox(Bounds.Origin - Bounds.BoxExtent, Bounds.Origin + Bounds.BoxExtent).ComputeSquaredDistanceToPoint(Eye));
    // The palms of the shore are six groups, each a mile long: the camera is always near one, and then hundreds of shadows would sway.
    const bool bNear = Shade > 0.f && Leaf.Own >= Tall && Away < Shade * (Leaf.bNear ? 1.3 : 1.) && !Part->IsA<UInstancedStaticMeshComponent>();
    const bool bStill = bWind && !bNear && Leaf.Own > 0 && Away > Leaf.Own * ViewScale() * (Leaf.bStill ? 1.02 : 1.1);
    if (bNear == Leaf.bNear && bStill == Leaf.bStill) return false;
    if (bNear != Leaf.bNear)
    {
        Leaf.bNear = bNear;
        Part->SetWorldPositionOffsetDisableDistance(bNear ? 0 : Leaf.Own);
        Part->MarkRenderStateDirty();       // only what is made afterwards reads the distance
    }
    if (bStill != Leaf.bStill)
    {
        Leaf.bStill = bStill;
        Part->SetEvaluateWorldPositionOffset(!bStill);
    }
    return true;
}

// The step is taken without giving them to the renderer anew: the form is chosen in every frame, and this is only its lower limit.
void UPalmFarThrift::Dress(const FVector& Eye, double Lens, float Metres)
{
    People = Coarse = 0;
    for (TActorIterator<APalmPed> It(GetWorld()); It; ++It)
    {
        const double Far = FVector::Dist(It->GetActorLocation(), Eye) * Lens;
        const USkeletalMeshComponent* const Bones = It->GetMesh();
        It->ForEachComponent<USkeletalMeshComponent>(false, [this, Far, Bones, Metres](USkeletalMeshComponent* Part)
        {
            const USkeletalMesh* const Mesh = Part != Bones ? Part->GetSkeletalMeshAsset() : nullptr;
            if (!Mesh || Mesh->GetLODNum() < 2) return;
            ++People;
            const bool bOurs = Part->bOverrideMinLod && Part->MinLodModel == 1;
            if (Part->bOverrideMinLod && !bOurs) return;        // UPalmLife has taken a coarser one
            const bool bWant = Metres > 0.f && Far > Metres * (bOurs ? 85. : 100.);
            Coarse += bWant ? 1 : 0;
            if (bWant == bOurs) return;
            if (bWant) Part->MinLodModel = 1;
            Part->bOverrideMinLod = bWant;
        });
    }
}

void UPalmFarThrift::Shadows(bool bWant)
{
    if (bWant != bShadows)
    {
        bShadows = bWant;
        Anew.Put(TEXT("1"));
        Sway.Put(bWant ? TEXT("-20") : nullptr);
        Redraw = 5;
    }
    else if (Redraw > 0 && --Redraw == 0) Anew.Put(nullptr);
}

void UPalmFarThrift::Tick(float DeltaTime)
{
    const APlayerController* const PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    const APlayerCameraManager* const Camera = PC ? PC->PlayerCameraManager.Get() : nullptr;
    if (!Camera) return;
    const bool bOn = CVarFar.GetValueOnGameThread() != 0;
    const FVector3f Now(bOn ? CVarFarPeople.GetValueOnGameThread() : 0.f, bOn ? CVarFarShade.GetValueOnGameThread() : 0.f, bOn && CVarFarWind.GetValueOnGameThread() ? 1.f : 0.f);
    if (Now != Asked)
    {
        // A switch was turned: all of them at once, and that is one slow frame.
        Asked = Now;
        Hurry = Slices;
        NextDress = 0.f;
        NextWord = 1.f;
    }
    if (const float Sooner = bOn ? FMath::Clamp(CVarFarSteps.GetValueOnGameThread(), 0.f, 4.f) : 0.f; Sooner != AskedSteps)
    {
        AskedSteps = Sooner;
        Steps.Put(Sooner > 0.f ? *FString::SanitizeFloat(Sooner) : nullptr);
        NextWord = 1.f;
    }
    Shadows(Now.Y > 0.f);
    const FVector Eye = Camera->GetCameraLocation();

    if (Settle > 0.f) Settle -= DeltaTime;
    else if (Gather()) NextWord = 2.f;

    int32 Changes = 0;
    bool bGone = false;
    for (int32 I = Next; I < Leaves.Num() && (Hurry > 0 || Changes < MostChanges); I += Slices)
    {
        bGone |= !Leaves[I].Part.IsValid();
        Changes += Look(Leaves[I], Eye, 100.f * Now.Y, Now.Z > 0.f) ? 1 : 0;
    }
    Next = (Next + 1) % Slices;
    if (Hurry > 0) --Hurry;
    if (bGone) Leaves.RemoveAllSwap([](const FLeaf& Leaf) { return !Leaf.Part.IsValid(); });

    if ((NextDress -= DeltaTime) <= 0.f)
    {
        NextDress = .2f;
        Dress(Eye, FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(double(Camera->GetFOVAngle()), 5., 120.) * .5)) / .84, Now.X);      // 1 for the usual picture of 80 degrees
    }
    if (NextWord > 0.f && (NextWord -= DeltaTime) <= 0.f) UE_LOG(LogTemp, Display, TEXT("%s"), *Status());
}

FString UPalmFarThrift::Status() const
{
    int32 Near = 0, Still = 0;
    for (const FLeaf& Leaf : Leaves)
    {
        Near += Leaf.bNear ? 1 : 0;
        Still += Leaf.bStill ? 1 : 0;
    }
    return FString::Printf(TEXT("PALM_FAR on=%d people_m=%.0f shade_m=%.0f wind=%.0f leaves=%d near=%d still=%d to_look_at=%d people=%d coarse=%d sway=%s anew=%s steps=%s"),
        CVarFar.GetValueOnGameThread(), Asked.X, Asked.Y, Asked.Z, Leaves.Num(), Near, Still, Fresh.Num(), People, Coarse, *Sway.Has(), *Anew.Has(), *Steps.Has());
}

static FAutoConsoleCommandWithWorldAndArgs GPalmFarThriftSay(TEXT("palm.Far.Status"), TEXT("palm.Far.Status: one line on what costs less because it is far away."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        const UPalmFarThrift* const Self = World ? World->GetSubsystem<UPalmFarThrift>() : nullptr;
        UE_LOG(LogTemp, Display, TEXT("%s"), Self ? *Self->Status() : TEXT("PALM_FAR none"));
    }));
