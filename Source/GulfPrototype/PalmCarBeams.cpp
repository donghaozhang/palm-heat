#include "PalmCarBeams.h"

#include "PalmAir.h"
#include "PalmCityState.h"
#include "PalmMap.h"
#include "PalmVehicle.h"
#include "PalmViews.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
TAutoConsoleVariable<int32> CVarBeams(TEXT("palm.CarBeams"), 1,
    TEXT("1 = in rain and mist the head lamps of the nearest cars throw a beam that can be seen, and lamps wear a soft glow. 0 = neither."));
TAutoConsoleVariable<float> CVarBeamsMuch(TEXT("palm.CarBeams.Much"), 1.f, TEXT("How bright those beams and glows are, times this."));

constexpr double BeamLong = 900., BeamDown = .061;          // cm; and how much it sinks on a centimetre of its way
constexpr float BeamThin = 13.f, BeamBroad = 84.f;          // half its width at the lamp and at its end
constexpr float BeamLight = .42f, HeadLight = .17f, RearLight = .10f;       // the brightest place of each on a rainy night
constexpr float BeamFromLens = 480.f;                       // from here on it is whole: before that a sheet two metres wide lies over half of the picture
constexpr double BeamsFrom = 7000., GlowsFrom = 16000., GlowRound = 130.;
// A glow is there for lamps down the street. Close by the lens has its own from the lamp, and one more only laid a grey fog over the car: none up to the first, all of it
// from the second on, in centimetres as a lens of 50 degrees sees them.
constexpr float GlowNone = 1500.f, GlowWhole = 4500.f;
// The red one comes later: one sheet hangs in the middle between both lamps, and on a car near enough to tell them apart it lay on the boot and turned the whole back of it red.
constexpr float RearNone = 3000.f, RearWhole = 8000.f;
constexpr float Heart = 8.f;                                // the older material has a white heart: much tint and little glow drown it
const FLinearColor HeadTint(1.f, .9f, .74f), RearTint(1.f, .05f, .025f);

// A hundred long along +X from the lamp; its picture runs along with U and across with V, from +Y to -Y. The older material knows round spots only: there each corner
// gets the place on such a spot that is as bright as the beam is here.
FPalmTiny BeamShape(bool bNew)
{
    constexpr int32 Along = 20, Across = 8;
    FPalmTiny Out;
    const auto Set = [bNew](FPalmTiny::FTri& T, int32 K, int32 I, int32 J)
    {
        const float U = FMath::Pow(float(I) / Along, 1.6f), V = float(J) / Across, Middle = 1.f - FMath::Abs(2.f * V - 1.f);
        T.P[K] = FVector3f(100.f * U, FMath::Lerp(BeamThin, BeamBroad, U) * (1.f - 2.f * V), 0.f);
        const float Lit = Middle * Middle * (3.f - 2.f * Middle) * FMath::SmoothStep(0.f, .035f, U) * FMath::Pow(1.f - U, 1.4f) / (1.f + 5.f * U);
        T.Uv[K] = bNew ? FVector2f(U, V) : FVector2f(1.f - .5f * FMath::Pow(Lit, 1.f / 2.2f), .5f);
    };
    for (int32 I = 0; I < Along; ++I)
        for (int32 J = 0; J < Across; ++J)
        {
            FPalmTiny::FTri& One = Out.Tris.AddDefaulted_GetRef();
            Set(One, 0, I, J); Set(One, 1, I + 1, J); Set(One, 2, I + 1, J + 1);
            FPalmTiny::FTri& Two = Out.Tris.AddDefaulted_GetRef();
            Set(Two, 0, I, J); Set(Two, 1, I + 1, J + 1); Set(Two, 2, I, J + 1);
        }
    return Out;
}

FVector BeamWay(const FPalmLitCar& Car) { return (Car.Ahead - FVector(0., 0., BeamDown)).GetSafeNormal(); }

FAutoConsoleCommandWithWorldAndArgs CmdBeamStatus(TEXT("palm.CarBeams.Status"), TEXT("Beams and glows of lamps in wet air: how many there are now."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        const UPalmCarBeams* const Beams = World ? World->GetSubsystem<UPalmCarBeams>() : nullptr;
        UE_LOG(LogTemp, Display, TEXT("PALM_BEAMS status %s"), Beams ? *Beams->Status() : TEXT("none"));
    }));
}

void UPalmCarBeams::Deinitialize()
{
    Cars.Reset();
    Sheets.Reset();
    Super::Deinitialize();
}

