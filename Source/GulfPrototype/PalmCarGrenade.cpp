#include "PalmCarGrenade.h"
#include "GulfCharacter.h"
#include "PalmAction.h"
#include "PalmBlastFx.h"
#include "PalmCarWreck.h"
#include "PalmHotelLobby.h"
#include "PalmVehicle.h"
#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshDescription.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PalmPopulation.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"

namespace
{
constexpr float CgSwing0 = .30f, CgRelease = .47f, CgSwing1 = .60f, CgCycle = .82f;
constexpr double CgReach = 2850.;
float CgEase(float X) { X = FMath::Clamp(X, 0.f, 1.f); return X * X * (3.f - 2.f * X); }
double CgNoise(const FVector& P) { return double(FMath::PerlinNoise3D(P)); }

void CgTurn(UPoseableMeshComponent& R, FName Bone, const FQuat& By)
{
    if (R.GetBoneIndex(Bone) == INDEX_NONE) return;
    FTransform T = R.GetBoneTransformByName(Bone, EBoneSpaces::ComponentSpace);
    T.SetRotation((By * T.GetRotation()).GetNormalized());
    R.SetBoneTransformByName(Bone, T, EBoneSpaces::ComponentSpace);
}

void CgLimb(UPoseableMeshComponent& R, FName Upper, FName Lower, FName Tip, const FVector& Target, const FVector& Pole)
{
    constexpr auto Space = EBoneSpaces::ComponentSpace;
    if (R.GetBoneIndex(Upper) == INDEX_NONE || R.GetBoneIndex(Lower) == INDEX_NONE || R.GetBoneIndex(Tip) == INDEX_NONE) return;
    const FTransform Local = R.GetRelativeTransform();
    FTransform A = R.GetBoneTransformByName(Upper, Space), B = R.GetBoneTransformByName(Lower, Space);
    const FVector O = A.GetLocation(), Mid = B.GetLocation(), End = R.GetBoneTransformByName(Tip, Space).GetLocation(), Goal = Local.InverseTransformPosition(Target);
    const double F = FVector::Distance(O, Mid), S = FVector::Distance(Mid, End);
    if (F < 1. || S < 1.) return;
    const FVector Dir = (Goal - O).GetSafeNormal();
    const double L = FMath::Clamp(FVector::Distance(Goal, O), FMath::Abs(F - S) + .5, F + S - .8), Along = (F * F + L * L - S * S) / (2. * L);
    const FVector Bend = O + Dir * Along + FVector::VectorPlaneProject(Local.InverseTransformVectorNoScale(Pole), Dir).GetSafeNormal() * FMath::Sqrt(FMath::Max(0., F * F - Along * Along));
    A.SetRotation(FQuat::FindBetweenNormals((Mid - O).GetSafeNormal(), (Bend - O).GetSafeNormal()) * A.GetRotation());
    R.SetBoneTransformByName(Upper, A, Space);
    B = R.GetBoneTransformByName(Lower, Space);
    const FVector From = B.GetLocation();
    B.SetRotation(FQuat::FindBetweenNormals((R.GetBoneTransformByName(Tip, Space).GetLocation() - From).GetSafeNormal(), (O + Dir * L - From).GetSafeNormal()) * B.GetRotation());
    R.SetBoneTransformByName(Lower, B, Space);
}

int32 CgPieceOf(const FVector& C)
{
    const double J = 9. * CgNoise(C / 21.) + 4. * CgNoise(C / 8.);
    if (C.Z > 243.) return 1;
    if (C.X + J > 252. && C.Z < 116.) return 2;
    if (C.X + J > 128. && C.Z + .4 * J > 137. && C.Z < 182. && FMath::Abs(C.Y) < 104.) return 3;
    if (FMath::Abs(C.Y) > 90. && C.X + J > 8. && C.X + J < 112. && C.Z + J > 74. && C.Z < 240.) return C.Y < 0. ? 4 : 5;
    if (C.X - J < -262. && C.Z + J > 78.) return C.Y < 0. ? 6 : 7;
    if (C.Y > 88. && C.X + J > -225. && C.X + J < -62. && C.Z + J > 128. && C.Z < 238.) return 8;
    return 0;
}

void CgFall(UPrimitiveComponent& C, double MassKg)
{
    C.SetCollisionProfileName(TEXT("BlockAll"));
    C.SetCollisionObjectType(ECC_PhysicsBody);
    C.SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore); C.SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore); C.SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
    C.SetLinearDamping(.05f); C.SetAngularDamping(.35f);
    C.SetSimulatePhysics(true);
    C.SetMassOverrideInKg(NAME_None, float(MassKg), true);
    C.BodyInstance.SetMaxDepenetrationVelocity(250.f);
}
}

bool UPalmCarGrenade::Asked()
{
    static const bool bAsked = [] { int32 V = 0; return FParse::Value(FCommandLine::Get(), TEXT("-PalmCarGrenade="), V) && V != 0; }();
    return bAsked;
}
UPalmCarGrenade* UPalmCarGrenade::In(const UObject* C) { const UWorld* World = C ? C->GetWorld() : nullptr; return World && Asked() ? World->GetSubsystem<UPalmCarGrenade>() : nullptr; }

APalmVehicle* UPalmCarGrenade::GetThrower() const { return His.Get(); }

bool UPalmCarGrenade::Clip()
{
    static const bool bClip = [] { int32 V = 0; return FParse::Value(FCommandLine::Get(), TEXT("-PalmClipHud="), V) && V != 0; }();
    return bClip;
}
void UPalmCarGrenade::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    if (!Asked() || Clip()) return;

    if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineDebugMaterials/M_SimpleUnlitTranslucent.M_SimpleUnlitTranslucent")))
    {
        Clear = UMaterialInstanceDynamic::Create(M, this);
        Clear->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.f, 0.f, 0.f, 0.f));
    }
}

