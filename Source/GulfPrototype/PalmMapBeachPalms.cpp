#include "PalmMapBeachPalms.h"

#include "PalmMap.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PhysicsEngine/BodySetup.h"
#include "Chaos/Convex.h"

namespace
{

struct FKindRow
{
    const TCHAR* Mesh;
    int32 Rings;
    int32 Placed;
    float Top;
};

const int32 Sides = 24;

struct FRingRow
{
    const TCHAR* Mesh;
    float H, X, Y, Reach;
    int32 Hidden;
    float Side[Sides];
};

struct FAtRow
{
    const TCHAR* Mesh;
    double X, Y, Z;
    float Yaw, Scale, Tilt;
};

const FKindRow GKinds[] = {
#define PALM_PALMS_KIND(Mesh, Rings, Placed, Top) {TEXT(Mesh), Rings, Placed, Top},
#define PALM_PALMS_RING(Mesh, H, X, Y, Reach, Hidden, ...)
#define PALM_PALMS_AT(Mesh, X, Y, Z, Yaw, Scale, Tilt)
#include "PalmMapBeach_Palms.inl"
#undef PALM_PALMS_KIND
#undef PALM_PALMS_RING
#undef PALM_PALMS_AT
    {nullptr, 0, 0, 0.f}};

const FRingRow GRings[] = {
#define PALM_PALMS_KIND(Mesh, Rings, Placed, Top)
#define PALM_PALMS_RING(Mesh, H, X, Y, Reach, Hidden, ...) {TEXT(Mesh), H, X, Y, Reach, Hidden, {__VA_ARGS__}},
#define PALM_PALMS_AT(Mesh, X, Y, Z, Yaw, Scale, Tilt)
#include "PalmMapBeach_Palms.inl"
#undef PALM_PALMS_KIND
#undef PALM_PALMS_RING
#undef PALM_PALMS_AT
    {nullptr, 0.f, 0.f, 0.f, 0.f, 0, {0.f}}};

const FAtRow GAt[] = {
#define PALM_PALMS_KIND(Mesh, Rings, Placed, Top)
#define PALM_PALMS_RING(Mesh, H, X, Y, Reach, Hidden, ...)
#define PALM_PALMS_AT(Mesh, X, Y, Z, Yaw, Scale, Tilt) {TEXT(Mesh), X, Y, Z, Yaw, Scale, Tilt},
#include "PalmMapBeach_Palms.inl"
#undef PALM_PALMS_KIND
#undef PALM_PALMS_RING
#undef PALM_PALMS_AT
    {nullptr, 0., 0., 0., 0.f, 0.f, 0.f}};

const int32 KindCount = UE_ARRAY_COUNT(GKinds) - 1;
const int32 RingCount = UE_ARRAY_COUNT(GRings) - 1;
const int32 AtCount = UE_ARRAY_COUNT(GAt) - 1;

const float Skin = 2.f;

const double MatchCm = 12.;
const int32 CalmTicksForSummary = 90;

const float CarGroundZ = .55f;
const float DrawRangeCm = 4500.f;

const TMap<FName, int32>& KindIndex()
{
    static TMap<FName, int32> Map;
    static bool bBuilt = false;
    if (!bBuilt)
    {
        bBuilt = true;
        for (int32 I = 0; I < KindCount; ++I) Map.Add(FName(GKinds[I].Mesh), I);
    }
    return Map;
}

TAutoConsoleVariable<int32> CVarPalmMapPalms(TEXT("palm.Map.Palms"), -1,
    TEXT("BEACH PM, on a map whose record has bPalms (start switch -PalmPalms=; followed while playing): -1 the record's own (our slim shape at every listed palm's trunk), ")
    TEXT("0 the pack's blocking shapes as it made them, 1 ours."),
    ECVF_Default);
TAutoConsoleVariable<int32> CVarPalmMapPalmsShow(TEXT("palm.Map.Palms.Show"), 0,
    TEXT("BEACH PM, for stills: 1 = our shape is drawn (green rings) round the palms near the camera, 2 = and the pack's blocking shape (red). Debug lines only."),
    ECVF_Default);

// A leaf that sways makes the sun's shadow under it be drawn anew in every frame.
TAutoConsoleVariable<float> CVarWindPalms(TEXT("palm.Map.Wind.Palms"), 80.f,
    TEXT("How far from the camera the wind moves the palms, in metres (times r.ViewDistanceScale); 0 = however far. Followed while playing."), ECVF_Default);
TAutoConsoleVariable<float> CVarWindShrubs(TEXT("palm.Map.Wind.Shrubs"), 20.f, TEXT("The same for hedges, bushes and dragon trees."), ECVF_Default);

FVector2f WindWanted() { return 100.f * FVector2f(CVarWindPalms.GetValueOnGameThread(), CVarWindShrubs.GetValueOnGameThread()); }

// What draws the part takes no new distance: only one that is made afterwards reads it.
// The strings of lights round the trunks lie in the palms' folder: they sway as far away as the trunk does, or they would hang beside it.
void StopWind(UStaticMeshComponent& Part, const FVector2f& Far)
{
    const int32 Cm = FMath::RoundToInt32(Part.GetStaticMesh()->GetPathName().Contains(TEXT("/PalmTrees/")) ? Far.X : Far.Y);
    if (Part.WorldPositionOffsetDisableDistance == Cm) return;
    Part.SetWorldPositionOffsetDisableDistance(Cm);
    Part.MarkRenderStateDirty();
}

bool WantOurs()
{
    static bool bSwitchRead = false;
    if (!bSwitchRead)
    {
        bSwitchRead = true;
        int32 Value = -1;
        if (FParse::Value(FCommandLine::Get(), TEXT("-PalmPalms="), Value)) CVarPalmMapPalms->Set(Value, ECVF_SetByCommandline);
    }
    return CVarPalmMapPalms.GetValueOnGameThread() != 0;
}

TArray<FVector2D> Hull2D(TArray<FVector2D> P)
{
    P.Sort([](const FVector2D& A, const FVector2D& B) { return A.X < B.X || (A.X == B.X && A.Y < B.Y); });
    TArray<FVector2D> H;
    if (P.Num() < 3) return P;
    const auto Cross = [](const FVector2D& O, const FVector2D& A, const FVector2D& B) { return (A.X - O.X) * (B.Y - O.Y) - (A.Y - O.Y) * (B.X - O.X); };
    for (int32 I = 0; I < P.Num(); ++I)
    {
        while (H.Num() >= 2 && Cross(H[H.Num() - 2], H[H.Num() - 1], P[I]) <= 0.) H.Pop(EAllowShrinking::No);
        H.Add(P[I]);
    }
    const int32 Lower = H.Num() + 1;
    for (int32 I = P.Num() - 2; I >= 0; --I)
    {
        while (H.Num() >= Lower && Cross(H[H.Num() - 2], H[H.Num() - 1], P[I]) <= 0.) H.Pop(EAllowShrinking::No);
        H.Add(P[I]);
    }
    H.Pop(EAllowShrinking::No);
    return H;
}

TArray<TArray<FVector>> PackRingsOf(const UStaticMesh* Mesh)
{
    TArray<TArray<FVector>> Rings;
    const UBodySetup* Setup = Mesh ? Mesh->GetBodySetup() : nullptr;
    if (!Setup) return Rings;
    TArray<TArray<FVector>> Solids;
    for (const FKConvexElem& Hull : Setup->AggGeom.ConvexElems)
    {
        TArray<FVector>& S = Solids.AddDefaulted_GetRef();
        const FTransform At = Hull.GetTransform();
        for (const FVector& V : Hull.VertexData) S.Add(At.TransformPosition(V));
        if (S.Num() < 4 && Hull.ElemBox.IsValid)
        {
            S.Reset();
            for (int32 Corner = 0; Corner < 8; ++Corner)
                S.Add(At.TransformPosition(FVector(Corner & 1 ? Hull.ElemBox.Max.X : Hull.ElemBox.Min.X, Corner & 2 ? Hull.ElemBox.Max.Y : Hull.ElemBox.Min.Y, Corner & 4 ? Hull.ElemBox.Max.Z : Hull.ElemBox.Min.Z)));
        }
    }
    for (const FKBoxElem& Box : Setup->AggGeom.BoxElems)
    {
        TArray<FVector>& S = Solids.AddDefaulted_GetRef();
        const FTransform At = Box.GetTransform();
        for (int32 Corner = 0; Corner < 8; ++Corner)
            S.Add(At.TransformPosition(FVector((Corner & 1 ? .5 : -.5) * Box.X, (Corner & 2 ? .5 : -.5) * Box.Y, (Corner & 4 ? .5 : -.5) * Box.Z)));
    }
    for (const TArray<FVector>& S : Solids)
    {
        if (S.Num() < 4 || S.Num() > 400) continue;
        for (double H = 20.; H <= 320.; H += 30.)
        {
            TArray<FVector2D> Cut;
            for (int32 A = 0; A < S.Num(); ++A)
                for (int32 B = A + 1; B < S.Num(); ++B)
                {
                    if ((S[A].Z - H) * (S[B].Z - H) > 0. || FMath::IsNearlyEqual(S[A].Z, S[B].Z)) continue;
                    const double T = (H - S[A].Z) / (S[B].Z - S[A].Z);
                    Cut.Add(FVector2D(S[A].X + (S[B].X - S[A].X) * T, S[A].Y + (S[B].Y - S[A].Y) * T));
                }
            const TArray<FVector2D> Ring = Hull2D(MoveTemp(Cut));
            if (Ring.Num() < 3) continue;
            TArray<FVector>& Out = Rings.AddDefaulted_GetRef();
            for (const FVector2D& Q : Ring) Out.Add(FVector(Q.X, Q.Y, H));
        }
    }
    const FKSphylElem* Capsule = Setup->AggGeom.SphylElems.Num() ? &Setup->AggGeom.SphylElems[0] : nullptr;
    UE_LOG(LogTemp, Display, TEXT("PALM_PALMS draw: the pack's shape of %s: hulls=%d boxes=%d balls=%d capsules=%d rings=%d first_capsule radius=%.1f length=%.1f centre=(%.1f,%.1f,%.1f) pitch=%.1f yaw=%.1f roll=%.1f"), *Mesh->GetName(),
        Setup->AggGeom.ConvexElems.Num(), Setup->AggGeom.BoxElems.Num(), Setup->AggGeom.SphereElems.Num(), Setup->AggGeom.SphylElems.Num(), Rings.Num(),
        Capsule ? Capsule->Radius : 0.f, Capsule ? Capsule->Length : 0.f, Capsule ? Capsule->Center.X : 0., Capsule ? Capsule->Center.Y : 0., Capsule ? Capsule->Center.Z : 0.,
        Capsule ? Capsule->Rotation.Pitch : 0., Capsule ? Capsule->Rotation.Yaw : 0., Capsule ? Capsule->Rotation.Roll : 0.);
    return Rings;
}
}