void UPalmCarBeams::Build(UWorld& World)
{
    bBuilt = true;
    UMaterialInterface* Skin = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr, TEXT("/Game/PalmDetail/M_PalmBeam.M_PalmBeam"), nullptr, LOAD_NoWarn | LOAD_Quiet));
    bNew = Skin != nullptr;
    if (!Skin) Skin = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/BlastFx/Materials/M_PalmGlow.M_PalmGlow"));
    UStaticMesh* const Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    Holder = Skin && Plane ? PalmTinyHolder(World) : nullptr;
    Beam = Holder ? BeamShape(bNew).Make(this, {Skin}, false) : nullptr;
    if (Beam)
        for (int32 I = 0; I < BeamCars * 2 + GlowCars; ++I)
        {
            const bool bBeam = I < BeamCars * 2;
            UMaterialInstanceDynamic* const Copy = UMaterialInstanceDynamic::Create(Skin, this);
            Copy->SetScalarParameterValue(TEXT("Beam"), bBeam ? 1.f : 0.f);
            if (bBeam) Copy->SetScalarParameterValue(TEXT("Near"), BeamFromLens);
            UStaticMeshComponent* const Part = NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
            Part->SetMobility(EComponentMobility::Movable);
            Part->SetStaticMesh(bBeam ? Beam.Get() : Plane);
            Part->SetMaterial(0, Copy);
            Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Part->SetGenerateOverlapEvents(false);
            Part->SetCanEverAffectNavigation(false);
            Part->SetCastShadow(false);
            Part->bAffectDistanceFieldLighting = false;
            Part->bAffectDynamicIndirectLighting = false;
            Part->SetVisibleInRayTracing(false);
            Part->TranslucencySortPriority = 4;         // over the streaks on the road and the dome of the sky
            Part->SetVisibility(false);
            Part->SetupAttachment(Holder->GetRootComponent());
            Part->RegisterComponent();
            Parts.Add(Part);
            Skins.Add(Copy);
            Sheets.AddDefaulted();
            Paint(I, HeadTint);
        }
    UE_LOG(LogTemp, Display, TEXT("PALM_BEAMS start beams=%d glows=%d skin=%s"), Beam ? BeamCars * 2 : 0, Beam ? GlowCars : 0, !Skin ? TEXT("none") : bNew ? TEXT("new") : TEXT("old"));
}

void UPalmCarBeams::Paint(int32 I, const FLinearColor& Tint) { Skins[I]->SetVectorParameterValue(TEXT("Tint"), bNew ? Tint : Tint * Heart); }

// Each car that has its sheets keeps them. A new one waits until those of the farthest have faded.
void UPalmCarBeams::Take(TArrayView<FSheet> Of, int32 Each, int32 Most, TFunctionRef<bool(const FPalmLitCar&)> May)
{
    for (FSheet& Sheet : Of) Sheet.bWanted = false;
    TArray<int32, TInlineAllocator<GlowCars>> Few;
    for (int32 C = 0; C < Cars.Num() && Few.Num() < Most; ++C) if (May(Cars[C])) Few.Add(C);
    for (int32 Pass = 0; Pass < 2; ++Pass)
        for (const int32 C : Few)
        {
            int32 At = Of.IndexOfByPredicate([&](const FSheet& Sheet) { return Sheet.Car == Cars[C].Car; });
            if (Pass == 1 && At == INDEX_NONE)
            {
                for (int32 I = 0; I < Of.Num() && At == INDEX_NONE; I += Each) if (!Of[I].bWanted && Of[I].Share <= 0.f) At = I;
                for (int32 K = 0; K < Each && At != INDEX_NONE; ++K) { FSheet& Sheet = Of[At + K]; Sheet.Car = Cars[C].Car; Sheet.Free = Sheet.Reach = 1.f; }
            }
            for (int32 K = 0; K < Each && At != INDEX_NONE; ++K) Of[At + K].bWanted = true;
        }
}

// One beam a frame is asked how far it gets: a car before it in the queue, or a wall, ends it.
void UPalmCarBeams::Look(UWorld& World)
{
    LookAt = (LookAt + 1) % (BeamCars * 2);
    FSheet& Sheet = Sheets[LookAt];
    const FPalmLitCar* const Car = Sheet.bWanted ? Cars.FindByPredicate([&](const FPalmLitCar& Each) { return Each.Car == Sheet.Car; }) : nullptr;
    if (!Car) return;
    const FVector From = Car->At[LookAt & 1], Way = BeamWay(*Car);
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmCarBeam), false, Car->Car.Get());
    FHitResult Hit;
    Sheet.Free = World.LineTraceSingleByChannel(Hit, From + Way * 10., From + Way * BeamLong, ECC_Visibility, Query) ? float(Hit.Distance / BeamLong) : 1.f;
}

