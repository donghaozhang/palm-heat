#include "PalmAuto.h"
#include "GulfCharacter.h"
#include "InputKeyEventArgs.h"
#include "PalmAction.h"
#include "PalmClips.h"
#include "PalmController.h"
#include "PalmDirector.h"
#include "PalmFare.h"
#include "PalmMap.h"
#include "PalmMapBeachTraffic.h"
#include "PalmMapBeachWk.h"
#include "PalmPed.h"
#include "PalmRoster.h"
#include "PalmText.h"
#include "PalmVehicle.h"
#include "PalmVehicleCamera.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerInput.h"
#include "Misc/App.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmAuto, Log, All);

namespace
{
TAutoConsoleVariable<int32> CVarTrouble(TEXT("palm.Auto.Trouble"), 1, TEXT("1 = now and then he makes trouble while he plays by himself. 0 = he keeps the peace."));
TAutoConsoleVariable<int32> CVarFidget(TEXT("palm.Auto.Fidget"), 0, TEXT("1 = for a long test: every few seconds he presses some other key of the game too. What that breaks it breaks for a player as well."));
TAutoConsoleVariable<int32> CVarBold(TEXT("palm.Auto.Bold"), 1, TEXT("1 = with the police after him he takes the emptier streets, goes over the kerb and pushes his way out. 0 = he waits behind what stands there, as before."));
TAutoConsoleVariable<int32> CVarFlee(TEXT("palm.Auto.Flee"), 1, TEXT("1 = with the police after him he leaves the car, runs through the alleys and hides in a corner until they give up. 0 = he always looks for the next car, as before."));
TAutoConsoleVariable<int32> CVarDay(TEXT("palm.Auto.Day"), 1, TEXT("1 = he has a day of his own: the beach, the sunset, an ice cream, a walk with somebody, money that lies about, lifts and drives. 0 = he strolls and drives by turns, as before."));
TAutoConsoleVariable<int32> CVarFight(TEXT("palm.Auto.Fight"), 1, TEXT("1 = when no corner hides him, and now and then because he feels like it, he fights the police from behind parked cars. 0 = he only runs, as before."));
TAutoConsoleVariable<int32> CVarRace(TEXT("palm.Auto.Race"), 1, TEXT("1 = on an empty road he puts his foot down for half a minute now and then. 0 = he drives as ever."));
TAutoConsoleVariable<int32> CVarLights(TEXT("palm.Auto.Lights"), 1, TEXT("1 = he stops at red lights unless the police are after him. 0 = he does not see them, as before."));
TAutoConsoleVariable<int32> CVarRescue(TEXT("palm.Auto.Rescue"), 1, TEXT("1 = his ways go round the walls, and where he does not get on, he goes back the way he came, then to the nearest path, and then does something else. 0 = he only jumps, as before."));
TAutoConsoleVariable<int32> CVarStreet(TEXT("palm.Auto.Street"), 1, TEXT("1 = he listens to the musicians and claps, takes pictures and eats the ice cream he buys. 0 = without, as before."));
TAutoConsoleVariable<int32> CVarSay(TEXT("palm.Auto.Say"), 1, TEXT("1 = a line on the screen says what he has in mind while he plays by himself. 0 = none."));
TAutoConsoleVariable<float> CVarLooks(TEXT("palm.Auto.Looks"), .2f, TEXT("Seconds between two looks for a way round what stands before his car; at once if that, his car or the lane is another. 0 = he looks in every frame, as before."));
TAutoConsoleVariable<int32> CVarManners(TEXT("palm.Auto.Manners"), 1, TEXT("1 = he hears out the driver he has run into, is slower with the horn in a row of cars, turns round only where the other half is free, and takes a parked car rather than one out of the traffic. 0 = as before."));
TAutoConsoleVariable<int32> CVarGlance(TEXT("palm.Auto.Glance"), 1, TEXT("1 = as he walks along, and at the wheel at a light or on a quiet stretch, he looks about him now and then, as a player does. 2 = only at the wheel. 0 = always straight on, as before."));
TAutoConsoleVariable<int32> CVarRoom(TEXT("palm.Auto.Room"), 1, TEXT("1 = the faster the car before him goes, the more room he leaves it, and right behind one he does not begin to race. 0 = he drives close up behind it, as before."));
TAutoConsoleVariable<int32> CVarStill(TEXT("palm.Auto.Still"), 1, TEXT("1 = in his corner he keeps still while a policeman goes by who cannot see him. 0 = he runs on as soon as one is six metres off, as before."));
TAutoConsoleVariable<int32> CVarCorner(TEXT("palm.Auto.Corner"), 1, TEXT("1 = in the corner where he hides he turns round to the way he came and holds the pistol. 0 = he crouches as he got there, with empty hands, as before."));
TAutoConsoleVariable<int32> CVarHours(TEXT("palm.Auto.Hours"), 1, TEXT("1 = he goes to see the sunset only while the sun goes down, and in the rain he rather drives. 0 = he does not look at the clock or the sky, as before."));
TAutoConsoleVariable<int32> CVarLively(TEXT("palm.Auto.Lively"), 1, TEXT("1 = shorter drives, something on foot between them, rather what is near, and a stop for a picture on a long way. 0 = as before."));
TAutoConsoleVariable<int32> CVarPatience(TEXT("palm.Auto.Patience"), 1, TEXT("1 = in a row that hardly moves he goes round it, turns off into a side street or leaves the car and walks, lets a passenger out when it takes too long, and begins with things on foot. 0 = he waits and drives, as before."));

TAutoConsoleVariable<int32> CVarEase(TEXT("palm.Auto.Ease"), 1, TEXT("1 = he gets under way and slows down as people do, walks on while he thinks about the way, goes up to whom he greets, and does not turn to and fro before a picture. 0 = full speed or none, as before."));

UPalmAuto* Autos(const UWorld* World) { return UPalmAuto::Of(World); }

FAutoConsoleCommandWithWorldAndArgs CmdAuto(TEXT("palm.Auto"), TEXT("palm.Auto 1|0: he plays by himself, or the player plays"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World) { if (UPalmAuto* Self = Autos(World)) Self->Set(A.Num() ? FCString::Atoi(*A[0]) != 0 : !Self->IsOn(), TEXT("asked")); }));
FAutoConsoleCommandWithWorldAndArgs CmdAutoDo(TEXT("palm.Auto.Do"), TEXT("palm.Auto.Do stroll|car|drive|leave|trouble|away|rob|flee|fight|live, or beach|sunset|cone|friend|sights|coins|music|fares|cruise|race: what he does next while he plays by himself"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World) { if (UPalmAuto* Self = Autos(World)) if (A.Num()) Self->Do(A[0]); }));

bool IsPolice(const APalmVehicle& Ride) { return Ride.GetDisplayName().Contains(TEXT("Police")); }

bool IsFast(const APalmVehicle& Ride)
{
    static const TCHAR* const Names[] = {TEXT("Ronin"), TEXT("Meteora"), TEXT("Scythe"), TEXT("Thresher GT"), TEXT("Vanta GT"), TEXT("Vespera"), TEXT("Cabana")};
    const FString Its = Ride.GetDisplayName();
    for (const TCHAR* const Name : Names) if (Its == Name) return true;
    return false;
}

// The lamps shine: with palm.Signals 0 nobody could see what they say.
bool AreLit()
{
    static const IConsoleVariable* const Lamps = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.Signals"));
    return !Lamps || Lamps->GetInt() != 0;
}
}

void UPalmAuto::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    int32 Asked = 0;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmAuto="), Asked) && Asked != 0) Set(true, TEXT("start"));
}

float UPalmAuto::Since() const { return bOn ? float(Clock - OnAt) : -1.f; }

void UPalmAuto::Set(bool bTo, const TCHAR* Why)
{
    if (bTo == bOn) return;
    if (!bTo)
    {
        LetGo();
        if (bLow && Hero && Hero->bIsCrouched) { Key(EKeys::C, true); Key(EKeys::C, false); }       // the player finds him on his feet
        if (PC) Pictures.Back(*PC);
        Hands.Drop(Hero);
    }
    bOn = bTo;
    bStickRests = !bTo;         // what was pushed in this frame adds up, so once more in the next
    OnAt = Clock;
    bDriving = bHasWay = false;
    bHides = bLow = bAsksFlee = bAsksFight = bCornered = bChased = bRacing = false;
    Track.Reset();
    Wedged = 0;
    WayOutUntil = NoFightUntil = SnackUntil = 0.;
    ChoosesAt = NoFleeUntil = ChasedFrom = 0.;
    Bad.Reset();
    Walked.Reset();
    UE_LOG(LogPalmAuto, Display, TEXT("PALM_AUTO %s: %s"), bOn ? TEXT("on") : TEXT("off"), Why);
    Asks.Reset();
    Thought = TEXT("");
    if (bOn && CVarPatience.GetValueOnGameThread() != 0) Day.Afresh();
    if (bOn) Go(EDoing::Strolls, TEXT("begins"), CVarDay.GetValueOnGameThread() == 0 ? 24. : CVarLively.GetValueOnGameThread() != 0 ? 6. : 12.);
}

void UPalmAuto::Touched(const FKey& Which)
{
    if (!bOn || bSending) return;
    // To look at him, to keep a film, to change the light or to stop for a moment is not to play.
    static const TSet<FKey> Leaves = {EKeys::F1, EKeys::F8, EKeys::F9, EKeys::K, EKeys::L, EKeys::F5, EKeys::M, EKeys::P, EKeys::Escape, EKeys::V, EKeys::Tilde, EKeys::LeftCommand,
        EKeys::RightCommand, EKeys::Enter, EKeys::Up, EKeys::Down};
    if (!Leaves.Contains(Which)) Set(false, *FString::Printf(TEXT("the player pressed %s"), *Which.ToString()));
}

void UPalmAuto::Do(const FString& What)
{
    if (!bOn) Set(true, TEXT("asked"));
    if (What == TEXT("flee"))
    {
        bAsksFlee = CVarFlee.GetValueOnGameThread() != 0;
        if (!bAsksFlee) UE_LOG(LogPalmAuto, Warning, TEXT("PALM_AUTO does not flee: palm.Auto.Flee is 0"));
        return;
    }
    if (What == TEXT("fight"))
    {
        bAsksFight = CVarFight.GetValueOnGameThread() != 0;
        if (!bAsksFight) UE_LOG(LogPalmAuto, Warning, TEXT("PALM_AUTO does not fight: palm.Auto.Fight is 0"));
        return;
    }
    if (EPalmErrand Errand; What == TEXT("live") || FPalmAutoDay::Named(What, Errand))
    {
        if (CVarDay.GetValueOnGameThread() != 0) Asks = What;
        else UE_LOG(LogPalmAuto, Warning, TEXT("PALM_AUTO has no errands: palm.Auto.Day is 0"));
        return;
    }
    static const TCHAR* const Names[] = {TEXT("stroll"), TEXT("car"), TEXT("boards"), TEXT("drive"), TEXT("leave"), TEXT("trouble"), TEXT("away"), TEXT("rob")};
    for (int32 I = 0; I < UE_ARRAY_COUNT(Names); ++I)
        if (What == Names[I])
        {
            if ((I == 1 || I == 3) && CVarPatience.GetValueOnGameThread() != 0) Day.Drives();       // a drive is what was asked for
            return Go(EDoing(I), TEXT("asked"), 60.);
        }
    UE_LOG(LogPalmAuto, Warning, TEXT("PALM_AUTO does not know %s"), *What);
}