UPalmTrunkShape::UPalmTrunkShape()
{
    PrimaryComponentTick.bCanEverTick = false;
    Mobility = EComponentMobility::Static;
    bHiddenInGame = true;
    CastShadow = false;
    bCanEverAffectNavigation = false;
    SetGenerateOverlapEvents(false);

    CanCharacterStepUpOn = ECB_No;
    SetWalkableSlopeOverride(FWalkableSlopeOverride(WalkableSlope_Unwalkable, 0.f));
}

FBoxSphereBounds UPalmTrunkShape::CalcBounds(const FTransform& LocalToWorld) const
{
    return LocalBox.IsValid ? FBoxSphereBounds(LocalBox.TransformBy(LocalToWorld)) : FBoxSphereBounds(LocalToWorld.GetLocation(), FVector(50.), 87.);
}

bool UPalmMapBeachPalms::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPalmMapBeachPalms::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmMapBeachPalms, STATGROUP_Tickables);
}

void UPalmMapBeachPalms::MakeKinds()
{
    Setups.SetNum(KindCount);
    Boxes.Init(FBox(ForceInit), KindCount);
    PerKind.Init(0, KindCount);
    PackRings.SetNum(KindCount);
    PackRingsTried.Init(false, KindCount);
    int32 Ring = 0;
    for (int32 K = 0; K < KindCount; ++K)
    {
        UBodySetup* Setup = NewObject<UBodySetup>(this, NAME_None, RF_Transient);
        Setup->CollisionTraceFlag = CTF_UseSimpleAsComplex;
        Setup->bNeverNeedsCookedCollisionData = true;
        const int32 First = Ring, End = FMath::Min(Ring + GKinds[K].Rings, RingCount);
        Setup->AggGeom.ConvexElems.Reserve(FMath::Max(0, End - First - 1));
        for (int32 R = First; R + 1 < End; ++R)
        {
            const FRingRow& A = GRings[R];
            const FRingRow& B = GRings[R + 1];
            const FVector PA(A.X, A.Y, A.H), PB(B.X, B.Y, B.H);
            const double Length = (PB - PA).Size();
            if (Length < .5) continue;

            FKConvexElem& Piece = Setup->AggGeom.ConvexElems.AddDefaulted_GetRef();
            TArray<Chaos::FConvex::FVec3Type> Corners;
            for (int32 Which = 0; Which < 2; ++Which)
            {
                const FRingRow& Row = Which ? B : A;
                for (int32 Side = 0; Side < Sides; ++Side)
                {
                    const double Turn = UE_DOUBLE_TWO_PI * Side / Sides;
                    const double Out = Row.Side[Side] + Skin;
                    const FVector Corner(Row.X + FMath::Cos(Turn) * Out, Row.Y + FMath::Sin(Turn) * Out, Row.H);
                    Piece.VertexData.Add(Corner);
                    Corners.Add(Chaos::FConvex::FVec3Type(Corner));
                    Boxes[K] += Corner;
                }
            }
            Piece.UpdateElemBox();
            Piece.SetConvexMeshObject(Chaos::FConvexPtr(new Chaos::FConvex(Corners, 0.f)));
            if (Piece.GetChaosConvexMesh() && Piece.GetChaosConvexMesh()->NumVertices() >= 4) ++Pieces; else ++PiecesFailed;
        }
        Ring = End;
        Setup->bCreatedPhysicsMeshes = true;
        Setups[K] = Setup;
    }
}

