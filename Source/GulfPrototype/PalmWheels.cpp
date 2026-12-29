#include "PalmWheels.h"

#include "PalmCarPart.h"
#include "PalmCityState.h"
#include "PalmPicture.h"
#include "PalmRide.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"
#include "PalmVehicleCabin.h"
#include "PalmWheelsShape.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"
#include "Tasks/Task.h"

namespace PalmWheels
{
TAutoConsoleVariable<int32> CVarOn(TEXT("palm.Wheels"), 1,
    TEXT("1: the cars near the camera have wheels with letters, tread and brakes, which lie flat where they stand on the road. 0: their own, as before."));

constexpr float NearBy = 1500.f, FarOff = 1900.f, SeesGrip = 850.f;         // cm, as the lens sees it: where a car gets them, where it gives them back, where one sees what holds the brake
constexpr float Fades = .25f;                                               // seconds
constexpr float SeesLugs = 650.f;                                           // cm: farther off no wheel has any
constexpr float Hottest = .32f;                                             // of what the material can: a dull red, and only the dark shows it
// Of a spoke and its gap, in one frame: from there on it is a disc with the picture of all of them, and below it the spokes again. So early the picture has hardly begun to
// blur: it takes their place where they are, and what comes after runs together bit by bit. Any later and a car that sets off jumps from sharp spokes to a smooth plate.
constexpr float Blurs = .12f, Clears = .09f;
constexpr float CoarseBelow = .14f;                                         // of the height of the picture, some seven metres off: there a third of the triangles will do
// Whether something hides a wheel is asked of the graphics chip and answered a picture late. A trunk near a long lens hides one wholly, and when it is past, the car
// has no wheel for one picture. So the question is asked with that much room all round it: a trunk does not hide so much, and what hides the car still hides the wheel.
constexpr float Roomy = 4.f;

FAutoConsoleCommandWithWorldAndArgs CmdStatus(TEXT("palm.Wheels.Status"), TEXT("One line in the log: which cars have the fine wheels now."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World) { if (const UPalmWheels* S = World ? World->GetSubsystem<UPalmWheels>() : nullptr) S->Tell(); }));

struct FCost
{
    double From = 0., Sum = 0., Most = 0.;
    int32 Frames = 0, Drawn = 0, Swaps = 0;

    void Say()
    {
        const double Now = FPlatformTime::Seconds();
        if (From <= 0.) From = Now;
        if (Now - From < 30. || Frames == 0) return;
        UE_LOG(LogTemp, Display, TEXT("PALM_WHEELS cost frames=%d wheels_avg=%.1f avg_ms=%.4f max_ms=%.3f swaps=%d"), Frames, float(Drawn) / Frames, Sum / Frames, Most, Swaps);
        *this = FCost();
        From = Now;
    }
} Cost;

/** On any thread. Every corner has a place of its own: the engine joins corners that share one when it draws depth alone, and these move by what each of them knows. */
TSharedPtr<FMeshDescription> Describe(const PalmWheelsShape::FShape& From)
{
    TSharedPtr<FMeshDescription> Is = MakeShared<FMeshDescription>();
    FMeshDescription& Shape = *Is;
    FStaticMeshAttributes Parts(Shape);
    Parts.Register();
    Parts.GetVertexInstanceUVs().SetNumChannels(3);
    auto Ps = Parts.GetVertexPositions();
    auto Nor = Parts.GetVertexInstanceNormals(); auto Tan = Parts.GetVertexInstanceTangents(); auto Sign = Parts.GetVertexInstanceBinormalSigns();
    auto Uvs = Parts.GetVertexInstanceUVs(); auto Colours = Parts.GetVertexInstanceColors();
    Shape.ReserveNewVertices(From.Points.Num());
    Shape.ReserveNewVertexInstances(From.Points.Num());
    Shape.ReserveNewTriangles(From.Corners.Num() / 3);
    const FPolygonGroupID Group = Shape.CreatePolygonGroup();
    Parts.GetPolygonGroupMaterialSlotNames()[Group] = FName(TEXT("Wheel"));
    TArray<FVertexInstanceID> Ids;
    Ids.Reserve(From.Points.Num());
    for (const PalmWheelsShape::FPoint& P : From.Points)
    {
        const FVertexID At = Shape.CreateVertex();
        Ps[At] = P.P;
        const FVertexInstanceID V = Shape.CreateVertexInstance(At);
        Nor[V] = P.N; Tan[V] = P.T; Sign[V] = P.Hand;
        Colours[V] = FVector4f(FLinearColor::FromSRGBColor(P.Colour));          // the way back is the same curve, so the bytes stay as they are
        Uvs.Set(V, 0, P.Uv); Uvs.Set(V, 1, P.More); Uvs.Set(V, 2, P.How);
        Ids.Add(V);
    }
    for (int32 I = 0; I + 2 < From.Corners.Num(); I += 3)
    {
        const int32 A = From.Corners[I], B = From.Corners[I + 1], C = From.Corners[I + 2];
        if (A == B || B == C || C == A || !Ids.IsValidIndex(A) || !Ids.IsValidIndex(B) || !Ids.IsValidIndex(C)) continue;
        const FVertexInstanceID Three[3] = { Ids[A], Ids[B], Ids[C] };
        Shape.CreateTriangle(Group, Three);
    }
    return Is;
}

