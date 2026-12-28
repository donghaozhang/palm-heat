#include "PalmFarThrift.h"

#include "PalmEngineSetting.h"
#include "PalmPed.h"
#include "PalmQuality.h"
#include "PalmVehicle.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Level.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "StaticMeshResources.h"

namespace
{
TAutoConsoleVariable<int32> CVarFar(TEXT("palm.Far.Thrift"), 1,
    TEXT("1 = what stands far away costs less (palm.Far.People, Shade, Wind, Steps), 0 = all as before. Followed while playing."), ECVF_Default);
TAutoConsoleVariable<float> CVarFarPeople(TEXT("palm.Far.People"), 0.f,
    TEXT("People farther from the camera than so many metres wear the second form at least, a quarter of the triangles; a long lens brings them nearer. Try 4.5. 0 = as before."),
    ECVF_Default);
TAutoConsoleVariable<float> CVarFarShade(TEXT("palm.Far.Shade"), 25.f,
    TEXT("Shadows of leaves sway only where they fall as near to the camera as about so many metres (the engine counts in doublings), farther away they stand still. Four times as far in a shot through a lens of 40 degrees or less. 0 = all sway, as before."),
    ECVF_Default);
TAutoConsoleVariable<int32> CVarFarWind(TEXT("palm.Far.Wind"), 0,
    TEXT("1 = palms and hedges beyond the reach of the wind are drawn as what stands still, 0 = as what moves, as before. A long shadow of theirs near the camera may miss or double for a moment."),
    ECVF_Default);
TAutoConsoleVariable<float> CVarFarSteps(TEXT("palm.Far.Steps"), 1.5f,
    TEXT("How many times sooner palms, hedges and cars go over to their coarser forms: 1.5 = at two thirds of the usual distance. 0 = as before."), ECVF_Default);
TAutoConsoleVariable<float> CVarFarCalima(TEXT("palm.Far.Calima"), 1.5f,
    TEXT("How many times sooner than it was made to the Calima R takes its second form, on top of palm.Far.Steps: 1.5 = at 17 m through the usual lens instead of 26. 0 = as before. Followed while playing."), ECVF_Default);
TAutoConsoleVariable<float> CVarFarCalimaLast(TEXT("palm.Far.CalimaLast"), 4.f,
    TEXT("How many times farther away than it was made to the Calima R takes its third form, in which black shows through its paint: 4 = at 260 m through the usual lens instead of 65. 0 = as before. Followed while playing."), ECVF_Default);

constexpr int32 Slices = 8;             // the leaves are looked at an eighth a frame
constexpr int32 MostChanges = 4;        // a frame

// The engine keeps the shadows in pictures, each twice as wide as the one before. This decides in how many of them a leaf sways; what has no distance beyond
// which the wind stops sways in all.
FPalmEngineSetting Sway{TEXT("r.Shadow.Virtual.Clipmap.WPODisableDistance.LodBias")};
// A leaf that sways is not in the picture that was kept: without this the shadows of the palms would be missing after a change. With it all are drawn anew, once,
// for what a step of the sun costs. That is for the switch only: what else would shift it, the lens and the dots of a frame, is taken back in BeforePicture.
FPalmEngineSetting Anew{TEXT("r.Shadow.Virtual.Clipmap.WPODisableDistance.InvalidateOnScaleChange")};
FPalmEngineSetting Steps{TEXT("r.StaticMeshLODDistanceScale")};

float ViewScale()
{
    static const IConsoleVariable* const Variable = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ViewDistanceScale"));
    return Variable ? FMath::Max(Variable->GetFloat(), 1.f) : 1.f;
}

/** How many doublings wider the renderer takes the pictures of shadows for the lens and the dots of the frame that comes, reckoned as FVirtualShadowMapClipmap
 *  does it. Less than 0: there is no picture. Long: 1 over the tangent of half the angle of that lens, 1.2 for the usual one. */
float WiderFor(const UGameViewportClient& Window, float& Long)
{
    static const IConsoleVariable* const Percent = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
    static const IConsoleVariable* const Least = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.Virtual.Clipmap.MinCameraViewportWidth"));
    static const IConsoleVariable* const Bias = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.Virtual.ResolutionLodBiasDirectional"));
    const UWorld* const World = Window.GetWorld();
    const ULocalPlayer* const Player = World ? World->GetFirstLocalPlayerFromController() : nullptr;
    FSceneViewProjectionData Lens;
    if (!Player || !Player->GetProjectionData(Window.Viewport, Lens) || Lens.ProjectionMatrix.M[0][0] <= 0.) return -1.f;
    const float Part = PalmQuality::Drives() ? PalmQuality::Share() : Percent && Percent->GetFloat() > 0.f ? Percent->GetFloat() / 100.f : 1.f;
    const int32 Dots = FMath::Max3(FMath::CeilToInt32(Lens.GetConstrainedViewRect().Width() * Part), Least ? Least->GetInt() : 0, 1);
    Long = Lens.ProjectionMatrix.M[0][0];
    float Scale = .5f / Long;
    Scale *= 16384.f / float(Dots);
    return FMath::Max((Bias ? Bias->GetFloat() : 0.f) + FMath::Log2(Scale), 0.f);
}

/** What the engine is given so that shadows sway as near to the camera as so many metres. In the usual picture, 80 degrees and 864 dots, Wider is 2.99: any
 *  faster car would step over 3, and back. So its whole steps are taken off again, and the pictures that sway stay the same ones. */
int32 Doublings(float Metres, float Wider)
{
    static const IConsoleVariable* const Wind = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.Map.Wind.Palms"));
    const float Reach = (Wind ? Wind->GetFloat() : 80.f) * ViewScale();
    return FMath::RoundToInt32(FMath::Log2(100.f * FMath::Max(Metres, 1.f)) + 3.f) - FMath::CeilToInt32(FMath::Log2(100.f * FMath::Max(Reach, 1.f))) - FMath::FloorToInt32(Wider);
}
}

