// The searchlights of the police cars.
#include "PalmPoliceBeam.h"
#include "PalmBelief.h"
#include "PalmCityState.h"
#include "PalmPoliceCrew.h"
#include "PalmTiny.h"
#include "PalmVehicle.h"
#include "PalmViews.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
TAutoConsoleVariable<int32> CVarPoliceBeam(TEXT("palm.Police.Beam"), 1, TEXT("0: police cars have no searchlight (as before). 1: in the dark they look for him with one, two cars at the most"));
TAutoConsoleVariable<float> CVarPoliceBeamGlow(TEXT("palm.Police.Beam.Glow"), 1.f, TEXT("Times how bright the searchlights of the police cars are"));
TAutoConsoleVariable<float> CVarPoliceBeamMost(TEXT("palm.Police.Beam.Most"), 12.f, TEXT("So many lux at the most the searchlights and the torches of the police put on one place together. 0: each as if it were the only one (as before)"));
TAutoConsoleVariable<float> CVarPoliceBeamAir(TEXT("palm.Police.Beam.Air"), 1.f, TEXT("0: the light of a police car or helicopter shows only where it falls. 1: one sees it in the air, too; and times how bright it is there"));

constexpr int32 MostBeams = 2;
constexpr double BeamSeen = 9000., BeamThrows = 3200., BeamOnHim = 4500.;       // from so far off one sees them; so far it shines; from so far off they keep it on him
constexpr double BeamLux = 9., BeamLeast = 60., BeamMost = 2700.;               // so bright on whatever it falls on, if that is not too near or too far for it
constexpr float BeamInner = 3.5f, BeamOuter = 10.f;
constexpr double BeamTurns = 75.;                                               // degrees a second, by hand

// A hundred long and a hundred wide at its end. The picture on it goes half as far as it could: there is light in it to the end, and it ends on whatever it falls on.
UStaticMesh* ShaftShape(UMaterialInterface& Skin)
{
    static TWeakObjectPtr<UStaticMesh> Made;
    if (Made.IsValid()) return Made.Get();
    constexpr int32 Along = 12, Across = 4;
    FPalmTiny Shape;
    const auto Set = [](FPalmTiny::FTri& T, int32 K, int32 I, int32 J)
    {
        const float U = FMath::Square(float(I) / Along), V = float(J) / Across;
        T.P[K] = FVector3f(100.f * U, 50.f * FMath::Lerp(.035f, 1.f, U) * (1.f - 2.f * V), 0.f);
        T.Uv[K] = FVector2f(.5f * U, V);
    };
    for (int32 I = 0; I < Along; ++I)
        for (int32 J = 0; J < Across; ++J)
        {
            FPalmTiny::FTri& One = Shape.Tris.AddDefaulted_GetRef();
            Set(One, 0, I, J); Set(One, 1, I + 1, J); Set(One, 2, I + 1, J + 1);
            FPalmTiny::FTri& Two = Shape.Tris.AddDefaulted_GetRef();
            Set(Two, 0, I, J); Set(Two, 1, I + 1, J + 1); Set(Two, 2, I, J + 1);
        }
    UStaticMesh* const Mesh = Shape.Make(GetTransientPackage(), {&Skin}, false);
    Made = Mesh;
    return Mesh;
}

struct FBeamLamp
{
    TWeakObjectPtr<APalmVehicle> Car;
    FVector Way = FVector::ZeroVector;
    double Free = BeamThrows, Reach = BeamThrows, Hand = 0.;    // to the first thing in its way, and how far it shines for that
    double Near = BeamThrows;                                   // to somebody who stands right before it
    float Share = 0.f, Power = 0.f, Glass = -1.f;
    bool bLeft = false, bLooked = false, bGoes = false;
};

