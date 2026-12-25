#include "PalmMapBeachCrash.h"

#include "PalmCrashFx.h"
#include "PalmMap.h"
#include "PalmRoadDynamics.h"
#include "Components/BoxComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "CollisionQueryParams.h"
#include "Engine/EngineTypes.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"

namespace
{
int32 GCrOn = 1;
FAutoConsoleVariableRef CVarCrOn(TEXT("palm.Map.CarCrash"), GCrOn,
    TEXT("BEACH CR, on a map whose record has bCarCrash: 1 = a crash takes 3 to 5 frames, turns the car round the point struck and is shown by the camera; 0 = the base's one-step answer."),
    ECVF_Default);
int32 GCrTrace = 0;
FAutoConsoleVariableRef CVarCrTrace(TEXT("palm.Map.CarCrash.Trace"), GCrTrace,
    TEXT("BEACH CR: 1 = a line PALM_CR step for every step of a blow."), ECVF_Default);

int32 GCrCam = 0;

FAutoConsoleVariableRef CVarCrCam(TEXT("palm.Map.CarCrash.Cam"), GCrCam,
    TEXT("BEACH CR: 1 = after a hard blow the driving camera swings round the car for a moment so that the nose is in the picture; 0 = it stays behind the car."),
    ECVF_Default);

float GCrCamKmh = 40.f, GCrCamSwing = 105.f, GCrCamRise = 5.f, GCrCamPull = .82f, GCrCamIn = .28f, GCrCamHold = .85f, GCrCamOut = .6f;
FAutoConsoleVariableRef CVarCrCamKmh(TEXT("palm.Map.CarCrash.Cam.Kmh"), GCrCamKmh, TEXT("BEACH CR: the pace across the face from which a blow is hard (km/h)."), ECVF_Default);
FAutoConsoleVariableRef CVarCrCamSwing(TEXT("palm.Map.CarCrash.Cam.Swing"), GCrCamSwing, TEXT("BEACH CR: degrees the camera swings round the car."), ECVF_Default);
FAutoConsoleVariableRef CVarCrCamRise(TEXT("palm.Map.CarCrash.Cam.Rise"), GCrCamRise, TEXT("BEACH CR: degrees the camera rises with the swing."), ECVF_Default);
FAutoConsoleVariableRef CVarCrCamPull(TEXT("palm.Map.CarCrash.Cam.Pull"), GCrCamPull, TEXT("BEACH CR: the boom's length at the swing's end, as a share."), ECVF_Default);
FAutoConsoleVariableRef CVarCrCamIn(TEXT("palm.Map.CarCrash.Cam.In"), GCrCamIn, TEXT("BEACH CR: seconds of the swing out."), ECVF_Default);
FAutoConsoleVariableRef CVarCrCamHold(TEXT("palm.Map.CarCrash.Cam.Hold"), GCrCamHold, TEXT("BEACH CR: seconds the nose is held in the picture."), ECVF_Default);
FAutoConsoleVariableRef CVarCrCamOut(TEXT("palm.Map.CarCrash.Cam.Out"), GCrCamOut, TEXT("BEACH CR: seconds of the way back behind the car."), ECVF_Default);

float GCrCamStillKmh = 12.f, GCrCamStillWait = .5f;
FAutoConsoleVariableRef CVarCrCamStillKmh(TEXT("palm.Map.CarCrash.Cam.StillKmh"), GCrCamStillKmh, TEXT("BEACH CR: the swing waits until the car is under this pace (km/h), and a car over it again takes the view back."), ECVF_Default);
FAutoConsoleVariableRef CVarCrCamStillWait(TEXT("palm.Map.CarCrash.Cam.StillWait"), GCrCamStillWait, TEXT("BEACH CR: the swing is dropped when the car is not under that pace this many seconds after the blow."), ECVF_Default);

const float MeetMin = 140.f;

const float Rebound = .07f;

const float GripWall = .22f, GripCar = .24f;

const float GiveLength = .13f, GiveWidth = .14f;

const float PatchSlack = 25.f;

const float Spring = 8.f;
float DentOf(float Into, float Share, const FPalmBeachCrash::FCar& Car)
{
    if (!Car.bDents) return 0.f;
    const float Dose = FMath::Clamp((.5f * FMath::Square(Into * Share * .01f) - 2.5f) / 246.f, 0.f, .96f);
    return Dose * FMath::Clamp(float(Car.Size.X) * .115f, 28.f, 65.f);
}
float GiveOf(float Into, const FPalmBeachCrash::FCar& Car, const FPalmBeachCrash::FCar* Other)
{
    const float Kmh = Into * .036f;
    const float Soft = Spring * FMath::Clamp(Kmh / 15.f, .25f, 1.f);
    if (!Car.bDents) return Soft + FMath::Clamp((Kmh - 15.f) * .25f, 0.f, 12.f);
    if (!Other) return Soft + DentOf(Into, 1.f, Car);
    const float Both = Car.Road->MassKg + Other->Road->MassKg;
    return Soft + DentOf(Into, Other->Road->MassKg / Both, Car) + DentOf(Into, Car.Road->MassKg / Both, *Other);
}

int32 FramesOf(float Into)
{
    return FMath::Clamp(FMath::RoundToInt(3.f + 2.f * (Into * .036f - 30.f) / 55.f), 3, 5);
}

FString ThingName(const FHitResult& Hit)
{
    const AActor* Actor = Hit.GetActor();
    const UPrimitiveComponent* Thing = Hit.GetComponent();
    const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Thing);
    return FString::Printf(TEXT("%s.%s"), Actor ? *Actor->GetName() : TEXT("none"),
        Mesh && Mesh->GetStaticMesh() ? *Mesh->GetStaticMesh()->GetName() : Thing ? *Thing->GetName() : TEXT("none"));
}