void UPalmCarGrenade::ThrowFree(APalmVehicle& Car)
{
    AGulfCharacter* Hero = Cast<AGulfCharacter>(Car.GetDriverCharacter());
    if (!Hero || Hero->IsDead() || !Car.Rider || Car.IsBoarding() || Car.Kind != EPalmVehicleKind::Car) return;
    if (His.Get() != &Car || Rider.Get() != Car.Rider) { LetGo(); His = &Car; Rider = Car.Rider; }
    if (Asks > 0) return;
    const int32 Left = Hero->GetGrenades() - (bInCycle && !bReleased ? 1 : 0);
    if (Left <= 0) { Hero->Feedback(TEXT("No grenades"), 1.6f); return; }
    const APalmVehicle* T = InReach(Car);
    if (!bPosing) bLensHis = false;
    ++Asks;
    Hold(); WindowDown(Car);
    UE_LOG(LogTemp, Display, TEXT("PALM_NADE asked n=%d gap=%.0f t=%.2f left=%d"), Thrown + Asks, T ? FVector::Dist(T->GetActorLocation(), Car.GetActorLocation()) : -1., GetWorld()->GetTimeSeconds(), Left);
}
APalmVehicle* UPalmCarGrenade::InReach(const APalmVehicle& Car) const
{
    const FVector At = Car.GetActorLocation(), Fwd = Car.GetActorForwardVector().GetSafeNormal2D();
    APalmVehicle* Best = nullptr;
    double Least = CgReach;
    for (TActorIterator<APalmVehicle> It(GetWorld()); It; ++It)
    {
        if (*It == &Car || It->ModelId != TEXT("SwatTruck") || It->IsHidden() || It->Driver) continue;
        const FVector To = It->GetActorLocation() - At;
        const double D = To.Size2D();
        if (D >= Least || FVector::DotProduct(To, Fwd) > -.5 * D) continue;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(PalmNadeSight), false, &Car);
        Q.AddIgnoredActor(*It);
        FHitResult Hit;
        if (GetWorld()->LineTraceSingleByObjectType(Hit, At + FVector(0., 0., 130.), It->GetActorLocation() + FVector(0., 0., 130.), FCollisionObjectQueryParams(ECC_WorldStatic), Q)) continue;
        Best = *It; Least = D;
    }
    return Best;
}
void UPalmCarGrenade::WindowDown(APalmVehicle& Car)
{
    UStaticMeshComponent* D = Car.LeftDoor;
    if (!D || !Clear) return;
    for (int32 I = 0; I < D->GetNumMaterials(); ++I)
        if (UMaterialInterface* M = D->GetMaterial(I); M && M != Clear && IsTranslucentBlendMode(M->GetBlendMode())) D->SetMaterial(I, Clear);
}
void UPalmCarGrenade::LetGo()
{
    if (UStaticMeshComponent* G = InHand.Get(); G && bInCycle && !bReleased) Away(G);
    InHand = nullptr; Rider = nullptr;
    Asks = 0; Lean = Cycle = After = LensHold = 0.f;
    bPosing = bInCycle = bReleased = bSecond = bLensHis = false;
}
void UPalmCarGrenade::Away(UStaticMeshComponent* G)
{
    TArray<USceneComponent*> Kids;
    G->GetChildrenComponents(true, Kids);
    for (USceneComponent* C : Kids) C->DestroyComponent();
    G->DestroyComponent();
}
bool UPalmCarGrenade::SeatedHead(const APalmVehicle& Car, FVector& Out)
{
    const UPalmCarGrenade* S = In(&Car);
    if (!S || Clip() || !S->bPosing || S->His.Get() != &Car) return false;
    Out = S->SeatHead;
    return true;
}

void UPalmCarGrenade::Throw(APalmVehicle& Car)
{
    if (!Clip()) { ThrowFree(Car); return; }
    if (!Car.Driver || !Car.Rider || Thrown + Asks >= 2) return;
    if (!His.IsValid())
    {
        double Best = FMath::Square(9000.);
        for (TActorIterator<APalmVehicle> It(GetWorld()); It; ++It)
        {
            const double D = FVector::DistSquared(It->GetActorLocation(), Car.GetActorLocation());
            if (*It != &Car && It->ModelId == TEXT("SwatTruck") && !It->IsHidden() && D < Best) { Best = D; Truck = *It; }
        }
        if (!Truck.IsValid()) { UE_LOG(LogTemp, Warning, TEXT("PALM_NADE no truck")); return; }
        His = &Car; Rider = Car.Rider;
        Prepare(*Truck);
    }
    ++Asks;
    UE_LOG(LogTemp, Display, TEXT("PALM_NADE asked n=%d gap=%.0f t=%.2f"), Thrown + Asks, FVector::Dist(Truck->GetActorLocation(), Car.GetActorLocation()), GetWorld()->GetTimeSeconds());
}

