#include "PalmKit.h"
#include "PalmKitShape.h"
#include "PalmMap.h"
#include "PalmPicture.h"
#include "PalmPoliceLook.h"
#include "PalmSkin.h"
#include "PalmWeave.h"

#include "Async/Async.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"

namespace
{
TAutoConsoleVariable<int32> CVarPalmPoliceKit(TEXT("palm.PoliceKit"), 1,
    TEXT("1 = police wear cap, badge, belt and the word on their backs, the others helmet and letters. 0 = clothes in one colour only, as before. At once; which figures they are is settled when they are made."));
constexpr float PalmKitFar = 5500.f, PalmKitHeadFar = 12000.f;

UStaticMesh* PalmKitBuild(UObject* Outer, const PalmKitShape::FShape& From, TConstArrayView<TObjectPtr<UMaterialInterface>> Paints)
{
    FMeshDescription Shape;
    FStaticMeshAttributes Parts(Shape);
    Parts.Register();
    Parts.GetVertexInstanceUVs().SetNumChannels(1);
    auto Ps = Parts.GetVertexPositions();
    auto Nor = Parts.GetVertexInstanceNormals(); auto Tan = Parts.GetVertexInstanceTangents(); auto Sign = Parts.GetVertexInstanceBinormalSigns();
    auto Uvs = Parts.GetVertexInstanceUVs(); auto Colours = Parts.GetVertexInstanceColors();
    UStaticMesh* const Mesh = NewObject<UStaticMesh>(Outer, NAME_None, RF_Transient);
    Mesh->bSupportRayTracing = false;
    TArray<FPolygonGroupID> Groups;
    for (int32 P = 0; P < Paints.Num(); ++P)
    {
        Groups.Add(FPolygonGroupID(INDEX_NONE));
        if (!From.Paint.Contains(uint8(P))) continue;
        const FName Name(*FString::Printf(TEXT("S%d"), P));
        Mesh->GetStaticMaterials().Add_GetRef(FStaticMaterial(Paints[P], Name)).UVChannelData = FMeshUVChannelInfo(100.f);
        Groups[P] = Shape.CreatePolygonGroup();
        Parts.GetPolygonGroupMaterialSlotNames()[Groups[P]] = Name;
    }
    TArray<FVertexID> Points;
    for (const PalmKitShape::FPoint& Point : From.Points)
    {
        Points.Add(Shape.CreateVertex());
        Ps[Points.Last()] = Point.P;
    }
    for (int32 T = 0; T < From.Paint.Num(); ++T)
    {
        FVertexInstanceID V[3];
        for (int32 K = 0; K < 3; ++K)
        {
            const PalmKitShape::FPoint& Point = From.Points[From.Corners[T * 3 + K]];
            V[K] = Shape.CreateVertexInstance(Points[From.Corners[T * 3 + K]]);
            Nor[V[K]] = Point.N;
            Tan[V[K]] = FVector3f::CrossProduct(FMath::Abs(Point.N.Z) < .9f ? FVector3f::ZAxisVector : FVector3f::XAxisVector, Point.N).GetSafeNormal();
            Sign[V[K]] = 1.f;
            Colours[V[K]] = FVector4f(1.f, 1.f, 1.f, 1.f);
            Uvs.Set(V[K], 0, Point.Uv);
        }
        Shape.CreateTriangle(Groups[From.Paint[T]], TArrayView<const FVertexInstanceID>(V, 3));
    }
    UStaticMesh::FBuildMeshDescriptionsParams Build;
    Build.bMarkPackageDirty = false; Build.bCommitMeshDescription = false; Build.bFastBuild = true; Build.bBuildSimpleCollision = false;
    UStaticMesh::FBuildMeshDescriptionsLODParams Lod;
    Lod.bUseFullPrecisionUVs = true;
    Build.PerLODOverrides.Add(Lod);
    return Mesh->BuildFromMeshDescriptions({&Shape}, Build) ? Mesh : nullptr;
}

/** ..._Female_10 is F10. */
FString PalmKitFigure(const FString& Mesh)
{
    int32 At = Mesh.Find(TEXT("Female_"), ESearchCase::IgnoreCase, ESearchDir::FromEnd);
    if (At != INDEX_NONE) return TEXT("F") + Mesh.Mid(At + 7);
    At = Mesh.Find(TEXT("Male_"), ESearchCase::IgnoreCase, ESearchDir::FromEnd);
    return At != INDEX_NONE ? TEXT("M") + Mesh.Mid(At + 5) : FString();
}
}

