#include "PalmPed.h"
#include "PalmWantedNow.h"
#include "PalmPoliceLook.h"
namespace PalmLaw { FVector Way(const APalmPed& Man, const FVector& Goal); }
#include "PalmAction.h"
#include "GulfCharacter.h"
#include "PalmFear.h"
#include "PalmGaze.h"
#include "PalmMapBeachTraffic.h"
#include "PalmMelee.h"
#include "PalmPoliceDoor.h"
#include "PalmPoliceFire.h"
#include "PalmPopulation.h"
#include "PalmPoseRate.h"
#include "PalmRide.h"
#include "PalmRoster.h"
#include "PalmSquad.h"
#include "PalmStagger.h"
#include "PalmVehicle.h"

#include "PalmMapBeachWk.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

APalmPed::APalmPed()
{
    PrimaryActorTick.bCanEverTick=true;
    GetCapsuleComponent()->InitCapsuleSize(32,92);
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera,ECR_Ignore);
    GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    AGulfCharacter::SetupAnimationDriver(GetMesh());
    Outfit=CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("ResidentOutfit"));
    Outfit->SetupAttachment(GetMesh());
    Outfit->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Outfit->SetGenerateOverlapEvents(false);
    Outfit->SetCanEverAffectNavigation(false);
    Outfit->SetCullDistance(17000.f);
    auto* Move=GetCharacterMovement();
    Move->bRunPhysicsWithNoController=true;
    Move->bOrientRotationToMovement=true;
    Move->RotationRate=FRotator(0,330,0);
    Move->MaxWalkSpeed=145.f;
    Move->MaxAcceleration=600.f;
    Move->GroundFriction=2.7f;
    Move->BrakingDecelerationWalking=470.f;
    AGulfCharacter::ConfigureGroundContact(Move);
    Move->GetNavAgentPropertiesRef().bCanCrouch=true;       // the police get down behind a car; nobody else ever asks for it
    Move->SetCrouchedHalfHeight(59.f);
    Move->MaxWalkSpeedCrouched=150.f;
    AutoPossessAI=EAutoPossessAI::Disabled;
}

bool APalmPed::InitializePed(int32 Preset,EPalmRole NewRole,FVector Direction,AGulfCharacter* Hero)
{
    const FGulfPreset* Appearance=GetDefault<AGulfCharacter>()->GetConfiguredPreset(Preset);

    const int32 Body=PalmPoliceLook::Body(Preset,NewRole,Hero);
    const FGulfPreset* Shown=Body==Preset?Appearance:GetDefault<AGulfCharacter>()->GetConfiguredPreset(Body);
    if (!Appearance || !Shown || !AGulfCharacter::FitOutfit(GetMesh(),Outfit,*Shown)) return false;
    Motion.Configure(GetMesh(), Shown->Asset.ToSoftObjectPath(), Body);
    PalmPoliceLook::Dress(Outfit,NewRole,Preset,Body);
    Player=Hero; Role=NewRole; Index=Preset;
    Home=GetActorLocation(); LastPosition=Home; Along=Direction.GetSafeNormal2D();
    if (Along.IsNearlyZero()) Along=FVector::ForwardVector;
    SetActorRotation(Along.Rotation());
    ThinkTimer=.03f*(Index%13);
    NextStop();
    SetActorTickEnabled(true);
    return true;
}

FString APalmPed::ContextLabel() const
{
    if (bSits && Role==EPalmRole::Waiter) return TEXT("Passerby");       // a guest of the café, whatever he does otherwise
    switch(Role)
    {
        case EPalmRole::Vendor: return TEXT("Ice cream vendor");
        case EPalmRole::Waiter: return TEXT("Waiter");
        case EPalmRole::Lifeguard: return TEXT("Lifeguard");
        case EPalmRole::Musician: return TEXT("Street musician");
        case EPalmRole::Officer: return TEXT("Patrol officer");
        case EPalmRole::Swat: return TEXT("SWAT officer");
        case EPalmRole::Beachgoer: return TEXT("Beachgoer");
        default: return TEXT("Passerby");
    }
}