/** Smooth: a third one that is only shown when it is asked for. */
UStaticMesh* Mesh(UObject* Outer, UMaterialInterface* Skin, const TSharedPtr<FMeshDescription>& Fine, const TSharedPtr<FMeshDescription>& Coarse, const TSharedPtr<FMeshDescription>& Smooth)
{
    if (!Fine.IsValid() || !Skin) return nullptr;
    UStaticMesh* const Is = NewObject<UStaticMesh>(Outer, NAME_None, RF_Transient);
    Is->bSupportRayTracing = false;
    Is->GetStaticMaterials().Add_GetRef(FStaticMaterial(Skin, TEXT("Wheel"))).UVChannelData = FMeshUVChannelInfo(200.f);
    UStaticMesh::FBuildMeshDescriptionsParams Build;
    Build.bMarkPackageDirty = false; Build.bCommitMeshDescription = false; Build.bFastBuild = true; Build.bBuildSimpleCollision = false;
    UStaticMesh::FBuildMeshDescriptionsLODParams Lod;
    Lod.bUseFullPrecisionUVs = true;
    Lod.bUseHighPrecisionTangentBasis = true;           // on chrome the usual one shows as steps
    TArray<const FMeshDescription*> All;
    All.Add(Fine.Get()); Build.PerLODOverrides.Add(Lod);
    if (Coarse.IsValid()) { All.Add(Coarse.Get()); Build.PerLODOverrides.Add(Lod); }
    if (Smooth.IsValid()) { All.Add(Smooth.Get()); Build.PerLODOverrides.Add(Lod); }
    if (!Is->BuildFromMeshDescriptions(All, Build)) return nullptr;
    if (FStaticMeshRenderData* const Data = Is->GetRenderData(); Data && Coarse.IsValid()) { Data->ScreenSize[1].Default = CoarseBelow * Roomy; if (Smooth.IsValid()) Data->ScreenSize[2].Default = 0.f; }
    return Is;
}

UStaticMeshComponent* Part(AActor* Box, UStaticMesh* Mesh, UMaterialInterface* Skin, bool bShadow)
{
    UStaticMeshComponent* const Is = NewObject<UPalmCarPart>(Box, NAME_None, RF_Transient);
    Box->AddInstanceComponent(Is);
    Is->SetMobility(EComponentMobility::Movable);
    Is->SetupAttachment(Box->GetRootComponent());
    Is->SetStaticMesh(Mesh);
    Is->SetMaterial(0, Skin);
    Is->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Is->SetGenerateOverlapEvents(false);
    Is->SetCanEverAffectNavigation(false);
    Is->SetReceivesDecals(false);
    Is->SetVisibleInRayTracing(false);
    Is->bAffectDistanceFieldLighting = false;
    Is->bAffectDynamicIndirectLighting = false;
    Is->SetCastShadow(bShadow);
    Is->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Rigid;          // what bends is a hand broad, under the car
    Is->SetBoundsScale(Roomy);
    Is->SetVisibility(false);
    Is->RegisterComponent();
    return Is;
}
}