struct FBeamLamps
{
    TWeakObjectPtr<UWorld> World;
    TWeakObjectPtr<AActor> Holder;
    TWeakObjectPtr<USpotLightComponent> Lights[MostBeams];
    TWeakObjectPtr<UStaticMeshComponent> Cards[MostBeams];
    TWeakObjectPtr<UMaterialInstanceDynamic> Glows[MostBeams];
    FPalmPoliceShaft Shafts[MostBeams];
    FBeamLamp Each[MostBeams];
    double SwapAt = 0.;
    int32 Turn = 0;
    bool bShown = false, bNone = false;
} BeamSet;

bool BeamPrepare(UWorld& World)
{
    if (BeamSet.World.Get() != &World) { BeamSet = FBeamLamps(); BeamSet.World = &World; }
    if (BeamSet.Holder.IsValid()) return true;
    if (BeamSet.bNone) return false;
    UStaticMesh* const Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    UMaterialInterface* const Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/BlastFx/Materials/M_PalmGlow.M_PalmGlow"));
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AActor* const Holder = World.SpawnActor<AActor>(Params);
    if (!Holder) { BeamSet.bNone = true; return false; }
    USceneComponent* const Root = NewObject<USceneComponent>(Holder, NAME_None, RF_Transient);
    Root->SetMobility(EComponentMobility::Movable);
    Holder->SetRootComponent(Root);
    Root->RegisterComponent();
    for (int32 I = 0; I < MostBeams; ++I)
    {
        USpotLightComponent* const Light = NewObject<USpotLightComponent>(Holder, NAME_None, RF_Transient);
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetIntensityUnits(ELightUnits::Candelas);
        Light->SetUseInverseSquaredFalloff(true);
        Light->SetIntensity(0.f);
        Light->SetLightColor(FLinearColor(.9f, .95f, 1.f));
        Light->SetInnerConeAngle(BeamInner);
        Light->SetOuterConeAngle(BeamOuter);
        Light->SetAttenuationRadius(float(BeamThrows));
        Light->SetCastShadows(false);
        Light->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
        Light->SetVolumetricScatteringIntensity(0.f);
        Light->SetIndirectLightingIntensity(0.f);
        Light->SetAffectTranslucentLighting(false);
        Light->SetSpecularScale(.003f);    // or a wet road is white from kerb to kerb; and with twenty times this there stood a white balloon on the pavement, with no lamp over it that anyone could see
        Light->SetVisibility(false);
        Light->SetupAttachment(Root);
        Light->RegisterComponent();
        BeamSet.Lights[I] = Light;
        BeamSet.Shafts[I].Make(*Holder, 260.f);
        if (!Plane || !Glow) continue;
        // The glass of the lamp, for whoever looks into it.
        UStaticMeshComponent* const Card = NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
        UMaterialInstanceDynamic* const Own = UMaterialInstanceDynamic::Create(Glow, Card);
        Own->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.88f, .95f, 1.f));
        Card->SetMobility(EComponentMobility::Movable);
        Card->SetStaticMesh(Plane);
        Card->SetMaterial(0, Own);
        Card->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Card->SetGenerateOverlapEvents(false);
        Card->SetCanEverAffectNavigation(false);
        Card->SetCastShadow(false);
        Card->bAffectDistanceFieldLighting = false;
        Card->bAffectDynamicIndirectLighting = false;
        Card->SetVisibleInRayTracing(false);
        Card->SetVisibility(false);
        Card->SetupAttachment(Root);
        Card->RegisterComponent();
        BeamSet.Cards[I] = Card;
        BeamSet.Glows[I] = Own;
    }
    BeamSet.Holder = Holder;
    PalmCity::Did(TEXT("police beams"));
    return true;
}

void BeamDarken(int32 I)
{
    if (USpotLightComponent* const Light = BeamSet.Lights[I].Get()) Light->SetVisibility(false);
    if (UStaticMeshComponent* const Card = BeamSet.Cards[I].Get()) Card->SetVisibility(false);
    BeamSet.Shafts[I].Hide();
    BeamSet.Each[I] = FBeamLamp();
}