void APalmPed::NextStop()
{
    if (FPalmCrowdPort::NextStop(*this)) return;
    ReplyState = EReplyState::None;
    ++Leg;
    const bool Stationary=Role==EPalmRole::Vendor || Role==EPalmRole::Lifeguard || Role==EPalmRole::Musician;

    float Extent=Stationary?0.f:HalfWay>0.f?HalfWay:Role==EPalmRole::Waiter?220.f:Role==EPalmRole::Beachgoer?340.f:680.f+(Index%5)*73.f;
    if (PalmBeachWalk::Active()) Extent=PalmBeachWalk::Extent(Home,Extent);

    Goal=Home+Along*Extent*(Leg%2==0?-1.f:1.f);
    Phase=Stationary?18.f:(1.2f+.36f*(Index%7));

    if (Stationary && PalmBeachWalk::Active() && FVector::DistSquared2D(GetActorLocation(),Home)>FMath::Square(150.f)) Phase=.6f;

    GetCharacterMovement()->MaxWalkSpeed=(Role==EPalmRole::Beachgoer?103.f:135.f+(Index%6)*5.f)*UPalmMotionLibrary::ActivePlan().PedestrianPace*Pace;
}

// From now on he lives here: he walks that way first, and to and fro from there.
void APalmPed::Resettle(const FVector& Place,const FVector& Way)
{
    SetActorLocationAndRotation(Place,Way.Rotation(),false,nullptr,ETeleportType::TeleportPhysics);
    GetCharacterMovement()->StopMovementImmediately();
    Home=LastPosition=Place; Along=Way;
    Leg=0; FleeLeft=Contact=HalfWay=0.f; bFollowing=bScared=false;
    GetMesh()->SetComponentTickIntervalAndCooldown(0.f);        // he may come from afar, where a few poses a second do
    NextStop();
    Phase=0.f;
}

void APalmPed::Alarm(const FVector& Location)
{
    if (!IsAvailable() || IsOfficer()) return;
    if (UPalmFear* const Fear=UPalmFear::IsOn()?UPalmFear::Of(GetWorld()):nullptr; Fear && Fear->Chase(*this,Location)) return;
    ReplyState = EReplyState::None;
    FVector Away=(GetActorLocation()-Location).GetSafeNormal2D();
    if (Away.IsNearlyZero()) Away=Along;
    const bool bOnHisWay=FleeLeft>0.f && ((Goal-GetActorLocation())|Away)>300.;        // perhaps round a wall: the next shot must not turn him against it again
    if (FleeLeft<=0.f) { LastPosition=GetActorLocation(); ThinkTimer=.37f; }
    bFollowing=false; FleeLeft=6.f+Index%7; Phase=0.f;
    const float Runs=360.f+(Index%6)*18.f;      // a run, not the jog he had: nobody jogs away from gunfire
    GetCharacterMovement()->MaxWalkSpeed=Runs;
    if (!bOnHisWay) Goal=GetActorLocation()+Away*FMath::Min(FleeLeft*Runs,3500.f);
}

bool APalmPed::Scream(float Delay)
{
    const double Now=GetWorld()->GetTimeSeconds();
    if (!IsAvailable() || Now<QuietUntil) return false;
    QuietUntil=Now+FMath::FRandRange(6.f,8.f);
    FTimerHandle Later;
    GetWorldTimerManager().SetTimer(Later,FTimerDelegate::CreateWeakLambda(this,[this]
    {
        if (IsAvailable()) { PalmAction::Sound(this,Index<40?TEXT("ped_scream_m"):TEXT("ped_scream_f"),.32f); UPalmGaze::Say(this,1.2f); }
    }),Delay,false);
    return true;
}