struct UPalmWheels::FMade
{
    TSharedPtr<FMeshDescription> Fine[PalmWheelsShape::Styles], Coarse[PalmWheelsShape::Styles], Smooth[PalmWheelsShape::Styles], Grip[PalmWheelsShape::Styles];
    PalmPicture::FSizes Pictures[PalmWheelsShape::Styles], Rings[PalmWheelsShape::Styles];
    int32 Triangles[PalmWheelsShape::Styles] = {};
    double Began = 0., Ended = 0.;
    TAtomic<int32> Left{ PalmWheelsShape::Styles };
    TAtomic<bool> bDone{ false };
};

void UPalmWheels::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    Made = MakeShared<FMade>();
    Made->Began = FPlatformTime::Seconds();
    for (int32 S = 0; S < PalmWheelsShape::Styles; ++S)         // side by side: at the start of a map everybody wants the background
        UE::Tasks::Launch(UE_SOURCE_LOCATION, [Into = Made, S]()
        {
            const PalmWheelsShape::EStyle Style = PalmWheelsShape::EStyle(S);
            PalmWheelsShape::FShape Fine, Coarse, Grip;
            PalmWheelsShape::Wheel(Style, true, Fine);
            PalmWheelsShape::Wheel(Style, false, Coarse);
            PalmWheelsShape::Caliper(Style, Grip);
            Into->Triangles[S] = Fine.Corners.Num() / 3;
            Into->Fine[S] = PalmWheels::Describe(Fine);
            Into->Coarse[S] = PalmWheels::Describe(Coarse);
            Into->Grip[S] = PalmWheels::Describe(Grip);
            if (Style == PalmWheelsShape::Rough)
            {
                PalmWheelsShape::FShape Smooth;
                PalmWheelsShape::Wheel(Style, true, Smooth, false);
                Into->Smooth[S] = PalmWheels::Describe(Smooth);
            }
            TArray<FColor> Dots, Round;
            PalmWheelsShape::Picture(Style, Dots);
            PalmWheelsShape::Ring(Dots, Round);
            const int32 Rows = Round.Num() / PalmWheelsShape::High;
            PalmPicture::Shrink(MoveTemp(Round), PalmWheelsShape::High, Rows, PalmPicture::EUse::Data, Into->Rings[S]);
            PalmPicture::Shrink(MoveTemp(Dots), PalmWheelsShape::Wide, PalmWheelsShape::High, PalmPicture::EUse::Data, Into->Pictures[S]);
            if (Into->Left.DecrementExchange() > 1) return;
            Into->Ended = FPlatformTime::Seconds();
            Into->bDone = true;
        }, LowLevelTasks::ETaskPriority::BackgroundNormal);
}

void UPalmWheels::Deinitialize()
{
    Near.Reset(); Shapes.Reset(); Grips.Reset(); Pictures.Reset(); Skins.Reset(); Rolling.Reset(); Held.Reset();
    Made.Reset();
    Box = nullptr;
    Super::Deinitialize();
}