// Beside the windscreen, on the side to which it shines.
FVector BeamFrom(const APalmVehicle& Car, bool bLeft)
{
    const UBoxComponent* const Box = Cast<UBoxComponent>(Car.GetRootComponent());
    const FVector Half = Box ? Box->GetUnscaledBoxExtent() : Car.GetHullExtentOld();
    return Car.GetActorTransform().TransformPositionNoScale(FVector(Half.X * .2, (bLeft ? -1. : 1.) * (Half.Y + 7.), Half.Z * .5));
}

// Where whoever holds it turns it. False: he has no use for it now.
bool BeamWants(const APalmVehicle& Car, const FBeamLamp& L, const FPalmBelief& B, double Now, FVector& Way)
{
    if (Car.IsHidden() || !Car.IsResponding() || Car.GetDriverCharacter()) return false;
    const FVector From = BeamFrom(Car, L.bLeft), To = B.At - From;
    const double Away = To.Size2D();
    // Nobody is in it to turn it: so it stays as he has left it.
    if (FPalmPoliceCrew::Left(Car) > 1) { Way = L.Way; return !Way.IsNearlyZero(); }
    if (!B.Lost())
    {
        if (B.bDrives || Away < 300. || Away > BeamOnHim) return false;
        Way = (To + FVector(0., 0., 10.)).GetSafeNormal();
        if (!L.bLooked || L.Free > Away - 250.) return true;        // else there is a wall between, and it is from the others that he knows whereabouts
    }
    // Over the place where he was seen last, as long as that is news; else along the house fronts on its own side of the street, and never quite evenly.
    const double S = Now * .85 + L.Hand, Swings = .8 * FMath::Sin(S) + .2 * FMath::Sin(2.3 * S + L.Hand);
    const bool bThere = !B.Lost() || (Away > 400. && Away < 3000. && B.Since < 30.);
    const double Yaw = bThere ? To.Rotation().Yaw + 16. * Swings : Car.GetActorRotation().Yaw + 62. + 38. * Swings;
    Way = FRotator(-1.5 + 2.2 * FMath::Sin(S * .63 + 1.), Yaw, 0.).Vector();
    return true;
}
}

float FPalmPoliceGlare::Share(const void* Lamp, const FVector& From, const FVector& Way, const FVector& Ends, double Candelas, double Reach, double InnerDegrees, double OuterDegrees, float Least)
{
    struct FLit { const void* Of = nullptr; uint64 Frame = 0; FVector From = FVector::ZeroVector, Way = FVector::ZeroVector; double Candelas = 0., Reach = 1., Inner = 1., Outer = 0.; };
    static FLit Lamps[8];
    const auto IsLit = [](const FLit& L) { return L.Of && L.Frame <= GFrameCounter && L.Frame + 1 >= GFrameCounter; };
    FLit* Mine = nullptr;
    for (FLit& Each : Lamps) if (Each.Of == Lamp) Mine = &Each;
    for (FLit& Each : Lamps) if (!Mine && !IsLit(Each)) Mine = &Each;
    if (!Mine) return 1.f;
    const auto Falls = [](double Candela, double Off, double Reaches) { return Candela / FMath::Square(Off * .01) * FMath::Square(1. - FMath::Pow(FMath::Min(Off / Reaches, 1.), 4.)); };
    double Lux = 0.;
    int32 Many = 1;
    for (const FLit& Each : Lamps)
    {
        if (&Each == Mine || !IsLit(Each)) continue;
        ++Many;
        const FVector To = Ends - Each.From;
        const double Off = FMath::Max(To.Size(), 50.);
        Lux += Falls(Each.Candelas, Off, Each.Reach) * FMath::Square(FMath::Clamp(((To | Each.Way) / Off - Each.Outer) / (Each.Inner - Each.Outer), 0., 1.));
    }
    Mine->Of = Lamp;
    Mine->Frame = GFrameCounter;
    Mine->From = From;
    Mine->Way = Way;
    Mine->Candelas = Candelas;
    Mine->Reach = FMath::Max(Reach, 1.);
    Mine->Inner = FMath::Cos(FMath::DegreesToRadians(InnerDegrees));
    Mine->Outer = FMath::Cos(FMath::DegreesToRadians(OuterDegrees));
    const double Most = CVarPoliceBeamMost.GetValueOnGameThread();
    if (Most <= 0. || Lux <= 0.) return 1.f;
    Lux += Falls(Candelas, FMath::Max(FVector::Dist(Ends, From), 50.), Mine->Reach);
    const float Left = float(FMath::Clamp(Most / FMath::Max(Lux, .01), double(Least), 1.));
    static uint64 SaidIn = 0;
    if (Left < .85f && (GFrameCounter > SaidIn + 600 || GFrameCounter < SaidIn))
    {
        SaidIn = GFrameCounter;
        UE_LOG(LogTemp, Display, TEXT("PALM_BEAM share=%.2f lux=%.1f lamps=%d"), Left, Lux, Many);
    }
    return Left;
}