void APalmPed::Speak(AGulfCharacter* Hero,bool bFriendly)
{
    if (!IsAvailable() || !Hero) return;
    Player=Hero;
    if (!bFriendly)
    {
        if (FPalmFightPort::Taunt(*this, Hero)) return;
        PalmAction::Sound(Hero,TEXT("hero_taunt"),.6f);
        if (IsOfficer()) Hero->ReportCrime(8.f); else Alarm(Hero->GetActorLocation());
        Hero->Feedback(ContextLabel()+TEXT(": Cool it!")); return;
    }
    if (bScared)        // he has other things on his mind
    {
        Hero->Feedback(ContextLabel()+(Hero->GetEquippedSlot()>0?TEXT(": Please, don't hurt me!"):TEXT(": Did you hear that? Get out of here!")),3.f);
        return;
    }
    Phase=4.5f; Goal=GetActorLocation();

    ConsumeMovementInputVector();
    ReplyState = EReplyState::Stopping;
    bFollowing=Role==EPalmRole::Resident && Index%5==0 && !bFollowing;
    const TCHAR* Reply=Role==EPalmRole::Vendor?TEXT("Ice cream for $5.   F — buy"):
        Role==EPalmRole::Lifeguard?TEXT("Strong current by the pier today."):
        Role==EPalmRole::Musician?TEXT("Stay for the next verse."):
        IsOfficer()?TEXT("Enjoy your walk."):bFollowing?TEXT("Let's walk together."):TEXT("Nice day for a walk.");
    Hero->Feedback(ContextLabel()+TEXT(": ")+Reply,3.5f);
    PalmAction::Sound(this,IsOfficer()?TEXT("cop_shout"):(Index<40?TEXT("greet_m"):TEXT("greet_f")),.65f);
}