void SayStart(const UWorld* World)
{
    static TWeakObjectPtr<const UWorld> Said;
    if (!World || Said.Get() == World) return;
    Said = World;
    UE_LOG(LogTemp, Display, TEXT("PALM_CR start map=%s car_crash=%d state=%d frames=3..5 give=drawn_dent+%.0fcm rebound=%.3f grip_wall=%.2f grip_car=%.2f meet_min_cm_s=%.0f box_gives_length=%.2f width=%.2f cam=%d cam_kmh=%.0f swing=%.0f rise=%.0f pull=%.2f in=%.2f hold=%.2f out=%.2f"),
        *World->GetMapName(), PalmMap::Of(World).bCarCrash ? 1 : 0, GCrOn, Spring, Rebound, GripWall, GripCar, MeetMin, GiveLength, GiveWidth,
        GCrCam, GCrCamKmh, GCrCamSwing, GCrCamRise, GCrCamPull, GCrCamIn, GCrCamHold, GCrCamOut);
}

float Inertia(const FVector& Size)
{
    return FMath::Max(2500.f, float(Size.X * Size.X + Size.Y * Size.Y) / 12.f);
}

struct FPair
{
    FPalmRoadDynamics* A = nullptr;
    FPalmRoadDynamics* B = nullptr;
    FVector Ra = FVector::ZeroVector, Rb = FVector::ZeroVector;
    float Ka = 1.f, Kb = 1.f;

    FVector Relative() const
    {
        FVector V = A->Velocity + FVector(-Ra.Y, Ra.X, 0.) * A->YawRate;
        if (B) V -= B->Velocity + FVector(-Rb.Y, Rb.X, 0.) * B->YawRate;
        V.Z = 0.;
        return V;
    }
    float Closing(const FVector& N) const { return -float(FVector::DotProduct(Relative(), N)); }

    void Push(const FVector& N, float Want, float Grip) const
    {
        if (Want <= 0.f) return;
        const FVector AroundA(-Ra.Y, Ra.X, 0.), AroundB(-Rb.Y, Rb.X, 0.);
        const double InvMa = 1. / A->MassKg, InvIa = InvMa / Ka;
        const double InvMb = B ? 1. / B->MassKg : 0., InvIb = B ? InvMb / Kb : 0.;
        const FVector T(-N.Y, N.X, 0.);
        const auto Effective = [&](const FVector& Dir)
        {
            return 1. / (InvMa + InvMb + FMath::Square(FVector::DotProduct(AroundA, Dir)) * InvIa + FMath::Square(FVector::DotProduct(AroundB, Dir)) * InvIb);
        };
        const double Jn = Want * Effective(N);
        const double Jt = FMath::Clamp(-FVector::DotProduct(Relative(), T) * Effective(T), -Grip * Jn, Grip * Jn);
        const FVector Impulse = Jn * N + Jt * T;
        A->Velocity += Impulse * InvMa;
        A->YawRate = FMath::Clamp(A->YawRate + float(FVector::DotProduct(AroundA, Impulse) * InvIa), -2.5f, 2.5f);
        if (B)
        {
            B->Velocity -= Impulse * InvMb;
            B->YawRate = FMath::Clamp(B->YawRate - float(FVector::DotProduct(AroundB, Impulse) * InvIb), -2.5f, 2.5f);
        }
    }
};