bool UPalmCarBeams::Shine(int32 I, float Glow)
{
    const bool bShow = Glow > .003f;
    Parts[I]->SetVisibility(bShow);
    if (FSheet& Sheet = Sheets[I]; bShow && FMath::Abs(Glow - Sheet.Shown) > .03f * FMath::Max(Sheet.Shown, 0.f))
    {
        Sheet.Shown = Glow;
        Skins[I]->SetScalarParameterValue(TEXT("Glow"), bNew ? Glow : Glow / Heart);
    }
    return bShow;
}

void UPalmCarBeams::PlaceBeam(int32 I, const FPalmLitCar& Car, const FVector& Eye, float Power)
{
    const FSheet& Sheet = Sheets[I];
    if (Car.Broken & (1 << (I & 1))) { Parts[I]->SetVisibility(false); return; }
    const double Long = BeamLong * Sheet.Reach;
    const FVector From = Car.At[I & 1], Way = BeamWay(Car), To = Eye - (From + Way * Long * .3);
    const double Away = FMath::Max(To.Size(), 1.);
    FVector Wide = FVector::CrossProduct(Way, To / Away);
    // A sheet that is seen from its end is no beam but a line, and from before the car it is a broad pale pane over its nose: there the lamp itself has to do. From behind
    // it goes away down the street and hides nothing. And six steps from the lens one from the side is still a white rag before whatever stands behind it.
    const double Side = Wide.Size(), Near = FMath::PointDistToSegment(Eye, From, From + Way * Long);
    const float Toward = float(FVector::DotProduct(Way, To / Away)), Front = FMath::SmoothStep(-.1f, .5f, Toward);
    const float Glow = BeamLight * Power * Sheet.Share * FMath::SmoothStep(FMath::Lerp(.03f, .14f, Front), FMath::Lerp(.12f, .5f, Front), float(Side)) * FMath::SmoothStep(300.f, 900.f, float(Near))
        * FMath::SmoothStep(.08f, .3f, Sheet.Reach) * (.75f + .35f * Front) * (1.f - FMath::SmoothStep(.7f, 1.f, float(Away / BeamsFrom)));
    if (Side < .01 || !Shine(I, Glow)) { Parts[I]->SetVisibility(false); return; }
    Wide *= (Wide.Z < 0. ? -1. : 1.) / Side;        // its upper edge stays above: the drops fall down it
    Parts[I]->SetWorldTransform(FTransform(FRotationMatrix::MakeFromXY(Way, Wide).ToQuat(), From, FVector(Long / 100., .15 + .85 * Sheet.Reach, 1.)));
}