void APalmPed::TurnToSpeaker(float DeltaSeconds)
{
    if (bSits)      // he answers from his chair
    {
        FacesFor = 0.f;
        if (ReplyState == EReplyState::Stopping) { ReplyState = EReplyState::Talking; Motion.Gesture(TEXT("Talk")); }
        return;
    }
    if (!(bChasing && bAtCar) && (bAsked || bChasing || Phase <= 0.f || ReplyState != EReplyState::None)) FacesFor = 0.f;
    if (FacesFor > 0.f)
    {
        FacesFor -= DeltaSeconds;
        const FVector Way = (Faces - GetActorLocation()).GetSafeNormal2D();
        if (!Way.IsNearlyZero()) SetActorRotation(FRotator(0.f, FMath::FixedTurn(GetActorRotation().Yaw, Way.Rotation().Yaw, 210.f * DeltaSeconds), 0.f));
    }
    if (ReplyState == EReplyState::None || !Player.IsValid()) return;
    const FVector Heading = (Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
    if (!Heading.IsNearlyZero())
    {
        const float Yaw = FMath::FixedTurn(GetActorRotation().Yaw, Heading.Rotation().Yaw, 230.f * DeltaSeconds);
        SetActorRotation(FRotator(0.f, Yaw, 0.f));
    }
    if (ReplyState == EReplyState::Stopping && GetVelocity().SizeSquared2D() < FMath::Square(2.f))
    {
        ReplyState = EReplyState::Talking;
        Motion.Gesture(TEXT("Talk"));
    }
}

float APalmPed::TakeDamage(float Damage,const FDamageEvent& Event,AController* Source,AActor* Causer)
{
    if (IsCrouched() && (Damage>=Stamina-35.f || Event.IsOfType(FRadialDamageEvent::ClassID))) { UnCrouch(); GetCharacterMovement()->UnCrouch(false); }      // about to fall: the limp body remembers how his figure stands in him
    { float Ported=0.f; if (FPalmFightPort::TakeDamage(*this,Damage,Event,Source,Causer,Ported)) return Ported; }
    if (Damage<=0 || !IsAvailable()) return 0.f;
    const float Applied=Super::TakeDamage(Damage,Event,Source,Causer);
    if (Applied>0.f && IsOfficer()) { Restraint.Reset(); ReachUntil=-1.; }
    Stamina=FMath::Max(0.f,Stamina-Applied);
    AGulfCharacter* Hero=Player.Get();
    if (Hero && ((Source && Source->IsPlayerController()) || Causer==Hero || (Causer && Causer->GetOwner()==Hero)))
        Hero->ReportCrime(IsOfficer()?55.f:32.f);
    PalmAction::Sound(this,Index>=40?TEXT("pain_f"):IsAvailable()?TEXT("pain_m"):TEXT("ped_death"),.65f);
    if (!IsAvailable())
    {
        Recovery=25.f; Contact=0; bFollowing=false; bChasing=false;
        if (UPalmSquad* const Squad=IsOfficer()?UPalmSquad::Of(GetWorld()):nullptr) Squad->Leave(*this);
        FPalmCrowdPort::Detail(*this,0.f);      // or the crowd takes him for a walker who got stuck and puts him away
        FVector Thrown,Chest;
        FPalmMelee::Blow(*this,Damage,Event,Causer,Thrown,Chest);
        if (FPalmFightPort::Fall(*this,Thrown,Chest,Causer)) return Applied;
        Motion.Suspend(GetMesh());
        GetCharacterMovement()->StopMovementImmediately();
        GetCharacterMovement()->DisableMovement();
        GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Outfit->SetRelativeRotation(FRotator(0,0,-78.f)); Outfit->SetRelativeLocation(FVector(0,0,18.f));
    }
    else
    {
        UPalmSquad* const Squad=IsOfficer()?UPalmSquad::Of(GetWorld()):nullptr;
        if (Squad) Squad->Hurt(*this);
        if (Causer) Alarm(Causer->GetActorLocation());
        // Whom a blast hurts it takes off his feet as well: nobody stands unharmed in the middle of the fire. He gets up again later.
        const bool bBlast=Applied>0.f && Event.IsOfType(FRadialDamageEvent::ClassID);
        // At the edge of it he is only pushed over.
        const bool bPushed=bBlast && !bSits && PalmStagger::Falls() && FVector::DistSquared(GetActorLocation(),static_cast<const FRadialDamageEvent&>(Event).Origin)>FMath::Square(320.f) &&
            PalmStagger::Hurt(*this,Applied,&Event,Causer);
        if (bBlast && !bPushed)
        {
            FPalmCrowdPort::Detail(*this,0.f);
            FVector Thrown,Chest;
            FPalmMelee::Blow(*this,Damage,Event,Causer,Thrown,Chest);
            if (FPalmFightPort::Fall(*this,Thrown,Chest,Causer) && Squad) Squad->Leave(*this);
        }
        else if (!bBlast && !bSits && PalmStagger::Hurt(*this,Applied,&Event,Causer) && !IsAvailable() && Squad) Squad->Leave(*this);      // a car took him along
    }
    return Applied;
}

void APalmPed::LoseGrip(const AGulfCharacter& Hero,double Now)
{
    // Clearing a hold does not warp the pawn or disable either capsule.
    // Look for a free shoulder beside the player's intended path. The
    // ordinary walking solver still checks steps, slope and moving cars.
    const FVector At=GetActorLocation();
    const FVector Away=(At-Hero.GetActorLocation()).GetSafeNormal2D();
    const FVector Want=Hero.GetLastMovementInputVector().GetSafeNormal2D();
    const FVector Side=FVector::CrossProduct(FVector::UpVector,Want);
    const auto* Body=GetCapsuleComponent();
    const FCollisionShape Size=FCollisionShape::MakeCapsule(
        Body->GetScaledCapsuleRadius(),Body->GetScaledCapsuleHalfHeight()-3.f);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmLoseGrip),false,this);
    Sidestep=FVector::ZeroVector;
    double Best=0.;
    for (const FVector& Test : {Away*.55+Side,Away*.55-Side,Away})
    {
        const FVector Dir=Test.GetSafeNormal2D();
        if (Dir.IsNearlyZero() || FVector::DotProduct(Dir,Away)<.05) continue;
        FHitResult Wall;
        const double Clear=GetWorld()->SweepSingleByChannel(Wall,At,At+Dir*151.,FQuat::Identity,
            ECC_Pawn,Size,Query) ? Wall.Distance : 151.;
        if (Clear<24.) continue;
        const double Value=Clear*(.57+.43*FMath::Abs(FVector::DotProduct(Dir,Side)));
        if (Value>Best) { Best=Value; Sidestep=Dir; }
    }
    RecoverGripAt=Now+1.32;
    ReachUntil=-1.;
    ThinkTimer=.05f;
    FPalmPoliceFire::Away(*this);
    if (!Sidestep.IsNearlyZero() && GetCharacterMovement()->IsMovingOnGround())
        GetCharacterMovement()->AddImpulse(Sidestep*157.,true);
    UE_LOG(LogTemp,Display,TEXT("PALM_CUFF evade officer=%d side=%s t=%.3f"),Index,*Sidestep.ToCompactString(),Now);
}