void UPalmAuto::Go(EDoing To, const TCHAR* Why, double Seconds)
{
    static const TCHAR* const Names[] = {TEXT("strolls"), TEXT("to-car"), TEXT("boards"), TEXT("drives"), TEXT("leaves"), TEXT("trouble"), TEXT("away"), TEXT("robs"), TEXT("flees"), TEXT("lives"), TEXT("fights"), TEXT("lies")};
    Doing = To;
    if (To == EDoing::Strolls || To == EDoing::Trouble) { bHasWay = bOnWay = false; LastWay = FVector::ZeroVector; }       // where he strolled before may be a mile away
    Began = Clock;
    Lasts = Seconds;
    Act = 0;
    ActAt = Clock;
    MovedAt = Clock;
    Bend = BendTo = 0.f;
    bPullsIn = bHides = false;
    if (To != EDoing::Drives && To != EDoing::Leaves && To != EDoing::Away) LetGo();
    const FVector At = Hero ? Hero->GetActorLocation() : FVector::ZeroVector;
    UE_LOG(LogPalmAuto, Display, TEXT("PALM_AUTO %s: %s at=(%.0f,%.0f) health=%.0f stars=%d car=%s t=%.1f"), Names[int32(To)], Why, At.X, At.Y,
        Hero ? Hero->GetHealth() : 0.f, Hero ? Hero->GetWantedLevel() : 0, Car.IsValid() ? *Car->GetDisplayName() : TEXT("-"), Clock);
}

void UPalmAuto::Fails(const TCHAR* What)
{
    const FVector At = PC && PC->GetPawn() ? PC->GetPawn()->GetActorLocation() : FVector::ZeroVector;
    UE_LOG(LogPalmAuto, Warning, TEXT("PALM_AUTO stuck: %s at=(%.0f,%.0f,%.0f) car=%s t=%.1f"), What, At.X, At.Y, At.Z, Car.IsValid() ? *Car->GetDisplayName() : TEXT("-"), Clock);
    PalmClips::Mark(What, 3.f);
}

void UPalmAuto::Key(const FKey& Which, bool bDown)
{
    if (!PC || (Down.Contains(Which) == bDown && (!bDown || PC->IsInputKeyDown(Which)))) return;        // a window that loses the focus lets go of every key
    if (bDown) Down.Add(Which); else Down.Remove(Which);
    TGuardValue<bool> Mine(bSending, true);
    PC->InputKey(FInputKeyEventArgs::CreateSimulated(Which, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
}

void UPalmAuto::Tap(const FKey& Which)
{
    if (Down.Contains(Which)) return;
    Key(Which, true);
    Taps.Add({Which, Clock + .12});
}

// The engine takes the dead zone off the stick again.
void UPalmAuto::Stick(double Right, double Forward)
{
    if (!PC || !PC->PlayerInput) return;
    const auto Push = [this](const FKey& Which, double Value)
    {
        FInputAxisProperties Its;
        const double Dead = PC->PlayerInput->GetAxisProperties(Which, Its) ? double(Its.DeadZone) : 0.;
        const double Raw = FMath::Abs(Value) < .01 ? 0. : FMath::Sign(Value) * (Dead + (1. - Dead) * FMath::Min(1., FMath::Abs(Value)));
        TGuardValue<bool> Mine(bSending, true);
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Which, IE_Axis, float(Raw)));
    };
    Push(EKeys::Gamepad_LeftX, Right);
    Push(EKeys::Gamepad_LeftY, Forward);
}

void UPalmAuto::LetGo()
{
    for (const FKey& Each : Down.Array()) Key(Each, false);
    Taps.Reset();
    Stick(0., 0.);
}

void UPalmAuto::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const double Step = FMath::Min(DeltaSeconds > 0.f ? double(DeltaSeconds) : FApp::GetDeltaTime(), .2);
    Clock += Step;
    if (!bOn)
    {
        if (bStickRests) { bStickRests = false; Stick(0., 0.); }
        return;
    }
    PC = Cast<APalmController>(GetWorld()->GetFirstPlayerController());
    if (!PC) return;
    if (!Net.Stands() && (CVarFlee.GetValueOnGameThread() != 0 || CVarDay.GetValueOnGameThread() != 0) && Net.Build(CVarRescue.GetValueOnGameThread() != 0 ? GetWorld() : nullptr) && !Net.Stands() && (bAsksFlee || !Asks.IsEmpty()))
    {
        UE_LOG(LogPalmAuto, Warning, TEXT("PALM_AUTO cannot do that: the table of the free ways is only the sample"));
        bAsksFlee = false;
        Asks.Reset();
    }
    if (GetWorld()->IsPaused()) { Began += Step; ActAt += Step; MovedAt += Step; OutAt += Step; Flee.Shift(Step); Day.Shift(Step); Fight.Shift(Step); StoodSince += Step; }       // what he is at does not run out meanwhile
    const float Cover = UPalmMapStage::Cover(GetWorld());
    if (Cover > 0.f) Pictures.Back(*PC);        // the curtain is part of his own view
    if (Cover >= 1.f) return;                   // while it lifts the world goes on already, and so does he
    for (int32 I = Taps.Num() - 1; I >= 0; --I)
        if (Clock >= Taps[I].Until) { const FKey Which = Taps[I].Key; Taps.RemoveAt(I); Key(Which, false); }
    if (PC->GetScreen() == EPalmScreen::Title)
    {
        if (Clock > PressedAt + 1.5) { PressedAt = Clock; Tap(EKeys::Enter); }
        return;
    }
    Hero = PC->GetHero();
    if (PC->GetScreen() != EPalmScreen::Playing || GetWorld()->IsPaused())
    {
        Pictures.Back(*PC);         // the menu is drawn over his own view
        if (Again.IsValid()) Fidget(false);
        return;
    }
    if (!Hero) return;

    APalmVehicle* const Ride = Cast<APalmVehicle>(PC->GetPawn());
    // A film goes on from one thing to the next. Only where he aims he needs his own eyes, and at first there is a line on the screen that says who plays.
    const bool bFilm = UPalmDirector::Cuts() ? Clock > OnAt + 2. && Doing != EDoing::Trouble && Doing != EDoing::Robs && (Doing != EDoing::Fights || Fight.MayFilm())
        : Clock > Began + 2. && (Ride ? Doing == EDoing::Drives : Doing == EDoing::Strolls || (Doing == EDoing::Lives && !Day.KeepsView()) || (Doing == EDoing::Flees && Flee.At() != FPalmAutoFlee::EStage::Hides) || (Doing == EDoing::Fights && Fight.MayFilm()));       // in his corner the stars tell the story
    const bool bMay = Cover <= 0.f && !Hero->IsDead() && bFilm;
    Tells(Ride);
    Pictures.Tick(*PC, Ride ? static_cast<const AActor&>(*Ride) : *Hero, Ride != nullptr, bMay, DeltaSeconds);
    if (Hero->IsDead())
    {
        if (Doing != EDoing::Lies) Go(EDoing::Lies, TEXT("down"));
        bLow = bAsksFight = false;
        Hands.Drop(Hero);
        return;
    }
    if (Doing == EDoing::Lies) Go(EDoing::Strolls, TEXT("on his feet again"), 12.);
    if (Doing != EDoing::Boards) Fidget(Ride != nullptr);

    if (Hero->GetWantedLevel() == 0) { ChasedFrom = Clock; bChased = bCornered = false; }
    else if (!bChased) { bChased = true; bBrave = FMath::FRand() < .35f; if (CVarLively.GetValueOnGameThread() != 0) Day.Upset(); }
    Day.bStreet = CVarStreet.GetValueOnGameThread() != 0;
    Day.bRaces = CVarRace.GetValueOnGameThread() != 0;
    Day.bLively = CVarLively.GetValueOnGameThread() != 0;
    Day.bClock = CVarHours.GetValueOnGameThread() != 0;
    Day.bPatient = CVarPatience.GetValueOnGameThread() != 0 && HasDay();
    Day.bEase = CVarEase.GetValueOnGameThread() != 0;
    Rests = UE_BIG_NUMBER;
    Flee.bStill = CVarStill.GetValueOnGameThread() != 0;
    Flee.bCorner = CVarCorner.GetValueOnGameThread() != 0;
    if (Ride)
    {
        Hands.Drop(Hero);
        if (bAsksFight && Doing == EDoing::Drives) Go(EDoing::Leaves, TEXT("to fight"));
        if (bAsksFlee && Net.Stands()) { bAsksFlee = false; Go(EDoing::Leaves, TEXT("into the alley")); bHides = true; Thinks(TEXT("Out  ·  into the alley")); }
        if (EPalmErrand Errand; Doing == EDoing::Drives && bDriving && HasDay() && CVarRace.GetValueOnGameThread() != 0 && FPalmAutoDay::Named(Asks, Errand) && Errand == EPalmErrand::Race)
        {
            Asks.Reset();           // this car will do
            Day.Did(Errand, Clock);
            Day.Begin(Errand, *Hero, Clock);
            RaceFrom = Began = Clock;
            Lasts = 90.;
        }
        if (!Asks.IsEmpty() && Net.Stands() && Hero->GetWantedLevel() == 0 && Doing == EDoing::Drives) Go(EDoing::Leaves, TEXT("something else to do"));
        if (Doing != EDoing::Drives && Doing != EDoing::Leaves)
        {
            Car = Ride;
            bDriving = false;
            Go(EDoing::Drives, TEXT("at the wheel"), DriveLasts());
        }
        return AtWheel(*Ride, DeltaSeconds);
    }
    if (Doing == EDoing::Drives || Doing == EDoing::Leaves)
    {
        const bool bRuns = MayFlee() && (bHides || (Hero->GetWantedLevel() > 0 && Net.IsPlace(Hero->GetActorLocation())));
        bDriving = false;
        OutAt = Clock;
        if (Hero->GetWantedLevel() > 0 && Car.IsValid()) Bad.AddUnique(Car);        // they stand all round it
        const bool bTrouble = WantsTrouble();
        ++Outings;
        if (Day.bPatient) Day.Afresh();
        if (bRuns) BeginFlee(TEXT("out of the car"));
        else Go(bTrouble ? EDoing::Trouble : EDoing::Strolls, TEXT("out of the car"), bTrouble ? 45. : HasDay() ? Day.bLively ? FMath::FRandRange(3., 6.) : FMath::FRandRange(6., 12.) : FMath::FRandRange(20., 35.));
    }
    if (bAsksFight && Doing != EDoing::Boards) { bAsksFight = false; BeginFight(TEXT("asked"), true); }
    if (Hero->GetWantedLevel() > 0 && (Doing == EDoing::Strolls || Doing == EDoing::ToCar || Doing == EDoing::Robs || Doing == EDoing::Lives) && !Chooses()) Go(EDoing::Away, TEXT("somebody is after him"));
    if (bAsksFlee && Net.Stands()) { bAsksFlee = false; BeginFlee(TEXT("asked")); }
    if (!Asks.IsEmpty() && Net.Stands() && Hero->GetWantedLevel() == 0 && Doing != EDoing::Boards)
    {
        EPalmErrand Errand = EPalmErrand::Num;
        const bool bNamed = FPalmAutoDay::Named(Asks, Errand);
        Asks.Reset();
#if !UE_BUILD_SHIPPING
        if (bNamed && Errand == EPalmErrand::Cone && Hero->GetHealth() >= 95.f) UGameplayStatics::ApplyDamage(Hero, 10.f, nullptr, nullptr, nullptr);     // nobody sells him one while he is not hurt
#endif
        if (bNamed) SetOut(Errand, TEXT("asked"));
        else NextErrand(TEXT("asked"));
    }
    if (Doing != EDoing::Flees && Doing != EDoing::Fights) Crouch(false);
    Pose = EPalmPose::None;
    Prop = EPalmProp::None;

    switch (Doing)
    {
    case EDoing::Strolls: Stroll(DeltaSeconds); break;
    case EDoing::ToCar: WalkToCar(DeltaSeconds); break;
    case EDoing::Boards:
        // The door is blocked for as long as he waits for it, or he does not get in at all.
        if (Car.IsValid() && FVector::DistSquared2D(Hero->GetActorLocation(), Car->GetActorLocation()) > FMath::Square(2500.)) Go(EDoing::Strolls, TEXT("taken away from the car"), 6.);     // arrested, for one
        else if (Clock > Began + (Hero->IsBoardWalking() || Hero->IsHidden() || (Car.IsValid() && Car->IsBoarding()) ? 14. : Hero->GetWantedLevel() > 0 ? 2.1 : 3.2))         // hidden: he sits down, maybe in the car beside it. With the police after him he does not stand there for long
        {
            if (Car.IsValid()) Bad.AddUnique(Car);
            Jams.Add({Hero->GetActorLocation(), Clock});
            Fails(TEXT("no-way-in"));
            Go(EDoing::ToCar, TEXT("did not get in"));
        }
        break;
    case EDoing::Trouble: MakeTrouble(DeltaSeconds); break;
    case EDoing::Away: GetAway(DeltaSeconds); break;
    case EDoing::Robs: Rob(DeltaSeconds); break;
    case EDoing::Flees: RunAndHide(DeltaSeconds); break;
    case EDoing::Lives: Live(DeltaSeconds); break;
    case EDoing::Fights: Battle(DeltaSeconds); break;
    default: break;
    }
    if (Pose == EPalmPose::None && Clock < SnackUntil && (Doing == EDoing::Strolls || Doing == EDoing::Lives || Doing == EDoing::ToCar)) { Pose = EPalmPose::Coffee; Prop = EPalmProp::IceCream; }
    if (CVarStreet.GetValueOnGameThread() == 0) Pose = EPalmPose::None;
    Hands.Tick(*Hero, *this, Things, Pose, Prop, Clock < FMath::Max(WithUntil, WavesUntil), Clock);
}

