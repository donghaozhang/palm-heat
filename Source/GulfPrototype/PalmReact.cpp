#include "PalmReact.h"
#include "GulfCharacter.h"
#include "PalmAction.h"
#include "PalmCityState.h"
#include "PalmFear.h"
#include "PalmLife.h"
#include "PalmMapBeachTraffic.h"
#include "PalmMapBeachWk.h"
#include "PalmMantisPawn.h"
#include "PalmTrackYield.h"
#include "PalmMotion.h"
#include "PalmPed.h"
#include "PalmPopulation.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmReact, Log, All);

namespace
{
TAutoConsoleVariable<int32> CVarReact(TEXT("palm.React"), 1, TEXT("1 = people look at him, mind being pushed, run from a gun that points at them, jump out of the way of a car, chat with each other and come to look after a bang. 0 = they do not."));

TAutoConsoleVariable<int32> CVarStare(TEXT("palm.React.Stare"), 1, TEXT("1 = heads turn after a patrol car with its siren on, a helicopter, and the player's car when it races by. 0 = nobody minds them."));
TAutoConsoleVariable<int32> CVarPasses(TEXT("palm.React.Passes"), 1, TEXT("1 = people on the pavement look after the player's car at any pace above a crawl, and now and then one stops, turns with it and waves or takes a picture. 0 = only when it races by."));
TAutoConsoleVariable<int32> CVarChatRoom(TEXT("palm.React.ChatRoom"), 1, TEXT("1 = two who meet stop for a word only where they stand neither right beside the player nor before the camera, and who walks with others does not stop for a third. 0 = anywhere, as before."));

constexpr float Beat = .25f;            // they think four times a second
constexpr int32 MostOnlookers = 6;

UPalmMotionAnimInstance* Body(const ACharacter& Who) { return Cast<UPalmMotionAnimInstance>(Who.GetMesh()->GetAnimInstance()); }
bool IsStroller(const APalmPed& Ped) { return Ped.GetRole() == EPalmRole::Resident || Ped.GetRole() == EPalmRole::Beachgoer; }
bool InTheRoad(const APalmPed& Ped) { return UPalmFear::IsOn() && PalmBeachTraffic::OnCarriageway(Ped.GetActorLocation().X, Ped.GetActorLocation().Y); }
}

void UPalmReact::LookAt(APalmPed& Ped, const AActor* At, const FVector& There, double Until)
{
    FMood& Mood = Moods.FindOrAdd(&Ped);
    Mood.At = At;
    Mood.There = There;
    Mood.Until = Until;
}

void UPalmReact::Notice(APalmPed& Ped, const AActor* At, const FVector& There, float Seconds)
{
    if (CVarReact.GetValueOnGameThread()) LookAt(Ped, At, There, GetWorld()->GetTimeSeconds() + Seconds);
}

// Stands there for so long and faces it.
void UPalmReact::Stop(APalmPed& Ped, float Seconds, const FVector& Facing, double Now, FName Sign)
{
    if (InTheRoad(Ped)) { LookAt(Ped, nullptr, Facing, Now + Seconds); return; }       // the cars wait for him there: he looks and walks on
    Ped.Phase = Seconds;
    Ped.ConsumeMovementInputVector();
    Ped.Faces = Facing;
    Ped.FacesFor = Seconds;
    FMood& Mood = Moods.FindOrAdd(&Ped);
    Mood.Sign = Sign;
    Mood.SignAt = Now + .45;
}

void UPalmReact::Happened(const FVector& Where, const TCHAR* What)
{
    if (FCString::Strcmp(What, TEXT("crash")) == 0) PalmCity::Happened(this, EPalmEvent::Crash, Where);
    else if (FCString::Strcmp(What, TEXT("somebody down")) == 0) PalmCity::Happened(this, EPalmEvent::Down, Where);
    if (!CVarReact.GetValueOnGameThread()) return;
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now > SightAt + 2.) UE_LOG(LogPalmReact, Display, TEXT("PALM_REACT %s at=(%.0f,%.0f)"), What, Where.X, Where.Y);
    Sight = Where;
    SightAt = Now;
    bCalled = false;
    const bool bEachByHimself = UPalmFear::IsOn() && FCString::Strcmp(What, TEXT("alarm")) == 0;        // the heads do not all turn in one frame: UPalmFear says when
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
        if (APalmPed* const Ped = Cast<APalmPed>(Each.Get()); Ped && (!bEachByHimself || Ped->IsOfficer()) && !Ped->IsHidden() && Ped->IsAvailable() && FVector::DistSquared2D(Ped->GetActorLocation(), Where) < FMath::Square(7000.))
            LookAt(*Ped, nullptr, Where, Now + FMath::FRandRange(2.f, 4.5f));

    // The drivers. After a crash those beside it only complain.
    const bool bCrash = FCString::Strcmp(What, TEXT("crash")) == 0;
    int32 Scared = 0, Horns = 0;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
    {
        APalmVehicle* const Ride = Each.Get();
        if (!Ride) continue;
        const bool bNew = bCrash ? Now > HornsAt && Ride->IsInTraffic() && FVector::DistSquared2D(Ride->GetActorLocation(), Where) < FMath::Square(3500.) : Ride->Startle(Where);
        if (!bNew) continue;
        ++Scared;
        if (Horns >= 3 || FMath::FRand() > (bCrash ? .7f : .4f)) continue;
        ++Horns;
        Honks.Add({Ride, Now + FMath::FRandRange(.5f, 2.6f)});
    }
    if (bCrash && Horns) HornsAt = Now + 9.;
    if (Scared) UE_LOG(LogPalmReact, Display, TEXT("PALM_REACT %d drivers %s, %d of them sound the horn"), Scared, bCrash ? TEXT("near a crash") : TEXT("want to be gone"), Horns);
}