void FPalmPoliceShaft::Make(AActor& Holder, float Near)
{
    UMaterialInterface* const Skin = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, TEXT("/Game/PalmDetail/M_PalmBeam.M_PalmBeam"), nullptr, LOAD_NoWarn | LOAD_Quiet));
    UStaticMesh* const Shape = Skin ? ShaftShape(*Skin) : nullptr;
    if (!Shape) return;
    UStaticMeshComponent* const Strip = NewObject<UStaticMeshComponent>(&Holder, NAME_None, RF_Transient);
    UMaterialInstanceDynamic* const Own = UMaterialInstanceDynamic::Create(Skin, Strip);
    Own->SetScalarParameterValue(TEXT("Beam"), 1.f);
    Own->SetScalarParameterValue(TEXT("Drops"), 0.f);
    Own->SetScalarParameterValue(TEXT("Near"), Near);
    Own->SetScalarParameterValue(TEXT("Glow"), 0.f);
    Own->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.8f, .9f, 1.f));
    Strip->SetMobility(EComponentMobility::Movable);
    Strip->SetStaticMesh(Shape);
    Strip->SetMaterial(0, Own);
    Strip->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Strip->SetGenerateOverlapEvents(false);
    Strip->SetCanEverAffectNavigation(false);
    Strip->SetCastShadow(false);
    Strip->bAffectDistanceFieldLighting = false;
    Strip->bAffectDynamicIndirectLighting = false;
    Strip->SetVisibleInRayTracing(false);
    Strip->TranslucencySortPriority = 4;        // over the dome of the sky, as the beams of the cars in the rain are
    Strip->SetUsingAbsoluteLocation(true);
    Strip->SetUsingAbsoluteRotation(true);
    Strip->SetUsingAbsoluteScale(true);
    Strip->SetVisibility(false);
    Strip->SetupAttachment(Holder.GetRootComponent());
    Strip->RegisterComponent();
    Part = Strip;
    Look = Own;
    Shown = Drops = 0.f;
}

void FPalmPoliceShaft::Hide()
{
    if (UStaticMeshComponent* const Strip = Part.Get(); Strip && Strip->IsVisible()) Strip->SetVisibility(false);
}