// Whom he talks to, which car he gets into or out of, and that he has just begun something.
void UPalmAuto::Tells(const APalmVehicle* Ride)
{
    FPalmBeat Beat;
    const FVector P = Hero->GetActorLocation();
    if (Ride)
    {
        const bool bSlow = Ride->GetSpeedKmh() < 8.f;
        if (!bSlow || Hero->GetWantedLevel() == 0) Officer = nullptr;
        else if (Clock > OfficerAt)
        {
            OfficerAt = Clock + .3;
            Officer = nullptr;
            for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
                if (const APalmPed* const Ped = Cast<APalmPed>(Each.Get()); Ped && Ped->IsOfficer() && Ped->IsAvailable() && !Ped->IsHidden() && FVector::DistSquared2D(Ped->GetActorLocation(), Ride->GetActorLocation()) < 380. * 380.) { Officer = Ped; break; }
        }
        Beat.bBoards = Doing == EDoing::Leaves && bSlow;
        Beat.With = Beat.bBoards ? static_cast<const AActor*>(Ride) : !bSlow ? nullptr : Officer.IsValid() ? Officer.Get() : Drive.Shouts();
        Beat.bTalks = Beat.With && !Beat.bBoards;
    }
    else if (Car.IsValid() && (Doing == EDoing::Boards || (Doing == EDoing::ToCar && FVector::DistSquared2D(P, Car->GetActorLocation()) < 800. * 800.) || (Clock < OutAt + 1.8 && FVector::DistSquared2D(P, Car->GetActorLocation()) < 600. * 600.)))
    {
        Beat.With = Car.Get();
        Beat.bBoards = true;
    }
    else if (Clock < WithUntil && With.IsValid()) { Beat.With = With.Get(); Beat.bTalks = true; }
    else if (Doing == EDoing::Lives)
    {
        Beat.With = Day.Talks(P);
        Beat.bTalks = Beat.With != nullptr;
        Beat.bLooks = Day.Looks();
        Beat.Act = 100 + Day.Count() * 32;
    }
    Beat.Act += int32(Pose);
    UPalmDirector::Tell(GetWorld(), Beat);
}

// Some key he has no use for himself. Pages he closes again after a while, and he stands up again.
void UPalmAuto::Fidget(bool bDrives)
{
    if (CVarFidget.GetValueOnGameThread() == 0 || Clock < FidgetAt) return;
    if (Again.IsValid())
    {
        Tap(Again);
        Again = FKey();
        FidgetAt = Clock + FMath::FRandRange(3., 9.);
        return;
    }
    static const TArray<FKey> OnFoot = {EKeys::SpaceBar, EKeys::C, EKeys::V, EKeys::LeftBracket, EKeys::RightBracket, EKeys::T, EKeys::Y, EKeys::Z, EKeys::G, EKeys::Q, EKeys::R, EKeys::Tab,
        EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::MouseScrollUp, EKeys::LeftMouseButton, EKeys::RightMouseButton, EKeys::M, EKeys::Escape, EKeys::F1, EKeys::L, EKeys::F9};
    static const TArray<FKey> InCar = {EKeys::SpaceBar, EKeys::H, EKeys::V, EKeys::Home, EKeys::G, EKeys::M, EKeys::Escape, EKeys::F1, EKeys::L, EKeys::F9, EKeys::F};
    static const TSet<FKey> Undone = {EKeys::C, EKeys::M, EKeys::Escape, EKeys::F1};
    const TArray<FKey>& Keys = bDrives ? InCar : OnFoot;
    const FKey Which = Keys[FMath::RandHelper(Keys.Num())];
    if (Undone.Contains(Which)) Again = Which;
    FidgetAt = Clock + (Again.IsValid() ? FMath::FRandRange(1.5, 3.) : FMath::FRandRange(3., 9.));
    UE_LOG(LogPalmAuto, Display, TEXT("PALM_AUTO fidgets %s"), *Which.ToString());
    Tap(Which);
}

// ---- on foot

// Like a hand on the mouse: it gets going, is never too quick to follow, and slows down before it is there.
void UPalmAuto::Look(const FRotator& To, float Dt, double Quick)
{
    FRotator View = PC->GetControlRotation();
    const double Turn = FMath::FindDeltaAngleDegrees(View.Yaw, To.Yaw), Nod = FMath::FindDeltaAngleDegrees(View.Pitch, To.Pitch);
    if (Clock > LookedAt + .15) Swings = 0.f;
    LookedAt = Clock;
    Swings = FMath::FInterpConstantTo(Swings, float(FMath::Clamp(Turn * Quick, -170., 170.)), Dt, 520.f);
    View.Yaw += FMath::Clamp(double(Swings) * Dt, -FMath::Abs(Turn), FMath::Abs(Turn));
    View.Pitch += Nod * (1. - FMath::Exp(-Quick * Dt));
    PC->SetControlRotation(View);
}

// Nobody and nothing for so far, and ground to stand on at the end.
bool UPalmAuto::IsFree(const FVector& From, const FVector& Way, double Long) const
{
    const FVector Lift(0., 0., 14.);
    FCollisionQueryParams Query(NAME_None, false, Hero);
    FHitResult Hit;
    if (GetWorld()->SweepSingleByChannel(Hit, From + Lift, From + Way * Long + Lift, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(36.f, 64.f), Query)) return false;
    const FVector Ahead = From + Way * FMath::Min(Long, 170.);
    return GetWorld()->LineTraceSingleByObjectType(Hit, Ahead + FVector(0., 0., 40.), Ahead - FVector(0., 0., 190.), FCollisionObjectQueryParams(ECC_WorldStatic), Query);
}

bool UPalmAuto::SomeWay(const FVector& From, FVector& OutEnd) const
{
    double Most = -1.e9;
    for (int32 I = 0; I < 12; ++I)
    {
        const FVector Way = FRotator(0., 30. * I + FMath::FRandRange(-12., 12.), 0.).Vector(), To = From + Way * 900.;
        if (!IsFree(From, Way, 760.)) continue;
        double Out = 0.;
        PalmBeachTraffic::OnCarriageway(To.X, To.Y, &Out);
        const double Good = FMath::Min(Out, 400.) + FMath::FRandRange(0., 120.) + 150. * FVector::DotProduct(Way, LastWay);        // on, rather than back
        if (Good > Most) { Most = Good; OutEnd = To; }
    }
    return Most > -1.e8;
}