// The picture with all its smaller sizes, made beside the game.
struct UPalmKit::FDrawn
{
    PalmPicture::FSizes Colour, Cover, Flat;
};

TStatId UPalmKit::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmKit, STATGROUP_Tickables);
}

bool UPalmKit::IsOn()
{
    return CVarPalmPoliceKit.GetValueOnGameThread() != 0;
}

void UPalmKit::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    if (IsOn()) Draw();
}

void UPalmKit::Draw()
{
    if (bDrawn) return;
    bDrawn = true;
    Drawing = Async(EAsyncExecution::ThreadPool, []
    {
        TSharedPtr<FDrawn> Into = MakeShared<FDrawn>();
        constexpr int32 N = PalmKitShape::PictureSize;
        TArray<FColor> Dots, Mask, Even;
        PalmKitShape::Picture(Dots);
        Mask.SetNumUninitialized(Dots.Num());
        for (int32 I = 0; I < Dots.Num(); ++I) { Mask[I] = FColor(Dots[I].A, Dots[I].A, Dots[I].A, 255); Dots[I].A = 255; }
        PalmPicture::Shrink(MoveTemp(Dots), N, N, PalmPicture::EUse::Colour, Into->Colour);
        PalmPicture::Shrink(MoveTemp(Mask), N, N, PalmPicture::EUse::Cover, Into->Cover);
        Even.Init(FColor(128, 128, 255, 255), 16);
        PalmPicture::Shrink(MoveTemp(Even), 4, 4, PalmPicture::EUse::Data, Into->Flat);
        return Into;
    });
}

void UPalmKit::Deinitialize()
{
    if (Drawing.IsValid()) Drawing.Wait();
    Drawing.Reset();
    Wearers.Reset();
    Shapes.Reset();
    Super::Deinitialize();
}

/** The paints, once the picture is drawn. */
bool UPalmKit::Paint()
{
    if (bPainted) return !bFailed;
    if (!Drawing.IsValid() || !Drawing.IsReady()) return false;
    bPainted = true;
    const TSharedPtr<FDrawn> Drawn = Drawing.Get();
    Drawing.Reset();
    Pictures = { PalmPicture::Make(Drawn->Colour, false), PalmPicture::Make(Drawn->Cover, false), PalmPicture::Make(Drawn->Flat) };
    UMaterialInterface* const Solid = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CasualRoster/PrototypeMaterials/M_Preset_Solid.M_Preset_Solid"));
    UMaterialInterface* const Masked = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CasualRoster/PrototypeMaterials/M_Preset_Masked.M_Preset_Masked"));
    Hidden = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CasualRoster/PrototypeMaterials/M_Preset_Hidden.M_Preset_Hidden"));
    bFailed = !Solid || !Masked || !Pictures[0] || !Pictures[1] || !Pictures[2];
    if (bFailed)
    {
        UE_LOG(LogTemp, Warning, TEXT("PALM_POLICELOOK kit: no paint for it (solid=%d masked=%d): the police stay in their clothes"), Solid ? 1 : 0, Masked ? 1 : 0);
        return false;
    }
    static const float Rough[PalmKitShape::Paints] = { .84f, .40f, .30f, .72f, .80f };
    for (int32 P = 0; P < PalmKitShape::Paints; ++P)
    {
        const bool bPrint = P == PalmKitShape::Print || P == PalmKitShape::Ink;
        UMaterialInstanceDynamic* const Each = UMaterialInstanceDynamic::Create(bPrint ? Masked : Solid, this);
        Each->SetTextureParameterValue(TEXT("ColorMap"), Pictures[0]);
        Each->SetTextureParameterValue(TEXT("NormalMap"), Pictures[2]);
        if (bPrint) Each->SetTextureParameterValue(TEXT("OpacityMap"), Pictures[1]);
        Each->SetVectorParameterValue(TEXT("Tint"), P == PalmKitShape::Ink ? FLinearColor(.016f, .022f, .060f) : FLinearColor::White);
        Each->SetScalarParameterValue(TEXT("Roughness"), Rough[P]);
        Each->SetScalarParameterValue(TEXT("Metallic"), P == PalmKitShape::Metal ? .95f : 0.f);
        Paints.Add(Each);
    }
    return true;
}