/** One thing at a time. True: there is nothing left to do. */
bool UPalmWheels::Build()
{
    using namespace PalmWheelsShape;
    if (bFailed || !Made.IsValid()) return true;
    if (!Base)
    {
        Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmDetail/M_PalmWheel.M_PalmWheel"));
        if (Base) return false;
        UE_LOG(LogTemp, Display, TEXT("PALM_WHEELS no material, the cars keep their own wheels"));
        bFailed = true;
        return true;
    }
    if (!Made->bDone) return true;                      // later, then
    if (Step < Styles)
    {
        const int32 S = Step;
        const FSize& Size = SizeOf(EStyle(S));
        UTexture2D* const Picture = PalmPicture::Make(Made->Pictures[S]);
        UTexture2D* const Ring = PalmPicture::Make(Made->Rings[S], false);
        Made->Pictures[S] = PalmPicture::FSizes(); Made->Rings[S] = PalmPicture::FSizes();
        if (!Picture || !Ring) { bFailed = true; return true; }
        Pictures.Add(Picture); Pictures.Add(Ring);
        FLinearColor Where, Pads;
        Behind(EStyle(S), Where, Pads);
        for (int32 Black1 = 0; Black1 < 2; ++Black1)
        {
            UMaterialInstanceDynamic* const Skin = UMaterialInstanceDynamic::Create(Base, this);
            Skin->SetTextureParameterValue(TEXT("Picture"), Picture);
            Skin->SetTextureParameterValue(TEXT("Ring"), Ring);
            Skin->SetScalarParameterValue(TEXT("Tall"), Size.Tall);
            Skin->SetVectorParameterValue(TEXT("Where"), Where);
            Skin->SetVectorParameterValue(TEXT("Pads"), Pads);
            Skin->SetVectorParameterValue(TEXT("Paint"), FLinearColor(.40f, .39f, .36f, Black1 || S == Cover ? 0.f : 1.f));
            if (Black1) Skins.Add(Skin); else Skins.Insert(Skin, S);
        }
        ++Step;
        return false;
    }
    if (Step < 2 * Styles)
    {
        const int32 S = Step - Styles;
        UStaticMesh* const Wheel = PalmWheels::Mesh(this, Skins[S], Made->Fine[S], Made->Coarse[S], Made->Smooth[S]);
        UStaticMesh* const Grip = PalmWheels::Mesh(this, Skins[S], Made->Grip[S], nullptr, nullptr);
        if (!Wheel || !Grip) { bFailed = true; return true; }
        Shapes.Add(Wheel); Grips.Add(Grip);
        Made->Fine[S].Reset(); Made->Coarse[S].Reset(); Made->Smooth[S].Reset(); Made->Grip[S].Reset();
        PalmCity::Did(TEXT("wheel shapes"));
        ++Step;
        return false;
    }
    if (!IsValid(Box))
    {
        Box = PalmTinyHolder(*GetWorld());
        if (!Box) { bFailed = true; return true; }
    }
    if (Rolling.Num() < 4 * MostCars)
    {
        for (int32 I = 0; I < 4; ++I)
        {
            Rolling.Add(PalmWheels::Part(Box, Shapes[0], Skins[0], true));
            Held.Add(PalmWheels::Part(Box, Grips[0], Skins[0], false));
        }
        return false;
    }
    int32 Triangles = 0;
    for (const int32 Each : Made->Triangles) Triangles += Each;
    UE_LOG(LogTemp, Display, TEXT("PALM_WHEELS start map=%s on=%d styles=%d triangles=%d made_ms=%.0f up_ms=%.1f up_most_ms=%.1f disc=1 cars=%d near_m=%.0f"), *GetWorld()->GetMapName(), PalmWheels::CVarOn.GetValueOnGameThread(), int32(Styles),
        Triangles, (Made->Ended - Made->Began) * 1000., UpMs, UpMost, MostCars, PalmWheels::NearBy * .01f);
    Made.Reset();
    bReady = true;
    return true;
}

int32 UPalmWheels::StyleOf(const APalmVehicle& V)
{
    using namespace PalmWheelsShape;
    if (V.Kind != EPalmVehicleKind::Car || V.RoadWheels.Num() != 4) return INDEX_NONE;
    if (!V.PackRow || !V.PackRow->Body)
    {
        if (V.ModelId == TEXT("Scythe")) return V.ActorHasTag(TEXT("Cinder")) ? SprintSix : CentreLock;
        if (V.ModelId == TEXT("Meteora")) return V.ActorHasTag(TEXT("Solano")) ? EnduranceTen : SweptFive;
        if (V.ModelId == TEXT("Vespera")) return V.ActorHasTag(TEXT("Sable")) ? SlottedDisc : PhoneDial;
        return INDEX_NONE;
    }
    const FStringView Body(V.PackRow->Body);
    const int32 Is = Body.EndsWith(TEXT("Muscle")) ? Alloy : Body.EndsWith(TEXT("Sedan")) ? Steel : Body.EndsWith(TEXT("Hatchback")) ? Cover : Body.EndsWith(TEXT("Pickup")) || Body.EndsWith(TEXT("SUV")) ? Rough : INDEX_NONE;
    if (Is == INDEX_NONE) return Is;
    for (const auto& Wheel : V.RoadWheels) if (FMath::Abs(float(Wheel.Rest.Z) - SizeOf(EStyle(Is)).Tall) > 1.f) return INDEX_NONE;
    return Is;
}