FCollisionQueryParams QueryOf(const FPalmBeachCrash::FCar& Car)
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmCrash), false, Car.Actor);
    if (Car.Driver) Query.AddIgnoredActor(Car.Driver);
    return Query;
}

void FindPatch(const FPalmBeachCrash::FCar& Car, const FPalmBeachCrash::FCar* Other, const FHitResult& Hit, const FVector& N, FPalmRoadDynamics::FCrash& C)
{
    const FTransform Frame = Car.Actor->GetActorTransform();
    const FVector E = Car.Hull->GetUnscaledBoxExtent();
    const FVector L = Frame.InverseTransformPositionNoScale(Hit.ImpactPoint);
    const FVector Nl = Frame.InverseTransformVectorNoScale(N);
    const float AtEnd = FMath::Abs(float(L.X)) / FMath::Max(1.f, float(E.X)), AtFlank = FMath::Abs(float(L.Y)) / FMath::Max(1.f, float(E.Y));
    C.Axis = (AtEnd > .93f && AtFlank > .93f) ? (FMath::Abs(Nl.X) >= FMath::Abs(Nl.Y) ? 0 : 1) : (AtEnd >= AtFlank ? 0 : 1);
    const float Facing = C.Axis == 0 ? float(Nl.X) : float(Nl.Y);
    const float Where = C.Axis == 0 ? float(L.X) : float(L.Y);
    C.Sign = FMath::Abs(Facing) > .2f ? (Facing < 0.f ? 1.f : -1.f) : (Where >= 0.f ? 1.f : -1.f);
    C.Budget = GiveOf(C.Into0, Car, Other);
    const float Depth = C.Sign * float(C.Axis == 0 ? E.X : E.Y);
    const float Span = float(C.Axis == 0 ? E.Y : E.X);

    const float OwnHeight = FMath::Clamp(float(L.Z), float(-E.Z) + 4.f, float(E.Z) - 4.f);
    float Heights[2] = {OwnHeight, OwnHeight};
    int32 Tries = 1;
    if (const UPrimitiveComponent* Thing = Hit.GetComponent())
    {
        const double Middle = Car.Actor->GetActorLocation().Z;
        const double Low = FMath::Max(Middle - E.Z, Thing->Bounds.Origin.Z - Thing->Bounds.BoxExtent.Z);
        const double High = FMath::Min(Middle + E.Z, Thing->Bounds.Origin.Z + Thing->Bounds.BoxExtent.Z);
        if (High - Low > 8.)
        {
            Heights[0] = FMath::Clamp(float((Low + High) * .5 - Middle), float(-E.Z) + 4.f, float(E.Z) - 4.f);
            Tries = 2;
        }
    }
    const FCollisionQueryParams Query = QueryOf(Car);
    const FCollisionResponseParams Answers(Car.Hull->GetCollisionResponseToChannels());
    const ECollisionChannel Channel = Car.Hull->GetCollisionObjectType();
    static const float Places[] = {-.92f, -.62f, -.31f, 0.f, .31f, .62f, .92f};
    double Weight = 0., Sum = 0.;
    float Lo = 1.e9f, Hi = -1.e9f;
    for (int32 Try = 0; Try < Tries && Weight <= 0.; ++Try)
    {
        for (const float Place : Places)
        {
            const float Along = Place * Span;
            const FVector Local = C.Axis == 0 ? FVector(Depth, Along, Heights[Try]) : FVector(Along, Depth, Heights[Try]);
            const FVector World = Frame.TransformPositionNoScale(Local);
            FHitResult Met;
            if (!Car.Actor->GetWorld()->LineTraceSingleByChannel(Met, World + N * 10., World - N * (C.Budget + 6.), Channel, Query, Answers)) continue;
            const float Gap = FMath::Max(0.f, Met.Distance - 10.f);
            const float W = C.Budget + 6.f - Gap;
            if (W <= 0.f) continue;
            Weight += W;
            Sum += W * Along;
            Lo = FMath::Min(Lo, Along);
            Hi = FMath::Max(Hi, Along);
        }
    }
    const float HitAlong = C.Axis == 0 ? float(L.Y) : float(L.X);
    const float Middle = Weight > 0. ? float(Sum / Weight) : FMath::Clamp(HitAlong, -Span, Span);
    C.Lo = Weight > 0. ? Lo - .16f * Span : Middle;
    C.Hi = Weight > 0. ? Hi + .16f * Span : Middle;
    C.Patch = C.Axis == 0 ? FVector2D(Depth, Middle) : FVector2D(Middle, Depth);
}