UStaticMesh* UPalmKit::Shape(int32 Row, EPiece Piece, bool bSwat)
{
    const int32 Key = Row * 16 + int32(Piece) + (bSwat ? 8 : 0);
    if (const TObjectPtr<UStaticMesh>* const Have = Shapes.Find(Key)) return *Have;
    PalmKitShape::FShape Numbers;
    switch (Piece)
    {
        case EPiece::Head: if (bSwat) PalmKitShape::Helmet(Row, Numbers); else PalmKitShape::Cap(Row, Numbers); break;
        case EPiece::Torso: PalmKitShape::Torso(Row, bSwat, Numbers); break;
        case EPiece::Left: PalmKitShape::Sleeve(Row, false, Numbers); break;
        case EPiece::Right: PalmKitShape::Sleeve(Row, true, Numbers); break;
        default: PalmKitShape::Belt(Row, Numbers); break;
    }
    Triangles += Numbers.Paint.Num();
    return Shapes.Add(Key, PalmKitBuild(this, Numbers, Paints));
}

/** Behind the black, some at a time: every shape an officer can need. All that is on one takes six milliseconds, and the first ones walk in when the picture is there. */
void UPalmKit::Ahead()
{
    const double From = FPlatformTime::Seconds();
    for (const bool bSwat : { false, true })
        for (const FString& Figure : PalmPoliceLook::Figures(bSwat))
        {
            const int32 Row = PalmKitShape::RowOf(PalmKitFigure(Figure));
            for (int32 P = 0; Row != INDEX_NONE && P < int32(bSwat ? EPiece::Left : EPiece::Num); ++P)
            {
                Shape(Row, EPiece(P), bSwat);
                if (FPlatformTime::Seconds() - From > .010) { MakeMs += (FPlatformTime::Seconds() - From) * 1000.; return; }
            }
        }
    MakeMs += (FPlatformTime::Seconds() - From) * 1000.;
    bAhead = true;
    UE_LOG(LogTemp, Display, TEXT("PALM_POLICELOOK kit ahead shapes=%d triangles=%d ms=%.0f"), Shapes.Num(), Triangles, MakeMs);
}