void UPalmWheels::Begin(FCar& Entry, APalmVehicle& V, bool bCut)
{
    UWorld* const World = GetWorld();
    const bool bPolice = V.ModelId.StartsWith(TEXT("Police"));
    UMaterialInterface* const Skin = Skins[Entry.Style + (bPolice ? int32(PalmWheelsShape::Styles) : 0)];
    for (int32 I = 0; I < 4; ++I)
    {
        const auto& Wheel = V.RoadWheels[I];
        FWheel& W = Entry.Wheels[I];
        UStaticMeshComponent* const Old = V.Parts.IsValidIndex(Wheel.Part) ? V.Parts[Wheel.Part].Get() : nullptr;
        W.Old = Old;
        W.Skin = Old ? Old->GetMaterial(0) : nullptr;
        W.Angle = float((V.GetUniqueID() * 37u + uint32(I) * 83u) % 360u);          // no two of them stand alike
        if (Old && Wheel.SupportNormal.Z <= .58f)       // it has been parked since the map began, and nobody has asked for the road under it
        {
            FHitResult Hit;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmWheelsFloor), false, &V);
            W.Hub = Old->GetComponentLocation();
            W.bFloor = World->LineTraceSingleByObjectType(Hit, W.Hub, W.Hub - FVector(0., 0., Wheel.Rest.Z + 12.), FCollisionObjectQueryParams(ECC_WorldStatic), Query) && !Hit.bStartPenetrating && Hit.ImpactNormal.Z > .58f;
            if (W.bFloor) { W.Floor = Hit.ImpactPoint; W.Up = Hit.ImpactNormal; }
        }
        for (UStaticMeshComponent* const New : { Rolling[Entry.Set * 4 + I].Get(), Held[Entry.Set * 4 + I].Get() })
        {
            if (!New) continue;
            New->SetForcedLodModel(0);
            New->SetStaticMesh(New == Rolling[Entry.Set * 4 + I] ? Shapes[Entry.Style] : Grips[Entry.Style]);
            New->SetMaterial(0, Skin);
            // Reusing a pool slot must also restore unit scale for the next car.
            const auto& Nominal = PalmWheelsShape::SizeOf(PalmWheelsShape::EStyle(Entry.Style));
            const double Radius = V.PackRow ? 1. : Wheel.Rest.Z / Nominal.Tall;
            // Keep the shoulder just inside the wing when the suspension compresses.
            const double Half = V.ModelId == TEXT("Vespera") ? (Wheel.Rest.X > 0. ? 12.6 : 14.1)
                : V.ModelId == TEXT("Scythe") ? (Wheel.Rest.X > 0. ? 13.2 : 15.2)
                : (Wheel.Rest.X > 0. ? 12.65 : 14.35);
            const double Width = V.PackRow ? 1. : Half / Nominal.Half;
            New->SetWorldScale3D(FVector(Radius, Width, Radius));
        }
    }
    Entry.Hidden = bCut ? 0.f : 1.f;
}

