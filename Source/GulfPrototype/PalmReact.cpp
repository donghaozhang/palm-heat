#include "PalmReact.h"
#include "GulfCharacter.h"
#include "PalmAction.h"
#include "PalmMapBeachTraffic.h"
#include "PalmMotion.h"
#include "PalmPed.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmReact, Log, All);

namespace
{
TAutoConsoleVariable<int32> CVarReact(TEXT("palm.React"), 1, TEXT("1 = people look at him, mind being pushed, run from a gun that points at them, chat with each other and come to look after a bang. 0 = they do not."));

constexpr float Beat = .25f;            // they think four times a second
constexpr int32 MostOnlookers = 6;

UPalmMotionAnimInstance* Body(const ACharacter& Who) { return Cast<UPalmMotionAnimInstance>(Who.GetMesh()->GetAnimInstance()); }
bool IsStroller(const APalmPed& Ped) { return Ped.GetRole() == EPalmRole::Resident || Ped.GetRole() == EPalmRole::Beachgoer; }
}

void UPalmReact::LookAt(APalmPed& Ped, const AActor* At, const FVector& There, double Until)
{
    FMood& Mood = Moods.FindOrAdd(&Ped);
    Mood.At = At;
    Mood.There = There;
    Mood.Until = Until;
}

// Stands there for so long and faces it.
void UPalmReact::Stop(APalmPed& Ped, float Seconds, const FVector& Facing, double Now, FName Sign)
{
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
    if (!CVarReact.GetValueOnGameThread()) return;
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now > SightAt + 2.) UE_LOG(LogPalmReact, Display, TEXT("PALM_REACT %s at=(%.0f,%.0f)"), What, Where.X, Where.Y);
    Sight = Where;
    SightAt = Now;
    bCalled = false;
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
        if (APalmPed* const Ped = Cast<APalmPed>(Each.Get()); Ped && !Ped->IsHidden() && Ped->IsAvailable() && FVector::DistSquared2D(Ped->GetActorLocation(), Where) < FMath::Square(7000.))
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
    if (bOn && Now >= Thought + Beat)
    {
        const float Step = float(FMath::Min(1., Now - Thought));
        Thought = Now;
        Think(*Hero, OnFoot != nullptr, Now, Step);
    }

    for (int32 I = Honks.Num() - 1; I >= 0; --I)
        if (Now >= Honks[I].At)
        {
            if (APalmVehicle* const Angry = Honks[I].Car.Get(); Angry && Angry->IsInTraffic()) PalmAction::Sound(Angry, TEXT("car_horn_short"), .6f);
            Honks.RemoveAtSwap(I);
        }

    // The heads.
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
        if (bOn && Ped->IsAvailable() && Now < Mood.Until && Ped->FleeLeft <= 0.f)
        {
            const FVector Head = Ped->GetActorLocation() + FVector(0., 0., 66.), To = (Mood.At.IsValid() ? Mood.At->GetActorLocation() + FVector(0., 0., 62.) : Mood.There) - Head;
            const float Aside = float(FMath::FindDeltaAngleDegrees(Ped->GetActorRotation().Yaw, To.Rotation().Yaw));
            if (FMath::Abs(Aside) < 112.f) { Yaw = FMath::Clamp(Aside, -68.f, 68.f); Pitch = float(FMath::Clamp(To.Rotation().Pitch, -28., 24.)); }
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
                    Next->Alarm(P);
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
    TArray<APalmPed*, TInlineAllocator<48>> Free;
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
        if (APalmPed* const Ped = Cast<APalmPed>(Each.Get()); Ped && Ped->MayAsk() && IsStroller(*Ped) && FVector::DistSquared2D(Ped->GetActorLocation(), Near) < FMath::Square(6500.) && Now > Moods.FindOrAdd(Ped).ChatsAt &&
            !Onlookers.ContainsByPredicate([Ped](const FOnlooker& O) { return O.Ped == Ped; }))
            Free.Add(Ped);
    for (int32 I = 0; I < Free.Num(); ++I)
        for (int32 K = I + 1; K < Free.Num(); ++K)
        {
            const FVector To = Free[K]->GetActorLocation() - Free[I]->GetActorLocation();
            if (To.SizeSquared2D() > FMath::Square(270.) || To.SizeSquared2D() < FMath::Square(75.) || FMath::Abs(To.Z) > 60.) continue;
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
    if (bCalled || Now < SightAt + 8.) return;
    bCalled = true;
    if (Now > SightAt + 60.) return;
    Onlookers.Reset();
    int32 Came = 0;
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
    {
        APalmPed* const Ped = Cast<APalmPed>(Each.Get());
        if (!Ped || !IsStroller(*Ped) || !Ped->IsAvailable() || Ped->IsHidden() || Ped->bAsked || Ped->bFollowing || Onlookers.Num() >= MostOnlookers) continue;
        const FVector P = Ped->GetActorLocation(), From = P - Sight;
        const double Far = From.Size2D();
        if (Far < 1300. || Far > 6500. || FMath::Abs(From.Z) > 400.) continue;
        const FVector Way = From.GetSafeNormal2D();
        double Stand = 1050. + 80. * Came;
        while (Stand < Far - 250. && PalmBeachTraffic::OnCarriageway(Sight.X + Way.X * Stand, Sight.Y + Way.Y * Stand)) Stand += 140.;
        if (Stand > Far - 200.) continue;
        FVector Spot = Sight + Way * Stand;
        Spot.Z = P.Z;
        FHitResult Hit;
        const FCollisionQueryParams Query(NAME_None, false, Ped);
        if (GetWorld()->SweepSingleByObjectType(Hit, P, Spot, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(32.f, 45.f), Query)) continue;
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
            if (FVector::DistSquared2D(Ped->GetActorLocation(), Each.Spot) < FMath::Square(140.))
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