void UPalmCarBeams::PlaceGlow(int32 I, const FPalmLitCar& Car, const FVector& Eye, float Power, float Dark, float Lens)
{
    FSheet& Sheet = Sheets[I];
    const FVector Middle = (Car.At[0] + Car.At[1] + Car.At[2] + Car.At[3]) * .25;
    const bool bRear = FVector::DotProduct(Eye - Middle, Car.Ahead) < 0.;
    // One sheet for the two lamps; with one of them broken it hangs before the other and is half as wide, and with both there is none.
    const int32 Out = (bRear ? Car.Broken >> 2 : Car.Broken) & 3, L = bRear ? 2 : 0;
    if (Out == 3) { Parts[I]->SetVisibility(false); return; }
    const FVector Mine = Out == 1 ? Car.At[L + 1] : Out == 2 ? Car.At[L] : (Car.At[L] + Car.At[L + 1]) * .5, Apart = (Car.At[L + 1] - Car.At[L]) * (Out ? .1 : 1.);
    const double Away = FMath::Max(FVector::Dist(Eye, Mine), 1.);
    const FVector To = (Eye - Mine) / Away;
    const float Facing = FMath::Abs(float(FVector::DotProduct(To, Car.Ahead)));
    if (bRear != Sheet.bRear) { Sheet.bRear = bRear; Paint(I, bRear ? RearTint : HeadTint); }
    const float Seems = float(Away) * Lens;
    // Red upon red made a queue at the lights in the rain one red mass from its first car to its last, windows and all: those that hang before one another share what one alone
    // would have. And red on a car shows by day too, no brighter than at night; it is the white of the head lamps that has to outshine the sky.
    float Before = 1.f;
    for (int32 K = BeamCars * 2; K < Sheets.Num() && bRear; ++K)
    {
        const FPalmLitCar* const Its = K != I && Sheets[K].bRear && Sheets[K].Eye == Sheet.Eye && Sheets[K].Share > 0.f ? Cars.FindByPredicate([&](const FPalmLitCar& Each) { return Each.Car == Sheets[K].Car; }) : nullptr;
        if (!Its) continue;
        const FVector There = (Its->At[2] + Its->At[3]) * .5 - Eye;
        const double Far = FMath::Max(There.Size(), 1.);
        Before += Sheets[K].Share * float(1. - FMath::SmoothStep(.3, 1.2, FVector::Dist(-There / Far, To) * FMath::Min(Far, Away) / GlowRound));
    }
    Power *= bRear ? 1.f / Before : FMath::Lerp(3.5f, 1.f, Dark);
    const float Glow = (bRear ? RearLight : HeadLight) * Power * Sheet.Share * FMath::SmoothStep(.08f, .6f, Facing) * FMath::SmoothStep(bRear ? RearNone : GlowNone, bRear ? RearWhole : GlowWhole, Seems) * (1.f - FMath::SmoothStep(.8f, 1.f, float(Away / GlowsFrom)));
    if (!Shine(I, Glow)) return;
    // Out of the glass towards the eye, or the car's own nose would cut it. Far down the street it grows: there is more of the wet air before it.
    const double Round = GlowRound * FMath::Clamp(Seems / 3500., 1., 2.4), Across = Round + .5 * FVector::CrossProduct(Apart, To).Size();
    Parts[I]->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZX(To, Apart).ToQuat(), Mine + To * FMath::Min(90., Away * .1), FVector(Across / 50., Round / 50., 1.)));
}

void UPalmCarBeams::Hide(const TCHAR* Why)
{
    if (!bShown) return;
    bShown = false;
    for (UStaticMeshComponent* Part : Parts) if (IsValid(Part)) Part->SetVisibility(false);
    for (FSheet& Sheet : Sheets) { Sheet.Car.Reset(); Sheet.Share = 0.f; Sheet.bWanted = false; }
    UE_LOG(LogTemp, Display, TEXT("PALM_BEAMS off: %s"), Why);
}