void UPalmReact::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    if (!PC || !PC->GetPawn()) return;
    APawn* const Pawn = PC->GetPawn();
    AGulfCharacter* const OnFoot = Cast<AGulfCharacter>(Pawn);
    const APalmVehicle* const Ride = Cast<APalmVehicle>(Pawn);
    AGulfCharacter* const Hero = OnFoot ? OnFoot : Ride ? Cast<AGulfCharacter>(Ride->GetDriverCharacter()) : nullptr;
    if (!Hero) return;
    const bool bOn = CVarReact.GetValueOnGameThread() != 0;
    const double Now = GetWorld()->GetTimeSeconds();
    // His own shots are told to everybody where he fires them. Those of the police are only heard; for people it is the same, once a second. So is a house that comes down,
    // and a blast of which nobody has told them.
    if (bOn && Now >= ShotsAt)
    {
        FVector From = FVector::ZeroVector;
        bool bFired = false;
        PalmCity::Since(this, SeenShots, [this, &From, &bFired](const FPalmEvent& Event)
        {
            if (Event.Kind == EPalmEvent::Collapse || Event.Kind == EPalmEvent::Blast)
            {
                if (FMath::Abs(Event.At - SightAt) < .5) return;
                From = Event.Where;
                bFired = true;
                return;
            }
            const APalmPed* const Who = Event.Kind == EPalmEvent::Shot ? Cast<APalmPed>(Event.Who.Get()) : nullptr;
            if (!Who || !Who->IsOfficer()) return;
            From = Event.Where;
            bFired = true;
        });
        if (APalmPopulation* const People = bFired ? APalmPopulation::Find(GetWorld()) : nullptr)
        {
            ShotsAt = Now + 1.;
            People->BroadcastAlarm(From);
        }
    }
    if (bOn && Now >= Thought + Beat)
    {
        const float Step = float(FMath::Min(1., Now - Thought));
        Thought = Now;
        Think(*Hero, OnFoot != nullptr, Now, Step);
        if (CVarStare.GetValueOnGameThread() != 0) Stare(*Hero, Now);
        GoesBy(CVarPasses.GetValueOnGameThread() != 0 ? Ride : nullptr, *Hero, Now);
    }
    else if (!bOn) Cheers.Reset();
    static const IConsoleVariable* const MakesWay = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.Walk.MakeWay"));
    if (bOn && Now >= Watched + .07 && (!MakesWay || MakesWay->GetInt() != 0))
    {
        Watched = Now;
        Dodge(*Hero, Pawn->GetActorLocation(), Now);
    }

    for (int32 I = Honks.Num() - 1; I >= 0; --I)
        if (Now >= Honks[I].At)
        {
            if (APalmVehicle* const Angry = Honks[I].Car.Get(); Angry && Angry->IsInTraffic()) PalmAction::Sound(Angry, TEXT("car_horn_short"), .6f);
            Honks.RemoveAtSwap(I);
        }

    // The heads. Who runs from something looks back over his shoulder.
    const UPalmFear* const Fear = UPalmFear::IsOn() ? UPalmFear::Of(GetWorld()) : nullptr;
    const FVector Eyes = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : Pawn->GetActorLocation();
    for (auto It = Moods.CreateIterator(); It; ++It)
    {
        APalmPed* const Ped = It.Key().Get();
        if (!Ped) { It.RemoveCurrent(); continue; }
        FMood& Mood = It.Value();
        if (!Mood.Sign.IsNone() && Now > Mood.SignAt + 1.5) Mood.Sign = NAME_None;        // too late for it
        UPalmMotionAnimInstance* const Its = Body(*Ped);
        if (!Its || Ped->IsHidden() || FVector::DistSquared(Ped->GetActorLocation(), Eyes) > FMath::Square(4500.)) continue;
        float Yaw = 0.f, Pitch = 0.f;
        bool bRuns = false;
        if (bOn && Ped->IsAvailable() && Now < Mood.Until && (Fear && Ped->bScared ? Fear->Looks(*Ped, bRuns) : Ped->FleeLeft <= 0.f))
        {
            const FVector Head = Ped->GetActorLocation() + FVector(0., 0., 66.), To = (Mood.At.IsValid() ? Mood.At->GetActorLocation() + FVector(0., 0., 62.) : Mood.There) - Head;
            const float Aside = float(FMath::FindDeltaAngleDegrees(Ped->GetActorRotation().Yaw, To.Rotation().Yaw));
            if (FMath::Abs(Aside) < 112.f || bRuns) { Yaw = FMath::Clamp(Aside, -68.f, 68.f); Pitch = float(FMath::Clamp(To.Rotation().Pitch, -28., 24.)); }
        }
        Mood.Yaw = FMath::FInterpTo(Mood.Yaw, Yaw, DeltaSeconds, 5.5f);
        Mood.Pitch = FMath::FInterpTo(Mood.Pitch, Pitch, DeltaSeconds, 5.5f);
        Its->HeadYaw = Mood.Yaw;
        Its->HeadPitch = Mood.Pitch;
        if (!Mood.Sign.IsNone() && Now >= Mood.SignAt && Ped->GetVelocity().SizeSquared2D() < 9.)
        {
            Ped->Motion.Gesture(Mood.Sign);
            Mood.Sign = NAME_None;
        }
    }

    // His own goes with the view, so far as a neck does; with a gun up it stays with the gun.
    if (UPalmMotionAnimInstance* const Its = OnFoot ? Body(*OnFoot) : nullptr)
    {
        float Yaw = 0.f, Pitch = 0.f;
        if (bOn && !OnFoot->IsDead() && !OnFoot->IsAiming() && OnFoot->GetCharacterMovement()->IsMovingOnGround())
        {
            const FRotator View = PC->GetControlRotation();
            const float Aside = float(FMath::FindDeltaAngleDegrees(OnFoot->GetActorRotation().Yaw, View.Yaw)), Share = OnFoot->GetVelocity().Size2D() > 420. ? .35f : .8f;
            if (FMath::Abs(Aside) < 125.f) { Yaw = FMath::Clamp(Aside * Share, -58.f, 58.f); Pitch = float(FMath::Clamp(FRotator::NormalizeAxis(View.Pitch) + 6., -22., 26.)) * Share * .7f; }
        }
        HeroYaw = FMath::FInterpTo(HeroYaw, Yaw, DeltaSeconds, 4.f);
        HeroPitch = FMath::FInterpTo(HeroPitch, Pitch, DeltaSeconds, 4.f);
        Its->HeadYaw = HeroYaw;
        Its->HeadPitch = HeroPitch;
    }
}