void EndBlow(const FPalmBeachCrash::FCar& Car, const TCHAR* Why, float BackKmh)
{
    FPalmRoadDynamics::FCrash& C = Car.Road->Crash;
    C.bActive = false;
    const FVector At = Car.Actor->GetActorLocation();
    UE_LOG(LogTemp, Display, TEXT("PALM_CR end id=%s why=%s frames=%llu steps=%d into_kmh=%.1f travel_cm=%.1f of=%.1f box_shorter_cm=(%.1f,%.1f) kmh_now=%.1f back_kmh=%.1f yaw_rate_deg_s=%.1f slaps_kmh=%.1f at=(%.0f,%.0f,%.1f) yaw=%.1f frame=%llu"),
        *Car.Id, Why, (unsigned long long)(GFrameCounter - C.Frame0), C.Steps, C.Into0 * .036f, C.Travel, C.Budget, C.Given.X, C.Given.Y,
        float(Car.Road->Velocity.Size2D()) * .036f, BackKmh, FMath::RadiansToDegrees(Car.Road->YawRate), C.Slaps * .036f, At.X, At.Y, At.Z,
        Car.Actor->GetActorRotation().Yaw, (unsigned long long)GFrameCounter);
}
}

bool FPalmBeachCrash::On(const UWorld* World)
{
    return GCrOn != 0 && World && PalmMap::Of(World).bCarCrash;
}

FPalmBeachCrash::FCam FPalmBeachCrash::Cam(const UWorld* World)
{
    return FCam{GCrCam != 0 && On(World), GCrCamKmh, GCrCamSwing, GCrCamRise, FMath::Clamp(GCrCamPull, .4f, 1.5f),
        FMath::Max(.05f, GCrCamIn), FMath::Max(0.f, GCrCamHold), FMath::Max(.05f, GCrCamOut),
        FMath::Max(0.f, GCrCamStillKmh), FMath::Max(0.f, GCrCamStillWait)};
}