void UPalmMapBeachPalms::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    if (!PalmMap::Of(&InWorld).bPalms) return;
    bBegun = true;
    Began = FPlatformTime::Seconds();
    MakeKinds();
    RowMatched.Init(false, AtCount);
    bOursNow = WantOurs();
    UE_LOG(LogTemp, Display, TEXT("PALM_PALMS start map=%s switch=%d kinds=%d rings=%d pieces_a_kind_sum=%d pieces_failed=%d table_placed=%d skin_cm=%.1f (a listed palm loses the pack's blocking shape and gets our own shape at its trunk while playing; no file is changed)"),
        *InWorld.GetMapName(), bOursNow ? 1 : 0, KindCount, RingCount, Pieces, PiecesFailed, AtCount, Skin);
    AddedHandle = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &UPalmMapBeachPalms::LevelAdded);
    for (ULevel* Level : InWorld.GetLevels()) Look(Level);
}

void UPalmMapBeachPalms::Deinitialize()
{
    if (AddedHandle.IsValid()) FWorldDelegates::LevelAddedToWorld.Remove(AddedHandle);
    AddedHandle.Reset();
    Super::Deinitialize();
}

void UPalmMapBeachPalms::LevelAdded(ULevel* Level, UWorld* World)
{
    if (!bBegun || !Level || World != GetWorld()) return;
    Look(Level);
}