void UPalmFarThrift::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    for (ULevel* const Level : InWorld.GetLevels()) Fresh.Add(Level);
    Added = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &UPalmFarThrift::LevelAdded);
    Window = InWorld.GetGameViewport();
    if (UGameViewportClient* const On = Window.Get()) Drawn = On->OnBeginDraw().AddUObject(this, &UPalmFarThrift::BeforePicture);
}

void UPalmFarThrift::Deinitialize()
{
    FWorldDelegates::LevelAddedToWorld.Remove(Added);
    if (UGameViewportClient* const On = Window.Get()) On->OnBeginDraw().Remove(Drawn);
    // What was written to the renderer does not outlive the world.
    Sway.Put(nullptr);
    Anew.Put(nullptr);
    Steps.Put(nullptr);
    Leaves.Empty();
    Made.Empty();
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
                Leaves.AddDefaulted_GetRef().Part = Part;
            });
    }
    return !Fresh.IsEmpty();
}

bool UPalmFarThrift::Look(FLeaf& Leaf, const FVector& Eye, bool bWind) const
{
    UStaticMeshComponent* const Part = Leaf.Part.Get();
    if (!Part || !Part->IsRegistered()) return false;
    const FBoxSphereBounds& Bounds = Part->Bounds;
    const double Away = FMath::Sqrt(FBox(Bounds.Origin - Bounds.BoxExtent, Bounds.Origin + Bounds.BoxExtent).ComputeSquaredDistanceToPoint(Eye));
    const double Reach = Part->WorldPositionOffsetDisableDistance * ViewScale();
    const bool bStill = bWind && Reach > 0. && Away > Reach * (Leaf.bStill ? 1.02 : 1.1);
    if (bStill == Leaf.bStill) return false;
    Leaf.bStill = bStill;
    Part->SetEvaluateWorldPositionOffset(!bStill);
    return true;
}

// To the coarser form nothing is built anew: which form is drawn is chosen in every frame, and this is only its lower limit. The way back needs it: the renderer
// goes by the limit it was given when it was given them, and a finer form than that ends the game (LODIndex >= MinLODLevel).
void UPalmFarThrift::Dress(const FVector& Eye, double Lens, float Metres)
{
    if (Metres <= 0.f && Coarse == 0) return;       // nobody to give anything back to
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
            if (!bWant) Part->MarkRenderStateDirty();
        });
    }
}

void UPalmFarThrift::BeforePicture()
{
    const UGameViewportClient* const On = Window.Get();
    float Long = 1.f;
    const float Now = On && Asked.Y > 0.f ? WiderFor(*On, Long) : 0.f;
    if (Now < 0.f) return;
    Wider = Now;
    // Whoever plays has no such lens; a film comes to it, and leaves it, on a cut. It is changed there only: all shadows are drawn anew for it, and in the middle of
    // a shot that zooms those that stood still would jump. Without a cut a lens has to go a long way, to 25 degrees or back to 55.
    const bool bCut = FMath::Abs(Long - Zoom) > .08f * Zoom;
    Zoom = Long;
    bLong = Long > (bCut ? 2.7f : bLong ? 1.9f : 4.5f);
    Shadows(Asked.Y * (bLong ? 4.f : 1.f));
}