FPalmBeachCrash::EAnswer FPalmBeachCrash::Meet(const FCar& Car, const FCar* Other, const FHitResult& Hit)
{
    UWorld* World = Car.Actor->GetWorld();
    FPalmRoadDynamics::FCrash& C = Car.Road->Crash;
    SayStart(World);
    if (C.bActive)
    {
        C.LastHit = World->GetTimeSeconds();

        const uint32 Met = Hit.GetActor() ? Hit.GetActor()->GetUniqueID() : 0;
        if (Other && Met != C.Thing && !Hit.bStartPenetrating)
        {
            C.Thing = Met;
            C.Other = Met;
            return EAnswer::Next;
        }
        return EAnswer::Going;
    }

    if (Other && Other->Road->Crash.bActive && Other->Road->Crash.Other == Car.Actor->GetUniqueID()) return EAnswer::Theirs;
    const FVector N = Hit.ImpactNormal.GetSafeNormal2D();
    if (N.IsNearlyZero() || Hit.bStartPenetrating) return EAnswer::Base;
    FPair Pair;
    Pair.A = Car.Road;
    Pair.Ra = Hit.ImpactPoint - Car.Actor->GetActorLocation();
    if (Other) { Pair.B = Other->Road; Pair.Rb = Hit.ImpactPoint - Other->Actor->GetActorLocation(); }
    const float Into = Pair.Closing(N);
    if (Into < MeetMin) return EAnswer::Base;

    C.bActive = true;
    C.Frame0 = GFrameCounter;
    C.Steps = 0;
    C.Into0 = Into;
    C.Travel = 0.f;
    C.Slaps = 0.f;
    C.Normal = FVector2D(N.X, N.Y);
    C.Frames = FramesOf(Into);
    C.Thing = Hit.GetActor() ? Hit.GetActor()->GetUniqueID() : 0;
    C.Other = Other ? Other->Actor->GetUniqueID() : 0;
    C.LastHit = World->GetTimeSeconds();
    if (C.Given.IsZero()) C.FullExtent = Car.Hull->GetUnscaledBoxExtent();
    FindPatch(Car, Other, Hit, N, C);

    const FVector Arm = Car.Actor->GetActorTransform().TransformVectorNoScale(FVector(C.Patch.X, C.Patch.Y, 0.));
    C.Lever = float(Arm.X * N.Y - Arm.Y * N.X);
    ++C.Serial;
    C.Time = C.LastHit;
    C.Kmh = Into * .036f;
    const FVector At = Car.Actor->GetActorLocation();
    UE_LOG(LogTemp, Display, TEXT("PALM_CR blow id=%s n=%d kmh=%.1f into_kmh=%.1f frames=%d give_cm=%.1f face=%s lever_cm=%.0f part=%.0f..%.0f on=%s other=%s n=(%.3f,%.3f) contact=(%.0f,%.0f,%.1f) at=(%.0f,%.0f,%.1f) yaw=%.2f box=(%.1f,%.1f) shorter_cm=(%.1f,%.1f) driver=%d frame=%llu"),
        *Car.Id, C.Serial, float(Car.Road->Velocity.Size2D()) * .036f, C.Kmh, C.Frames, C.Budget,
        C.Axis == 0 ? (C.Sign > 0.f ? TEXT("nose") : TEXT("tail")) : (C.Sign > 0.f ? TEXT("right") : TEXT("left")), C.Lever, C.Lo, C.Hi,
        *ThingName(Hit), Other ? *Other->Id : TEXT("none"), N.X, N.Y, Hit.ImpactPoint.X, Hit.ImpactPoint.Y, Hit.ImpactPoint.Z, At.X, At.Y, At.Z,
        Car.Actor->GetActorRotation().Yaw, Car.Hull->GetUnscaledBoxExtent().X, Car.Hull->GetUnscaledBoxExtent().Y, C.Given.X, C.Given.Y,
        Car.Driver ? 1 : 0, (unsigned long long)GFrameCounter);
    return EAnswer::First;
}