void UPalmMapBeachPalms::Look(ULevel* Level)
{
    if (!Level) return;
    const double From = FPlatformTime::Seconds();
    const TMap<FName, int32>& Index = KindIndex();
    TInlineComponentArray<UStaticMeshComponent*> Parts;
    for (AActor* Actor : Level->Actors)
    {
        if (!Actor) continue;
        Parts.Reset();
        Actor->GetComponents(Parts);
        for (UStaticMeshComponent* Part : Parts)
        {
            const UStaticMesh* Mesh = Part ? Part->GetStaticMesh() : nullptr;
            const int32* Kind = Mesh ? Index.Find(Mesh->GetFName()) : nullptr;
            if (Mesh && Mesh->GetPathName().StartsWith(TEXT("/Game/CityBeachStrip/Meshes/Foliage/")))
            {
                Leaves.Add(Part);
                StopWind(*Part, WindFar);
                const FString Name = Kind ? FString() : Mesh->GetName();
                for (int32 K = 0; K < KindCount && !Name.IsEmpty(); ++K)
                    if (Name.StartsWith(GKinds[K].Mesh)) { Strings.Add({Part, K}); break; }
            }
            if (!Kind || Seen.Contains(FObjectKey(Part))) continue;
            Seen.Add(FObjectKey(Part));
            if (const UInstancedStaticMeshComponent* Many = Cast<UInstancedStaticMeshComponent>(Part))
            {
                FoliagePalms += Many->GetInstanceCount();
                continue;
            }
            if (Part->GetCollisionEnabled() == ECollisionEnabled::NoCollision || !Setups.IsValidIndex(*Kind) || !Setups[*Kind]) continue;
            FPalm& Palm = Palms.AddDefaulted_GetRef();
            Palm.Part = Part;
            Palm.Kind = *Kind;
            Palm.CollisionWas = uint8(Part->GetCollisionEnabled());
            ++PerKind[*Kind];

            const FVector At = Part->GetComponentLocation();
            double Best = MatchCm;
            for (int32 Row = 0; Row < AtCount; ++Row)
            {
                if (RowMatched[Row] || FCString::Strcmp(GAt[Row].Mesh, GKinds[*Kind].Mesh) != 0) continue;
                const double Off = FVector::Dist(At, FVector(GAt[Row].X, GAt[Row].Y, GAt[Row].Z));
                if (Off < Best)
                {
                    Best = Off;
                    Palm.Row = Row;
                }
            }
            if (Palm.Row != INDEX_NONE) RowMatched[Palm.Row] = true; else ++Unlisted;

            UPalmTrunkShape* Shape = NewObject<UPalmTrunkShape>(Actor, MakeUniqueObjectName(Actor, UPalmTrunkShape::StaticClass(), FName(*FString::Printf(TEXT("PalmTrunk_%s"), GKinds[*Kind].Mesh))), RF_Transient);
            Shape->Setup = Setups[*Kind];
            Shape->LocalBox = Boxes[*Kind];
            Shape->SetCollisionObjectType(Part->GetCollisionObjectType());
            Shape->SetCollisionResponseToChannels(Part->GetCollisionResponseToChannels());
            Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Shape->SetWorldTransform(Part->GetComponentTransform());
            Shape->RegisterComponent();
            Palm.Shape = Shape;
            Put(Palm, bOursNow);
        }
    }
    ++Levels;
    LookSeconds += FPlatformTime::Seconds() - From;
    bSummaryDue = true;
    Calm = 0;
}