void UPalmReact::Think(AGulfCharacter& Hero, bool bOnFoot, double Now, float Step)
{
    const FVector P = Hero.GetActorLocation(), Goes = Hero.GetVelocity();
    const bool bArmed = Hero.GetEquippedSlot() > 0, bAims = bOnFoot && bArmed && Hero.IsAiming(), bQuiet = Hero.GetWantedLevel() == 0 && !Hero.IsDead();
    FVector Eye = P;
    FRotator View = Hero.GetControlRotation();
    if (const APlayerController* const PC = Cast<APlayerController>(Hero.GetController()); PC && bAims) PC->GetPlayerViewPoint(Eye, View);
    UPalmFear* const Fear = UPalmFear::IsOn() ? UPalmFear::Of(GetWorld()) : nullptr;

    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
    {
        APalmPed* const Ped = Cast<APalmPed>(Each.Get());
        if (!Ped || Ped->IsHidden() || !Ped->IsAvailable() || Ped->FleeLeft > 0.f || Ped->bChasing) continue;
        const FVector To = P - Ped->GetActorLocation();
        const double Away = To.Size2D();
        if (Away > 2600. || FMath::Abs(To.Z) > 250. || !bOnFoot) continue;
        FMood& Mood = Moods.FindOrAdd(Ped);
        if (Mood.WavesAt == 0.) { Mood.WavesAt = Now + FMath::FRandRange(2.f, 30.f); Mood.Next = Now + FMath::FRandRange(0.f, 3.f); }

        // A gun that points at him. Those beside him go too.
        const bool bAtHim = bAims && Away < 2200. && FVector::DotProduct((Ped->GetActorLocation() + FVector(0., 0., 30.) - Eye).GetSafeNormal(), View.Vector()) > .995;
        Mood.Aimed = bAtHim ? Mood.Aimed + Step : 0.f;
        if (Mood.Aimed > .45f && !Ped->IsOfficer())
        {
            Mood.Aimed = 0.f;
            int32 Gone = 0;
            for (const TWeakObjectPtr<ACharacter>& Beside : UPalmRoster::People(GetWorld()))
                if (APalmPed* const Next = Cast<APalmPed>(Beside.Get()); Next && !Next->IsHidden() && !Next->IsOfficer() && FVector::DistSquared2D(Next->GetActorLocation(), Ped->GetActorLocation()) < FMath::Square(520.))
                {
                    if (!Fear || !Fear->Aimed(*Next, P)) Next->Alarm(P);        // some put their hands up first
                    if (++Gone < 3) Next->Scream(.15f * Gone);
                }
            UE_LOG(LogPalmReact, Display, TEXT("PALM_REACT a gun points at %d: %d run"), Ped->GetRosterIndex(), Gone);
            continue;
        }

        if (Ped->bAsked || Ped->ReplyState != APalmPed::EReplyState::None) continue;
        const FVector Way = To.GetSafeNormal2D();
        const double Facing = FVector::DotProduct(Way, Ped->GetActorForwardVector());

        // Run into.
        if (Away < 98. && Now > Mood.MindsAt && FVector::DotProduct(Goes, -Way) > 150.)
        {
            Mood.MindsAt = Now + 10.;
            Stop(*Ped, 2.6f, P, Now, TEXT("Talk"));
            LookAt(*Ped, &Hero, P, Now + 4.);
            Ped->GetCharacterMovement()->AddImpulse(-Way * 170., true);
            PalmAction::Sound(Ped, Ped->IsOfficer() ? TEXT("cop_shout") : Ped->GetRosterIndex() < 40 ? TEXT("insult_m") : TEXT("insult_f"), .6f);
            static const TCHAR* const Says[] = {TEXT("Hey, watch it!"), TEXT("Mind where you're going!"), TEXT("Excuse me?!")};
            Hero.Feedback(Ped->ContextLabel() + TEXT(": ") + Says[FMath::RandHelper(UE_ARRAY_COUNT(Says))]);
            UE_LOG(LogPalmReact, Display, TEXT("PALM_REACT pushed %d"), Ped->GetRosterIndex());
            continue;
        }

        // He comes by.
        if (Away < 430. && Facing > .2 && bQuiet && !bArmed && !Ped->IsOfficer() && Now > Mood.WavesAt && Now > WavedAt + 11. && Goes.Size2D() < 330.)
        {
            Mood.WavesAt = Now + 80.;
            WavedAt = Now;
            Stop(*Ped, 2.2f, P, Now, TEXT("Wave"));
            LookAt(*Ped, &Hero, P, Now + 3.);
            PalmAction::Sound(Ped, Ped->GetRosterIndex() < 40 ? TEXT("greet_m") : TEXT("greet_f"), .5f);
            UE_LOG(LogPalmReact, Display, TEXT("PALM_REACT %d waves at him"), Ped->GetRosterIndex());
            continue;
        }
        if (Now > Mood.Next && Now > Mood.Until && Away < (bArmed ? 1500. : 950.) && Facing > -.1)
        {
            Mood.Next = Now + FMath::FRandRange(4.f, 11.f);
            if (bArmed || FMath::FRand() < .6f) LookAt(*Ped, &Hero, P, Now + FMath::FRandRange(1.3f, bArmed ? 5.f : 3.2f));
        }
    }
    Meet(P, Now);
    if (FVector::DistSquared2D(P, Sight) < FMath::Square(10000.)) Call(Now);
    Watch(Now);
}