void FPalmBeachCrash::Take(const FCar& Car, const FCar* Other, const FHitResult& Hit, float Rest, float VerticalSpeed)
{
    FPalmRoadDynamics& R = *Car.Road;
    FPalmRoadDynamics::FCrash& C = R.Crash;
    if (!C.bActive) return;
    UWorld* World = Car.Actor->GetWorld();
    ++C.Steps;
    C.LastHit = World->GetTimeSeconds();
    Rest = FMath::Clamp(Rest, 0.f, 1.f / 30.f);
    const FVector Stored(C.Normal.X, C.Normal.Y, 0.);

    if (Hit.bStartPenetrating && !Other && Hit.PenetrationDepth > .2f && Hit.PenetrationDepth < 40.f)
    {
        const FVector Out = Hit.Normal.GetSafeNormal2D();
        if (!Out.IsNearlyZero() && FMath::Abs(Hit.Normal.Z) < .6f) Car.Actor->AddActorWorldOffset(Out * (Hit.PenetrationDepth + .1f), true);
    }

    const FTransform Frame = Car.Actor->GetActorTransform();
    FVector E = Car.Hull->GetUnscaledBoxExtent();

    if (C.Axis == 0) C.Patch.X = C.Sign * E.X; else C.Patch.Y = C.Sign * E.Y;
    FVector N = Stored;
    FVector2D Point = C.Patch;
    bool bSecond = false;
    if (!Hit.bStartPenetrating)
    {
        const FVector Now = Hit.ImpactNormal.GetSafeNormal2D();
        if (!Now.IsNearlyZero())
        {
            const FVector L = Frame.InverseTransformPositionNoScale(Hit.ImpactPoint);
            const float Along = float(C.Axis == 0 ? L.Y : L.X), Depth = float(C.Axis == 0 ? L.X : L.Y);
            const bool bOnFace = FMath::Abs(Depth - C.Sign * float(C.Axis == 0 ? E.X : E.Y)) < 12.f;
            if (FVector::DotProduct(Now, Stored) < .7 || !bOnFace || Along < C.Lo - PatchSlack || Along > C.Hi + PatchSlack)
            {
                bSecond = true;
                N = Now;
                Point = FVector2D(L.X, L.Y);
            }
        }
    }

    FPair Pair;
    Pair.A = &R;
    Pair.Ka = Inertia(Car.Size);
    Pair.Ra = Frame.TransformVectorNoScale(FVector(Point.X, Point.Y, 0.));
    Pair.Ra.Z = 0.;
    if (Other)
    {
        Pair.B = Other->Road;
        Pair.Kb = Inertia(Other->Size);
        Pair.Rb = Car.Actor->GetActorLocation() + Pair.Ra - Other->Actor->GetActorLocation();
        Pair.Rb.Z = 0.;
    }
    const float Grip = Other ? GripCar : GripWall;
    const float Before = Pair.Closing(N);
    const FVector VelocityBefore = R.Velocity, OtherBefore = Other ? Other->Road->Velocity : FVector::ZeroVector;
    float Travel = 0.f;
    bool bLast = false;
    if (bSecond)
    {

        Pair.Push(N, Before, Grip);
        C.Slaps += FMath::Max(0.f, Before);
    }
    else
    {
        const float Left = C.Budget - C.Travel;
        const uint64 Gone = GFrameCounter - C.Frame0;
        bLast = Gone >= uint64(C.Frames) || Left < .5f || Before < FMath::Max(25.f, .03f * C.Into0);
        if (bLast)
        {

            // Crushed metal gives nothing back. From sixty kilometres an hour the seven hundredths would have the car roll away backwards for more than three seconds.
            const float Back = Rebound * C.Into0;
            Pair.Push(N, Before + (UPalmCrashFx::In(Car.Actor) ? FMath::Min(Back, 50.f) : Back), Grip);
        }
        else
        {

            const float FrameDt = FMath::Clamp(World->GetDeltaSeconds(), 1.f / 60.f, 1.f / 12.f);
            const float PerFrame = 1.f - FMath::Pow(.03f, 1.f / float(FMath::Max(1, C.Frames)));
            const float Use = Left * (1.f - FMath::Pow(1.f - PerFrame, FMath::Clamp(Rest, 1.f / 480.f, FrameDt) / FrameDt));
            const float After = FMath::Min(Before, Use / FMath::Max(Rest, 1.f / 480.f));
            Pair.Push(N, Before - After, Grip);
            Travel = FMath::Min(FMath::Max(0.f, Pair.Closing(N)) * Rest, Left);
        }
    }

    const auto Lean = [](FPalmRoadDynamics& Body, const FVector& Change, const AActor* Actor)
    {
        if (Body.bPalmettoPrototype) return;
        const float Follow = 1.f - FMath::Exp(-7.f / 60.f);
        Body.LongAcceleration = FMath::Lerp(Body.LongAcceleration, float(FVector::DotProduct(Change, Actor->GetActorForwardVector())) * 60.f, Follow);
        Body.LateralAcceleration = FMath::Lerp(Body.LateralAcceleration, float(FVector::DotProduct(Change, Actor->GetActorRightVector())) * 60.f, Follow);
    };
    Lean(R, R.Velocity - VelocityBefore, Car.Actor);
    if (Other) Lean(*Other->Road, Other->Road->Velocity - OtherBefore, Other->Actor);
    const FVector Tangent = R.Velocity - N * FVector::DotProduct(R.Velocity, N);

    if (Travel > .01f)
    {
        const FVector Nl = Frame.InverseTransformVectorNoScale(N);
        const float Cos = FMath::Max(.35f, FMath::Abs(float(C.Axis == 0 ? Nl.X : Nl.Y)));
        const float Limit = C.Axis == 0 ? GiveLength * float(Car.Size.X) : GiveWidth * float(Car.Size.Y);
        double& Given = C.Axis == 0 ? C.Given.X : C.Given.Y;
        const float Shorter = FMath::Clamp(Travel / Cos, 0.f, FMath::Max(0.f, Limit - float(Given)));
        if (Shorter > .01f)
        {
            (C.Axis == 0 ? E.X : E.Y) -= Shorter;
            Given += Shorter;
            Car.Hull->SetBoxExtent(E);
        }
        Travel = FMath::Min(Travel, Shorter * Cos);
    }

    const FVector Start = Car.Actor->GetActorLocation();
    const FVector Move = Tangent * Rest - N * Travel + FVector(0., 0., VerticalSpeed * Rest);
    if (!Move.IsNearlyZero(.001)) Car.Actor->AddActorWorldOffset(Move, true);
    const float Went = FMath::Max(0.f, -float(FVector::DotProduct(Car.Actor->GetActorLocation() - Start, N)));
    C.Travel += Went;
    if (GCrTrace != 0)
        UE_LOG(LogTemp, Display, TEXT("PALM_CR step id=%s step=%d frame+%llu second=%d pen=%d rest_ms=%.1f into_kmh=%.2f>%.2f kmh=%.2f travel_cm=%.2f sum=%.1f of=%.1f box_shorter=(%.1f,%.1f) yaw_rate_deg_s=%.1f last=%d"),
            *Car.Id, C.Steps, (unsigned long long)(GFrameCounter - C.Frame0), bSecond ? 1 : 0, Hit.bStartPenetrating ? 1 : 0, Rest * 1000.f,
            Before * .036f, Pair.Closing(N) * .036f, float(R.Velocity.Size2D()) * .036f, Went, C.Travel, C.Budget, C.Given.X, C.Given.Y,
            FMath::RadiansToDegrees(R.YawRate), bLast ? 1 : 0);
    if (bLast) EndBlow(Car, TEXT("taken"), -Pair.Closing(N) * .036f);
}