void UPalmMapBeachPalms::Put(FPalm& Palm, bool bOurs)
{
    UStaticMeshComponent* Part = Palm.Part.Get();
    UPalmTrunkShape* Shape = Palm.Shape.Get();
    if (!Part || !Shape) return;
    Part->SetCollisionEnabled(bOurs ? ECollisionEnabled::NoCollision : ECollisionEnabled::Type(Palm.CollisionWas));
    Shape->SetCollisionEnabled(bOurs ? ECollisionEnabled::Type(Palm.CollisionWas) : ECollisionEnabled::NoCollision);
}

void UPalmMapBeachPalms::PutAll(bool bOurs)
{
    for (FPalm& Palm : Palms) Put(Palm, bOurs);
    bOursNow = bOurs;
}

FString UPalmMapBeachPalms::Kinds() const
{
    FString Text;
    for (int32 K = 0; K < KindCount; ++K)
        Text += FString::Printf(TEXT("%s%s:%d/%d"), K ? TEXT(",") : TEXT(""), GKinds[K].Mesh, PerKind.IsValidIndex(K) ? PerKind[K] : 0, GKinds[K].Placed);
    return Text.IsEmpty() ? FString(TEXT("none")) : Text;
}

void UPalmMapBeachPalms::Summary(const TCHAR* Why)
{
    int32 Missing = 0, Shaped = 0;
    FString First;
    for (int32 Row = 0; Row < AtCount; ++Row)
    {
        if (RowMatched[Row]) continue;
        ++Missing;
        if (First.Len() < 160) First += FString::Printf(TEXT("%s%s@(%.0f,%.0f)"), First.IsEmpty() ? TEXT("") : TEXT(","), GAt[Row].Mesh, GAt[Row].X, GAt[Row].Y);
    }
    for (const FPalm& Palm : Palms)
        if (Palm.Part.IsValid() && Palm.Shape.IsValid()) ++Shaped;
    ++Summaries;
    const bool bOff = Missing > 0 || Unlisted > 0;
    const FString Line = FString::Printf(TEXT("PALM_PALMS summary why=%s switch=%d palms=%d ours_on=%d table=%d rows_missing=%d palms_unlisted=%d%s%s kinds=%s foliage_palms_without_any_shape=%d levels=%d look_ms=%.1f seconds=%.1f"),
        Why, bOursNow ? 1 : 0, Shaped, bOursNow ? Shaped : 0, AtCount, Missing, Unlisted, Missing ? TEXT(" missing=") : TEXT(""), Missing ? *First : TEXT(""), *Kinds(), FoliagePalms, Levels,
        LookSeconds * 1000., FPlatformTime::Seconds() - Began);
    if (bOff) { UE_LOG(LogTemp, Warning, TEXT("%s (the map does not hold what the table was generated from: every palm that IS there has our shape from its own place; generate the table again)"), *Line); }
    else { UE_LOG(LogTemp, Display, TEXT("%s"), *Line); }
}