// A car comes at them: a few quick steps to the side it is not on, and a word after it. One in five notices it late. The drivers in the traffic see to it
// themselves that nobody is hurt, so long as they are calm.
void UPalmReact::Dodge(AGulfCharacter& Hero, const FVector& Near, double Now)
{
    struct FComing { const APalmVehicle* Car; FVector2D Place, Way, Half; double Goes, Z; };
    TArray<FComing, TInlineAllocator<16>> Coming;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
    {
        const APalmVehicle* const Car = Each.Get();
        if (!Car || Car->GetVehicleKind() == EPalmVehicleKind::Boat || Car->GetVehicleKind() == EPalmVehicleKind::Helicopter) continue;
        const FVector P = Car->GetActorLocation();
        // From rest a crawler can meet a walker before the ordinary
        // 9 km/h car trigger, especially in reverse. Use expected travel
        // only for this decision. The hull must still stop at a person.
        const auto* Tank = Car->IsTracked() ? Cast<APalmMantisPawn>(Car) : nullptr;
        const double Goes = Tank ? Tank->TrackApproach() : Car->GetSignedSpeed();
        if (FMath::Abs(Goes) < (Tank ? 65. : Car->IsInTraffic() ? 1000. : 250.) || FVector::DistSquared2D(P, Near) > FMath::Square(9000.)) continue;
        const UBoxComponent* const Box = Cast<UBoxComponent>(Car->GetRootComponent());
        const FVector Half = Box ? Box->GetScaledBoxExtent() : Car->GetHullExtentOld();
        Coming.Add({Car, FVector2D(P), FVector2D(Car->GetActorForwardVector() * FMath::Sign(Goes)).GetSafeNormal(), FVector2D(Half), FMath::Abs(Goes), P.Z});
    }
    int32 Went = 0;
    if (!Coming.IsEmpty())
        for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
        {
            APalmPed* const Ped = Cast<APalmPed>(Each.Get());
            if (!Ped || Ped->IsHidden() || !Ped->IsAvailable()) continue;
            FMood& Mood = Moods.FindOrAdd(Ped);
            const FVector P = Ped->GetActorLocation();
            const int32 Who = Ped->GetRosterIndex();
            const double Sees = Who % 5 == 3 ? .35 : .95 + .08 * (Who % 4);        // seconds before it is there
            for (const FComing& Car : Coming)
            {
                const FVector2D To = FVector2D(P) - Car.Place, Right(-Car.Way.Y, Car.Way.X);
                const double On = FVector2D::DotProduct(To, Car.Way) - Car.Half.X;
                const double Off = FVector2D::DotProduct(To, Right);
                const bool Crawler = Car.Car->IsTracked();
                if (Now < (Crawler ? Mood.TracksAt : Mood.DodgesAt) || FMath::Abs(P.Z - Car.Z) > 220.) continue;
                const double Wide = Car.Half.Y + (Crawler ? 82. : Ped->bAsked ? 10. : 75.);
                double Across = 0.;
                if (Crawler)
                {
                    const FVector2D Walk(Ped->GetVelocity());
                    Across = FVector2D::DotProduct(Walk,Right);
                    if (!FPalmTrackYield::Risk(On,Off,Car.Half.X*2.,Car.Half.Y,Car.Goes,
                        FVector2D::DotProduct(Walk,Car.Way),Across)) continue;
                    // Other walkers can hear the engine too. Walls and
                    // intervening vehicles still block this local reaction.
                    FCollisionQueryParams Sense(SCENE_QUERY_STAT(PalmTracksAhead),false,Ped);
                    Sense.AddIgnoredActor(Car.Car);
                    FHitResult Screen;
                    int32 Skipped = 0;
                    while (GetWorld()->LineTraceSingleByChannel(Screen,P,Car.Car->GetActorLocation(),ECC_Visibility,Sense)
                        && Cast<APalmPed>(Screen.GetActor()) && Skipped++ < 5)
                        Sense.AddIgnoredActor(Screen.GetActor());
                    if (Screen.bBlockingHit) continue;
                }
                else if (On < -80. || On > Car.Goes * Sees || FMath::Abs(Off) > Wide) continue;

                // The side he is nearer to; from the middle, off the road.
                double Side = Off < 0. ? -1. : 1.;
                if (Crawler && FMath::Abs(Off)<40. && FMath::Abs(Across)>48.) Side = FMath::Sign(Across);
                else if (FMath::Abs(Off) < 35.)
                {
                    double Left = 0., Other = 0.;
                    PalmBeachTraffic::OnCarriageway(P.X - Right.X * 260., P.Y - Right.Y * 260., &Left);
                    PalmBeachTraffic::OnCarriageway(P.X + Right.X * 260., P.Y + Right.Y * 260., &Other);
                    if (Left != Other) Side = Other > Left ? 1. : -1.;
                }
                const double Edge = Crawler ? FMath::Max(Wide+115.,FMath::Abs(Off)+85.) : Wide+70.;
                const auto Goal = [&](double Which, double Forward = 40.)
                {
                    return P + FVector(Right, 0.) * (Which * Edge - Off) + FVector(Car.Way, 0.) * Forward;
                };
                const auto IsWall = [&](const FVector& End)
                {
                    FHitResult Hit;
                    FCollisionQueryParams Query(NAME_None, false, Ped);
                    if (Crawler)
                    {
                        Query.AddIgnoredActor(Car.Car);
                        return GetWorld()->SweepTestByChannel(P,End,FQuat::Identity,ECC_Pawn,
                            FCollisionShape::MakeCapsule(30.f,45.f),Query);
                    }
                    return GetWorld()->SweepSingleByObjectType(Hit, P, End, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(30.f, 45.f), Query);
                };
                FVector Destination = Goal(Side);
                if (IsWall(Destination))
                {
                    if (Crawler && !IsWall(Goal(Side,155.))) Destination = Goal(Side,155.);
                    else if (Crawler && !IsWall(Goal(Side,-95.))) Destination = Goal(Side,-95.);
                    else if (Crawler && FMath::Abs(Off)<Wide &&
                        !IsWall(P+FVector(Right,0.)*(Side*Wide-Off)))
                        Destination = P+FVector(Right,0.)*(Side*Wide-Off);
                    else if (FMath::Abs(Off) <= Car.Half.Y + 36. && !IsWall(Goal(-Side))) Destination = Goal(-Side);
                    else continue;
                }
                if (Crawler)
                {
                    Mood.TracksAt = Now + .36;
                    Ped->Swerve = 0.f;
                    UE_LOG(LogPalmReact,Display,TEXT("PALM_TRACKYIELD who=%d ahead=%.1f side=%.1f across=%.1f t=%.3f"),
                        Who,On,Off,Across,Now);
                }
                Mood.DodgesAt = Now + 2.2;
                Mood.Sign = NAME_None;
                Ped->ReplyState = APalmPed::EReplyState::None;
                Ped->bFollowing = false;
                Ped->Phase = Ped->FacesFor = 0.f;
                const bool bRuns = Ped->FleeLeft > .7f;         // from something else, and he goes on with it
                Ped->FleeLeft = FMath::Max(Ped->FleeLeft, .7f);
                Ped->ThinkTimer = Ped->bChasing ? 1.14f : .74f;      // UPalmSquad has him back from .4 on
                Ped->LastPosition = P;
                Ped->Goal = bRuns && !Crawler ? P + (Destination - P).GetSafeNormal2D() * FMath::Min(Ped->FleeLeft * 500., 3500.) : Destination;
                if (Ped->IsCrouched()) Ped->UnCrouch();         // an officer behind his cover: crouched he would only creep
                UCharacterMovementComponent* const Legs = Ped->GetCharacterMovement();
                Legs->MaxWalkSpeed = 500.f;
                const FVector Away = (Ped->Goal - P).GetSafeNormal2D();
                if (Legs->IsMovingOnGround() && (!Crawler || FVector::DotProduct(Legs->Velocity,Away)<330.))
                    Legs->Velocity = Away * 330.;
                ++Went;
                if (Car.Goes > 1100. && Went < 3 && !Ped->IsOfficer()) Ped->Scream(.05f + .2f * Went);
                if (Car.Car->GetDriverCharacter() == &Hero && Now > WordAt) { WordAt = Now + 5.; Words.Add({Ped, Car.Car, Now + 1.7}); }
                break;
            }
        }
    if (Went) UE_LOG(LogPalmReact, Display, TEXT("PALM_REACT %d out of the way of a car"), Went);

    for (int32 I = Words.Num() - 1; I >= 0; --I)
        if (Now >= Words[I].At)
        {
            APalmPed* const Ped = Words[I].Ped.Get();
            const APalmVehicle* const Car = Words[I].Car.Get();
            Words.RemoveAtSwap(I);
            if (!Ped || !Car || Ped->IsHidden() || !Ped->IsAvailable() || Ped->bAsked || Ped->bChasing || Ped->FleeLeft > .5f || FVector::DistSquared2D(Ped->GetActorLocation(), Car->GetActorLocation()) > FMath::Square(5000.)) continue;
            Ped->FleeLeft = 0.f;
            Stop(*Ped, 2.8f, Car->GetActorLocation(), Now, TEXT("Talk"));
            LookAt(*Ped, Car, Car->GetActorLocation(), Now + 3.5);
            PalmAction::Sound(Ped, Ped->IsOfficer() ? TEXT("cop_shout") : Ped->GetRosterIndex() < 40 ? TEXT("insult_m") : TEXT("insult_f"), .7f);
        }
}