void UPalmCarBeams::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    const bool bOn = CVarBeams.GetValueOnGameThread() != 0;
    if (!bBuilt && bOn && PalmMap::Of(World).bCarLamps && Black.Look(World)) Build(*World);
    if (Sheets.Num() == 0 || !IsValid(Holder)) return;
    const float Damp = bOn ? UPalmAir::Damp(World) : 0.f;
    PalmViews::FPicture Seen[2];
    const int32 Eyes = Damp > .02f ? PalmViews::Of(*World, Seen) : 0;
    if (Eyes == 0) { Hide(bOn ? TEXT("the air is dry") : TEXT("palm.CarBeams 0")); return; }

    const FPalmCityState& City = PalmCity::Now(World);
    const bool bSpare = City.Late > .2f;
    float Lens[2] = { 1.f, 1.f };           // less than 1: a long one, all things seem nearer
    bool bCut[2] = { false, false };
    for (int32 E = 0; E < Eyes; ++E)
    {
        FVector& Was = E == 0 ? EyeWas : FilmWas;
        Lens[E] = float(FMath::Tan(Seen[E].Half) / FMath::Tan(FMath::DegreesToRadians(25.)));
        bCut[E] = FVector::DistSquared(Seen[E].At, Was) > FMath::Square(600.);
        Was = Seen[E].At;
    }
    for (FSheet& Sheet : Sheets)
    {
        if (Sheet.Eye >= Eyes) Sheet.Eye = 0;
        if (bCut[Sheet.Eye]) Sheet.Share = 0.f;     // another picture: whatever hangs there is free at once, and what comes is there from its first frame on
    }
    UPalmCarLamps::Lit(*World, Seen[0].At, GlowsFrom, GlowCars * 3, Cars);
    // Of two pictures each has its cars, the nearest to either lens first; there are no more sheets than for one.
    const auto Off = [&Seen](const FPalmLitCar& Car) { return FMath::Min(FVector::DistSquared(Car.At[0], Seen[0].At), FVector::DistSquared(Car.At[0], Seen[1].At)); };
    if (Eyes > 1) Cars.Sort([&Off](const FPalmLitCar& A, const FPalmLitCar& B) { return Off(A) < Off(B); });
    Take(TArrayView<FSheet>(Sheets).Left(BeamCars * 2), 2, bSpare ? 1 : BeamCars, [&](const FPalmLitCar& Car) { return Eyes < 2 || Seen[0].Has(Car.At[0]) || Seen[1].Has(Car.At[0]); });
    // The queue beside the camera and what stands behind it would have all of the glows, and the street ahead none.
    Take(TArrayView<FSheet>(Sheets).RightChop(BeamCars * 2), 1, bSpare ? GlowCars / 2 : GlowCars, [&](const FPalmLitCar& Car)
    {
        for (int32 E = 0; E < Eyes; ++E)
        {
            const FVector To = Car.At[0] - Seen[E].At;
            const double Away = To.Size();
            if (Away * Lens[E] > ((To | Car.Ahead) > 0. ? RearNone : GlowNone) && (To | Seen[E].Ahead) > Away * FMath::Cos(FMath::Min(Seen[E].Half + .12, 1.5))) return true;
        }
        return false;
    });
    for (int32 K = 0; K < (bCut[0] || bCut[1] ? BeamCars * 2 : 1); ++K) Look(*World);
    if (bNew && FMath::Abs(City.Rain - DropsShown) > .1f)
    {
        DropsShown = City.Rain;
        for (int32 I = 0; I < BeamCars * 2; ++I) Skins[I]->SetScalarParameterValue(TEXT("Drops"), City.Rain);
    }
    // By day a beam is lost in the light of the sky, what was left of it looked like dust on the road; and a lamp has to outshine that light to have a glow at all.
    const float Power = Damp * FMath::Max(CVarBeamsMuch.GetValueOnGameThread(), 0.f), Dark = PalmCity::Dark(World);
    int32 Now = 0;
    for (int32 I = 0; I < Sheets.Num(); ++I)
    {
        FSheet& Sheet = Sheets[I];
        const FPalmLitCar* const Car = Sheet.Car.IsValid() ? Cars.FindByPredicate([&](const FPalmLitCar& Each) { return Each.Car == Sheet.Car; }) : nullptr;
        // A sheet faces one lens. It is turned to the picture that has the car; if both have it, or neither, it stays as it is.
        if (const bool bHis = Car && Seen[0].Has(Car->At[0]); Eyes > 1 && Car && bHis != Seen[1].Has(Car->At[0])) Sheet.Eye = bHis ? 0 : 1;
        const int32 E = Sheet.Eye;
        Sheet.Share = !Car ? 0.f : bCut[E] ? (Sheet.bWanted ? 1.f : 0.f) : FMath::FInterpConstantTo(Sheet.Share, Sheet.bWanted ? 1.f : 0.f, DeltaSeconds, 3.f);
        Sheet.Reach = bCut[E] ? Sheet.Free : FMath::FInterpTo(Sheet.Reach, Sheet.Free, DeltaSeconds, 12.f);
        if (Sheet.Share <= 0.f) { Parts[I]->SetVisibility(false); if (!Sheet.bWanted) Sheet.Car.Reset(); continue; }
        if (I < BeamCars * 2) PlaceBeam(I, *Car, Seen[E].At, Power * FMath::Lerp(.12f, 1.f, Dark));
        else PlaceGlow(I, *Car, Seen[E].At, Power, Dark, Lens[E]);
        Now += Parts[I]->IsVisible() ? 1 : 0;
    }
    if (Now == 0 || bShown) return;
    bShown = true;
    UE_LOG(LogTemp, Display, TEXT("PALM_BEAMS on %s"), *Status());
}

FString UPalmCarBeams::Status() const
{
    int32 Now[2] = {}, Film = 0;
    for (int32 I = 0; I < Parts.Num(); ++I) if (Parts[I] && Parts[I]->IsVisible()) { ++Now[I < BeamCars * 2 ? 0 : 1]; Film += Sheets[I].Eye; }
    return FString::Printf(TEXT("beams=%d glows=%d film=%d cars=%d damp=%.2f dark=%.2f skin=%s"), Now[0], Now[1], Film, Cars.Num(), UPalmAir::Damp(GetWorld()), PalmCity::Dark(GetWorld()), bNew ? TEXT("new") : TEXT("old"));
}