void UPalmMapBeachPalms::Draw(UWorld& World, int32 Mode)
{
    const APlayerController* Player = World.GetFirstPlayerController();
    if (!Player) return;
    FVector Eye;
    FRotator Look;
    Player->GetPlayerViewPoint(Eye, Look);
    for (const FPalm& Palm : Palms)
    {
        const UStaticMeshComponent* Part = Palm.Part.Get();
        if (!Part || FVector::DistSquared2D(Part->GetComponentLocation(), Eye) > FMath::Square(DrawRangeCm)) continue;
        const FTransform At = Part->GetComponentTransform();
        if (Setups.IsValidIndex(Palm.Kind) && Setups[Palm.Kind])
            for (const FKConvexElem& Piece : Setups[Palm.Kind]->AggGeom.ConvexElems)
            {
                if (Piece.VertexData.Num() != Sides * 2) continue;
                const FColor Color = bOursNow ? FColor(40, 255, 70) : FColor(120, 160, 120);
                for (int32 Side = 0; Side < Sides; ++Side)
                {
                    const int32 Next = (Side + 1) % Sides;
                    DrawDebugLine(&World, At.TransformPosition(Piece.VertexData[Side]), At.TransformPosition(Piece.VertexData[Next]), Color, false, -1.f, 0, 1.f);
                    DrawDebugLine(&World, At.TransformPosition(Piece.VertexData[Sides + Side]), At.TransformPosition(Piece.VertexData[Sides + Next]), Color, false, -1.f, 0, 1.f);
                    if (Side % 4 == 0) DrawDebugLine(&World, At.TransformPosition(Piece.VertexData[Side]), At.TransformPosition(Piece.VertexData[Sides + Side]), Color, false, -1.f, 0, 1.f);
                }
            }
        if (Mode < 2) continue;
        if (!PackRingsTried[Palm.Kind])
        {
            PackRingsTried[Palm.Kind] = true;
            PackRings[Palm.Kind] = PackRingsOf(Part->GetStaticMesh());
        }

        if (const UBodySetup* Pack = Part->GetStaticMesh() ? Part->GetStaticMesh()->GetBodySetup() : nullptr)
        {
            const float Scale = float(At.GetScale3D().GetAbsMax());
            for (const FKSphylElem& Capsule : Pack->AggGeom.SphylElems)
                DrawDebugCapsule(&World, At.TransformPosition(Capsule.Center), (Capsule.Length * .5f + Capsule.Radius) * Scale, Capsule.Radius * Scale,
                    At.GetRotation() * Capsule.Rotation.Quaternion(), FColor(255, 40, 30), false, -1.f, 0, bOursNow ? 1.f : 2.f);
        }
        for (const TArray<FVector>& Ring : PackRings[Palm.Kind])
            for (int32 I = 0; I < Ring.Num(); ++I)
                DrawDebugLine(&World, At.TransformPosition(Ring[I]), At.TransformPosition(Ring[(I + 1) % Ring.Num()]), FColor(255, 40, 30), false, -1.f, 0, bOursNow ? 1.f : 2.f);
    }
}