// Only on the pavement, with nobody after him and nothing in his way, and to a side where neither the house nor the wall behind him fills the picture.
FVector2D UPalmAuto::Glance(double Goes, double Far)
{
    const FVector P = Hero->GetActorLocation();
    if (CVarGlance.GetValueOnGameThread() != 1 || Hero->GetWantedLevel() > 0 || BendTo != 0.f || Clock < StepAsideUntil || PalmBeachTraffic::OnCarriageway(P.X, P.Y))
    {
        GlanceEnds = 0.;
        GlanceAt = FMath::Max(GlanceAt, Clock + 2.5);
        return FVector2D::ZeroVector;
    }
    if (Clock < GlanceEnds) return GlanceTo;
    if (Clock < GlanceAt || Far < 700.) return FVector2D::ZeroVector;        // not just before a corner; but what he has begun he does not break off there
    GlanceAt = Clock + 3.;
    const FCollisionQueryParams Query(NAME_None, false, Hero);
    const FVector Eye = P + FVector(0., 0., 60.);
    const double First = FMath::RandBool() ? 1. : -1.;
    for (const double Hand : {First, -First})
    {
        const double Turn = Hand * FMath::FRandRange(30., 52.);
        const FVector Way = FRotator(0., Goes + Turn, 0.).Vector();
        FHitResult Hit;
        if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Way * 1100., ECC_Visibility, Query) || GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye - Way * 360., ECC_Visibility, Query)) continue;
        GlanceTo = FVector2D(Turn, FMath::FRandRange(4., 14.));
        GlanceEnds = Clock + FMath::FRandRange(1.8, 3.);
        GlanceAt = GlanceEnds + FMath::FRandRange(6., 12.);
        return GlanceTo;
    }
    return FVector2D::ZeroVector;
}

// A step on the way to a place, round what stands before him. True: he is there.
bool UPalmAuto::Walk(const FVector& Goal, double Within, float Dt, bool bLook)
{
    const FVector P = Hero->GetActorLocation();
    const bool bRescue = CVarRescue.GetValueOnGameThread() != 0;
    FVector To = Goal;
    if (bRescue && FVector::DistSquared2D(Goal, P) > Within * Within)
    {
        if (Track.Num() && FVector::DistSquared2D(Track.Last(), P) > 1000. * 1000.) Track.Reset();         // he was put there
        if (Clock < WayOutUntil && FVector::DistSquared2D(WayOut, P) > 70. * 70.) { To = WayOut; Within = 0.; }
        else
        {
            WayOutUntil = 0.;
            if (Track.IsEmpty() || FVector::DistSquared2D(Track.Last(), P) > 150. * 150.) { if (Track.Num() >= 24) Track.RemoveAt(0); Track.Add(P); }
        }
    }
    FVector Way = To - P;
    Way.Z = 0.;
    const double Far = Way.Size();
    if (Far <= Within) { Stick(0., 0.); return true; }
    Way /= Far;

    if (Clock >= LookAt)
    {
        const bool bAnew = Clock > LookAt + .5;                 // he stood, or did something else, until now
        LookAt = Clock + .1;
        if (Clock > LeanUntil) Lean = FMath::RandBool() ? 1.f : -1.f;
        const double Long = FMath::Min(Far, 280.);
        float Found = 0.f;
        bool bFound = IsFree(P, Way, Long);
        for (const float Turn : {20.f, 40.f, 62.f, 88.f, 118.f})
        {
            for (const float Hand : {Lean, -Lean})
            {
                if (bFound) break;
                if (!IsFree(P, Way.RotateAngleAxis(Turn * Hand, FVector::UpVector), FMath::Min(Long, 210.))) continue;
                bFound = true;
                Found = Turn * Hand;
                Lean = Hand;
                LeanUntil = Clock + 1.6;
            }
        }
        BendTo = Found;
        if (FVector::Dist2D(P, MovedFrom) > 60.) { MovedFrom = P; MovedAt = Clock; if (BendTo == 0.f) Pushes = 0; }
        else if (Clock > MovedAt + 1.6)         // he pushes and stays where he is
        {
            MovedAt = Clock;
            Lean = -Lean;
            LeanUntil = StepAsideUntil = Clock + 1.1;
            if (bRescue) Wedge(P);
            else
            {
                if (++Pushes == 4) Fails(TEXT("on-foot"));
                Tap(EKeys::SpaceBar);
            }
        }
        // To and fro before a wall he moves enough, and gets nowhere: there it counts that he comes nearer. Otherwise he looks for another way at once.
        const double Rest = FVector::Dist2D(Goal, P);
        if (bAnew || Clock < WayOutUntil || Rest < Nearest - 60. || FVector::DistSquared2D(Goal, NearTo) > 150. * 150.) { NearTo = Goal; Nearest = Rest; NearAt = Clock; }
        else if (bRescue && Clock > NearAt + 3.2)
        {
            NearAt = WedgedWhen = Clock;
            WedgedAt = P;
            Wedged = 3;
            Wedge(P);
        }
    }
    Bend = FMath::FInterpTo(Bend, Clock < StepAsideUntil ? 95.f * Lean : BendTo, Dt, 7.f);
    const double Goes = Way.Rotation().Yaw + Bend;
    if (bLook)
    {
        const FVector2D Aside = Glance(Goes, Far);
        Look(FRotator(-9. + Aside.Y, Goes + Aside.X, 0.), Dt, 1.7);
    }
    const double Turn = FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(PC->GetControlRotation().Yaw, Goes));
    const double Pace = Paces();
    WentYaw = Goes;
    Stick(FMath::Sin(Turn) * Pace, FMath::Cos(Turn) * Pace);
    return false;
}

bool UPalmAuto::Eases() const
{
    return CVarEase.GetValueOnGameThread() != 0 && Hero->GetWantedLevel() == 0 && (Doing == EDoing::Strolls || Doing == EDoing::Lives || Doing == EDoing::ToCar) && Clock >= WayOutUntil && Clock >= StepAsideUntil;
}

double UPalmAuto::Paces()
{
    if (!Eases()) { WalkedAt = Clock; WalksSince = Clock - 1.; return 1.; }
    if (Clock > WalkedAt + .4) WalksSince = Clock;
    WalkedAt = Clock;
    const double Least = Down.Contains(EKeys::LeftAlt) ? .7 : .45;         // who walks is slow already
    const double Begins = FMath::Lerp(Least, 1., FMath::Clamp((Clock - WalksSince) / .55, 0., 1.)), Ends = FMath::Lerp(Least, 1., FMath::Clamp((Rests - 40.) / 240., 0., 1.));
    return FMath::Min(Begins, Ends);
}

void UPalmAuto::Wedge(const FVector& At)
{
    ++Pushes;
    Wedged = Clock < WedgedWhen + 25. && FVector::DistSquared2D(At, WedgedAt) < 600. * 600. ? Wedged + 1 : 1;
    if (Wedged == 1) WedgedAt = At;
    WedgedWhen = Clock;
    WayOutUntil = 0.;
    const TCHAR* How = TEXT("jump");
    const auto Out = [&](const FVector& To, const TCHAR* Which) { WayOut = To; WayOutUntil = Clock + 1.5 + FVector::Dist2D(To, At) / 250.; StepAsideUntil = 0.; How = Which; };
    if (Wedged == 2)
    {
        for (int32 I = Track.Num() - 1; I >= 0; --I)
            if (const double Away = FVector::Dist2D(Track[I], At); Away > 280. && Away < 900.) { Out(Track[I], TEXT("back")); break; }
    }
    else if (Wedged == 3 && Net.Stands())
    {
        double Least = 1500.;
        for (const FPalmAutoNet::FNode& Node : Net.All())
        {
            const double Away = FVector::Dist2D(Node.At, At);
            if (Away < 200. || Away >= Least || FMath::Abs(Node.At.Z + 92. - At.Z) > 200. || !IsFree(At, (Node.At - At).GetSafeNormal2D(), FMath::Min(Away, 500.))) continue;
            Least = Away;
            Out(Node.At, TEXT("path"));
        }
    }
    else if (Wedged >= 4)
    {
        How = TEXT("something else");
        Fails(TEXT("on-foot"));
        Wedged = 0;
        Pushes = 3;                 // who goes by a way of the net looks for another one
        Track.Reset();
        if (Doing == EDoing::Strolls) { bHasWay = false; LastWay = -LastWay; }
        else if ((Doing == EDoing::ToCar || Doing == EDoing::Away) && Car.IsValid()) { Bad.AddUnique(Car); Car = nullptr; }
        else if (Doing == EDoing::Robs) Go(EDoing::ToCar, TEXT("no way to the kerb"));
    }
    if (WayOutUntil <= 0. && Wedged > 0) Tap(EKeys::SpaceBar);
    UE_LOG(LogPalmAuto, Display, TEXT("PALM_AUTO rescue %s: step=%d at=(%.0f,%.0f) t=%.1f"), How, Wedged, At.X, At.Y, Clock);
}

void UPalmAuto::Greet()
{
    if (Clock < GreetAt) return;
    const FVector P = Hero->GetActorLocation(), Nose = Hero->GetActorForwardVector();
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
    {
        const APalmPed* const Ped = Cast<APalmPed>(Each.Get());
        if (!Ped || !Ped->MayAsk()) continue;
        const FVector To = Ped->GetActorLocation() - P;
        if (To.Size2D() > 460. || FVector::DotProduct(To.GetSafeNormal2D(), Nose) < .5) continue;
        GreetAt = Clock + FMath::FRandRange(12., 20.);
        With = Ped;
        WithUntil = Clock + 2.8;
        Tap(EKeys::T);
        return;
    }
}

bool UPalmAuto::Chats(float Dt)
{
    if (Clock >= WithUntil || !With.IsValid()) return false;
    // Nobody calls out to somebody four metres off and stands there: a few steps nearer, if they do not lead into the road.
    const FVector At = With->GetActorLocation(), P = Hero->GetActorLocation(), Way = (At - P).GetSafeNormal2D(), Ahead = P + Way * 150.;
    const bool bNearer = Eases() && FVector::Dist2D(At, P) > 230. && Clock < WithUntil - .7 && !PalmBeachTraffic::OnCarriageway(Ahead.X, Ahead.Y) && IsFree(P, Way, 150.);
    if (bNearer) Key(EKeys::LeftAlt, true);
    Rests = FVector::Dist2D(At, P) - 210.;
    if (!bNearer || Walk(At, 210., Dt, false)) Stick(0., 0.);
    Look(FRotator(-7., (With->GetActorLocation() - Hero->GetActorLocation()).Rotation().Yaw, 0.), Dt, 2.6);
    MovedAt = Clock;
    return true;
}

void UPalmAuto::Stroll(float Dt)
{
    const FVector P = Hero->GetActorLocation();
    if (Clock > Began + Lasts)
    {
        if (Doing == EDoing::Strolls && NextErrand(TEXT("strolled enough"))) return;
        const bool bRobs = CVarTrouble.GetValueOnGameThread() != 0 && Outings % 3 == 1 && Hero->GetWantedLevel() == 0;
        return Go(bRobs ? EDoing::Robs : EDoing::ToCar, TEXT("strolled enough"), 40.);
    }
    if (Chats(Dt)) return;
    if (!bHasWay)
    {
        int32 Which = INDEX_NONE;
        if (PalmBeachWalk::WayNear(P, Walked, Which, Near, End))
        {
            Walked.Add(Which);
            if (Walked.Num() > 4) Walked.RemoveAt(0);
            // Not back to its beginning when he stands beside it already.
            Near = FMath::ClosestPointOnSegment(P, Near, End);
            if (FVector::Dist2D(P, End) < 900.) Swap(Near, End);
        }
        else if (Walked.Reset(); SomeWay(P, End)) { Near = P; LastWay = (End - P).GetSafeNormal2D(); }
        else if (Day.WantsWalk() && NextErrand(TEXT("no way to stroll"))) return;
        else
        {
            if (Day.bPatient) Day.Drives();
            return Go(EDoing::ToCar, TEXT("no way to stroll"));
        }
        bHasWay = true;
        bOnWay = false;
    }
    Key(EKeys::LeftAlt, bOnWay && !PalmBeachTraffic::OnCarriageway(P.X, P.Y));       // along the way he walks, to it and on the road he jogs
    if (Walk(bOnWay ? End : Near, 130., Dt))
    {
        if (bOnWay) bHasWay = false;
        bOnWay = !bOnWay;
    }
    if (!PalmBeachTraffic::OnCarriageway(P.X, P.Y)) Greet();
}