/** bAll: every piece at once. Otherwise one new shape in a picture. */
void UPalmKit::Make(FPalmKitWearer& Who, bool bAll)
{
    Who.bMade = true;
    USkeletalMeshComponent* const Outfit = Who.Outfit.Get();
    const USkeletalMesh* const Mesh = Outfit ? Outfit->GetSkeletalMeshAsset() : nullptr;
    // The clothes follow the bones of the figure that nobody sees, and so does the kit.
    USceneComponent* const Holder = Outfit ? Outfit->GetAttachParent() : nullptr;
    USkeletalMeshComponent* const Mover = Cast<USkeletalMeshComponent>(Holder);
    AActor* const Owner = Outfit ? Outfit->GetOwner() : nullptr;
    if (!Mesh || !Mover || !Owner) return;
    Who.Row = PalmKitShape::RowOf(PalmKitFigure(Mesh->GetName()));
    if (Who.Row == INDEX_NONE)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_POLICELOOK kit who=%s figure=%s swat=%d parts=0 nobody measured this one"), *Owner->GetName(), *PalmKitFigure(Mesh->GetName()), Who.bSwat ? 1 : 0);
        return;
    }
    const double From = FPlatformTime::Seconds();
    const int32 Had = Shapes.Num();
    static const FName Bones[int32(EPiece::Num)][3] =
    {
        { TEXT("head"), TEXT("head"), TEXT("head") }, { TEXT("spine_04"), TEXT("spine_05"), TEXT("spine_03") }, { TEXT("upperarm_twist_02_l"), TEXT("upperarm_twist_01_l"), TEXT("upperarm_l") },
        { TEXT("upperarm_twist_02_r"), TEXT("upperarm_twist_01_r"), TEXT("upperarm_r") }, { TEXT("pelvis"), TEXT("pelvis"), TEXT("pelvis") }
    };
    const int32 Most = int32(Who.bSwat ? EPiece::Left : EPiece::Num);        // the others have all of it in the vest
    for (; Who.Next < Most && (bAll || Shapes.Num() == Had); ++Who.Next)
    {
        const int32 P = Who.Next;
        FName Bone;
        int32 At = INDEX_NONE;
        for (const FName& Try : Bones[P])
        {
            At = Mesh->GetRefSkeleton().FindBoneIndex(Try);
            Bone = Try;
            if (At != INDEX_NONE && Mover->GetBoneIndex(Try) != INDEX_NONE) break;
            At = INDEX_NONE;
        }
        if (At == INDEX_NONE || !Mesh->GetRefBasesInvMatrix().IsValidIndex(At)) continue;
        UStaticMesh* const Piece = Shape(Who.Row, EPiece(P), Who.bSwat);
        if (!Piece) continue;
        UStaticMeshComponent* const Part = NewObject<UStaticMeshComponent>(Owner, NAME_None, RF_Transient);
        Part->SetStaticMesh(Piece);
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCanEverAffectNavigation(false);
        Part->SetCastShadow(P == int32(EPiece::Head) || P == int32(EPiece::Belt));
        Part->bAffectDistanceFieldLighting = false;
        Part->SetCullDistance(P == int32(EPiece::Head) ? PalmKitHeadFar : PalmKitFar);
        Part->LightingChannels = Outfit->LightingChannels;
        Part->SetupAttachment(Mover, Bone);
        // The same step the skin takes: out of the space of the figure as it was made, into that of the bone.
        Part->SetRelativeTransform(FTransform(FMatrix(Mesh->GetRefBasesInvMatrix()[At])));
        Part->SetVisibility(false);
        Part->RegisterComponent();
        Who.Parts.Add(Part);
    }
    const double Ms = (FPlatformTime::Seconds() - From) * 1000.;
    MakeMs += Ms;
    Worst = FMath::Max(Worst, Ms);
    Who.Ms += Ms;
    Who.bMade = Who.Next >= Most;
    if (!Who.bMade) return;
    UE_LOG(LogTemp, Display, TEXT("PALM_POLICELOOK kit who=%s figure=%s swat=%d parts=%d hats=%d ms=%.2f"), *Owner->GetName(), *PalmKitFigure(Mesh->GetName()), Who.bSwat ? 1 : 0, Who.Parts.Num(), Who.Hats.Num(), Who.Ms);
}

/** With ours on, his own hat is not to be seen; without, it is. */
void UPalmKit::Show(FPalmKitWearer& Who, bool bOn)
{
    USkeletalMeshComponent* const Outfit = Who.Outfit.Get();
    if (!Outfit || Who.Parts.IsEmpty()) return;
    // Whoever hides the man, for he stands in the camera, hides his clothes only. And who cannot fall limp is laid down by turning his clothes, while the bones of the kit stay upright.
    const bool bSeen = bOn && Outfit->IsVisible() && !Outfit->bHiddenInGame && Outfit->GetRelativeRotation().IsNearlyZero(1.f);
    if (Who.bSeen != bSeen)
    {
        Who.bSeen = bSeen;
        for (const TWeakObjectPtr<UStaticMeshComponent>& Each : Who.Parts) if (UStaticMeshComponent* const Part = Each.Get()) Part->SetVisibility(bSeen);
    }
    // Under the cap the hair is not drawn, or strands of it come out through the band. One whose cap is gone, for he lies on the ground, needs it again.
    const bool bCapped = bOn && !Who.bSwat && Who.Row != INDEX_NONE && Outfit->GetRelativeRotation().IsNearlyZero(1.f), bHair = Who.bCapped != bCapped;
    Who.bCapped = bCapped;
    if (Who.bOn == bOn)
    {
        if (bHair) UPalmSkin::Fit(Outfit);
        return;
    }
    Who.bOn = bOn;
    if (!Hidden || Who.Hats.IsEmpty())
    {
        if (bHair) UPalmSkin::Fit(Outfit);
        return;
    }
    UPalmSkin::Strip(Outfit);
    if (bOn)
    {
        Who.HatWas.Reset();
        for (const int32 Slot : Who.Hats)
        {
            Who.HatWas.Add(Outfit->GetMaterial(Slot));
            Outfit->SetMaterial(Slot, Hidden);
        }
    }
    else for (int32 I = 0; I < Who.Hats.Num(); ++I) if (Who.HatWas.IsValidIndex(I) && Outfit->GetMaterial(Who.Hats[I]) == Hidden) Outfit->SetMaterial(Who.Hats[I], Who.HatWas[I]);
    UPalmSkin::Fit(Outfit);
}