bool UPalmWheels::Draw(FCar& Entry, float Dt, float Wet)
{
    APalmVehicle* const V = Entry.Car.Get();
    if (!V || V->IsHidden() || V->RoadWheels.Num() != 4) return false;
    bool bWaits = false;                                // the renderer does not have them yet, and until it has, it would draw none at all
    if (Entry.bGoes)
    {
        if ((Entry.Hidden += Dt / PalmWheels::Fades) >= 1.f) return false;
    }
    else if (!Entry.bSwapped)
    {
        for (int32 I = 0; I < 4; ++I) if (const UStaticMeshComponent* const New = Rolling[Entry.Set * 4 + I]) bWaits |= !New->GetVisibleFlag() || New->IsPSOPrecaching();
        if (!bWaits) Entry.Hidden = FMath::Max(0.f, Entry.Hidden - Dt / PalmWheels::Fades);
    }
    else Entry.Hidden = 0.f;

    const PalmWheelsShape::FSize& Size = PalmWheelsShape::SizeOf(PalmWheelsShape::EStyle(Entry.Style));
    const FVector Ahead = V->GetActorForwardVector();
    const float Fast = float(FMath::Abs(FVector::DotProduct(V->Road.Velocity, Ahead))) * .01f;
    const bool bGrips = Entry.Away < PalmWheels::SeesGrip;
    for (int32 I = 0; I < 4; ++I)
    {
        FWheel& W = Entry.Wheels[I];
        UStaticMeshComponent* const Old = W.Old.Get();
        UStaticMeshComponent* const New = Rolling[Entry.Set * 4 + I];
        UStaticMeshComponent* const Grip = Held[Entry.Set * 4 + I];
        FPalmRideStand Is;
        if (!New || !Grip || !Old || Old->GetMaterial(0) != W.Skin.Get() || !FPalmRide::Stands(*V, I, Is)) return false;
        const float Radius = V->PackRow ? Size.Tall : float(V->RoadWheels[I].Rest.Z);
        if (const FPalmRoadDynamics::FTyres& Tyres = V->Road.Tyres; Tyres.bOn)       // locked it stands, though the car goes on; and one that spins is ahead of it
        {
            const int32 Axle = V->RoadWheels[I].Rest.X > 0. ? 0 : 1;
            const float Along = float(FVector::DotProduct(V->Road.Velocity, Ahead)), Slips = FMath::Clamp(FMath::Max(Tyres.Loose[Axle] * 4.f, FMath::Abs(Tyres.Rolls[Axle] - Along) / 150.f - .4f), 0.f, 1.f);
            if (V->Road.Handbrake < .35f || FMath::Abs(Along) > 60.f) Is.Rate = FMath::Lerp(Is.Rate, FMath::RadiansToDegrees(Tyres.Rolls[Axle] / FMath::Max(20.f, Radius)), Slips);
        }
        if (!Is.bDown && W.bFloor && FVector::DistSquared(Is.Hub, W.Hub) < 4.) { Is.bDown = true; Is.Load = 1.f; Is.Where = W.Floor; Is.Up = W.Up; }

        // It stands on the road, whatever the old one does: that may hang a little over it or stick in it. One that is clearly in the air stays there.
        float Down = 1000.f;
        FVector Hub = Is.Hub;
        if (Is.bDown)
        {
            const float Now = float(FVector::DotProduct(Is.Hub - Is.Where, Is.Up)), Gap = Now - Radius;
            const float Shift = Gap * (1.f - FMath::SmoothStep(3.f, 6.f, FMath::Abs(Gap))) + Size.Sag * Is.Load;
            Hub -= Is.Up * Shift;
            Down = Now - Shift;
        }
        const bool bRight = V->RoadWheels[I].Rest.Y > 0., bFront = V->RoadWheels[I].Rest.X > 0.;
        const FVector Out = Old->GetComponentQuat().GetAxisY() * (bRight ? -1. : 1.);           // along the axle, away from the car
        const FQuat Straight = FRotationMatrix::MakeFromYX(Out, Ahead).ToQuat();
        const float Turns = FMath::Abs(Is.Rate) * Frame / 360.f, Blind = FMath::SmoothStep(.035f, .08f, Turns);         // in one frame; 1: all of it has run together, all the way round
        W.Angle = FMath::Fmod(W.Angle + Is.Rate * (1.f - Blind) * Dt, 360.f);
        W.bDisc = Turns > Size.Pitch * (W.bDisc ? PalmWheels::Clears : PalmWheels::Blurs);
        const FQuat Spin = FRotator(bRight ? -W.Angle : W.Angle, 0.f, 0.f).Quaternion(), Lies = Straight * Spin;
        if (Entry.Style == PalmWheelsShape::Rough)      // once half a lug goes by in a frame, they would seem to run backwards
        {
            const bool bSmooth = Entry.Away < PalmWheels::SeesLugs && Turns > (W.bSmooth ? .010f : .014f);
            if (bSmooth != W.bSmooth) { W.bSmooth = bSmooth; New->SetForcedLodModel(bSmooth ? 3 : 0); }
        }

        const float Hard = FMath::Clamp(Is.Brake - .45f, 0.f, .75f) * 1.8f;     // in g: whoever rolls up to a red light heats nothing, and a wall is no brake
        W.Heat = FMath::Min(PalmWheels::Hottest, W.Heat * FMath::Exp(-Dt / 5.f) + Hard * Fast * Dt / (bFront ? 38.f : 70.f));
        const FVector Holds = Spin.UnrotateVector(FVector(-1., 0., 0.));        // where the caliper is, for the disc, on which it is only a picture
        float Data[12] = { float(Is.Up.X), float(Is.Up.Y), float(Is.Up.Z), Down, FMath::Lerp(Turns, .5f, Blind), FMath::Clamp(Entry.Hidden, 0.f, 1.f), W.Heat < .02f ? 0.f : W.Heat, Wet,
            float(Holds.X), float(Holds.Z), W.bDisc ? 1.f : 0.f, 0.f };
        // A wheel that stands says nothing: whatever is moved, if only by a hair, has its shadow drawn anew in every frame.
        bool bSame = W.bTold && New->GetVisibleFlag() && FVector::DistSquared(Hub, W.At) < 1.e-4 && Lies.Equals(W.Lies, 1.e-5);
        for (int32 K = 0; K < int32(UE_ARRAY_COUNT(Data)) && bSame; ++K) bSame = K == 5 ? Data[K] == W.Told[K] : FMath::Abs(Data[K] - W.Told[K]) < (K == 3 ? .01f : 2.e-4f);
        if (!bSame)
        {
            New->SetWorldLocationAndRotation(Hub, Lies);
            New->SetCustomPrimitiveDataFloatArray(0, MakeArrayView(Data));
            W.At = Hub; W.Lies = Lies; W.bTold = true;
            FMemory::Memcpy(W.Told, Data, sizeof(Data));
        }
        if (!New->GetVisibleFlag()) { New->ResetSceneVelocity(); New->SetVisibility(true); }
        // A light that is told to shine on the car's own wheel (UPalmRim marks the car the picture is about) shines on this one, too.
        if (const FLightingChannels& Told = Old->LightingChannels; Told.bChannel2 != New->LightingChannels.bChannel2)
            for (UStaticMeshComponent* const One : { New, Grip }) One->SetLightingChannels(Told.bChannel0, Told.bChannel1, Told.bChannel2);

        // Nor is it left out behind something close to the camera when the car's own wheel is not (UPalmCarStays).
        if (const UPalmCarPart* const Own = Cast<UPalmCarPart>(Old))
            for (UStaticMeshComponent* const One : { New, Grip }) if (UPalmCarPart* const Its = Cast<UPalmCarPart>(One)) Its->Stay(Own->Stays());

        const bool bGrip = bGrips && !W.bDisc, bShown = Grip->GetVisibleFlag();
        if (bShown != bGrip) { Grip->ResetSceneVelocity(); Grip->SetVisibility(bGrip); }
        if (!bGrip || (bSame && bShown)) continue;
        Grip->SetWorldLocationAndRotation(Hub, Straight);          // behind the axle on either side
        Data[3] = 1000.f; Data[4] = 0.f;
        Grip->SetCustomPrimitiveDataFloatArray(0, MakeArrayView(Data));
    }
    PalmWheels::Cost.Drawn += 4;
    if (Entry.Hidden <= 0.f && !bWaits && !Entry.bGoes && !Entry.bSwapped)
    {
        for (const FWheel& W : Entry.Wheels) if (UStaticMeshComponent* const Old = W.Old.Get()) Old->SetHiddenInGame(true);
        Entry.bSwapped = true;
        ++PalmWheels::Cost.Swaps;
    }
    return true;
}