void UPalmCarGrenade::Lens(const APalmVehicle& Car, FMinimalViewInfo& Out, bool bOwn)
{
    UPalmCarGrenade* S = In(&Car);
    if (!S || S->His.Get() != &Car || (Clip() && !S->Truck.IsValid())) return;
    const double Now = Car.GetWorld()->GetTimeSeconds();
    const float Step = S->LensAt < 0. ? 0.f : FMath::Clamp(float(Now - S->LensAt), 0.f, .1f);
    if (!Clip() && Now - S->LensAt > .5) S->LensIn = 0.f;
    S->LensAt = Now;
    if (!Clip())
    {

        if (bOwn) S->bLensHis = true;
        const bool bOut = S->LensHold > 0.f && !S->bLensHis;
        S->LensIn = FMath::Clamp(S->LensIn + (bOut ? Step / .75f : -Step / (S->bLensHis ? .35f : .8f)), 0.f, 1.f);
        if (S->LensIn <= 0.f) { S->LensLen = 1.; return; }
    }
    else
    S->LensIn = FMath::Min(1.f, S->LensIn + Step / .75f);
    if (Clip() && S->SinceDeath > 1.1f) S->LensWide = FMath::Min(1.f, S->LensWide + Step / 1.9f);
    const double W = CgEase(S->LensIn), Far = CgEase(S->LensWide);
    const FQuat Yaw(FVector::ZAxisVector, FMath::DegreesToRadians(double(Car.GetActorRotation().Yaw)));
    const FVector O = Car.ModelRoot ? Car.ModelRoot->GetComponentLocation() : Car.GetActorLocation();

    const FVector Window = O + Yaw.RotateVector(FVector(-8., -100., 128.));
    FVector At = O + Yaw.RotateVector(FMath::Lerp(FVector(205., -262., 148.), FVector(470., -150., 205.), Far));
    FCollisionQueryParams Q(SCENE_QUERY_STAT(PalmNadeLens), false, &Car);
    if (S->Truck.IsValid()) Q.AddIgnoredActor(S->Truck.Get()); if (S->Holder.IsValid()) Q.AddIgnoredActor(S->Holder.Get());
    FHitResult Hit;
    double Len = 1.;
    if (Car.GetWorld()->SweepSingleByObjectType(Hit, Window, At, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(16.f), Q) && !Hit.bStartPenetrating) Len = FMath::Max(.45, double(Hit.Time));
    S->LensLen = Len < S->LensLen ? Len : FMath::Min(Len, S->LensLen + 1.2 * Step);
    At = FMath::Lerp(Window, At, S->LensLen);
    FVector Look = S->Truck.IsValid() ? S->Truck->GetActorLocation() + FVector(0., 0., 40.) : FVector::ZeroVector;
    if (!Clip())
    {
        const FVector To = S->bAtTruck && S->Truck.IsValid() ? Yaw.UnrotateVector(Look - O) : FVector(-1200., -60., 60.);
        S->LensLook = S->LensIn < .1f ? To : FMath::VInterpTo(S->LensLook, To, Step, 5.f);
        Look = O + Yaw.RotateVector(S->LensLook);
    }
    const FVector Him = (Window - At).GetSafeNormal(), It = (Look - At).GetSafeNormal();
    const FVector Dir = FMath::Lerp(Him, It, FMath::Lerp(.52, .74, Far)).GetSafeNormal();
    Out.Location = FMath::Lerp(Out.Location, At, W);
    Out.Rotation = FQuat::Slerp(Out.Rotation.Quaternion(), Dir.ToOrientationQuat(), W).Rotator();
}