void UPalmKit::Equip(USkeletalMeshComponent* Outfit, bool bSwat, const TArray<int32>& Hats)
{
    UWorld* const World = Outfit ? Outfit->GetWorld() : nullptr;
    UPalmKit* const Us = World ? World->GetSubsystem<UPalmKit>() : nullptr;
    if (!Us) return;
    for (const FPalmKitWearer& Each : Us->Wearers) if (Each.Outfit == Outfit) return;
    FPalmKitWearer& Who = Us->Wearers.AddDefaulted_GetRef();
    Who.Outfit = Outfit;
    Who.bSwat = bSwat;
    Who.Hats = Hats;
}

float UPalmKit::HairEnds(const USkinnedMeshComponent* Outfit)
{
    const UWorld* const World = Outfit ? Outfit->GetWorld() : nullptr;
    const UPalmKit* const Us = World ? World->GetSubsystem<UPalmKit>() : nullptr;
    if (Us) for (const FPalmKitWearer& Each : Us->Wearers) if (Each.bCapped && Each.Outfit.Get() == Outfit) return PalmKitShape::CapEdge(Each.Row) + .1f;       // behind the band, which begins there
    return 0.f;
}

bool UPalmKit::Wears(const USkinnedMeshComponent* Outfit)
{
    const UWorld* const World = Outfit ? Outfit->GetWorld() : nullptr;
    const UPalmKit* const Us = World ? World->GetSubsystem<UPalmKit>() : nullptr;
    return Us && Us->Wearers.ContainsByPredicate([Outfit](const FPalmKitWearer& Each) { return Each.bOn && Each.Outfit.Get() == Outfit; });
}

FString UPalmKit::Status() const
{
    int32 Worn = 0, Parts = 0;
    for (const FPalmKitWearer& Each : Wearers) if (Each.Outfit.IsValid() && Each.bOn && Each.Parts.Num()) { ++Worn; Parts += Each.Parts.Num(); }
    return FString::Printf(TEXT("on=%d police=%d in_kit=%d parts=%d shapes=%d triangles=%d make_ms=%.1f worst_ms=%.2f"), IsOn() ? 1 : 0, Wearers.Num(), Worn, Parts, Shapes.Num(), Triangles, MakeMs, Worst);
}

void UPalmKit::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const bool bOn = IsOn();
    const bool bBlack = UPalmMapStage::Cover(GetWorld()) > .5f;
    if (bOn && bBlack && !bAhead && Paint()) Ahead();
    if (Wearers.IsEmpty()) return;
    if (bOn && !bDrawn) Draw();
    if (bOn && !Paint()) return;
    Wearers.RemoveAllSwap([](const FPalmKitWearer& Each) { return !Each.Outfit.IsValid(); });
    // Another shirt goes with the kit, and cloth may have its weave or not. Whoever switches one of them while they stand here sees it at once.
    const bool bWoven = PalmWeave::IsOn();
    if (bLooked && (bOn != bWasOn || bWoven != bWasWoven))
    {
        for (FPalmKitWearer& Each : Wearers) Show(Each, false);
        const int32 Count = PalmPoliceLook::Anew();
        UE_LOG(LogTemp, Display, TEXT("PALM_POLICELOOK kit switch on=%d woven=%d dressed_anew=%d"), bOn ? 1 : 0, bWoven ? 1 : 0, Count);
    }
    bLooked = true;
    bWasOn = bOn;
    bWasWoven = bWoven;
    // Behind the black everybody at once, else one a frame.
    bool bBusy = false;
    for (FPalmKitWearer& Each : Wearers)
    {
        if (bOn && !Each.bMade)
        {
            if (bBusy) continue;
            Make(Each, bBlack);
            bBusy = !bBlack;
            if (!Each.bMade) continue;
        }
        Show(Each, bOn);
    }
}

namespace
{
FAutoConsoleCommandWithWorldAndArgs CmdPalmKitStatus(TEXT("palm.PoliceKit.Status"), TEXT("palm.PoliceKit.Status: one line, who of the police wears the kit and what it cost."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (const UPalmKit* const Us = World ? World->GetSubsystem<UPalmKit>() : nullptr) UE_LOG(LogTemp, Display, TEXT("PALM_POLICELOOK kit status %s"), *Us->Status());
    }));
}