// Something loud goes by. Most look after it, each a moment later than the next; with a siren some who walk stop for it.
void UPalmReact::Stare(const AGulfCharacter& Hero, double Now)
{
    struct FLoud { const APalmVehicle* Car; FVector At; double Reach; bool bSiren; };
    TArray<FLoud, TInlineAllocator<8>> Loud;
    const FVector Here = Hero.GetActorLocation();
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
    {
        const APalmVehicle* const Car = Each.Get();
        if (!Car || Car->IsHidden() || Loud.Num() >= 8) continue;
        const FVector P = Car->GetActorLocation();
        if (FVector::DistSquared2D(P, Here) > FMath::Square(12000.)) continue;
        const bool bFlies = Car->GetVehicleKind() == EPalmVehicleKind::Helicopter, bSiren = Car->IsResponding();
        const double Goes = FMath::Abs(double(Car->GetSignedSpeed()));
        if (bFlies ? P.Z > Here.Z + 700. : bSiren ? Goes > 350. : Car->GetDriverCharacter() == &Hero && Goes > 1900.) Loud.Add({Car, P, bFlies ? 7500. : bSiren ? 3600. : 2400., bSiren && !bFlies});
    }
    if (Loud.IsEmpty()) return;
    int32 Looks = 0;
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
    {
        APalmPed* const Ped = Cast<APalmPed>(Each.Get());
        if (!Ped || Ped->IsHidden() || !Ped->IsAvailable() || Ped->IsOfficer() || Ped->FleeLeft > 0.f || Ped->bAsked || Ped->ReplyState != APalmPed::EReplyState::None) continue;
        const FVector P = Ped->GetActorLocation();
        for (const FLoud& Its : Loud)
        {
            if (FVector::DistSquared2D(P, Its.At) > FMath::Square(Its.Reach)) continue;
            FMood& Mood = Moods.FindOrAdd(Ped);
            if (Now < Mood.StaresAt) break;
            if (FMath::FRand() < .45f) break;       // perhaps the next moment
            Mood.StaresAt = Now + FMath::FRandRange(8.f, 16.f);
            LookAt(*Ped, Its.Car, FVector::ZeroVector, Now + FMath::FRandRange(2.2f, 4.2f));
            ++Looks;
            if (Its.bSiren && Ped->MayAsk() && Ped->Phase <= 0.f && Ped->GetVelocity().SizeSquared2D() < FMath::Square(190.) && FMath::FRand() < .4f) Stop(*Ped, FMath::FRandRange(2.f, 3.6f), Its.At, Now);
            break;
        }
    }
    if (Looks && Now > StaredAt + 5.)
    {
        StaredAt = Now;
        UE_LOG(LogPalmReact, Display, TEXT("PALM_REACT %d look after something loud"), Looks);
    }
}