void UPalmCarGrenade::Pose(APalmVehicle& Car, float Dt)
{
    UPoseableMeshComponent* R = Rider.Get();
    if (!R || R != Car.Rider) { bPosing = false; return; }
    const bool bFree = !Clip();
    if (!bPosing)
    {
        if (Asks == 0) return;
        bPosing = true; FreeCoil = -9.f;
        Base = TArray<FTransform>(R->BoneSpaceTransforms); BaseAt = R->GetRelativeLocation();
        const FTransform L = R->GetRelativeTransform();
        WheelHand = L.TransformPosition(R->GetBoneTransformByName(TEXT("hand_r"), EBoneSpaces::ComponentSpace).GetLocation());
        RestHand = L.TransformPosition(R->GetBoneTransformByName(TEXT("hand_l"), EBoneSpaces::ComponentSpace).GetLocation());
        SeatHead = L.TransformPosition(R->GetBoneTransformByName(TEXT("head"), EBoneSpaces::ComponentSpace).GetLocation());
    }

    const bool bOut = Asks > 0 || bInCycle || After > 0.f;
    if (!bInCycle && Asks == 0) After -= Dt;
    Lean = FMath::Clamp(Lean + (bOut ? Dt / .36f : -Dt / .42f), 0.f, 1.f);
    if (!bInCycle && Asks > 0 && Lean > .55f)
    {
        bInCycle = true; bReleased = false; bSecond = Thrown > 0; Cycle = 0.f; --Asks;
        if (bFree)
        {
            APalmVehicle* T = InReach(Car);
            bAtTruck = T != nullptr;
            if (T && T != Truck.Get()) { Truck = T; OnTruck = 0; Hull = nullptr; SinceBurst = SinceDeath = -1.f; }
            if (T && Pieces.Num() == 0) Prepare(*T);
        }
        UStaticMesh* Mesh = PalmAction::EquipmentMesh(TEXT("W_grenade"));
        UStaticMeshComponent* G = NewObject<UStaticMeshComponent>(Holder.Get(), NAME_None, RF_Transient);
        G->SetMobility(EComponentMobility::Movable);
        G->SetStaticMesh(Mesh);
        G->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        G->SetCanEverAffectNavigation(false);
        G->RegisterComponent();
        G->AttachToComponent(R, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("hand_l"));
        G->SetRelativeLocation(FVector(9., -3., -1.));
        G->SetWorldScale3D(FVector(1.45));

        UStaticMeshComponent* Dot = NewObject<UStaticMeshComponent>(Holder.Get(), NAME_None, RF_Transient);
        Dot->SetMobility(EComponentMobility::Movable);
        Dot->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
        Dot->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Dot->SetCastShadow(false);
        Dot->RegisterComponent();
        Dot->AttachToComponent(G, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
        Dot->SetRelativeLocation(FVector(0., 0., 6.5));
        Dot->SetWorldScale3D(FVector(.032));
        if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/HotelNew/M_LB_Spark.M_LB_Spark")))
        {
            UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(M, this);
            D->SetVectorParameterValue(TEXT("Glow"), FLinearColor(16.f, 4.2f, .8f));
            Dot->SetMaterial(0, D);
        }
        InHand = G;
    }
    const float W = CgEase(Lean);
    float Swing = 0.f;
    if (bInCycle)
    {
        Cycle += Dt;
        Swing = CgEase((Cycle - CgSwing0) / (CgSwing1 - CgSwing0));
        if (Cycle > CgSwing1) Swing = 1.f;
    }
    const int32 Head = R->GetBoneIndex(TEXT("head"));
    const FVector HeadScale = R->BoneSpaceTransforms.IsValidIndex(Head) ? R->BoneSpaceTransforms[Head].GetScale3D() : FVector::OneVector;
    for (int32 I = 0; I < Base.Num() && I < R->BoneSpaceTransforms.Num(); ++I) R->BoneSpaceTransforms[I] = Base[I];
    if (R->BoneSpaceTransforms.IsValidIndex(Head)) R->BoneSpaceTransforms[Head].SetScale3D(HeadScale);

    R->SetRelativeLocation(BaseAt + (bFree ? FVector::ZeroVector : FVector(-4., -4., 9.)) * double(W));
    R->MarkRefreshTransformDirty();

    const FVector X = FVector::XAxisVector, Y = FVector::YAxisVector, Z = FVector::ZAxisVector;
    auto Deg = [](double D) { return FMath::DegreesToRadians(D); };
    if (bFree) FreeCoil = FMath::FInterpTo(FreeCoil, bInCycle ? -9.f + 23.f * Swing : After > 0.f || Asks == 0 ? 14.f : -9.f, Dt, 16.f);
    const double Coil = W * (bFree ? double(FreeCoil) : bInCycle ? -14. + 44. * Swing : 14.), Bump = W * 1.6 * CgNoise(FVector(GetWorld()->GetTimeSeconds() * 5., 3.3, 0.));
    if (bFree)
    {
        CgTurn(*R, TEXT("spine_01"), FQuat(Y, Deg(-W * 2. + Bump)) * FQuat(X, Deg(-W * 3.)) * FQuat(Z, Deg(-W * 2.)));
        CgTurn(*R, TEXT("spine_02"), FQuat(Y, Deg(W * 6.)) * FQuat(Z, Deg(W * 4. - .4 * Coil)));
        CgTurn(*R, TEXT("spine_03"), FQuat(Y, Deg(W * 8.)) * FQuat(Z, Deg(-W * 5. - .6 * Coil)));
        CgTurn(*R, TEXT("neck_01"), FQuat(Y, Deg(-W * 20.)) * FQuat(Z, Deg(-W * 29.)));
        CgTurn(*R, TEXT("head"), FQuat(Z, Deg(-W * 38.)));
        CgTurn(*R, TEXT("clavicle_l"), FQuat(Y, Deg(-W * 16.)) * FQuat(Z, Deg(W * 3.)));
    }
    else
    {
    CgTurn(*R, TEXT("spine_01"), FQuat(Y, Deg(W * 24. + Bump)) * FQuat(X, Deg(-W * 24.)) * FQuat(Z, Deg(-W * 16.)));
    CgTurn(*R, TEXT("spine_02"), FQuat(Y, Deg(W * 12.)) * FQuat(Z, Deg(-W * 20. - .4 * Coil)));
    CgTurn(*R, TEXT("spine_03"), FQuat(Z, Deg(-W * 22. - .6 * Coil)));
    CgTurn(*R, TEXT("neck_01"), FQuat(Z, Deg(-W * 22.)));
    CgTurn(*R, TEXT("head"), FQuat(Y, Deg(-W * 22.)) * FQuat(Z, Deg(-W * 30.)));
    const FVector Reach = R->GetRelativeTransform().InverseTransformVector(FVector(0., -23., 8.) * double(W));
    for (FName Joint : { FName(TEXT("spine_01")), FName(TEXT("spine_02")) })
    {
        FTransform Spine = R->GetBoneTransformByName(Joint, EBoneSpaces::ComponentSpace);
        Spine.AddToTranslation(.5 * Reach);
        R->SetBoneTransformByName(Joint, Spine, EBoneSpaces::ComponentSpace);
    }
    }
    CgLimb(*R, TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), WheelHand, FVector(-.4, 1., -.4));
    const FTransform L = R->GetRelativeTransform();
    const FVector Shoulder = L.TransformPosition(R->GetBoneTransformByName(TEXT("upperarm_l"), EBoneSpaces::ComponentSpace).GetLocation());

    static const FVector ClipWay[] = { FVector(32., -16., -26.), FVector(38., -26., 4.), FVector(16., -30., 42.), FVector(-26., -30., 44.), FVector(-50., -22., 6.) };
    static const FVector OpenWay[] = { FVector(24., -36., 12.), FVector(32., -36., 22.), FVector(16., -35., 37.), FVector(-5., -37., 30.), FVector(-9., -40., 15.) };
    const FVector* Way = bFree ? OpenWay : ClipWay;
    const double At = !bInCycle ? 0. : Cycle < CgSwing0 ? CgEase(Cycle / CgSwing0) : Cycle < CgSwing1 ? 1. + 3. * (Cycle - CgSwing0) / (CgSwing1 - CgSwing0) : 4. * (1. - CgEase((Cycle - CgSwing1 - .05f) / (CgCycle - CgSwing1)));
    const int32 K = FMath::Clamp(int32(At), 0, 3);
    const double F = At - K;
    const FVector& P0 = Way[FMath::Max(0, K - 1)]; const FVector& P1 = Way[K]; const FVector& P2 = Way[K + 1]; const FVector& P3 = Way[FMath::Min(4, K + 2)];
    FVector Hand = .5 * ((2. * P1) + (P2 - P0) * F + (2. * P0 - 5. * P1 + 4. * P2 - P3) * F * F + (3. * P1 - P0 - 3. * P2 + P3) * F * F * F);
    if (bFree && bInCycle && Cycle > CgSwing1) Hand = FMath::Lerp(Way[4], Way[0], double(CgEase((Cycle - CgSwing1) / (CgCycle - CgSwing1))));
    const FVector HandAt = FMath::Lerp(RestHand, Shoulder + Hand, double(W)) + FVector(0., 0., bFree ? 9. * FMath::Sin(UE_PI * double(W)) : 0.);
    CgLimb(*R, TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), HandAt, bFree ? FVector(.5, -.6, .6) : FVector(-.25, -1., -.35));
    R->RefreshBoneTransforms();
    if (bInCycle && !bReleased && Cycle >= CgRelease) { bReleased = true; Release(Car); }
    if (bInCycle && Cycle >= CgCycle) { bInCycle = false; After = bFree ? .15f : bSecond ? .30f : .8f; }
    if (Lean <= 0.f && !bOut)
    {
        for (int32 I = 0; I < Base.Num() && I < R->BoneSpaceTransforms.Num(); ++I) R->BoneSpaceTransforms[I] = Base[I];
        if (R->BoneSpaceTransforms.IsValidIndex(Head)) R->BoneSpaceTransforms[Head].SetScale3D(HeadScale);
        R->SetRelativeLocation(BaseAt); R->MarkRefreshTransformDirty(); R->RefreshBoneTransforms();
        bPosing = false;
    }
}
void UPalmCarGrenade::Release(APalmVehicle& Car)
{
    UStaticMeshComponent* G = InHand.Get();
    if (!G) return;
    ++Thrown;
    if (!Clip())
    {
        AGulfCharacter* Hero = Cast<AGulfCharacter>(Car.GetDriverCharacter());
        if (Hero) Hero->GrenadeAtWheel();
        Thrower = Hero;
        if (const APalmVehicle* T = InReach(Car); !T || T != Truck.Get())
        {

            const TArray<AActor*> Own = { &Car };
            if (Hero) APalmArcadeProjectile::Launch(Hero, G->GetComponentLocation(), Car.GetActorForwardVector().GetSafeNormal2D() * -1. + Car.Road.Velocity / 1250., true, &Own);
            for (TActorIterator<APalmArcadeProjectile> P(GetWorld()); P; ++P) Car.Hull->IgnoreActorWhenMoving(*P, true);
            Away(G);
            UE_LOG(LogTemp, Display, TEXT("PALM_NADE thrown n=%d back on the road left=%d t=%.2f"), Thrown, Hero ? Hero->GetGrenades() : -1, GetWorld()->GetTimeSeconds());
            return;
        }
        bSecond = OnTruck++ > 0;
    }
    G->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
    FFlight F;
    F.Part = G; F.From = F.Last = G->GetComponentLocation(); F.bKills = bSecond;
    F.Fly = bSecond ? .72f : .66f; F.Fuse = bSecond ? 0.f : .20f;
    F.High = bSecond ? 95. : 80.;
    if (!Clip())
    {
        F.Fly = FMath::Clamp(float(FVector::Dist(Truck->GetActorLocation(), F.From)) / 1700.f, .6f, 1.4f);
        F.High = FMath::Max(80., 135. * FMath::Square(double(F.Fly)));
    }
    F.Spin = FVector(620., 240., 130.);
    Flights.Add(F);
    UE_LOG(LogTemp, Display, TEXT("PALM_NADE thrown n=%d gap=%.0f t=%.2f"), Thrown, Truck.IsValid() ? FVector::Dist(Truck->GetActorLocation(), Car.GetActorLocation()) : -1., GetWorld()->GetTimeSeconds());
}