void APalmPed::CheckHold()
{
    // Awareness is sampled on the AI cadence. The actual hand-to-torso
    // test must stay clear every frame, including the officer's own cover.
    const double Now=GetWorld()->GetTimeSeconds();
    AGulfCharacter* Hero=Player.Get();
    bool Reach=bChasing && !bAtCar && Now>=RecoverGripAt && Now<=ReachUntil && Hero && Hero->IsPlayerControlled() &&
        Hero->GetWantedLevel()>0 && !Hero->IsDead() && !IsHidden() && !IsCrouched();
    double Gap=0.;
    if (Reach)
    {
        const FVector From=GetActorLocation(), To=Hero->GetActorLocation();
        Gap=FVector::Dist(From,To);
        Reach=Gap<=145. && FMath::Abs(From.Z-To.Z)<=70.;
        // Until he drives, his capsule waits where he stood when he began to get in. He himself may sit behind a shut door by then.
        if (Reach)
            for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
                if (const APalmVehicle* const Car=Each.Get(); Car && Car->IsBoarding() && Car->GetDriverCharacter()==Hero) { Reach=!FPalmRide::ShutIn(*Car); break; }
        if (Reach)
        {
            FCollisionQueryParams Q(SCENE_QUERY_STAT(PalmCuffReach),false,this);
            Q.AddIgnoredActor(Hero);
            const FVector A=From+FVector(0.,0.,28.), B=To+FVector(0.,0.,22.);
            const FCollisionShape Hand=FCollisionShape::MakeSphere(12.f);
            Reach=!GetWorld()->SweepTestByChannel(A,B,FQuat::Identity,ECC_Pawn,Hand,Q)
                && !GetWorld()->SweepTestByChannel(A,B,FQuat::Identity,ECC_Visibility,Hand,Q);
        }
    }
    const double Before=Restraint.Since;
    const bool WasHolding=Before>=0. && !Restraint.Running;
    const auto Result=Restraint.Sample(Now,Reach,Reach?Hero->GetVelocity().Size2D():0.,
        Reach && Hero->StrainingToMove());
    const bool Holding=Restraint.Since>=0. && !Restraint.Running;
    if (Holding) Hero->FrameArrest(GetActorLocation(),Now);
    if (Result==FPalmRestraint::EResult::Break && Hero) LoseGrip(*Hero,Now);
    if (Holding!=WasHolding || Result!=FPalmRestraint::EResult::None)
    {
        const TCHAR* Action=Result==FPalmRestraint::EResult::Arrest?TEXT("taken"):
            Result==FPalmRestraint::EResult::Bump?TEXT("bump"):Holding?TEXT("begin"):TEXT("release");
        UE_LOG(LogTemp,Display,TEXT("PALM_CUFF %s officer=%d gap=%.1f held=%.3f t=%.3f"),Action,Index,Gap,
            WasHolding?Now-Before:0.,Now);
    }
    if (Result==FPalmRestraint::EResult::Arrest) Hero->Arrest();
    else if (Result==FPalmRestraint::EResult::Bump)
        UGameplayStatics::ApplyDamage(Hero,Role==EPalmRole::Swat?14.f:8.f,nullptr,this,nullptr);
}