// The player's car goes by at an ordinary pace. Most of those on the pavement look after it, each when it is his turn. Of those whom it is still to come to now and then one stops,
// turns with it, and waves or takes a picture.
void UPalmReact::GoesBy(const APalmVehicle* Car, const AGulfCharacter& Hero, double Now)
{
    for (int32 I = Cheers.Num() - 1; I >= 0; --I)
    {
        APalmPed* const Ped = Cheers[I].Ped.Get();
        const APalmVehicle* const His = Cheers[I].Car.Get();
        if (!Ped || !His || !Ped->IsAvailable() || Ped->IsHidden() || Ped->bAsked || Ped->bScared || Ped->FleeLeft > 0.f || Ped->Phase <= 0.f) { Cheers.RemoveAtSwap(I); continue; }
        Ped->Faces = His->GetActorLocation();
        Ped->FacesFor = .5f;
    }
    const double Goes = Car ? FMath::Abs(double(Car->GetSignedSpeed())) : 0.;
    if (Goes < 350. || Car->GetVehicleKind() == EPalmVehicleKind::Boat || Car->GetVehicleKind() == EPalmVehicleKind::Helicopter) return;
    const FVector P = Car->GetActorLocation(), Way = (Car->GetActorForwardVector() * FMath::Sign(Car->GetSignedSpeed())).GetSafeNormal2D(), Right(-Way.Y, Way.X, 0.);
    const bool bCheers = Now >= CheersAt && Cheers.Num() < 2 && Goes < 2300. && Hero.GetWantedLevel() == 0 && PalmCity::QuietFor(this) > 12.;
    constexpr double Early = 2.7;       // so many seconds before it is there he has to make up his mind
    APalmPed* Best = nullptr;
    double BestIn = 0.;
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
    {
        APalmPed* const Ped = Cast<APalmPed>(Each.Get());
        if (!Ped || Ped->IsHidden() || !Ped->IsAvailable() || Ped->IsOfficer() || Ped->FleeLeft > 0.f || Ped->bScared || Ped->bAsked || Ped->ReplyState != APalmPed::EReplyState::None) continue;
        const FVector To = Ped->GetActorLocation() - P;
        const double Aside = FMath::Abs(FVector::DotProduct(To, Right)), In = FVector::DotProduct(To, Way) / Goes;
        if (Aside > 1500. || FMath::Abs(To.Z) > 350. || In > 3.6 || In < -.5) continue;
        if (In < 1.3)
        {
            FMood& Mood = Moods.FindOrAdd(Ped);
            if (Now < Mood.StaresAt || FMath::FRand() < .4f) continue;      // or the next moment
            Mood.StaresAt = Now + FMath::FRandRange(14.f, 30.f);
            if (FMath::FRand() < .35f) continue;        // to him it is only a car
            LookAt(*Ped, Car, FVector::ZeroVector, Now + FMath::FRandRange(2.2f, 4.f));
            ++LookedAfter;
        }
        else if (bCheers && In > 2. && Aside > 250. && (!Best || FMath::Abs(In - Early) < FMath::Abs(BestIn - Early)) && Ped->MayAsk() && IsStroller(*Ped) && !InTheRoad(*Ped) && Ped->GetVelocity().SizeSquared2D() < FMath::Square(200.) &&
            !Onlookers.ContainsByPredicate([Ped](const FOnlooker& O) { return O.Ped == Ped; }) && !Chats.ContainsByPredicate([Ped](const FChat& C) { return C.One == Ped || C.Other == Ped; }))
        {
            Best = Ped;
            BestIn = In;
        }
    }
    if (Best)
    {
        const UPalmLife* const Life = UPalmLife::Of(GetWorld());
        const bool bPicture = Life && ++Cheered % 3 != 0 && Life->HasFreeHands(*Best);
        CheersAt = Now + FMath::FRandRange(4.5f, 8.f);
        Stop(*Best, float(BestIn) + (bPicture ? 2.4f : 1.8f), P, Now, bPicture ? NAME_None : FName(TEXT("Wave")));
        FMood& Mood = Moods.FindOrAdd(Best);
        if (!bPicture) Mood.SignAt = Now + FMath::Max(.45, BestIn - 1.);
        Mood.StaresAt = Now + 25.;
        LookAt(*Best, Car, FVector::ZeroVector, Now + BestIn + 2.4);
        Cheers.Add({Best, Car, bPicture});
        UE_LOG(LogPalmReact, Display, TEXT("PALM_REACT %d stops for his car and %s kmh=%.0f in=%.1f at=(%.0f,%.0f)"), Best->GetRosterIndex(), bPicture ? TEXT("takes a picture") : TEXT("waves"), Goes * .036, BestIn, Best->GetActorLocation().X,
            Best->GetActorLocation().Y);
    }
    if (LookedAfter > 0 && Now > PassedAt + 6.)
    {
        PassedAt = Now;
        UE_LOG(LogPalmReact, Display, TEXT("PALM_REACT %d look after his car kmh=%.0f"), LookedAfter, Goes * .036);
        LookedAfter = 0;
    }
}