// ---- his day

bool UPalmAuto::HasDay() const { return CVarDay.GetValueOnGameThread() != 0 && Net.Stands(); }

double UPalmAuto::DriveLasts() const
{
    const EPalmErrand What = HasDay() ? Day.Which() : EPalmErrand::Num;
    if (!HasDay() || !Day.bLively) return What == EPalmErrand::Cruise || What == EPalmErrand::Race ? FMath::FRandRange(60., 110.) : FMath::FRandRange(110., 170.);
    // Two minutes of nothing but streets are too long to look at. With somebody who waves, or a passenger, he drives on until they are there.
    return What == EPalmErrand::Cruise ? FMath::FRandRange(28., 42.) : What == EPalmErrand::Race ? FMath::FRandRange(46., 60.) : FMath::FRandRange(34., 48.);
}

bool UPalmAuto::NextErrand(const TCHAR* Why)
{
    if (!HasDay()) return false;
    double Score = 0.;
    const EPalmErrand What = Day.Next(*Hero, Net, Clock, CVarTrouble.GetValueOnGameThread() != 0, Score);
    UE_LOG(LogPalmAuto, Display, TEXT("PALM_AUTO errand %s: why=%s score=%.0f cash=%d health=%.0f t=%.1f"), FPalmAutoDay::Name(What), Why, Score, Hero->GetCash(), Hero->GetHealth(), Clock);
    if (Day.bPatient) UE_LOG(LogPalmAuto, Display, TEXT("PALM_AUTO picks %s: %s walked=%d missed=%d t=%.1f"), FPalmAutoDay::Name(What), Day.WantsWalk() ? TEXT("on foot first") : TEXT("anything"), Day.Walked, Day.Missed, Clock);
    SetOut(What, Why);
    return true;
}

void UPalmAuto::SetOut(EPalmErrand What, const TCHAR* Why)
{
    Day.Did(What, Clock);
    Day.Begin(What, *Hero, Clock);
    Pushes = 0;
    if (FPalmAutoDay::IsOnFoot(What))
    {
        Go(EDoing::Lives, Why);
        if (Hero->GetEquippedSlot() > 0) Tap(EKeys::Q);         // not with a gun in his hand
    }
    else if (What == EPalmErrand::Rob) Go(EDoing::Robs, Why, 40.);
    else if (What == EPalmErrand::Trouble) Go(EDoing::Trouble, Why, 45.);
    else
    {
        if (What == EPalmErrand::Race && Car.IsValid() && !IsFast(*Car)) Car = nullptr;         // not in that one
        Go(EDoing::ToCar, Why);
    }
    Thinks(FPalmAutoDay::Line(What == EPalmErrand::Fares && Hero->GetCash() >= 80 ? EPalmErrand::Cruise : What));       // he gives lifts with money in his pocket, too
}

void UPalmAuto::Live(float Dt)
{
    if (Chats(Dt)) return Day.Shift(Dt);
    const FPalmAutoWish Wish = Day.Step(*Hero, Net, Clock);
    if (Day.At() == FPalmAutoDay::EStage::Done && Day.Which() == EPalmErrand::Cone) SnackUntil = Clock + 35.;
    if (Day.At() == FPalmAutoDay::EStage::Done) return Go(EDoing::Strolls, TEXT("that is done"), Day.bLively ? FMath::FRandRange(2.5, 5.) : FMath::FRandRange(5., 10.));
    if (Day.At() == FPalmAutoDay::EStage::Failed) return Go(EDoing::Strolls, TEXT("something else, then"), 4.);
    const FVector P = Hero->GetActorLocation();
    // While he thinks about the way he goes on: nobody stops in the middle of the pavement for that.
    const bool bPonders = Day.Ponders() && !Wish.bGo;
    if (!bPonders || Clock > LivedAt + .3)
    {
        if (LivedAt - PondersFrom > .25) UE_LOG(LogPalmAuto, Display, TEXT("PALM_AUTO ponders s=%.2f walks_on=%.2f ease=%d t=%.1f"), LivedAt - PondersFrom, WentOn, CVarEase.GetValueOnGameThread(), Clock);
        PondersFrom = Clock;
        WentOn = 0.;
    }
    LivedAt = Clock;
    if (bPonders && Eases() && Clock < WalkedAt + .4 && Clock < PondersFrom + 1.5)
    {
        const FVector Way = FRotator(0., WentYaw, 0.).Vector(), Ahead = P + Way * 320.;
        if (IsFree(P, Way, 320.) && !PalmBeachTraffic::OnCarriageway(Ahead.X, Ahead.Y)) { WentOn += Dt; Walk(Ahead, 40., Dt, false); return; }
    }
    Rests = Day.Rest(P, Net);
    Obey(Wish, Dt);
    if (Pushes >= 3) { Pushes = 0; Day.Stuck(*Hero, Net, Clock); }
    if (Wish.bGreets && !PalmBeachTraffic::OnCarriageway(P.X, P.Y)) Greet();
}

void UPalmAuto::Thinks(const TCHAR* Line)
{
    if (!*Line || (FCString::Strcmp(Line, Thought) == 0 && Clock < ThoughtAt + 45.)) return;
    Thought = Line;
    ThoughtAt = FMath::Max(Clock, OnAt + 7.);       // until then it says there that he plays by himself
}

const TCHAR* UPalmAuto::GetThought(float& OutAge) const
{
    OutAge = float(Clock - ThoughtAt);
    return bOn && *Thought && OutAge >= 0.f && OutAge < ThoughtLasts && CVarSay.GetValueOnGameThread() != 0 ? Thought : nullptr;
}

// Room to drive off: nothing close before its nose.
bool UPalmAuto::CanGo(const APalmVehicle& Ride) const
{
    const FTransform Frame(FRotator(0., Ride.GetActorRotation().Yaw, 0.), Ride.GetActorLocation());
    const FVector Half = Ride.GetHullExtentOld();
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
    {
        const APalmVehicle* const Other = Each.Get();
        if (!Other || Other == &Ride || Other->IsHidden()) continue;
        const FVector At = Frame.InverseTransformPosition(Other->GetActorLocation());
        if (At.X > 0. && At.X < Half.X + Other->GetHullExtentOld().X + 380. && FMath::Abs(At.Y) < Half.Y + 120.) return false;
    }
    return true;
}

int32 UPalmAuto::Before(const APalmVehicle& Ride) const
{
    const FTransform Frame(FRotator(0., Ride.GetActorRotation().Yaw, 0.), Ride.GetActorLocation());
    int32 Count = 0;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
    {
        const APalmVehicle* const Other = Each.Get();
        if (!Other || Other == &Ride || Other->IsHidden() || Other->GetSpeedKmh() > 4.f) continue;
        const FVector At = Frame.InverseTransformPosition(Other->GetActorLocation());
        if (At.X > 0. && At.X < 1800. && FMath::Abs(At.Y) < 260.) ++Count;
    }
    return Count;
}

bool UPalmAuto::IsPassed(const APalmVehicle& Ride) const
{
    const FTransform Frame(FRotator(0., Ride.GetActorRotation().Yaw, 0.), Ride.GetActorLocation());
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
    {
        const APalmVehicle* const Other = Each.Get();
        if (!Other || Other == &Ride || Other->IsHidden() || FMath::Abs(Other->GetSignedSpeed()) < 150.f) continue;
        const FVector At = Frame.InverseTransformPosition(Other->GetActorLocation());
        const double Then = At.X + Frame.InverseTransformVectorNoScale(Other->GetActorForwardVector()).X * Other->GetSignedSpeed() * 2.5;
        if (At.Y < 0. && At.Y > -700. && FMath::Min(At.X, Then) < 500. && FMath::Max(At.X, Then) > -500.) return true;
    }
    return false;
}

// The nearest one; but rather one a little further off than one in a jam, or where he has just been stuck.
bool UPalmAuto::ChooseCar(double Within)
{
    const FVector P = Hero->GetActorLocation();
    double Least = UE_BIG_NUMBER;
    Car = nullptr;
    // With the police after him not one they stand round, nor one that looks into the jam he has just come out of.
    const bool bBold = CVarBold.GetValueOnGameThread() != 0;
    const FPalmAutoLaw Law(bBold && Hero->GetWantedLevel() > 0 ? GetWorld() : nullptr);
    const bool bFast = CVarRace.GetValueOnGameThread() != 0 && HasDay() && Day.Which() == EPalmErrand::Race && Hero->GetWantedLevel() == 0;
    const bool bMinds = CVarManners.GetValueOnGameThread() != 0 && Hero->GetWantedLevel() == 0;
    Jams.RemoveAll([this](const FJam& Jam) { return Clock > Jam.When + 90.; });
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
    {
        APalmVehicle* const Ride = Each.Get();
        if (!Ride || Ride->IsHidden() || Ride->GetDriverCharacter() || Ride->GetVehicleKind() != EPalmVehicleKind::Car || Ride->GetSpeedKmh() > 1.f || IsPolice(*Ride)) continue;
        if (Bad.Contains(Each) || Ride->GetHullExtentOld().X > 330. || Ride->GetBodyDamage() > .6f) continue;
        const FVector At = Ride->GetActorLocation();
        const double Away = FVector::Dist(P, At);
        const double Likes = bFast && IsFast(*Ride) ? 4000. : 0.;       // he goes a little further for one of those
        if (Away >= Within || Away - Likes >= Least || !CanGo(*Ride)) continue;
        double Cost = Away - Likes + 1500. * Before(*Ride);
        if (bMinds && (Ride->IsInTraffic() || Ride->IsDeserted())) Cost += 40000.;      // somebody waits in it at a light, or stands beside it: only if there is no other
        for (const FJam& Jam : Jams) if (FVector::DistSquared2D(At, Jam.At) < 4500. * 4500.)
        {
            Cost += bBold ? 9000. : 4000.;
            if (bBold && FVector::DotProduct(Ride->GetActorForwardVector(), Jam.At - At) > 0.) Cost += 1500.;
            break;
        }
        if (FPalmAutoLaw::Nearest(Law.Cars, At) < 2500.) Cost += 6000.;
        if (FPalmAutoLaw::Nearest(Law.Officers, At) < 1500.) Cost += 3000.;
        if (Cost >= Least) continue;
        Least = Cost;
        Car = Ride;
    }
    return Car.IsValid();
}