void UPalmWheels::Back(FCar& Entry)
{
    if (!Entry.bSwapped) return;
    for (const FWheel& W : Entry.Wheels) if (UStaticMeshComponent* const Old = W.Old.Get()) Old->SetHiddenInGame(false);
    Entry.bSwapped = false;
}

void UPalmWheels::Clear(FCar& Entry)
{
    Back(Entry);
    for (int32 I = Entry.Set * 4; I < Entry.Set * 4 + 4; ++I)
    {
        if (Rolling.IsValidIndex(I) && Rolling[I]) Rolling[I]->SetVisibility(false);
        if (Held.IsValidIndex(I) && Held[I]) Held[I]->SetVisibility(false);
    }
}

void UPalmWheels::Off()
{
    for (FCar& Entry : Near) Clear(Entry);
    Near.Reset();
}

void UPalmWheels::Choose(bool bCut)
{
    struct FFound { APalmVehicle* Car; float Away; int32 Style; };
    TArray<FFound, TInlineAllocator<16>> Found;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
    {
        APalmVehicle* const V = Each.Get();
        if (!V || V->IsHidden()) continue;
        const FCar* const Has = Near.FindByPredicate([V](const FCar& C) { return C.Car.Get() == V && !C.bGoes; });
        const float Away = FPalmRide::Away(*V);
        if (Away >= (Has ? PalmWheels::FarOff : PalmWheels::NearBy)) continue;
        if (const int32 Style = Has ? Has->Style : StyleOf(*V); Style != INDEX_NONE) Found.Add({ V, Has ? Away * .8f : Away, Style });         // who has them keeps them, or two cars would take them from each other
    }
    Found.Sort([](const FFound& A, const FFound& B) { return A.Away < B.Away; });
    if (Found.Num() > MostCars) Found.SetNum(MostCars, EAllowShrinking::No);

    for (int32 I = Near.Num() - 1; I >= 0; --I)
    {
        FCar& Entry = Near[I];
        const FFound* const Still = Found.FindByPredicate([&Entry](const FFound& F) { return F.Car == Entry.Car.Get(); });
        if (Still) { Entry.bGoes = false; Entry.Away = FPalmRide::Away(*Still->Car); continue; }
        Back(Entry);
        Entry.bGoes = true;
        if (bCut || Found.Num() == MostCars) { Clear(Entry); Near.RemoveAtSwap(I, EAllowShrinking::No); }
    }
    for (const FFound& Each : Found)
    {
        if (Near.ContainsByPredicate([&Each](const FCar& C) { return C.Car.Get() == Each.Car; })) continue;
        int32 Set = 0;
        while (Set < MostCars && Near.ContainsByPredicate([Set](const FCar& C) { return C.Set == Set; })) ++Set;
        if (Set == MostCars) break;                     // one is still on its way back
        FCar& Entry = Near.AddDefaulted_GetRef();
        Entry.Car = Each.Car; Entry.Style = Each.Style; Entry.Set = Set; Entry.Away = Each.Away;
        Begin(Entry, *Each.Car, bCut);
    }
}