// Two who walk past each other stop for a word.
void UPalmReact::Meet(const FVector& Near, double Now)
{
    for (int32 I = Chats.Num() - 1; I >= 0; --I)
    {
        FChat& Chat = Chats[I];
        APalmPed* const One = Chat.One.Get();
        APalmPed* const Other = Chat.Other.Get();
        const bool bGoesOn = One && Other && One->IsAvailable() && Other->IsAvailable() && One->FleeLeft <= 0.f && Other->FleeLeft <= 0.f && One->ReplyState == APalmPed::EReplyState::None &&
            Other->ReplyState == APalmPed::EReplyState::None && !One->bAsked && !Other->bAsked && One->Phase > 0.f && Other->Phase > 0.f;
        if (!bGoesOn || Now > Chat.Until)
        {
            for (APalmPed* const Left : {One, Other})          // whoever is left does not talk to the air
                if (Left && Left->IsAvailable() && !Left->bAsked && Left->ReplyState == APalmPed::EReplyState::None && Left->FacesFor > 0.f)
                {
                    Left->FacesFor = 0.f;
                    Left->Phase = FMath::Min(Left->Phase, .8f);
                }
            Chats.RemoveAtSwap(I);
            continue;
        }
        if (Now < Chat.Next) continue;
        Chat.bOther = !Chat.bOther;
        Chat.Next = Now + FMath::FRandRange(2.4f, 4.2f);
        (Chat.bOther ? Other : One)->Motion.Gesture(TEXT("Talk"));
    }
    if (Chats.Num() >= 3) return;
    const bool bRoom = CVarChatRoom.GetValueOnGameThread() != 0;
    const UPalmLife* const Life = bRoom ? UPalmLife::Of(GetWorld()) : nullptr;
    FVector Lens = Near;
    FRotator LensWay;
    float LensFov = 0.f;
    if (const APlayerController* const PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager && !PalmBeachWalk::View(*PC, Lens, LensWay, LensFov)) Lens = PC->PlayerCameraManager->GetCameraLocation();
    const auto IsInTheWay = [&Near, &Lens](const FVector& At) { return FVector::DistSquared2D(At, Near) < FMath::Square(480.) || FMath::PointDistToSegment(FVector(At.X, At.Y, 0.), FVector(Lens.X, Lens.Y, 0.), FVector(Near.X, Near.Y, 0.)) < 300. || FVector::DistSquared2D(At, Lens) < FMath::Square(620.); };
    TArray<APalmPed*, TInlineAllocator<48>> Free;
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
        if (APalmPed* const Ped = Cast<APalmPed>(Each.Get()); Ped && Ped->MayAsk() && IsStroller(*Ped) && FVector::DistSquared2D(Ped->GetActorLocation(), Near) < FMath::Square(6500.) && Now > Moods.FindOrAdd(Ped).ChatsAt && !InTheRoad(*Ped) &&
            !Onlookers.ContainsByPredicate([Ped](const FOnlooker& O) { return O.Ped == Ped; }))
            Free.Add(Ped);
    for (int32 I = 0; I < Free.Num(); ++I)
        for (int32 K = I + 1; K < Free.Num(); ++K)
        {
            const FVector To = Free[K]->GetActorLocation() - Free[I]->GetActorLocation();
            if (To.SizeSquared2D() > FMath::Square(270.) || To.SizeSquared2D() < FMath::Square(75.) || FMath::Abs(To.Z) > 60.) continue;
            bool bLeads = false;
            if (bRoom && (IsInTheWay(Free[I]->GetActorLocation() + To * .5) || (Life && (Life->MateOf(*Free[I], bLeads) || Life->MateOf(*Free[K], bLeads))))) continue;
            for (APalmPed* const Ped : {Free[I], Free[K]}) Moods.FindOrAdd(Ped).ChatsAt = Now + FMath::FRandRange(25.f, 50.f);
            if (FMath::FRand() > .6f) continue;
            const float Seconds = FMath::FRandRange(8.f, 17.f);
            Stop(*Free[I], Seconds, Free[K]->GetActorLocation(), Now, TEXT("Talk"));
            Stop(*Free[K], Seconds, Free[I]->GetActorLocation(), Now);
            LookAt(*Free[I], Free[K], FVector::ZeroVector, Now + Seconds);
            LookAt(*Free[K], Free[I], FVector::ZeroVector, Now + Seconds);
            PalmAction::Sound(Free[I], Free[I]->GetRosterIndex() < 40 ? TEXT("greet_m") : TEXT("greet_f"), .35f);
            Chats.Add({Free[I], Free[K], Now + Seconds, Now + 3.4, false});
            UE_LOG(LogPalmReact, Display, TEXT("PALM_REACT %d and %d chat for %.0f s at=(%.0f,%.0f)"), Free[I]->GetRosterIndex(), Free[K]->GetRosterIndex(), Seconds, Free[I]->GetActorLocation().X, Free[I]->GetActorLocation().Y);
            return;
        }
}