void UPalmCarGrenade::Burst(const FVector& At, FName Effect, bool bNearTruck)
{
    UWorld* World = GetWorld();
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(World, 0);
    if (auto* Fx = World->SpawnActor<APalmBlastFxActor>(At, FRotator::ZeroRotator, Params))
    {
        Fx->CameraAway = Camera ? float(FVector::Dist(Camera->GetCameraLocation(), At)) : -1.f;
        Fx->Begin(Effect, { Effect }, 14.f, nullptr, FVector::ForwardVector, 60.f);
        if (Hull.IsValid()) Fx->AttachToComponent(Hull.Get(), FAttachmentTransformRules::KeepWorldTransform);
        if (!Clip() && Effect != TEXT("TruckFire"))
        {
            PalmAction::Sound(Fx, TEXT("explosion_big"), .8f);
            if (auto* Population = APalmPopulation::Find(World)) Population->BroadcastAlarm(At);
        }
    }
    if (bNearTruck && Truck.IsValid())
    {
        TArray<AActor*> Not;
        if (His.IsValid()) { Not.Add(His.Get()); if (ACharacter* C = His->GetDriverCharacter()) Not.Add(C); }
        PalmAction::BlastDamage(World, At, Not, His.Get(), nullptr);
    }
}
UStaticMeshComponent* UPalmCarGrenade::Loose(UStaticMesh* Mesh, const FTransform& At, UStaticMeshComponent* Look, double MassKg)
{
    UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Holder.Get(), NAME_None, RF_Transient);
    C->SetMobility(EComponentMobility::Movable);
    C->SetStaticMesh(Mesh);
    if (Look) for (int32 S = 0; S < Look->GetNumMaterials(); ++S) C->SetMaterial(S, Look->GetMaterial(S));
    if (Soot) C->SetOverlayMaterial(Soot);
    C->SetEvaluateWorldPositionOffset(false);
    C->SetWorldTransform(At);
    C->SetCanEverAffectNavigation(false);
    C->RegisterComponent();
    if (MassKg > 0.) CgFall(*C, MassKg);
    else C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    return C;
}
void UPalmCarGrenade::Hold()
{
    if (Holder.IsValid()) return;
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    AActor* H = GetWorld()->SpawnActor<AActor>(Params);
    USceneComponent* Root = NewObject<USceneComponent>(H, NAME_None, RF_Transient);
    H->SetRootComponent(Root); Root->RegisterComponent();
    Holder = H;
}
void UPalmCarGrenade::Prepare(APalmVehicle& T)
{
    const double T0 = FPlatformTime::Seconds();
    Hold();
    if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/HotelNew/M_LB_Soot.M_LB_Soot"))) Soot = UMaterialInstanceDynamic::Create(M, this);
    UStaticMesh* Src = T.Body ? T.Body->GetStaticMesh() : nullptr;
    if (!Src || !Src->GetRenderData() || Src->GetRenderData()->LODResources.Num() == 0) return;
    const FStaticMeshLODResources& Lod = Src->GetRenderData()->LODResources[0];
    const FIndexArrayView Index = Lod.IndexBuffer.GetArrayView();
    const auto& Pos = Lod.VertexBuffers.PositionVertexBuffer; const auto& Tan = Lod.VertexBuffers.StaticMeshVertexBuffer; const auto& Col = Lod.VertexBuffers.ColorVertexBuffer;
    const int32 Uvs = FMath::Clamp(int32(Tan.GetNumTexCoords()), 1, 4), Count = 9;

    auto Bent = [](const FVector& P)
    {
        const FVector From = P - FVector(205., -20., 40.);
        const double K = FMath::Square(FMath::Clamp(1. - From.Size() / 250., 0., 1.));
        return P + From.GetSafeNormal() * (52. * K) + FVector(0., 0., 26. * K) + FVector(CgNoise(P / 34.), CgNoise(P / 34. + FVector(9.)), CgNoise(P / 34. + FVector(23.))) * (5. + 30. * K);
    };
    TArray<TArray<int32>> Tris[9];
    for (auto& A : Tris) A.SetNum(Src->GetStaticMaterials().Num());
    for (const FStaticMeshSection& S : Lod.Sections)
        for (uint32 I = 0; I < S.NumTriangles; ++I)
        {
            FVector C = FVector::ZeroVector;
            for (int32 K = 0; K < 3; ++K) C += FVector(Pos.VertexPosition(Index[S.FirstIndex + I * 3 + K])) / 3.;
            const int32 W = CgPieceOf(FVector(-C.X, -C.Y, C.Z));
            for (int32 K = 0; K < 3; ++K) Tris[W][S.MaterialIndex].Add(int32(Index[S.FirstIndex + I * 3 + K]));
        }
    for (int32 W = 0; W < Count; ++W)
    {
        FMeshDescription MD;
        FStaticMeshAttributes At(MD);
        At.Register();
        At.GetVertexInstanceUVs().SetNumChannels(Uvs);
        auto Ps = At.GetVertexPositions(); auto Nor = At.GetVertexInstanceNormals(); auto Tn = At.GetVertexInstanceTangents(); auto Sg = At.GetVertexInstanceBinormalSigns(); auto Cl = At.GetVertexInstanceColors(); auto Tx = At.GetVertexInstanceUVs();
        UStaticMesh* Mesh = NewObject<UStaticMesh>(this, NAME_None, RF_Transient);
        FBox Box(ForceInit);
        for (int32 Slot = 0; Slot < Tris[W].Num(); ++Slot)
        {
            const FName Name(*FString::Printf(TEXT("S%d"), Slot));
            const FStaticMaterial& Own = Src->GetStaticMaterials()[Slot];
            Mesh->GetStaticMaterials().Add_GetRef(FStaticMaterial(Own.MaterialInterface, Name)).UVChannelData = Own.UVChannelData;      // the packaged game does not measure it
            const TArray<int32>& Tri = Tris[W][Slot];
            if (Tri.Num() == 0) continue;
            const FPolygonGroupID Group = MD.CreatePolygonGroup();
            At.GetPolygonGroupMaterialSlotNames()[Group] = Name;

            for (int32 Face = 0; Face < 2; ++Face)
            {
                TMap<int32, FVertexInstanceID> Made;
                for (int32 I = 0; I + 2 < Tri.Num(); I += 3)
                {
                    FVertexInstanceID V[3];
                    if (Tri[I] == Tri[I + 1] || Tri[I + 1] == Tri[I + 2] || Tri[I + 2] == Tri[I]) continue;
                    for (int32 K = 0; K < 3; ++K)
                    {
                        const int32 Id = Tri[I + (Face ? 2 - K : K)];
                        if (const FVertexInstanceID* Had = Made.Find(Id)) { V[K] = *Had; continue; }
                        const FVector N(FVector3f(Tan.VertexTangentZ(Id)));
                        const FVector P(Pos.VertexPosition(Id)), Q = Bent(FVector(-P.X, -P.Y, P.Z));
                        const FVector R = FVector(-Q.X, -Q.Y, Q.Z) - (Face ? N * 2.5 : FVector::ZeroVector);
                        const FVertexID Vx = MD.CreateVertex();
                        Ps[Vx] = FVector3f(R);
                        Box += R;
                        const FVertexInstanceID In = MD.CreateVertexInstance(Vx);
                        Nor[In] = FVector3f(Face ? -N : N); Tn[In] = FVector3f(FVector3f(Tan.VertexTangentX(Id))); Sg[In] = Tan.VertexTangentZ(Id).W < 0.f ? -1.f : 1.f;
                        Cl[In] = Col.GetNumVertices() == Pos.GetNumVertices() ? FVector4f(FLinearColor(Col.VertexColor(Id))) : FVector4f(1.f, 1.f, 1.f, 1.f);
                        for (int32 U = 0; U < Uvs; ++U) Tx.Set(In, U, Tan.GetVertexUV(Id, U));
                        Made.Add(Id, In);
                        V[K] = In;
                    }
                    MD.CreateTriangle(Group, TArrayView<const FVertexInstanceID>(V, 3));
                }
            }
        }
        if (!Box.IsValid) { Pieces.Add(nullptr); PieceMiddle.Add(FVector::ZeroVector); continue; }
        UStaticMesh::FBuildMeshDescriptionsParams Build;
        Build.bMarkPackageDirty = false; Build.bCommitMeshDescription = false; Build.bFastBuild = true; Build.bBuildSimpleCollision = false;
        UStaticMesh::FBuildMeshDescriptionsLODParams L;
        L.bUseFullPrecisionUVs = true;
        Build.PerLODOverrides.Add(L);
        Mesh->BuildFromMeshDescriptions({ &MD }, Build);
        UBodySetup* Body = Mesh->GetBodySetup();
        if (!Body) { Mesh->CreateBodySetup(); Body = Mesh->GetBodySetup(); }
        Body->CollisionTraceFlag = CTF_UseSimpleAsComplex; Body->bNeverNeedsCookedCollisionData = true;
        Body->AggGeom.EmptyElements();
        const FVector E = Box.GetSize();
        FKBoxElem Elem(FMath::Max(8., E.X * .92), FMath::Max(8., E.Y * .92), FMath::Max(8., E.Z * (W == 0 ? .86 : .9)));
        Elem.Center = Box.GetCenter();
        Body->AggGeom.BoxElems.Add(Elem);
        Body->bCreatedPhysicsMeshes = true;
        Pieces.Add(Mesh); PieceMiddle.Add(Box.GetCenter());
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_NADE truck read pieces=%d soot=%d ms=%.0f"), Pieces.Num(), Soot ? 1 : 0, (FPlatformTime::Seconds() - T0) * 1000.);
}
void UPalmCarGrenade::BlowUp()
{
    APalmVehicle* T = Truck.Get();
    if (!T || !T->Body || Pieces.Num() == 0 || !Pieces[0] || Hull.IsValid()) return;
    FRandomStream Rng(4711);
    const FTransform At = T->Body->GetComponentTransform();
    const FQuat Q = T->GetActorQuat();
    const FVector V = T->Road.Velocity;
    UStaticMeshComponent* H = Loose(Pieces[0], At, T->Body, 5200.);
    Hull = H;
    H->SetPhysicsLinearVelocity(V * .7 + FVector(0., 0., 590.));
    H->SetPhysicsAngularVelocityInRadians(Q.RotateVector(FVector(-1.55, -1.05, .35)));

    const double Kg[9] = { 0., 40., 90., 60., 80., 80., 70., 70., 60. };
    const FVector Out[9] = { FVector::ZeroVector, FVector(-60., 40., 1050.), FVector(420., -160., 420.), FVector(160., 120., 1150.), FVector(120., -760., 520.), FVector(60., 720., 560.), FVector(-520., -240., 360.), FVector(-480., 300., 420.), FVector(-160., 620., 460.) };
    for (int32 W = 1; W < Pieces.Num(); ++W)
    {
        if (!Pieces[W]) continue;
        UStaticMeshComponent* C = Loose(Pieces[W], At, T->Body, Kg[W]);
        C->SetPhysicsLinearVelocity(V * .7 + Q.RotateVector(Out[W]) * double(Rng.FRandRange(.85f, 1.15f)));
        C->SetPhysicsAngularVelocityInRadians(FVector(Rng.VRand()) * double(Rng.FRandRange(4.f, 9.f)));
    }

    for (int32 I = 0; I < T->Parts.Num(); ++I)
    {
        UStaticMeshComponent* P = T->Parts[I];
        if (!P || !P->GetStaticMesh() || !T->PartNames.IsValidIndex(I) || !T->PartNames[I].ToString().Contains(TEXT("Wheel"))) continue;
        const FString N = T->PartNames[I].ToString();
        const bool bFront = N.EndsWith(TEXT("FL"));
        UStaticMeshComponent* C = Loose(P->GetStaticMesh(), P->GetComponentTransform(), P, 0.);
        if (!bFront && !N.EndsWith(TEXT("RR"))) { C->AttachToComponent(H, FAttachmentTransformRules::KeepWorldTransform); continue; }

        // An unseen ball does the falling and the wheel rides on it. Do not copy the wheel's mesh to give it a ball of its own:
        // duplicating a cooked mesh is a fatal error in a packaged game (its NavCollision then counts as not cooked).
        USphereComponent* Ball = NewObject<USphereComponent>(Holder.Get(), NAME_None, RF_Transient);
        Ball->InitSphereRadius(52.f);
        Ball->SetWorldLocation(P->GetComponentTransform().TransformPosition(P->GetStaticMesh()->GetBounds().Origin));
        Ball->SetCanEverAffectNavigation(false);
        Ball->RegisterComponent();
        CgFall(*Ball, 85.);
        C->AttachToComponent(Ball, FAttachmentTransformRules::KeepWorldTransform);
        Ball->SetPhysicsLinearVelocity(V * .9 + Q.RotateVector(bFront ? FVector(520., -330., 640.) : FVector(-160., 420., 430.)));
        Ball->SetPhysicsAngularVelocityInRadians(Q.RotateVector(FVector(0., 14., 2.)));
    }

    T->Road.Velocity = FVector::ZeroVector;
    T->SetActorHiddenInGame(true);
    T->SetActorEnableCollision(false);
    T->SetActorTickEnabled(false);
    TArray<AActor*> Riding;
    T->GetAttachedActors(Riding, true, true);
    for (AActor* A : Riding) A->SetActorHiddenInGame(true);
    TInlineComponentArray<USceneComponent*> All(T);
    for (USceneComponent* C : All) C->SetHiddenInGame(true);
    SinceDeath = 0.f;
    if (Soot) Soot->SetScalarParameterValue(TEXT("Level"), 1.f);
    const FVector Mid = T->GetActorLocation();
    Burst(Mid + Q.RotateVector(FVector(150., 0., 10.)), TEXT("TruckBurst"), false);
    Burst(Mid + Q.RotateVector(FVector(20., 0., 60.)), TEXT("TruckFire"), false);
    if (UPalmCarWreck* W = UPalmCarWreck::In(this)) W->Shake(.95f);
    if (!Clip())
    {

        T->bPatrolUnit = T->bResponding = false;
        LensHold = .9f;
        if (AGulfCharacter* Hero = Thrower.Get())
        {
            const int32 Was = Hero->GetWantedLevel();
            Hero->ReportCrime(55.f);
            UE_LOG(LogTemp, Display, TEXT("PALM_NADE stars %d>%d"), Was, Hero->GetWantedLevel());
        }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_NADE truck blown up at=(%.0f,%.0f,%.0f) gap=%.0f t=%.2f"), Mid.X, Mid.Y, Mid.Z, His.IsValid() ? FVector::Dist(Mid, His->GetActorLocation()) : -1., GetWorld()->GetTimeSeconds());
}
void UPalmCarGrenade::Tick(float Dt)
{

    if (Asked() && !Clip() && Pieces.Num() == 0 && Dt > 0.f && Looked < 120 && GFrameCounter % 15 == 0)
    {
        ++Looked;
        for (TActorIterator<APalmVehicle> It(GetWorld()); It; ++It) if (It->ModelId == TEXT("SwatTruck") && It->Body && It->Body->GetStaticMesh()) { Looked = 120; Prepare(**It); break; }
    }
    APalmVehicle* Car = His.Get();
    if (!Car || Dt <= 0.f) return;
    if (!Clip())
    {
        if ((bPosing || Asks > 0) && (!Car->Driver || Car->IsBoarding() || !Rider.IsValid() || Rider.Get() != Car->Rider)) LetGo();
        LensHold = Asks > 0 || bInCycle || Flights.Num() > 0 ? FMath::Max(LensHold, .3f) : FMath::Max(0.f, LensHold - Dt);
    }
    if (bPosing || Asks > 0) Pose(*Car, Dt);
    APalmVehicle* T = Truck.Get();
    for (int32 I = Flights.Num() - 1; I >= 0; --I)
    {
        FFlight& F = Flights[I];
        UStaticMeshComponent* G = F.Part.Get();
        if (!G || !T) { Flights.RemoveAt(I); continue; }
        F.Age += Dt;
        if (F.Age < F.Fly || F.Aim.IsZero())
        {
            const FVector Ground = T->ModelRoot->GetComponentLocation();
            F.Aim = Ground + T->GetActorQuat().RotateVector(F.bKills ? FVector(235., -25., 34.) : FVector(330., -215., 8.));
        }
        const double S = FMath::Min(1., double(F.Age / F.Fly));
        FVector P = FMath::Lerp(F.From, F.Aim, S) + FVector(0., 0., 4. * F.High * S * (1. - S));
        if (F.Age > F.Fly)
        {
            const double B = double((F.Age - F.Fly) / FMath::Max(.01f, F.Fuse));
            P = F.Aim + T->GetActorForwardVector() * (60. * B) + FVector(0., 0., 60. * B * (1. - B));
        }
        G->SetWorldLocation(P);
        G->AddWorldRotation(FRotator(F.Spin.X * Dt, F.Spin.Y * Dt, F.Spin.Z * Dt));
        if (F.Age < F.Fly + F.Fuse) continue;
        const bool bKills = F.bKills && (Clip() || !Hull.IsValid());
        TArray<USceneComponent*> Kids;
        G->GetChildrenComponents(true, Kids);
        for (USceneComponent* C : Kids) C->DestroyComponent();
        G->DestroyComponent();
        Flights.RemoveAt(I);
        UPalmHotelLobby::Grenade(this, P);
        if (bKills) { BlowUp(); continue; }
        SinceBurst = 0.f;
        Burst(P, TEXT("GrenadeBurst"), true);
        if (UPalmCarWreck* W = UPalmCarWreck::In(this)) W->Shake(.5f);
        UE_LOG(LogTemp, Display, TEXT("PALM_NADE burst beside gap=%.0f t=%.2f"), FVector::Dist(T->GetActorLocation(), Car->GetActorLocation()), GetWorld()->GetTimeSeconds());
    }
    if (!T) return;

    if (SinceDeath < 0.f && (Clip() ? Thrown > 0 : SinceBurst >= 0.f && SinceBurst < 4.f))
    {
        if (SinceBurst >= 0.f) SinceBurst += Dt;
        const double Most = SinceBurst >= 0.f ? 640. : 980., Pace = T->Road.Velocity.Size2D();
        if (Pace > Most) T->Road.Velocity *= FMath::Max(Most / Pace, 1. - (SinceBurst >= 0.f ? 2.6 : 1.2) * Dt);
    }
    if (SinceDeath >= 0.f)
    {
        SinceDeath += Dt;
        if (UStaticMeshComponent* H = Hull.Get()) T->SetActorLocation(H->Bounds.Origin, false, nullptr, ETeleportType::TeleportPhysics);
    }
}