void UPalmMapBeachPalms::Tick(float DeltaTime)
{
    ++Ticks;
    const bool bWant = WantOurs();
    if (bWant != bOursNow)
    {
        PutAll(bWant);
        Summary(TEXT("switch"));
    }
    if (bSummaryDue && ++Calm >= CalmTicksForSummary)
    {
        bSummaryDue = false;
        Summary(TEXT("arrived"));
    }
    if (const FVector2f Far = WindWanted(); Far != WindFar)
    {
        WindFar = Far;
        for (const auto& Leaf : Leaves)
            if (UStaticMeshComponent* Part = Leaf.Get(); Part && Part->GetStaticMesh()) StopWind(*Part, WindFar);
        UE_LOG(LogTemp, Display, TEXT("PALM_PALMS wind parts=%d palms_m=%.0f lower_m=%.0f (0 = however far)"), Leaves.Num(), WindFar.X / 100.f, WindFar.Y / 100.f);
    }
    const int32 Show = CVarPalmMapPalmsShow.GetValueOnGameThread();
    if (Show > 0 && GetWorld()) Draw(*GetWorld(), Show);
}

FVector UPalmMapBeachPalms::Bark(int32 Kind, double High, double Turn, double Out)
{
    if (Kind < 0 || Kind >= KindCount) return FVector(0., 0., High);
    int32 First = 0;
    for (int32 K = 0; K < Kind; ++K) First += GKinds[K].Rings;
    const int32 Last = FMath::Min(First + GKinds[Kind].Rings, RingCount) - 1;
    if (Last <= First) return FVector(0., 0., High);
    int32 R = First;
    while (R + 1 < Last && GRings[R + 1].H < High) ++R;
    const FRingRow &A = GRings[R], &B = GRings[R + 1];
    const double Up = FMath::Clamp((High - A.H) / FMath::Max(.01, double(B.H - A.H)), 0., 1.), Side = FMath::Frac(Turn) * Sides, Angle = UE_DOUBLE_TWO_PI * Turn;
    const int32 S = FMath::Min(int32(Side), Sides - 1), Next = (S + 1) % Sides;
    const auto Reach = [&](const FRingRow& Row) { return FMath::Lerp(double(Row.Side[S]), double(Row.Side[Next]), Side - S); };
    const double Far = FMath::Lerp(Reach(A), Reach(B), Up) + Out;
    return FVector(FMath::Lerp(double(A.X), double(B.X), Up) + FMath::Cos(Angle) * Far, FMath::Lerp(double(A.Y), double(B.Y), Up) + FMath::Sin(Angle) * Far, High);
}