void UPalmAuto::WalkToCar(float Dt)
{
    constexpr double Farthest = 16000.;         // a car he had in mind may be a mile away by now: he was arrested, or got up again at the clinic
    if (!Car.IsValid() || Car->GetDriverCharacter() || Car->GetSpeedKmh() > 2.f || Bad.Contains(Car) || FVector::DistSquared2D(Hero->GetActorLocation(), Car->GetActorLocation()) > FMath::Square(Farthest))
        if (!ChooseCar(Farthest)) { Bad.Reset(); return Go(EDoing::Strolls, TEXT("no car to take"), 15.); }
    if (Clock > Began + 70.) { Bad.AddUnique(Car); Fails(TEXT("far-car")); return Go(EDoing::Strolls, TEXT("did not get to the car"), 8.); }
    const FTransform Frame(FRotator(0., Car->GetActorRotation().Yaw, 0.), Car->GetActorLocation());
    const FVector P = Hero->GetActorLocation(), Half = Car->GetHullExtentOld(), From = Frame.InverseTransformPosition(P);
    const FVector Beside = Frame.TransformPosition(FVector(-20., (From.Y < 0. ? -1. : 1.) * (Half.Y + 95.), 0.));
    Key(EKeys::LeftAlt, false);
    Key(EKeys::LeftShift, Hero->GetWantedLevel() > 0 && FVector::Dist2D(P, Beside) > 700.);
    Rests = FVector::Dist2D(P, Beside) - 190.;
    if (!Walk(Beside, 190., Dt)) return;
    if (Clock < OutAt + 2.) return;         // he has only just got out of one: the door is not shut yet
    LetGo();
    Tap(EKeys::F);
    Go(EDoing::Boards, TEXT("F"));
}

// ---- at the wheel

void UPalmAuto::AtWheel(APalmVehicle& Ride, float Dt)
{
    if (!bDriving)
    {
        bDriving = true;
        Drive = FPalmAutoDrive();
        bRacing = false;
        RaceFrom = Clock + (HasDay() && Day.Which() == EPalmErrand::Race ? 4. : FMath::FRandRange(15., 30.));
        StoodAt = Ride.GetActorLocation();
        StoodSince = Clock;
        OutsideEnds = 0.;
        OutsideAt = Clock + 6.;         // first of all he drives off
        if (!Drive.Begin(Ride)) { Bad.AddUnique(&Ride); return Go(EDoing::Leaves, TEXT("no road here")); }
        PalmClips::Mark(TEXT("drive"), 8.f);
    }
    const bool bHaste = Hero->GetWantedLevel() > 0;
    if (bHaste && !bHides) Thinks(TEXT("Shake them off"));
    const UPalmFare* const Fare = UPalmFare::Of(GetWorld());
    if (!Day.bPatient) Drive.Forget();
    if (Doing == EDoing::Leaves && bPullsIn) Drive.PullIn();
    bool bStand = Doing == EDoing::Leaves && (!bPullsIn || Drive.IsIn() || Clock > Began + (Drive.Jam > 0 && Ride.GetSpeedKmh() > 3.f ? 12. : 6.)), bPerson = false, bRides = false, bLate = false;      // out of a row to the kerb takes longer
    FVector Where = FVector::ZeroVector;
    // He sits in it, but not for a drive: he began there, or has just shaken somebody off. Then he looks for a place to leave it, and for nobody who waves.
    const bool bOnlyOut = Day.bPatient && !bHaste && !FPalmAutoDay::IsInCar(Day.Which()) && Day.Which() != EPalmErrand::Rob && !(Fare && Fare->Holds());
    if (Fare && Doing == EDoing::Drives && !bHaste && !(CVarRace.GetValueOnGameThread() != 0 && HasDay() && Day.Which() == EPalmErrand::Race && !Fare->Holds()))
    {
        FString Name;
        float Left = 0.f;
        int32 Pay = 0;
        bRides = Fare->Riding(Name, Left, Pay);
        bStand = Fare->Holds();
        const bool bMark = Fare->Mark(Where, bPerson), bPasses = bOnlyOut && bPerson;
        if (bPasses) bPerson = false;
        if (bMark && !bPasses) Drive.To(Where);
        else Drive.Anywhere();
        const float Mean = Drive.Crawl(), Pace = Mean < 900.f ? Mean : Ride.GetSpeedKmh();        // just after he has tried something there is no mean yet
        bLate = Day.bPatient && bRides && bMark && Left < (Pace > 15.f || FVector::Dist2D(Ride.GetActorLocation(), Where) < 15000. ? -25.f : -1.f);        // while he gets on, or nearly there, he still tries to bring them there
    }
    else Drive.Anywhere();

    bool bHorn = false;
    Drive.bBold = CVarBold.GetValueOnGameThread() != 0;
    Drive.bLights = CVarLights.GetValueOnGameThread() != 0 && AreLit();
    Drive.LooksEvery = FMath::Clamp(double(CVarLooks.GetValueOnGameThread()), 0., 1.);
    Drive.bManners = CVarManners.GetValueOnGameThread() != 0;
    Drive.bRoom = CVarRoom.GetValueOnGameThread() != 0;
    // Whoever begins to wave further on does not put an end to it: he brakes for them in time.
    Race(Ride, Doing == EDoing::Drives && !bHaste && !bRides && (!bPerson || (bRacing && Drive.bRoom)) && !bStand && !bOnlyOut);
    const FVector2D Push = Drive.Step(Ride, Dt, bHaste, bStand, bHorn);
    Stick(Push.X, Push.Y);
    if (bHorn) Tap(EKeys::H);
    if (Drive.Hears() != bHeard)
    {
        bHeard = Drive.Hears();
        if (bHeard) Thinks(TEXT("My fault  ·  let them talk"));
        UE_LOG(LogPalmAuto, Display, TEXT("PALM_AUTO %s: at=(%.0f,%.0f) t=%.1f"), bHeard ? TEXT("hears them out") : TEXT("heard enough"), Ride.GetActorLocation().X, Ride.GetActorLocation().Y, Clock);
    }
    if (Clock > SaidAt + 3.)
    {
        SaidAt = Clock;
        const FVector At = Ride.GetActorLocation();
        UE_LOG(LogPalmAuto, Display, TEXT("PALM_AUTO wheel kmh=%.0f at=(%.0f,%.0f) stick=%.2f,%.2f %s fare=%s stars=%d"), Ride.GetSpeedKmh(), At.X, At.Y, Push.X, Push.Y,
            *Drive.Say(), bRides ? TEXT("rides") : bPerson ? TEXT("waves") : bStand ? TEXT("holds") : TEXT("-"), Hero->GetWantedLevel());
    }
    // Whatever it is that he does not see himself: a car that has not come ten metres on in all this time does not get on. Waiting at lights counts, too:
    // they go round three times in it, and a row that moves at all has come so far by then.
    if (bStand || FVector::DistSquared2D(StoodAt, Ride.GetActorLocation()) > 1000. * 1000.) { StoodAt = Ride.GetActorLocation(); StoodSince = Clock; }
    else if (CVarRescue.GetValueOnGameThread() != 0 && Doing == EDoing::Drives && Clock > StoodSince + (bHaste ? 25. : 90.)) Drive.Quit();
    LooksOut(Ride, Dt, Doing == EDoing::Drives && !bHaste && !bRacing && !Drive.Hears());
    // In a jam: round it, or off at the next crossing, or out and on foot. With a passenger he tries the first two over again until it has taken too long.
    if (Day.bPatient && Doing == EDoing::Drives && !bHaste && !bStand && !bRacing && !Drive.Hears() && !Drive.GivesUp())
    {
        const float Kmh = Drive.Crawl();
        const TCHAR* Does = nullptr;
        bool bOut = false;
        if (bLate && !Drive.IsInTheWay(Ride) && (Drive.IsJammed() || Drive.IsOnStraight())) { Does = TEXT("lets-them-out"); bOut = true; }
        else if (Drive.IsJammed())
        {
            if (Drive.Jam == 0 && Drive.GoRound(Ride)) Does = TEXT("goes-round");
            else if (Drive.Jam < 2 && Drive.TurnOff(Ride)) { Does = TEXT("turns-off"); Drive.Jam = 1; }
            else if (bRides || Drive.IsInTheWay(Ride)) { Does = TEXT("sits-it-out"); Drive.Jam = -1; }
            else { Does = TEXT("walks"); bOut = true; }
        }
        if (Does)
        {
            const FVector At = Ride.GetActorLocation();
            UE_LOG(LogPalmAuto, Display, TEXT("PALM_AUTO jam %s: kmh=%.1f fare=%s at=(%.0f,%.0f) %s t=%.1f"), Does, FMath::Min(Kmh, 999.f), bRides ? TEXT("rides") : bPerson ? TEXT("waves") : TEXT("-"), At.X, At.Y, *Drive.Say(), Clock);
            Drive.Tried();
        }
        if (bOut)
        {
            Bad.AddUnique(&Ride);
            Jams.Add({Ride.GetActorLocation(), Clock});
            if (bLate) Thinks(PalmText::Chinese() ? TEXT("来不及了  ·  就在这儿下吧") : TEXT("Too late for that  ·  out here, then"));
            else Thinks(PalmText::Chinese() ? TEXT("堵死了  ·  下去走走") : TEXT("Nothing moves here  ·  on foot, then"));
            Go(EDoing::Leaves, bLate ? TEXT("too late with a passenger") : TEXT("a jam"));
            bPullsIn = true;
            return;
        }
    }
    if (Doing == EDoing::Drives)
    {
        if (Drive.GivesUp()) { Bad.AddUnique(&Ride); Jams.Add({Ride.GetActorLocation(), Clock}); Fails(TEXT("at-the-wheel")); Go(EDoing::Leaves, TEXT("the car does not get on")); }
        else if (bHaste && Clock > ChoosesAt && MayFlee())
        {
            ChoosesAt = Clock + 1.;
            if (IsPlaceToRun(Ride)) { Go(EDoing::Leaves, TEXT("into the alley")); bHides = true; Thinks(TEXT("Out  ·  into the alley")); }
        }
        else if (Clock > Began + (bOnlyOut ? FMath::Min(Lasts, 12.) : Lasts) && !bRides && !bPerson && !bStand && !bHaste && !bRacing && !Drive.Hears() && Drive.IsOnStraight())
        {
            // If it is time for trouble, where there is something to shoot at; not for ever, though.
            const bool bHere = !WantsTrouble() || Clock > Began + Lasts + 90. || FindTarget(Ride.GetActorLocation() + Ride.GetActorForwardVector() * 700., &Ride);
            if (bHere) { Go(EDoing::Leaves, TEXT("drove enough")); bPullsIn = true; }
        }
        return;
    }
    if (bHides)
    {
        Key(EKeys::SpaceBar, Ride.GetSpeedKmh() > 2.8f);        // the handbrake
        if (Clock > Began + 9.) { Key(EKeys::SpaceBar, false); ChoosesAt = Clock + 20.; bDriving = false; return Go(EDoing::Drives, TEXT("he does not get out here"), 60.); }
    }
    else if (CVarRescue.GetValueOnGameThread() != 0 && Clock > Began + 40.) { bDriving = false; return Go(EDoing::Drives, TEXT("he does not get out here either"), 60.); }
    if (bStand && Ride.GetSpeedKmh() < 3.f && Clock > PressedAt + 3.5 && (bHaste || Clock > Began + 16. || !IsPassed(Ride))) { PressedAt = Clock; Tap(EKeys::F); }
}