void FPalmPoliceShaft::Show(const UWorld& World, const FVector& Camera, const FVector& From, const FVector& Way, double Long, double Wide, float Glow)
{
    UStaticMeshComponent* const Strip = Part.Get();
    UMaterialInstanceDynamic* const Own = Look.Get();
    if (!Strip || !Own) return;
    const auto Across = [&](const FVector& Eye) { return FVector::CrossProduct(Way, (Eye - (From + Way * Long * .3)).GetSafeNormal()); };
    FVector Side = Across(Camera);
    double Seen = Side.Size();
    // With two pictures it turns to the one that has it and, when both have, half to each. It is the same from both of its faces, so between two cameras that look at each other nothing is lost.
    PalmViews::FPicture Pictures[2];
    if (PalmViews::Of(World, Pictures) > 1)
    {
        const auto Has = [&](const PalmViews::FPicture& One) { return One.Has(From) || One.Has(From + Way * Long * .4) || One.Has(From + Way * Long); };
        const FVector There = Across(Pictures[1].At);
        if (Has(Pictures[1]) && There.Size() > .02)
        {
            const FVector Its = There.GetSafeNormal() * (FVector::DotProduct(Side, There) < 0. ? -1. : 1.);
            Side = Has(Pictures[0]) && Seen > .02 ? (Side.GetSafeNormal() + Its).GetSafeNormal() : Its;
            Seen = Has(Pictures[0]) ? FMath::Max(Seen, There.Size()) : There.Size();
            Side *= Seen;
        }
    }
    // From its end it is no strip but a line. The glass shines for that.
    Glow *= float(FMath::SmoothStep(.02, .1, Seen)) * FMath::Max(CVarPoliceBeamAir.GetValueOnGameThread(), 0.f);
    const bool bShow = Glow > .003f && Seen > .01;
    if (Strip->IsVisible() != bShow) Strip->SetVisibility(bShow);
    if (!bShow) return;
    if (FMath::Abs(Glow - Shown) > .03f * Shown) { Shown = Glow; Own->SetScalarParameterValue(TEXT("Glow"), Glow); }        // not every frame
    if (const float Rain = PalmCity::Now(&World).Rain; FMath::Abs(Rain - Drops) > .1f) { Drops = Rain; Own->SetScalarParameterValue(TEXT("Drops"), .4f * Rain); }
    Strip->SetWorldTransform(FTransform(FRotationMatrix::MakeFromXY(Way, Side * ((Side.Z < 0. ? -1. : 1.) / Seen)).ToQuat(), From, FVector(Long / 100., Wide / 50., 1.)));
}