void APalmPed::Decide(float Step)
{
    ReachUntil=-1.;
    if (FPalmFightPort::Decide(*this, Step)) return;
    AGulfCharacter* Hero=Player.Get();
    const auto* PC=GetWorld()->GetFirstPlayerController();
    const APawn* Current=PC?PC->GetPawn().Get():nullptr;
    if (!Hero || !Current) return;
    const FVector P=GetActorLocation(), Target=Current->GetActorLocation();
    const float Dist=FVector::Dist2D(P,Target);

    PalmPoseRate::Note(*this, Outfit, Dist, bSits, Motion.IsGesturing(), bChasing || bFollowing || (bScared ? Dist < 4500.f : FleeLeft > 0.f) || ReplyState != EReplyState::None);       // a whole street is afraid at once: not all of them in full
    FPalmCrowdPort::Detail(*this, Dist);
    if (bAsked || (bScared && !bChasing)) { LastPosition=P; return; }
    if (bTaken && FleeLeft <= 0.f && ReplyState == EReplyState::None && !bFollowing && !bChasing) { LastPosition=P; return; }
    const int32 Level=Hero->GetWantedLevel();
    const bool Respond=IsOfficer() && Level>0 && (Role!=EPalmRole::Swat || Level>=4) && !Hero->IsDead();
    if (Respond && Dist<11000.f)
    {
        ReplyState = EReplyState::None;
        if (!bChasing && PalmWantedNow::On())
            UE_LOG(LogTemp,Display,TEXT("PALM_WANTEDNOW chase officer=%d role=%s dist %.0f level %d frame %llu t=%.3f"),Index,
                Role==EPalmRole::Swat?TEXT("swat"):TEXT("officer"),Dist,Level,(unsigned long long)GFrameCounter,GetWorld()->GetTimeSeconds());
        UPalmSquad* const Squad=UPalmSquad::Of(GetWorld());
        if (((!bChasing && Dist<4500.f) || Dist<2000.f) && !(Squad && Current==Hero && FPalmSquadTalk::On()))       // the squad has words for him
            if (auto* Pop=APalmPopulation::Find(GetWorld()); Pop && Pop->MayShout()) PalmAction::Sound(this,Role==EPalmRole::Swat?TEXT("swat_shout"):TEXT("cop_shout"),Role==EPalmRole::Swat?.4f:.6f);
        bChasing=true; Phase=0.f; Goal=Hero->IsSearching()?Hero->GetLastKnownPosition():Target;

        GetCharacterMovement()->MaxWalkSpeed=(Role==EPalmRole::Swat?500.f:450.f)*UPalmMotionLibrary::ActivePlan().SprintSpeed/690.f;
        bool bSees=false;
        if ((Current==Hero)==bAtCar) Contact=0.f;       // the player has just got in or out: what he waited for the one does not count for the other
        if (Dist<4900.f && (!Squad || Squad->MayNotice(*this,*Hero,Target)))
        {
            FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmWitness),false,this);
            Params.AddIgnoredActor(Current); Params.AddIgnoredActor(Hero);
            if (const AActor* const Cover=Squad?Squad->CoverOf(*this):nullptr) Params.AddIgnoredActor(Cover);
            FHitResult Obstruction;
            if (!GetWorld()->LineTraceSingleByChannel(Obstruction,P+FVector(0,0,46),Target+FVector(0,0,40),ECC_Visibility,Params) && (!Squad || Squad->Notices(*this,*Hero,Target,Step)))
            {
                bSees=true;
                Hero->WitnessedByPolice(); Goal=Target;
                if (Current==Hero && Dist<420.f) ReachUntil=GetWorld()->GetTimeSeconds()+.52;
            }
        }
        const bool bHasPlace=FPalmPoliceDoor::Decide(*this,*Hero,PC->GetPawn(),Step,bSees,Goal);      // he sits in a car that stands
        if (Squad && bHasPlace) Squad->Leave(*this);
        const bool bTold=!bHasPlace && Squad && Squad->Decide(*this,*Hero,PC->GetPawn(),Dist,bSees);       // where he stands and how
        if (!bTold) Goal=PalmLaw::Way(*this,Goal);
        if (!bHasPlace && !bTold && FPalmPoliceFire::Decide(*this,*Hero,Current==Hero,Dist,bSees)) Phase=.5f;      // he stands and shoots
        PalmPoliceLook::Held(*this,P,LastPosition,Goal,Current,Hero,Contact);
    }
    else if (bChasing) { bChasing=false; Contact=0.f; if (UPalmSquad* const Squad=UPalmSquad::Of(GetWorld())) Squad->Leave(*this); FPalmPoliceFire::Away(*this); FPalmPoliceDoor::Away(*this); NextStop(); }
    else if (UPalmSquad* const Beat=IsOfficer() && FleeLeft<=0.f && ReplyState==EReplyState::None && Level<=0?UPalmSquad::Of(GetWorld()):nullptr; Beat && Beat->Curious(*this)) {}      // what was that?
    else if (FleeLeft>0)
    {
        ReplyState = EReplyState::None;
        FleeLeft-=Step;
        if (FleeLeft<=0.f) NextStop();
        else if (FVector::DistSquared2D(P,LastPosition)<FMath::Square(20.f))        // something is in his way: along it, not against it
            Goal=P+(Goal-P).GetSafeNormal2D().RotateAngleAxis(Index%2?60.f:-60.f,FVector::UpVector)*FMath::Min(FleeLeft*GetCharacterMovement()->MaxWalkSpeed,3500.f);
    }
    else if (ReplyState != EReplyState::None)
    {
        Phase -= Step;
        if (Phase <= 0.f) ReplyState = EReplyState::None;
    }
    else if (bFollowing)
    {
        if (Dist>2200.f) { bFollowing=false; NextStop(); }
        else if (Dist>250.f) { Goal=Target; Phase=0.f; }
        else { Goal=P; Phase=.5f; }
    }
    else if (Phase>0.f) Phase-=Step;
    else if (FVector::DistSquared2D(P,Goal)<FMath::Square(85.f)) NextStop();
    else if (Dist<8500.f && FVector::DistSquared2D(P,LastPosition)<FMath::Square(5.f))
    {

        FVector Side=FVector::CrossProduct(Along,FVector::UpVector);
        Goal=P+Along*(Leg%2?160.f:-160.f)+Side*(Index%2?100.f:-100.f);
        if (UPalmFear::IsOn() && PalmBeachTraffic::OnCarriageway(Goal.X,Goal.Y)) Goal-=Side*(Index%2?200.f:-200.f);       // to the other side, and not into the road
        ++Leg;
    }
    LastPosition=P;
}