void UPalmFarThrift::Calimas(float Sooner, float Later)
{
    int32 Cars = 0, Pieces = 0;
    for (TActorIterator<APalmVehicle> It(GetWorld()); It; ++It)
    {
        if (!It->ActorHasTag(TEXT("Calima"))) continue;
        ++Cars;
        It->ForEachComponent<UStaticMeshComponent>(false, [this, Sooner, Later, &Pieces](UStaticMeshComponent* Part)
        {
            // Only what the car was made with: a body that was bent since has one form, and a wheel of somebody else has steps of its own.
            UStaticMesh* const Mesh = Part->GetStaticMesh();
            FStaticMeshRenderData* const Data = Mesh && Mesh->GetStaticMaterials().Num() > 0 && Mesh->GetStaticMaterials()[0].MaterialSlotName.ToString().StartsWith(TEXT("Calima_")) ? Mesh->GetRenderData() : nullptr;
            if (!Data || Data->LODResources.Num() != 3) return;
            FVector2f& Was = Made.FindOrAdd(Mesh, FVector2f::ZeroVector);
            if (Was.X <= 0.f) Was = FVector2f(Data->ScreenSize[1].Default, Data->ScreenSize[2].Default);
            const FVector2f Want(Was.X * Sooner, Was.Y / Later);
            if (FMath::IsNearlyEqual(Data->ScreenSize[1].Default, Want.X, 1.e-5f) && FMath::IsNearlyEqual(Data->ScreenSize[2].Default, Want.Y, 1.e-5f)) return;
            Data->ScreenSize[1].Default = Want.X;
            Data->ScreenSize[2].Default = Want.Y;
            Part->MarkRenderStateDirty();
            ++Pieces;
        });
    }
    if (Pieces > 0) UE_LOG(LogTemp, Display, TEXT("PALM_FAR_CALIMA sooner=%.2f later=%.2f cars=%d pieces=%d"), Sooner, Later, Cars, Pieces);
}

void UPalmFarThrift::Shadows(float Metres)
{
    const int32 Want = Metres > 0.f ? Doublings(Metres, Wider) : AsFound;
    if (Want != Doubled)
    {
        Doubled = Want;
        Anew.Put(TEXT("1"));
        Sway.Put(Want == AsFound ? nullptr : *FString::FromInt(Want));
        Redraw = 5;
    }
    else if (Want == AsFound && Redraw > 0 && --Redraw == 0) Anew.Put(nullptr);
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
    // A car that is made or fetched later comes with the steps it was made with.
    const float Finer = bOn && CVarFarCalima.GetValueOnGameThread() > 0.f ? FMath::Clamp(CVarFarCalima.GetValueOnGameThread(), 1.f, 4.f) : 1.f;
    const float Last = bOn && CVarFarCalimaLast.GetValueOnGameThread() > 0.f ? FMath::Clamp(CVarFarCalimaLast.GetValueOnGameThread(), 1.f, 8.f) : 1.f;
    if ((NextCar -= DeltaTime) <= 0.f || Finer != AskedCalima || Last != AskedLast)
    {
        NextCar = 1.f;
        if (Finer != 1.f || AskedCalima != 1.f || Last != 1.f || AskedLast != 1.f) Calimas(Finer, Last);
        AskedCalima = Finer;
        AskedLast = Last;
    }
    const FVector Eye = Camera->GetCameraLocation();

    if (Settle > 0.f) Settle -= DeltaTime;
    else if (Gather()) NextWord = 2.f;

    int32 Changes = 0;
    bool bGone = false;
    for (int32 I = Next; I < Leaves.Num() && (Hurry > 0 || Changes < MostChanges); I += Slices)
    {
        bGone |= !Leaves[I].Part.IsValid();
        Changes += Look(Leaves[I], Eye, Now.Z > 0.f) ? 1 : 0;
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
    int32 Still = 0;
    for (const FLeaf& Leaf : Leaves) Still += Leaf.bStill ? 1 : 0;
    return FString::Printf(TEXT("PALM_FAR on=%d people_m=%.0f shade_m=%.0f wind=%.0f leaves=%d still=%d to_look_at=%d people=%d coarse=%d sway=%s lens=%.2f long=%d anew=%s steps=%s"),
        CVarFar.GetValueOnGameThread(), Asked.X, Asked.Y, Asked.Z, Leaves.Num(), Still, Fresh.Num(), People, Coarse, *Sway.Has(), Wider, bLong ? 1 : 0, *Anew.Has(), *Steps.Has());
}

static FAutoConsoleCommandWithWorldAndArgs GPalmFarThriftSay(TEXT("palm.Far.Status"), TEXT("palm.Far.Status: one line on what costs less because it is far away."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        const UPalmFarThrift* const Self = World ? World->GetSubsystem<UPalmFarThrift>() : nullptr;
        UE_LOG(LogTemp, Display, TEXT("%s"), Self ? *Self->Status() : TEXT("PALM_FAR none"));
    }));