void UPalmAuto::LooksOut(APalmVehicle& Ride, float Dt, bool bMay)
{
    if (CVarGlance.GetValueOnGameThread() == 0) return;
    const float Kmh = Ride.GetSpeedKmh();
    if (!bMay || PC->GetViewTarget() != &Ride || Kmh > 62.f || (Kmh > 3.f && !Drive.IsOnStraight()))
    {
        OutsideEnds = 0.;
        OutsideAt = FMath::Max(OutsideAt, Clock + 4.);
        return;
    }
    if (Clock < OutsideEnds)        // there in a second or two, slowly at first and at last, then a little further, and as soon as he lets go of it the camera goes back behind the car
    {
        const double Left = OutsideEnds - Clock;
        const float Swing = Left > 1.4 ? HALF_PI * FMath::Sin(PI * FMath::Clamp(float(Left - 1.4) / OutsideLong, 0.f, 1.f)) : 0.f;
        FPalmDriveCamPort::Look(Ride, (OutsideTurn / OutsideLong * Swing + FMath::Sign(OutsideTurn) * 3.f) * Dt / 1.45f, 5.f * Swing * Dt);
        return;
    }
    if (Clock < OutsideAt) return;
    OutsideAt = Clock + 3.;
    const FVector Eye = Ride.GetActorLocation() + FVector(0., 0., 170.), Nose = Ride.GetActorForwardVector().GetSafeNormal2D();
    FCollisionQueryParams Query(NAME_None, false, &Ride);
    Query.AddIgnoredActor(Hero);
    const float First = FMath::RandBool() ? 1.f : -1.f;
    for (const float Hand : {First, -First})
    {
        const float Turn = Hand * FMath::FRandRange(36.f, 58.f);
        const FVector Way = Nose.RotateAngleAxis(Turn, FVector::UpVector);
        FHitResult Hit;
        if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Way * 1800., ECC_Visibility, Query) || GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye - Way * 900., ECC_Visibility, Query)) continue;
        OutsideTurn = Turn;
        OutsideLong = FMath::Abs(Turn) / 32.f;
        OutsideEnds = Clock + OutsideLong + 1.4;
        OutsideAt = OutsideEnds + FMath::FRandRange(9., 17.);
        return;
    }
}

void UPalmAuto::Race(const APalmVehicle& Ride, bool bMay)
{
    const bool bErrand = HasDay() && Day.Which() == EPalmErrand::Race;
    bMay &= CVarRace.GetValueOnGameThread() != 0;
    if (bRacing)
    {
        const bool bHit = Ride.GetBodyDamage() > RaceDamage + .08f;
        if (!bMay || bHit || Clock > RaceUntil)
        {
            bRacing = false;
            RaceFrom = Clock + (bErrand && !bHit ? 10. : FMath::FRandRange(45., 90.));
            UE_LOG(LogPalmAuto, Display, TEXT("PALM_AUTO race over: %s t=%.1f"), bHit ? TEXT("a knock") : bMay ? TEXT("enough") : TEXT("something else"), Clock);
        }
    }
    else if (bMay && Clock > RaceFrom)
    {
        RaceFrom = Clock + .3;
        if (Drive.MayRace(Ride))
        {
            bRacing = true;
            RaceUntil = Clock + (bErrand ? 34. : FMath::FRandRange(18., 28.));
            RaceDamage = Ride.GetBodyDamage();
            Thinks(TEXT("An empty road  ·  let's see what it does"));
            PalmClips::Mark(TEXT("race"), 12.f);
            UE_LOG(LogPalmAuto, Display, TEXT("PALM_AUTO races: car=%s at=(%.0f,%.0f) t=%.1f"), *Ride.GetDisplayName(), Ride.GetActorLocation().X, Ride.GetActorLocation().Y, Clock);
        }
    }
    Drive.bRaces = bRacing;
}

// ---- trouble

bool UPalmAuto::WantsTrouble() const { return !HasDay() && CVarTrouble.GetValueOnGameThread() != 0 && Outings % 2 == 0 && Hero && Hero->GetWantedLevel() == 0 && Hero->GetRockets() > 0; }

APalmVehicle* UPalmAuto::FindTarget(const FVector& From, const AActor* NotThis) const
{
    APalmVehicle* Best = nullptr;
    double Least = UE_BIG_NUMBER;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
    {
        APalmVehicle* const Ride = Each.Get();
        if (!Ride || Ride == NotThis || Ride->IsHidden() || Ride->GetDriverCharacter() || Ride->IsInTraffic() || Ride->GetVehicleKind() == EPalmVehicleKind::Boat || Ride->GetSpeedKmh() > 1.f) continue;
        const FVector To = Ride->GetActorLocation() - From;
        if (To.Size2D() < 1300. || To.Size2D() > 3200. || FMath::Abs(To.Z) > 500.) continue;
        FHitResult Hit;
        FCollisionQueryParams Query(NAME_None, false, Hero);
        Query.AddIgnoredActor(NotThis);
        if (GetWorld()->LineTraceSingleByChannel(Hit, From + FVector(0., 0., 60.), Ride->GetActorLocation(), ECC_Visibility, Query) && Hit.GetActor() != Ride) continue;
        const double Cost = FMath::Abs(To.Size2D() - 1900.);
        if (Cost < Least) { Least = Cost; Best = Ride; }
    }
    return Best;
}

// A shot at an empty car, and off he goes.
void UPalmAuto::MakeTrouble(float Dt)
{
    const FVector P = Hero->GetActorLocation();
    const auto Turn = [this](int32 To) { Act = To; ActAt = Clock; };
    const auto PutAway = [this] { if (Hero->GetEquippedSlot() == 6) Tap(EKeys::Q); };       // the key takes it out again, too, if it is away already
    if (Clock > Began + Lasts) { PutAway(); return Go(EDoing::Strolls, TEXT("thought better of it"), 20.); }
    if (Act == 0 && Hero->GetRockets() <= 0) return Go(EDoing::Strolls, TEXT("no rockets left"), 20.);
    switch (Act)
    {
    case 0:         // what at
    {
        if (Clock > LookAt2) { LookAt2 = Clock + .5; Target = FindTarget(P, Car.Get()); }
        if (Clock > Began + 14. && !Target.IsValid()) return Go(EDoing::Strolls, TEXT("nothing here to shoot at"), 8.);
        if (Target.IsValid()) { TargetAt = Target->GetActorLocation(); LetGo(); Tap(EKeys::Six); return Turn(1); }
        return Stroll(Dt);
    }
    case 1:         // the rocket launcher, up to the eye
        Look(FRotator(-6., (TargetAt - P).Rotation().Yaw, 0.), Dt, 2.6);
        if (Clock > ActAt + .9) Key(EKeys::RightMouseButton, true);
        if (Clock > ActAt + 1.8) Turn(2);
        break;
    case 2:         // hold on it, fire
    case 3:
    {
        FVector Eye;
        FRotator Now;
        PC->GetPlayerViewPoint(Eye, Now);
        const FRotator To = (TargetAt + FVector(0., 0., 20.) - Eye).Rotation();
        if (PC->GetViewTarget() == Hero) Look(To, Dt, 4.5);     // through another camera he would turn after his own turning
        if (Act == 2) Key(EKeys::RightMouseButton, true);
        const bool bOnIt = FMath::Abs(FMath::FindDeltaAngleDegrees(Now.Yaw, To.Yaw)) < 1.2 && FMath::Abs(FMath::FindDeltaAngleDegrees(Now.Pitch, To.Pitch)) < 1.2;
        if (Act == 2 && Clock > ActAt + (bOnIt ? 1.2 : 3.5)) { Tap(EKeys::LeftMouseButton); Turn(3); }
        if (Act == 3 && Clock > ActAt + 2.2) { Key(EKeys::RightMouseButton, false); Turn(4); }
        break;
    }
    case 4:         // looks at it a moment
        if (Clock > ActAt + 1.5) { PutAway(); Target = nullptr; Go(EDoing::Away, TEXT("done")); }
        break;
    default: break;
    }
}

// Into the nearest car that can drive off; as long as there is none, away from whoever is nearest.
void UPalmAuto::GetAway(float Dt)
{
    if (Hero->GetWantedLevel() == 0) return Go(EDoing::Strolls, TEXT("nobody is after him"), HasDay() && Day.bLively ? 7. : 20.);
    if (Clock > ChoosesAt && Chooses() && Doing != EDoing::Away) return;
    if (Clock > OutAt + 2.)         // first of all away from the door he has just come out of
    {
        if (!Car.IsValid() || Car->GetDriverCharacter() || Car->GetSpeedKmh() > 2.f || Bad.Contains(Car) || !CanGo(*Car)) ChooseCar(9000.);
        if (Car.IsValid()) { WalkToCar(Dt); return; }
    }
    const FVector P = Hero->GetActorLocation();
    FVector Off = FVector::ZeroVector;
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
        if (const APalmPed* const Ped = Cast<APalmPed>(Each.Get()); Ped && Ped->IsOfficer() && Ped->IsAvailable())
            Off += (P - Ped->GetActorLocation()).GetSafeNormal2D() / FMath::Max(1., FVector::Dist2D(P, Ped->GetActorLocation()) * .01);
    if (Off.IsNearlyZero()) Off = Hero->GetActorForwardVector();
    Key(EKeys::LeftShift, true);
    Walk(P + Off.GetSafeNormal2D() * 900., 100., Dt);
}

// ---- a corner to hide in

bool UPalmAuto::MayFlee() const { return CVarFlee.GetValueOnGameThread() != 0 && Net.Stands() && Clock > NoFleeUntil; }