void FPalmBeachCrash::Tend(const FCar& Car)
{
    FPalmRoadDynamics::FCrash& C = Car.Road->Crash;
    UWorld* World = Car.Actor->GetWorld();
    const double Now = World->GetTimeSeconds();
    if (C.bActive && (GFrameCounter - C.Frame0 > uint64(C.Frames) + 2 || Now - C.LastHit > .12))
        EndBlow(Car, TEXT("contact-lost"), 0.f);
    if (C.bActive || C.Given.IsZero() || Now < C.NextRoom) return;
    C.NextRoom = Now + .1;
    const FVector E = Car.Hull->GetUnscaledBoxExtent();
    const FVector Full = C.FullExtent;

    if (!E.Equals(FVector(Full.X - C.Given.X, Full.Y - C.Given.Y, Full.Z), .05))
    {
        C.Given = FVector2D::ZeroVector;
        C.FullExtent = FVector::ZeroVector;
        return;
    }
    const FCollisionQueryParams Query = QueryOf(Car);
    const FCollisionResponseParams Answers(Car.Hull->GetCollisionResponseToChannels());
    if (World->OverlapBlockingTestByChannel(Car.Hull->GetComponentLocation(), Car.Hull->GetComponentQuat(), Car.Hull->GetCollisionObjectType(),
        FCollisionShape::MakeBox(FVector(Full.X - .2, Full.Y - .2, FMath::Max(1., E.Z - 1.))), Query, Answers)) return;
    Car.Hull->SetBoxExtent(Full);
    const FVector At = Car.Actor->GetActorLocation();
    UE_LOG(LogTemp, Display, TEXT("PALM_CR box id=%s full_again was_shorter_cm=(%.1f,%.1f) box=(%.1f,%.1f) at=(%.0f,%.0f,%.1f) frame=%llu"),
        *Car.Id, C.Given.X, C.Given.Y, Full.X, Full.Y, At.X, At.Y, At.Z, (unsigned long long)GFrameCounter);
    C.Given = FVector2D::ZeroVector;
}