void APalmPed::Tick(float Dt)
{
    Super::Tick(Dt);
    if (Index==INDEX_NONE) return;
    if (!IsAvailable()) { Restraint.Reset(); ReachUntil=-1.; FPalmPoliceFire::Away(*this); }
    if (FPalmFightPort::Tick(*this, Dt)) { Restraint.Reset(); ReachUntil=-1.; return; }
    if (IsAvailable() && PalmStagger::Holds(*this))      // hit a moment ago: he has enough to do with his feet, and runs when he has them again
    {
        Restraint.Reset(); ReachUntil=-1.;
        ConsumeMovementInputVector();
        GetCharacterMovement()->Velocity=FVector(0.,0.,GetCharacterMovement()->Velocity.Z);
        const bool bDown=PalmStagger::IsDown(*this);
        if (bDown && IsOfficer())       // no gun in a hand he falls on, and nobody counts on him
        {
            if (UPalmSquad* const Squad=UPalmSquad::Of(GetWorld())) Squad->Leave(*this);
            FPalmPoliceFire::Away(*this);
        }
        if (bDown || !FPalmPoliceFire::Tick(*this, Dt)) Motion.Update(*this, Dt);
        return;
    }
    if (!IsAvailable())
    {
        Recovery-=Dt;
        if (Recovery<=0.f && (FPalmMelee::Seen(*this,GetActorLocation()) || FPalmMelee::Seen(*this,Home))) Recovery=.5f;
        if (Recovery<=0.f)
        {
            SetActorLocation(Home,false,nullptr,ETeleportType::TeleportPhysics);
            GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            Outfit->SetRelativeLocationAndRotation(FVector::ZeroVector,FRotator::ZeroRotator);
            GetCharacterMovement()->SetMovementMode(MOVE_Walking);
            Stamina=100.f; FleeLeft=0; NextStop();
        }
        return;
    }
    if (IsOfficer() && RecoverGripAt-GetWorld()->GetTimeSeconds()>.77)
    {
        ConsumeMovementInputVector();
        if (!Sidestep.IsNearlyZero()) AddMovementInput(Sidestep,1.f,true);
        Motion.Update(*this,Dt);
        return;
    }
    ThinkTimer-=Dt;
    if (ThinkTimer<=0.f) { ThinkTimer=.37f; Decide(.37f); }
    if (IsOfficer()) CheckHold();
    TurnToSpeaker(Dt);
    if (!FPalmPoliceFire::Tick(*this, Dt)) Motion.Update(*this, Dt);
    if (GetActorLocation().Z<-1700.f) { SetActorLocation(Home,false,nullptr,ETeleportType::TeleportPhysics); NextStop(); }
    if (Phase<=0.f && FVector::DistSquared2D(GetActorLocation(),Goal)>FMath::Square(bChasing?StopsAt:60.f))
    {
        const FVector Ask=(Goal-GetActorLocation()).GetSafeNormal2D().RotateAngleAxis(Swerve,FVector::UpVector);
        const FVector Way=bChasing?Ask:Gait.Past(*this,Ask,FVector::Dist2D(GetActorLocation(),Goal),Dt);        // round what is in his way
        if (!Way.IsZero()) AddMovementInput(Way,1.f,true);
        if (Gait.GivesUp() && !bTaken && !bScared && !bFollowing && FleeLeft<=0.f && ReplyState==EReplyState::None) NextStop();
    }
}