// It has been quiet for a while: those who live here come nearer, each straight on from where he is, and not on to the road.
void UPalmReact::Call(double Now)
{
    UPalmFear* const Fear = UPalmFear::IsOn() ? UPalmFear::Of(GetWorld()) : nullptr;
    if (bCalled || Now < SightAt + (Fear ? 15. : 8.)) return;       // where they have been afraid it takes longer
    bCalled = true;
    if (Now > SightAt + 60.) return;
    Onlookers.Reset();
    int32 Came = 0;
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
    {
        APalmPed* const Ped = Cast<APalmPed>(Each.Get());
        if (!Ped || !IsStroller(*Ped) || !Ped->IsAvailable() || Ped->IsHidden() || Ped->bAsked || Ped->bFollowing || Ped->IsTaken() || Onlookers.Num() >= MostOnlookers) continue;
        const FVector P = Ped->GetActorLocation(), From = P - Sight;
        const double Far = From.Size2D();
        if (Far < 1300. || Far > 6500. || FMath::Abs(From.Z) > 400.) continue;
        const FVector Way = From.GetSafeNormal2D();
        double Stand = 1050. + 80. * Came;
        const auto OnRoad = [this, &Way](double At, double Least) { double Off = 1.e9; return PalmBeachTraffic::OnCarriageway(Sight.X + Way.X * At, Sight.Y + Way.Y * At, &Off) || Off < Least; };
        if (Fear)       // as far as the kerb on his side: nobody crosses the road for it
        {
            const double Nearest = Stand;
            for (Stand = Far; Stand - 160. >= Nearest && !OnRoad(Stand - 160., 60.); Stand -= 160.) {}
        }
        else while (Stand < Far - 250. && OnRoad(Stand, 0.)) Stand += 140.;
        if (Stand > Far - 200.) continue;
        FVector Spot = Sight + Way * Stand;
        Spot.Z = P.Z;
        FHitResult Hit;
        const FCollisionQueryParams Query(NAME_None, false, Ped);
        if (GetWorld()->SweepSingleByObjectType(Hit, P, Spot, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(32.f, 45.f), Query)) continue;
        if (Fear && !Fear->Release(*Ped)) continue;
        Ped->FleeLeft = 0.f;
        Ped->Phase = 0.f;
        Ped->Goal = Spot;
        Ped->GetCharacterMovement()->MaxWalkSpeed = 190.f + 9.f * (Ped->GetRosterIndex() % 5);
        LookAt(*Ped, nullptr, Sight, Now + 40.);
        Onlookers.Add({Ped, Spot, Now + 34.});
        ++Came;
    }
    if (Came) UE_LOG(LogPalmReact, Display, TEXT("PALM_REACT %d come to look at=(%.0f,%.0f)"), Came, Sight.X, Sight.Y);
}

void UPalmReact::Watch(double Now)
{
    for (int32 I = Onlookers.Num() - 1; I >= 0; --I)
    {
        FOnlooker& Each = Onlookers[I];
        APalmPed* const Ped = Each.Ped.Get();
        const bool bMoved = Ped && FVector::DistSquared2D(Ped->GetActorLocation(), Each.Spot) > FMath::Square(7000.);      // to another street, while nobody saw it
        if (bMoved) Moods.FindOrAdd(Ped).Until = 0.;
        if (!Ped || bMoved || Ped->IsHidden() || !Ped->IsAvailable() || Ped->FleeLeft > 0.f || Ped->bAsked || Ped->ReplyState != APalmPed::EReplyState::None) { Onlookers.RemoveAtSwap(I); continue; }
        if (Now > Each.Until)
        {
            Ped->NextStop();
            Onlookers.RemoveAtSwap(I);
            continue;
        }
        if (!Each.bThere)
        {
            if (FVector::DistSquared2D(Ped->GetActorLocation(), Each.Spot) < FMath::Square(140.) && !InTheRoad(*Ped))
            {
                const float Stays = FMath::FRandRange(9.f, 20.f);
                Each.bThere = true;
                Each.Until = Now + Stays;
                Stop(*Ped, Stays, Sight, Now, FMath::FRand() < .6f ? FName(TEXT("Talk")) : FName());
            }
            else if (!Ped->Goal.Equals(Each.Spot, 1.))       // he took another way round something
            {
                if (++Each.Tries > 12) Each.Until = Now;
                else if (Each.Tries % 3 == 0) { Ped->Goal = Each.Spot; Ped->Phase = 0.f; }
            }
        }
        else if (FMath::FRand() < .03f) Ped->Motion.Gesture(TEXT("Talk"));
    }
}