void FPalmPoliceBeam::Tick(UWorld& World, TConstArrayView<APalmVehicle*> Cars)
{
    const bool bOurs = BeamSet.World.Get() == &World;
    const APlayerController* const PC = World.GetFirstPlayerController();
    float Dark = 0.f;
    if (!Cars.IsEmpty() && PC && PC->PlayerCameraManager && CVarPoliceBeam.GetValueOnGameThread() != 0 && FPalmBelief::On() && FPalmBelief::Of(World).How != FPalmBelief::EHow::Nobody)
        Dark = FMath::Clamp((PalmCity::Dark(&World) - .3f) / .4f, 0.f, 1.f);
    if (Dark <= 0.f || !BeamPrepare(World))
    {
        if (!bOurs || !BeamSet.bShown) return;
        for (int32 I = 0; I < MostBeams; ++I) BeamDarken(I);
        BeamSet.bShown = false;
        return;
    }
    const FPalmBelief& B = FPalmBelief::Of(World);
    const FVector Camera = PC->PlayerCameraManager->GetCameraLocation();
    const double Now = World.GetTimeSeconds();
    const float Dt = World.GetDeltaSeconds();
    PalmViews::FPicture Pictures[2];
    const int32 Eyes = PalmViews::Of(World, Pictures);
    const auto Away = [&](const APalmVehicle& V)
    {
        const double Own = FVector::DistSquared(V.GetActorLocation(), Camera);
        return Eyes > 1 ? FMath::Min(Own, FVector::DistSquared(V.GetActorLocation(), Pictures[1].At)) : Own;      // near in one of the pictures
    };

    // The nearest two that have a use for it; whoever has one keeps it unless another one is much nearer.
    APalmVehicle* Next = nullptr;
    FVector Way;
    for (APalmVehicle* const V : Cars)
    {
        if (!V || BeamSet.Each[0].Car.Get() == V || BeamSet.Each[1].Car.Get() == V || Away(*V) > FMath::Square(BeamSeen) || (Next && Away(*V) >= Away(*Next))) continue;
        if (FPalmPoliceCrew::Left(*V) < 2 && BeamWants(*V, FBeamLamp(), B, Now, Way)) Next = V;
    }
    for (int32 I = 0; I < MostBeams && Next; ++I)
    {
        FBeamLamp& L = BeamSet.Each[I];
        if (L.Car.IsValid()) continue;
        L = FBeamLamp();
        L.Car = Next;
        L.Hand = double(Next->GetUniqueID() % 97) * .37;
        BeamSet.bShown = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_BEAM lit unit=%s lamp=%d lost=%d away=%.0f dark=%.2f t=%.2f"), *Next->GetName(), I, B.Lost() ? 1 : 0, FMath::Sqrt(Away(*Next)), Dark, Now);
        Next = nullptr;
    }
    if (Next && (Now > BeamSet.SwapAt || Now < BeamSet.SwapAt - 2.))
    {
        BeamSet.SwapAt = Now + 1.;
        FBeamLamp& Last = Away(*BeamSet.Each[0].Car) > Away(*BeamSet.Each[1].Car) ? BeamSet.Each[0] : BeamSet.Each[1];
        if (Away(*Last.Car) > 2. * Away(*Next)) Last.bGoes = true;
    }

    BeamSet.Turn = (BeamSet.Turn + 1) % MostBeams;
    const float Gain = Dark * FMath::Max(CVarPoliceBeamGlow.GetValueOnGameThread(), 0.f);
    for (int32 I = 0; I < MostBeams; ++I)
    {
        FBeamLamp& L = BeamSet.Each[I];
        const APalmVehicle* const Car = L.Car.Get();
        USpotLightComponent* const Light = BeamSet.Lights[I].Get();
        bool bLit = Car && Light && !L.bGoes && Away(*Car) < FMath::Square(BeamSeen * 1.15) && BeamWants(*Car, L, B, Now, Way);
        if (bLit)
        {
            // There is one on either side of the car: it goes out here before it is lit there.
            const double Aside = FMath::FindDeltaAngleDegrees(Car->GetActorRotation().Yaw, Way.Rotation().Yaw);
            if ((Aside < 0.) != L.bLeft && FMath::Abs(Aside) > 8. && FMath::Abs(Aside) < 172.)
            {
                if (L.Share > 0.f) bLit = false;
                else { L.bLeft = !L.bLeft; L.Way = FVector::ZeroVector; L.bLooked = false; }
            }
        }
        L.Share = FMath::FInterpConstantTo(L.Share, bLit ? 1.f : 0.f, Dt, bLit ? 4.f : 7.f);
        if (!bLit && (L.Share <= 0.f || !Car || !Light))
        {
            const bool bKeeps = Car && Light && !L.bGoes && BeamWants(*Car, L, B, Now, Way);     // only for the other side
            if (bKeeps) { Light->SetVisibility(false); BeamSet.Shafts[I].Hide(); if (UStaticMeshComponent* const Card = BeamSet.Cards[I].Get()) Card->SetVisibility(false); }
            else if (Car || (Light && Light->IsVisible())) BeamDarken(I);
            continue;
        }
        const FVector At = BeamFrom(*Car, L.bLeft);
        if (L.Way.IsNearlyZero()) L.Way = Way;
        else if (bLit)
        {
            const FRotator Is = L.Way.Rotation(), To = Way.Rotation();
            const double Most = BeamTurns * Dt, Turn = FMath::FindDeltaAngleDegrees(Is.Yaw, To.Yaw);
            L.Way = FRotator(FMath::FInterpTo(Is.Pitch, To.Pitch, double(Dt), 6.), Is.Yaw + FMath::Clamp(Turn * FMath::Min(9. * Dt, 1.), -Most, Most), 0.).Vector();
        }
        if (I == BeamSet.Turn || !L.bLooked)
        {
            FCollisionObjectQueryParams Things(ECC_WorldStatic);
            Things.AddObjectTypesToQuery(ECC_Vehicle);
            const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmPoliceBeam), false, Car);
            FHitResult Hit;
            const bool bHit = World.LineTraceSingleByObjectType(Hit, At, At + L.Way * BeamThrows, Things, Query) && !Hit.bStartPenetrating;
            L.Free = bHit ? FMath::Max(double(Hit.Distance), 120.) : BeamThrows;
            // Whoever stands right before the lamp is in its way, and would be nothing but white.
            L.Near = World.LineTraceSingleByObjectType(Hit, At, At + L.Way * FMath::Min(L.Free, 900.), FCollisionObjectQueryParams(ECC_Pawn), Query) ? FMath::Max(double(Hit.Distance), 120.) : BeamThrows;
        }
        // As bright on the wall as if it went on, and nothing behind it. Neither a white patch near by nor nothing at all across the street: he opens and closes it.
        const double Want = FMath::Min(L.Free * 1.1 + 200., BeamThrows);
        L.Reach = !L.bLooked || Want < L.Reach ? Want : FMath::FInterpTo(L.Reach, Want, double(Dt), 8.);
        const double Fades = FMath::Square(1. - FMath::Pow(FMath::Min(L.Free / L.Reach, 1.), 4.));
        const double Falls = FMath::Min3(L.Free, L.Near, B.Lost() ? BeamThrows : FVector::Dist(At, B.At));
        const float Power = float(FMath::Clamp(BeamLux * FMath::Square(Falls * .01), BeamLeast, BeamMost) * FMath::Clamp(1. / FMath::Max(Fades, .05), 1., 2.2));
        const FVector Looks = PalmViews::EyeOn(Pictures, Eyes, At, L.Way, Camera);
        const double Off = FVector::Dist(Looks, At);
        const float On = L.Share * Gain * float(1. - FMath::SmoothStep(.85, 1.15, Off / BeamSeen));
        const float Left = Power * FPalmPoliceGlare::Share(&L, At, L.Way, At + L.Way * Falls, Power * On, L.Reach, BeamInner, BeamOuter, .35f);
        L.Power = !L.bLooked ? Left : FMath::FInterpTo(L.Power, Left, Dt, 7.f);
        L.bLooked = true;
        Light->SetAttenuationRadius(float(L.Reach));
        Light->SetIntensity(L.Power * On);
        Light->SetWorldLocationAndRotation(At + L.Way * 8., L.Way.Rotation());
        if (!Light->IsVisible()) Light->SetVisibility(true);
        BeamSet.Shafts[I].Show(World, Camera, At + L.Way * 8., L.Way, L.Free * 1.02, L.Free * .115, On * .2f);

        UStaticMeshComponent* const Card = BeamSet.Cards[I].Get();
        UMaterialInstanceDynamic* const Own = BeamSet.Glows[I].Get();
        if (!Card || !Own) continue;
        const FVector Eye = (Looks - At).GetSafeNormal();
        const double Facing = Eye | L.Way;
        const float Blinds = FMath::Pow(float(FMath::Clamp(Facing, 0., 1.)), 8.f), Glass = On * FMath::Lerp(.25f, 1.4f, Blinds) * float(FMath::Clamp((Facing + .3) * 3., 0., 1.));
        const bool bGlass = Glass > .004f;
        if (Card->IsVisible() != bGlass) Card->SetVisibility(bGlass);
        if (!bGlass) continue;
        const double Size = FMath::Lerp(13., 26., double(Blinds)) * FMath::Clamp(Off / 2200., 1., 2.2);
        if (FMath::Abs(Glass - L.Glass) > .02f + .06f * Glass) { L.Glass = Glass; Own->SetScalarParameterValue(TEXT("Glow"), Glass); }      // not every frame
        Card->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(Eye).ToQuat(), At + L.Way * 11., FVector(Size / 100.)));
    }
}