void UPalmWheels::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (PalmWheels::CVarOn.GetValueOnGameThread() == 0 || bFailed)
    {
        if (Near.Num() > 0) Off();
        return;
    }
    UWorld* const World = GetWorld();
    if (!bReady)
    {
        if (!Black.Look(World)) return;
        Black.Build([this]()
        {
            const double Then = FPlatformTime::Seconds();
            const bool bAll = Build();
            const float Took = float((FPlatformTime::Seconds() - Then) * 1000.);
            UpMs += Took; UpMost = FMath::Max(UpMost, Took);
            return bAll;
        });
        if (!bReady) return;
    }
    const APlayerController* const PC = World->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager || !IsValid(Box) || World->IsPaused() || DeltaSeconds <= 0.f) return;

    const double From = FPlatformTime::Seconds();
    PalmWheels::Cost.Say();
    Frame = FMath::Lerp(Frame, FMath::Min(DeltaSeconds, .1f), .2f);
    const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
    const bool bCut = FVector::DistSquared(Eye, EyeWas) > FMath::Square(600.);           // another camera: nobody saw how it was before
    EyeWas = Eye;
    const double Now = World->GetTimeSeconds();
    if (bCut || Now >= LookAt || Now < LookAt - 1.) { LookAt = Now + .1; Choose(bCut); }
    const float Wet = FMath::Clamp(PalmCity::Now(World).Wet, 0.f, 1.f);
    for (int32 I = Near.Num() - 1; I >= 0; --I)
        if (!Draw(Near[I], DeltaSeconds, Wet)) { Clear(Near[I]); Near.RemoveAtSwap(I, EAllowShrinking::No); }
    const double Ms = (FPlatformTime::Seconds() - From) * 1000.;
    PalmWheels::Cost.Sum += Ms; PalmWheels::Cost.Most = FMath::Max(PalmWheels::Cost.Most, Ms); ++PalmWheels::Cost.Frames;
}

FPalmRoadDynamics& UPalmWheels::RoadOf(APalmVehicle& Car) { return Car.Road; }
const FPalmRoadDynamics& UPalmWheels::RoadOf(const APalmVehicle& Car) { return Car.Road; }

void UPalmWheels::Tell() const
{
    FString Cars;
    for (const FCar& Entry : Near)
        if (const APalmVehicle* const V = Entry.Car.Get())
            Cars += FString::Printf(TEXT(" %s:%d:%.0fm%s"), *V->ModelId, Entry.Style, Entry.Away * .01f, Entry.bSwapped ? TEXT("") : TEXT("*"));
    UE_LOG(LogTemp, Display, TEXT("PALM_WHEELS now on=%d ready=%d failed=%d cars=%d%s"), PalmWheels::CVarOn.GetValueOnGameThread(), bReady ? 1 : 0, bFailed ? 1 : 0, Near.Num(), *Cars);
}