bool UPalmAuto::Chooses()
{
    if (WantsFight() && BeginFight(bCornered ? TEXT("no corner is any good") : TEXT("he feels like it"), false)) return true;
    if (!MayFlee()) return false;
    ChoosesAt = Clock + 1.5;
    const FVector P = Hero->GetActorLocation();
    const FPalmAutoLaw Law(GetWorld());
    if (Hero->GetHealth() >= 45.f && Clock > OutAt + 2. && FPalmAutoLaw::Nearest(Law.Officers, P) > 3500. && FPalmAutoLaw::Nearest(Law.Cars, P) > 4000. && ChooseCar(2500.))
    {
        ChoosesAt = Clock + 10.;            // that is what he does now
        if (Doing != EDoing::Away) Go(EDoing::Away, TEXT("a car close by"));
        return true;
    }
    if (!Net.IsPlace(P)) return false;
    BeginFlee(TEXT("on foot"));
    return true;
}

// After half a minute, or as soon as he does not get on: beside an alley, with a little way between him and them.
bool UPalmAuto::IsPlaceToRun(const APalmVehicle& Ride) const
{
    const double Chased = Clock - FMath::Max(ChasedFrom, Began);
    if (Chased < 25.) return false;
    const FVector P = Ride.GetActorLocation(), At = P + Ride.GetActorForwardVector() * 1200.;
    if (!Net.IsPlace(At)) return false;
    const FPalmAutoLaw Law(GetWorld());
    return FPalmAutoLaw::Nearest(Law.Officers, At) > 1500. && FPalmAutoLaw::Nearest(Law.Cars, P) > (Chased > 70. ? 900. : 1800.);
}

void UPalmAuto::Crouch(bool bTo)
{
    if (Clock < LowAt) return;                              // the key is still on its way
    if (Hero->bIsCrouched == bTo) { if (!bTo) bLow = false; return; }
    if (!bTo && !bLow) return;                              // the player crouched him: that is his affair
    LowAt = Clock + .8;
    if (bTo) bLow = true;
    Tap(EKeys::C);
}

void UPalmAuto::Obey(const FPalmAutoWish& Wish, float Dt)
{
    Key(EKeys::LeftShift, Wish.bGo && Wish.bRun);
    Key(EKeys::LeftAlt, Wish.bGo && Wish.bSlow);
    Crouch(Wish.bLow);
    if (Wish.bGo) Walk(Wish.To, 60., Dt);
    else
    {
        // His last step is a short one.
        const double Left = Eases() ? 1. - (Clock - WalkedAt) / .35 : 0., Turn = FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(PC->GetControlRotation().Yaw, WentYaw));
        if (Left > 0. && Wish.Pose == EPalmPose::None) Stick(FMath::Sin(Turn) * Left * .45, FMath::Cos(Turn) * Left * .45);
        else Stick(0., 0.);
        MovedAt = Clock;
        Pushes = 0;
    }
    if (Wish.bLook) Look(Wish.Look, Dt, Wish.Quick);
    if (Wish.Tap.IsValid()) Tap(Wish.Tap);
    if (Wish.Tap == EKeys::T) WavesUntil = Clock + 2.4;
    Pose = Wish.Pose;
    Prop = Wish.Prop;
}

void UPalmAuto::BeginFlee(const TCHAR* Why)
{
    Go(EDoing::Flees, Why);
    Pushes = 0;
    Flee.Begin(*Hero, Net, Clock);
    if (FCString::Strcmp(Thought, TEXT("Out  ·  into the alley")) != 0) Thinks(TEXT("Shake them off"));
}

void UPalmAuto::RunAndHide(float Dt)
{
    const FPalmAutoFlee::EStage Was = Flee.At();
    const int32 Moves = Flee.GetMoves();
    const FPalmAutoWish Wish = Flee.Step(*Hero, Net, Clock);
    if (Flee.GetMoves() > Moves) Thinks(TEXT("They saw me  ·  move"));
    else if (Flee.At() != Was && Flee.At() == FPalmAutoFlee::EStage::Hides) Thinks(TEXT("Stay low"));
    else if (Flee.At() == FPalmAutoFlee::EStage::Done && !Flee.IsTaken()) Thinks(TEXT("Clear"));
    else if (Flee.IsPassed()) Thinks(TEXT("Not a sound"));
    if (Flee.bCorner && (Flee.At() == FPalmAutoFlee::EStage::Done || Flee.At() == FPalmAutoFlee::EStage::Lost) && Hero->GetEquippedSlot() > 0) Tap(EKeys::Q);
    if (Flee.At() == FPalmAutoFlee::EStage::Done) return Go(EDoing::Strolls, TEXT("nobody is after him"), HasDay() && Day.bLively ? 7. : 20.);
    if (Flee.At() == FPalmAutoFlee::EStage::Lost)
    {
        NoFleeUntil = Clock + 40.;
        bCornered = true;
        return Go(Hero->GetWantedLevel() > 0 ? EDoing::Away : EDoing::Strolls, TEXT("nowhere to hide"), 10.);
    }
    Obey(Wish, Dt);
    if (Pushes >= 2) { Pushes = 0; Flee.Stuck(*Hero, Net, Clock); }
}

// ---- a fight

bool UPalmAuto::WantsFight() const
{
    return CVarFight.GetValueOnGameThread() != 0 && CVarTrouble.GetValueOnGameThread() != 0 && Clock > NoFightUntil && (bBrave || bCornered) && !Hero->IsSearching() && Hero->GetHealth() >= 60.f
        && Hero->GetWantedLevel() >= 2 && Hero->GetWantedLevel() <= 3;
}

bool UPalmAuto::BeginFight(const TCHAR* Why, bool bAnyhow)
{
    if (!Fight.Begin(*Hero, Clock, bAnyhow)) { NoFightUntil = Clock + 5.; return false; }
    Go(EDoing::Fights, Why);
    Pushes = 0;
    Thinks(TEXT("No way out  ·  fight"));
    PalmClips::Mark(TEXT("fight"), 14.f);
    return true;
}

// His own view all the time: the bullets go where the picture looks.
void UPalmAuto::Battle(float Dt)
{
    const FPalmAutoWish Wish = Fight.Step(*Hero, *PC, Clock);
    if (Fight.At() == FPalmAutoFight::EStage::Done || Fight.At() == FPalmAutoFight::EStage::Lost)
    {
        LetGo();
        if (Hero->GetEquippedSlot() > 0) Tap(EKeys::Q);
        NoFightUntil = Clock + 60.;
        bBrave = false;
        if (Hero->GetWantedLevel() == 0) return Go(EDoing::Strolls, TEXT("the fight is over"), 8.);
        NoFleeUntil = 0.;
        if (MayFlee() && Net.IsPlace(Hero->GetActorLocation())) return BeginFlee(TEXT("out of the fight"));
        return Go(EDoing::Away, TEXT("out of the fight"));
    }
    Key(EKeys::LeftShift, Wish.bGo && Wish.bRun);
    Key(EKeys::LeftAlt, false);
    Key(EKeys::RightMouseButton, Wish.bAim);
    if (Wish.bFire || !Taps.ContainsByPredicate([](const FTap& Each) { return Each.Key == EKeys::LeftMouseButton; })) Key(EKeys::LeftMouseButton, Wish.bFire);
    Crouch(Wish.bLow);
    if (Wish.bGo) Walk(Wish.To, 40., Dt, !Wish.bLook);
    else { Stick(0., 0.); MovedAt = Clock; Pushes = 0; }
    if (Wish.bLook) Look(Wish.Look, Dt, Wish.Quick);
    if (Wish.Tap.IsValid()) Tap(Wish.Tap);
    if (Pushes >= 2) { Pushes = 0; Fight.Stuck(*Hero, Clock); }
}

// ---- somebody else's car

APalmVehicle* UPalmAuto::ComesBy(const FVector& Kerb) const
{
    const FVector Right(-LaneWay.Y, LaneWay.X, 0.);
    APalmVehicle* Best = nullptr;
    double Least = 4200.;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
    {
        APalmVehicle* const Ride = Each.Get();
        if (!Ride || !Ride->IsInTraffic() || IsPolice(*Ride) || Ride->GetHullExtentOld().X > 330. || FVector::DotProduct(Ride->GetActorForwardVector(), LaneWay) < .9) continue;
        const FVector To = Kerb - Ride->GetActorLocation();
        const double Along = FVector::DotProduct(To, LaneWay);
        if (Along < 1100. || Along >= Least || FMath::Abs(FVector::DotProduct(To, Right)) > 900.) continue;
        Least = Along;
        Best = Ride;
    }
    return Best;
}

// He stands at the kerb and holds a gun at the next car. Whoever drives it leaves it to him (UPalmDrivers).
void UPalmAuto::Rob(float Dt)
{
    const FVector P = Hero->GetActorLocation();
    const auto Turn = [this](int32 To) { Act = To; ActAt = Clock; };
    const auto PutAway = [this]
    {
        Key(EKeys::RightMouseButton, false);
        if (Hero->GetEquippedSlot() > 0) Tap(EKeys::Q);
    };
    APalmVehicle* const Ride = Cast<APalmVehicle>(Target.Get());
    if (Act < 4 && Clock > Began + Lasts) { PutAway(); return Go(EDoing::ToCar, TEXT("no car came by")); }
    switch (Act)
    {
    case 0:
        if (!UPalmFare::Pavement(P, LaneWay, TargetAt)) return Go(EDoing::ToCar, TEXT("no street here"));
        Target = nullptr;
        return Turn(1);
    case 1:         // to the kerb
        if (Walk(TargetAt, 140., Dt)) Turn(2);
        break;
    case 2:         // up the street, until one comes
        Look(FRotator(-6., (-LaneWay).Rotation().Yaw, 0.), Dt, 2.2);
        Target = ComesBy(TargetAt);
        if (Target.IsValid()) { if (Hero->GetEquippedSlot() != 1) Tap(EKeys::One); Turn(3); }
        break;
    case 3:         // at it
    {
        if (!Ride || Ride->IsHidden() || Clock > ActAt + 14. || FVector::DotProduct(TargetAt - Ride->GetActorLocation(), LaneWay) < -500.)
        {
            Key(EKeys::RightMouseButton, false);        // it went by
            return Turn(2);
        }
        FVector Eye;
        FRotator Now;
        PC->GetPlayerViewPoint(Eye, Now);
        Look((Ride->GetActorLocation() + FVector(0., 0., 30.) - Eye).Rotation(), Dt, 5.);
        if (Clock > ActAt + .6) Key(EKeys::RightMouseButton, true);
        if (Ride->IsDeserted()) Turn(4);
        break;
    }
    case 4:         // until they are out of it
        if (Clock < ActAt + 1.7) break;
        PutAway();
        Target = nullptr;
        if (!Ride || Ride->GetDriverCharacter()) return Go(EDoing::ToCar, TEXT("it is gone"));
        Car = Ride;
        Go(EDoing::ToCar, TEXT("they have left it to him"));
        break;
    default: break;
    }
}