int32 UPalmMapBeachPalms::Number(int32 Kind)
{
    return Kind >= 0 && Kind < KindCount ? FCString::Atoi(*FString(GKinds[Kind].Mesh).Right(2)) : 0;
}

bool UPalmMapBeachPalms::WallForCar(AActor& Car, FHitResult& Hit, const FVector& Fall)
{
    UWorld* World = Car.GetWorld();
    if (!World || !PalmMap::Of(World).bPalms) return false;
    const UPalmTrunkShape* Trunk = Cast<UPalmTrunkShape>(Hit.GetComponent());
    if (!Trunk || Hit.ImpactNormal.Z <= CarGroundZ) return false;
    const FVector Slanted = Hit.ImpactNormal;

    FVector Flat = Slanted.Size2D() >= .2 ? Slanted.GetSafeNormal2D() : (Car.GetActorLocation() - Trunk->GetComponentLocation()).GetSafeNormal2D();
    if (Flat.IsNearlyZero()) Flat = -Car.GetActorForwardVector().GetSafeNormal2D();

    const bool bLetDown = Fall.Z < 0. && !Hit.bStartPenetrating && Slanted.Size2D() >= .2;
    if (bLetDown) Car.AddActorWorldOffset(FVector::VectorPlaneProject(Fall * (1.f - Hit.Time), Slanted), true);
    Hit.ImpactNormal = Hit.Normal = Flat;
    if (UPalmMapBeachPalms* Me = World->GetSubsystem<UPalmMapBeachPalms>())
    {
        ++Me->CarWalls;
        const double Now = World->GetTimeSeconds();
        if (Now - Me->CarWallLine >= 1.)
        {
            Me->CarWallLine = Now;
            UE_LOG(LogTemp, Display, TEXT("PALM_PALMS wall car=%s on=%s.%s face_n=(%.2f,%.2f,%.2f) wall_n=(%.2f,%.2f) pen=%d let_down_cm=%.1f n_so_far=%d (a slanted face of a trunk shape is a wall to a car, never ground)"),
                *Car.GetName(), *GetNameSafe(Trunk->GetOwner()), *Trunk->GetName(), Slanted.X, Slanted.Y, Slanted.Z, Flat.X, Flat.Y,
                Hit.bStartPenetrating ? 1 : 0, bLetDown ? -Fall.Z * (1.f - Hit.Time) : 0., Me->CarWalls);
        }
    }
    return true;
}

FString UPalmMapBeachPalms::Status(const UObject* WorldContext)
{
    UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
    const UPalmMapBeachPalms* Me = World ? World->GetSubsystem<UPalmMapBeachPalms>() : nullptr;
    if (!Me) return TEXT("no palm shapes");
    if (!Me->bBegun) return TEXT("palm shapes off for this map");
    int32 Missing = 0;
    for (bool bMatched : Me->RowMatched)
        if (!bMatched) ++Missing;
    return FString::Printf(TEXT("switch=%d palms=%d table=%d rows_missing=%d palms_unlisted=%d kinds=%s foliage_palms_without_any_shape=%d levels=%d ticks=%d summaries=%d look_ms=%.1f car_walls=%d"),
        Me->bOursNow ? 1 : 0, Me->Palms.Num(), AtCount, Missing, Me->Unlisted, *Me->Kinds(), Me->FoliagePalms, Me->Levels, Me->Ticks, Me->Summaries, Me->LookSeconds * 1000., Me->CarWalls);
}
