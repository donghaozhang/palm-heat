#include "PalmController.h"
#include "InputKeyEventArgs.h"
#include "GulfCharacter.h"
#include "PalmArmory.h"
#include "PalmCoastMission.h"
#include "PalmMap.h"

#include "PalmMapBeachMM.h"

#include "PalmMotion.h"
#include "PalmRoster.h"
#include "PalmAuto.h"
#include "PalmClips.h"
#include "PalmDirector.h"
#include "PalmSettings.h"
#include "PalmSound.h"
#include "PalmGroundFinish.h"
#include "PalmImpactFeedback.h"
#include "PalmVehicle.h"
#include "PalmWeaponWheel.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/InputComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/PointLight.h"
#include "Components/PointLightComponent.h"
#include "Sound/SoundWave.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Sound/SoundBase.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/IConsoleManager.h"

namespace
{
const float Crossings[] = {-192,-150,0,150,192};
const TCHAR* CrossNames[] = {TEXT("SOUTH POINTE DRIVE"),TEXT("3RD STREET"),TEXT("PALM STREET"),TEXT("PIER AVENUE"),TEXT("INLET BOULEVARD")};

/** An automatic run and a film play behind other windows from start to end, and some people want that too. */
bool PlaysUnattended()
{
    static const bool bAsked = []
    {
        const TCHAR* Line = FCommandLine::Get();
        FString Script;
        int32 Film = 0;
        FParse::Value(Line, TEXT("PalmClipHud="), Film);
        return Film > 0 || FParse::Param(Line, TEXT("PalmKeepRunning")) || FParse::Param(Line, TEXT("AgentMode")) ||
            FParse::Value(Line, TEXT("PalmPlaytest="), Script);
    }();
    return bAsked;
}
}

bool PalmTesterKey(const FInputKeyEventArgs& Params, const APawn* Pawn)
{
    static const bool bTesting = FParse::Param(FCommandLine::Get(), TEXT("PalmDevKeys"));
    // The walk, the houses, the clothes, the cameras. A key that is held down repeats itself and must not get past either.
    static const TSet<FKey> Keys = {EKeys::B, EKeys::O, EKeys::U, EKeys::J, EKeys::Seven, EKeys::Eight, EKeys::Nine, EKeys::Zero,
        EKeys::Hyphen, EKeys::Equals};
    if (bTesting || Params.Event == IE_Released) return false;
    // These physical keys are also watched by old art preview tools.
    // Keep them out of raw player input. Route just the press to stock
    // selection when on foot, leaving -PalmDevKeys and driving alone.
    if (Pawn && Keys.Contains(Params.Key) && Params.Event == IE_Pressed)
        if (auto* PC=Cast<APalmController>(Pawn->GetController()); PC && PC->GetScreen()==EPalmScreen::Playing)
            if (auto* Hero=PC->GetHero(); Hero && Hero==Pawn) Hero->UseAnnexKey(Params.Key);
    return Keys.Contains(Params.Key) || (Params.Key == EKeys::H && !Cast<APalmVehicle>(Pawn));      // in a car H is the horn
}

void APalmController::SetupInputComponent()
{
    Super::SetupInputComponent();
    auto Bind = [this](const FKey Key, void(APalmController::*Method)())
    {
        auto& Binding = InputComponent->BindKey(Key, IE_Pressed, this, Method);
        Binding.bExecuteWhenPaused = true;
        Binding.bConsumeInput = false;
    };
    Bind(EKeys::Enter, &APalmController::StartPlay);
    Bind(EKeys::Escape, &APalmController::TogglePause);
    Bind(EKeys::P, &APalmController::TogglePause);
    Bind(EKeys::M, &APalmController::ToggleMap);
    Bind(EKeys::L, &APalmController::NextLight);
    Bind(EKeys::F5, &APalmController::NextLight);
    Bind(EKeys::F1, &APalmController::ToggleOverlay);
    Bind(EKeys::F9, &APalmController::KeepFilm);
    Bind(EKeys::F8, &APalmController::ToggleAuto);
    Bind(EKeys::Home, &APalmController::CenterView);
    Bind(EKeys::K, &APalmController::NextMotionPlan);
    Bind(EKeys::H, &APalmController::ToggleMotionLeads);
    Bind(EKeys::B, &APalmController::ToggleBoardWalk);

    FInputKeyBinding Ground(FInputChord(EKeys::O), IE_Pressed);
    Ground.bExecuteWhenPaused = true;
    Ground.bConsumeInput = false;
    Ground.KeyDelegate.GetDelegateForManualSet().BindWeakLambda(this, [this]() { FPalmGroundFinish::KeyPressed(this); });
    InputComponent->KeyBindings.Emplace(MoveTemp(Ground));
    Bind(EKeys::Up, &APalmController::MenuUp);
    Bind(EKeys::Down, &APalmController::MenuDown);
    Bind(EKeys::Left, &APalmController::MenuLeft);
    Bind(EKeys::Right, &APalmController::MenuRight);
    Bind(EKeys::LeftMouseButton, &APalmController::MenuClick);
}

void APalmController::BeginPlay()
{
    Super::BeginPlay();
    if (!IsLocalController()) return;
    // What the engine has to say about its settings is for who works on the game, not for who plays it.
    if (FString Script; !GIsEditor && !FParse::Value(FCommandLine::Get(), TEXT("-PalmPlaytest="), Script)) GAreScreenMessagesEnabled = false;
    for(TObjectPtr<UAudioComponent>* Channel : {&Ambience,&AmbienceBefore,&Air,&AirBefore})
    {
        *Channel=NewObject<UAudioComponent>(this);
        (*Channel)->bAutoActivate=false;
        (*Channel)->bAllowSpatialization=false;
        (*Channel)->RegisterComponent();
    }
    PalmSettings::Begin(*this);
    ApplyLight();
    FPalmWeaponWheel::Enabled();
    const bool bStartInWorld = FParse::Param(FCommandLine::Get(),TEXT("PalmPlay"));
    if (FParse::Param(FCommandLine::Get(), TEXT("PalmPursuitStart"))
        && !FParse::Param(FCommandLine::Get(), TEXT("PalmMantisStart")))
        CoastRun = MakeShared<FPalmCoastMission>();
    SetScreen(bStartInWorld ? EPalmScreen::Playing : EPalmScreen::Title);
}

AGulfCharacter* APalmController::GetHero() const
{
    if (auto* Hero=Cast<AGulfCharacter>(GetPawn())) return Hero;
    if (auto* Car=Cast<APalmVehicle>(GetPawn())) return Cast<AGulfCharacter>(Car->GetDriverCharacter());
    return nullptr;
}
// An officer right behind the car takes the whole picture: this view does without anybody who stands before the lens. In first person he may,
void APalmController::UpdateHiddenComponents(const FVector& ViewLocation, TSet<FPrimitiveComponentId>& HiddenComponents)
{
    const AGulfCharacter* const Hero = GetHero();
    if (!Hero || FVector::DistSquared(ViewLocation, Hero->GetActorLocation()) < FMath::Square(190.)) return;
    if (const APalmVehicle* const Car = Cast<APalmVehicle>(GetPawn()); Car && GetViewTarget() == Car)       // nor in the views from its bonnet and its tail
    {
        const FVector At = Car->GetActorTransform().InverseTransformPosition(ViewLocation), Half = Car->GetHullExtentOld();
        if (FMath::Abs(At.X) < Half.X + 90. && FMath::Abs(At.Y) < Half.Y) return;
    }
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
    {
        const ACharacter* const Person = Each.Get();
        if (!Person || Person == Hero || Person->IsHidden()) continue;
        const FVector Away = ViewLocation - Person->GetActorLocation();
        if (Away.SizeSquared2D() > FMath::Square(130.) || FMath::Abs(Away.Z) > Person->GetSimpleCollisionHalfHeight() + 25.) continue;
        Person->ForEachComponent<UPrimitiveComponent>(true, [&HiddenComponents](const UPrimitiveComponent* Part) { if (Part->IsRegistered()) HiddenComponents.Add(Part->GetPrimitiveSceneId()); });
    }
}
void APalmController::SetScreen(EPalmScreen Next)
{

    if (Next==EPalmScreen::Map && !PalmMap::Of(GetWorld()).bIslandMaps && !PalmMapBeachMM::On(this)) return;

    if (Screen==EPalmScreen::Playing && Next!=EPalmScreen::Playing) ReleasePad();
    if (Next!=EPalmScreen::Playing) if (AGulfCharacter* Hero=GetHero())
    {
        FPalmArmory::Leave(*Hero, false);
        Hero->CloseWeaponWheel(TEXT("screen"));
    }
    Screen=Next;
    ScreenAt=FPlatformTime::Seconds();
    if (Next==EPalmScreen::Playing) PalmClips::Begin();
    MenuRow=0;
    bOnBack=false;
    QuitAskedAt=-100.;
    const bool Freeze=Next!=EPalmScreen::Playing || UPalmMapStage::NightHoldsPause(this);
    if (Freeze != IsPaused()) SetPause(Freeze);
    const bool bMenu=Next==EPalmScreen::Pause || Next==EPalmScreen::Controls || Next==EPalmScreen::Settings;
    const bool bNavigate=Next==EPalmScreen::Map && PalmMapBeachMM::On(this);
    bShowMouseCursor=bMenu || bNavigate;
    if (Freeze && Ambience) Ambience->Stop();
    if (bShowMouseCursor) SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
    else SetInputMode(FInputModeGameOnly());
    if (bNavigate) OpenNavigator();
}

int32 APalmController::MenuRows(EPalmScreen Page)
{
    return Page==EPalmScreen::Pause ? 5 : Page==EPalmScreen::Settings ? PalmSettings::Rows : 0;
}
/** What the mouse points at: a row, or MenuRows() for the last line of the page, or nothing (-1). Side is which way a click turns a setting. */
int32 APalmController::RowUnderMouse(int32& Side) const
{
    int32 W=0, H=0;
    float X=0.f, Y=0.f;
    GetViewportSize(W,H);
    if (!H || !GetMousePosition(X,Y)) return INDEX_NONE;
    const float S=MenuScale(W,H), Left=W*.13f, Last=H*.84f;
    Side=X>Left+(MenuValue-110)*S && X<Left+MenuValue*S ? -1 : 1;
    if (X<Left-30*S || X>Left+MenuWidth*S) return INDEX_NONE;
    if (Y>Last-12*S && Y<Last+40*S) return MenuRows(Screen);
    const int32 Row=FMath::FloorToInt32((Y-MenuRowY(Screen,0,H,S)+10*S)/(MenuRowStep(Screen)*S));
    return Row>=0 && Row<MenuRows(Screen) ? Row : INDEX_NONE;
}
void APalmController::MenuClick()
{
    if (Screen!=EPalmScreen::Pause && Screen!=EPalmScreen::Controls && Screen!=EPalmScreen::Settings) return;
    int32 Side=1;
    const int32 Row=RowUnderMouse(Side);
    if (Row==INDEX_NONE) return;
    if (Row==MenuRows(Screen)) { if (Screen!=EPalmScreen::Pause) SetScreen(EPalmScreen::Pause); return; }
    if (MenuRow!=Row) MoveRow(Row-MenuRow);
    if (Screen==EPalmScreen::Pause) StartPlay();
    else AdjustSetting(Side);
}
void APalmController::StartPlay()
{
    if(Screen==EPalmScreen::Pause) {
        const EPalmScreen Pages[]={EPalmScreen::Playing,EPalmScreen::Controls,EPalmScreen::Settings};
        if (MenuRow<UE_ARRAY_COUNT(Pages)) { SetScreen(Pages[MenuRow]); return; }
        if (MenuRow==UE_ARRAY_COUNT(Pages)) return ToggleAuto();
        const double Since=FPlatformTime::Seconds()-QuitAskedAt;
        if (!AsksToQuit()) QuitAskedAt=FPlatformTime::Seconds();
        else if (Since>.3) {        // a double click is one wish, not two
            UE_LOG(LogTemp, Display, TEXT("PALM_MENU quit"));
            UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
        }
    } else if(Screen==EPalmScreen::Controls || Screen==EPalmScreen::Settings) SetScreen(EPalmScreen::Pause);
    else if(Screen!=EPalmScreen::Playing) SetScreen(EPalmScreen::Playing);
}
void APalmController::KeepFilm() { PalmClips::Keep(); }
void APalmController::ToggleAuto()
{
    UPalmAuto* const Auto=UPalmAuto::Of(GetWorld());
    if (!Auto) return;
    Auto->Set(!Auto->IsOn(), TEXT("the player wants it"));
    if (Screen!=EPalmScreen::Playing) SetScreen(EPalmScreen::Playing);
}
void APalmController::NoteKey(const FKey& Key)
{
    UPalmAuto* const Auto=Screen==EPalmScreen::Playing ? UPalmAuto::Of(GetWorld()) : nullptr;
    if (Auto) Auto->Touched(Key);
}
void APalmController::TogglePause()
{
    const bool OpenMenu=Screen==EPalmScreen::Playing || Screen==EPalmScreen::Controls || Screen==EPalmScreen::Settings;
    SetScreen(OpenMenu?EPalmScreen::Pause:EPalmScreen::Playing);
}
void APalmController::MenuUp() { MoveRow(-1); }
void APalmController::MenuDown() { MoveRow(1); }
void APalmController::MoveRow(int32 Step)
{
    const int32 Rows=MenuRows(Screen);
    if (!Rows) return;
    MenuRow=(MenuRow+Step+Rows)%Rows;
    bOnBack=false;
    QuitAskedAt=-100.;
}
void APalmController::MenuLeft() { AdjustSetting(-1); }
void APalmController::MenuRight() { AdjustSetting(1); }
void APalmController::ToggleOverlay() { if(Screen==EPalmScreen::Playing) bOverlay=!bOverlay; }

void APalmController::NextMotionPlan()
{
    if (Screen!=EPalmScreen::Playing) return;
    if (UPalmDirector::Switch(*this) || !FParse::Param(FCommandLine::Get(),TEXT("PalmDevKeys"))) return;
    const FString Label=UPalmMotionLibrary::CyclePlan();
    AGulfCharacter* Hero=GetHero();
    if (Hero && !Label.IsEmpty()) Hero->Feedback(Label,4.f);
}

void APalmController::ToggleMotionLeads()
{
    if (Screen!=EPalmScreen::Playing) return;
    AGulfCharacter* Hero=Cast<AGulfCharacter>(GetPawn());

    if (!Hero || !Hero->InputEnabled()) return;
    Hero->Feedback(UPalmMotionLibrary::ToggleLeads(),4.f);
}

void APalmController::ToggleBoardWalk()
{
    if (Screen!=EPalmScreen::Playing) return;
    AGulfCharacter* Hero=Cast<AGulfCharacter>(GetPawn());
    if (!Hero || !Hero->InputEnabled() || Hero->IsBoardWalking()) return;
    IConsoleVariable* Switch=IConsoleManager::Get().FindConsoleVariable(TEXT("palm.BoardWalk"));
    if (!Switch) return;

    Switch->Set(APalmVehicle::IsBoardWalkEnabled() ? 0 : 1, ECVF_SetByConsole);
    Hero->Feedback(APalmVehicle::IsBoardWalkEnabled() ? TEXT("Boarding: walks to the door") : TEXT("Boarding: classic"),4.f);
}
void APalmController::CenterView()
{
    if (GetPawn() && Screen==EPalmScreen::Playing)
        SetControlRotation(FRotator(-8.f,GetPawn()->GetActorRotation().Yaw,0.f));
}
void APalmController::AdjustSetting(int32 Direction)
{
    if (Screen==EPalmScreen::Settings) PalmSettings::Step(MenuRow,Direction,*this);
}
void APalmController::StepLight(int32 Direction)
{
    if (PalmMap::Of(GetWorld()).NightLevel) { UPalmMapStage::ToggleNight(this); return; }
    LightPhase=(LightPhase+3+Direction)%3;
    ApplyLight();
}
void APalmController::ToggleMap() { if (Screen==EPalmScreen::Map || Screen==EPalmScreen::Playing) SetScreen(Screen==EPalmScreen::Map?EPalmScreen::Playing:EPalmScreen::Map); }
void APalmController::NextLight()
{

    if (Screen==EPalmScreen::Playing) StepLight(1);
}
void APalmController::ApplyLight()
{
    SceneLighting.Select(GetWorld(), LightPhase);
}

float APalmController::Coast(float N)
{
    float W = 130 + 6.5f*FMath::Sin((N+40)/61) + 2.2f*FMath::Sin((N-15)/23) + .9f*FMath::Sin(N/9.5f+.7f) +
        7*FMath::Exp(-FMath::Square(N-150.f)/(2*34*34));
    const float T=FMath::Clamp(1-(240-FMath::Abs(N))/38.f,0.f,1.f);
    return W-38*(1-FMath::Sqrt(1-T*T));
}
FString APalmController::District() const
{

    if(GetPawn() && PalmMapBeachMM::On(this)) return PalmMapBeachMM::SoundDistrict(GetPawn()->GetActorLocation());

    if(!GetPawn() || !PalmMap::Of(GetWorld()).bIslandMaps) return {};
    const FVector Pos=GetPawn()->GetActorLocation()/100;
    const float E=Pos.Y,N=Pos.X;
    if((E>45 && FMath::Abs(N-150)<7) || (E>=205 && E<=250 && N>=128 && N<=172)) return TEXT("SUNSET PIER");
    if(E < -176.5) return N>190 && E > -242 ? TEXT("MARINA") : TEXT("BISCAYNE BAY");
    if(E>Coast(N)-2 || FMath::Abs(N)>242) return TEXT("ATLANTIC OCEAN");
    if(N < -199) return TEXT("SOUTH POINTE PARK");
    if(N > 199) return TEXT("MARINA");
    if(E>45) return TEXT("SOUTH BEACH");
    if(E>9) return TEXT("PALM PARK");
    if(E>-47) return TEXT("OCEAN DRIVE");
    if(E>-52) return TEXT("BACK ALLEY");
    if(E>-150) return TEXT("COLLINS AVENUE");
    return TEXT("BAYSIDE");
}
FString APalmController::Street() const
{
    if(!GetPawn()) return {};

    if(PalmMapBeachMM::On(this)) return PalmMapBeachMM::Street(GetPawn()->GetActorLocation());

    const FVector P=GetPawn()->GetActorLocation()/100;
    if(P.Y<10 && P.Y>-176) for(int32 I=0; I<5;++I) if(FMath::Abs(P.X-Crossings[I])<9) return CrossNames[I];
    if(FMath::Abs(P.X)<200){
        if(FMath::Abs(P.Y)<11) return TEXT("OCEAN DRIVE");
        if(FMath::Abs(P.Y+101)<11) return TEXT("COLLINS AVENUE");
        if(FMath::Abs(P.Y+160)<11) return TEXT("BAY ROAD");
    }
    return {};
}

USoundBase* APalmController::Sound(FName Name)
{
    if(Name.IsNone()) return nullptr;
    if(auto* Item=Sounds.Find(Name)) return *Item;
    FString Id=Name.ToString();
    USoundBase* Asset=LoadObject<USoundBase>(nullptr,*(TEXT("/Game/PalmHeat/Audio/")+Id+TEXT(".")+Id));
    if(auto* Wave=Cast<USoundWave>(Asset)) Wave->bLooping=true;         // cut to loop, but not marked so
    Sounds.Add(Name,Asset);
    return Asset;
}
/** What a step sounds like where he stands. */
static const TCHAR* StepSound(const ACharacter& Hero)
{
    const FVector Feet=Hero.GetActorLocation()-FVector(0,0,Hero.GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    if(Feet.Z<-506. && PalmMap::Of(Hero.GetWorld()).bBeachSea) return TEXT("footstep_water");
    FHitResult Floor;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmStep),true,&Hero);        // the triangle he stands on tells the material
    Params.bReturnFaceIndex=true;
    if(!Hero.GetWorld()->LineTraceSingleByObjectType(Floor,Feet+FVector(0,0,30),Feet-FVector(0,0,60),FCollisionObjectQueryParams(ECC_WorldStatic),Params)) return TEXT("footstep_concrete");
    switch(UPalmImpactFeedback::GroundOf(Floor))
    {
    case EPalmGround::Asphalt: return TEXT("footstep_asphalt");
    case EPalmGround::Sand: return TEXT("footstep_sand");
    case EPalmGround::Grass: return TEXT("footstep_grass");
    case EPalmGround::Wood: return TEXT("footstep_wood");
    case EPalmGround::Metal: return TEXT("footstep_metal");
    case EPalmGround::Water: return TEXT("footstep_water");
    default: return TEXT("footstep_concrete");
    }
}
void APalmController::SetLoop(TObjectPtr<UAudioComponent>& Channel,TObjectPtr<UAudioComponent>& Before,FName& Previous,FName Desired,float Volume)
{
    if(!Channel || !Before) return;
    if(Previous!=Desired && !Before->IsPlaying())       // one change at a time, or it flutters along the border of two places
    {
        Swap(Channel,Before);
        Before->FadeOut(1.5f,0.f);
        Channel->SetSound(Sound(Desired));
        Previous=Desired;
    }
    Channel->SetVolumeMultiplier(Volume*PalmSettings::Ambience());
    if(Channel->Sound && !Channel->IsPlaying()) Channel->FadeIn(1.5f);
}
void APalmController::PlayerTick(float DeltaTime)
{
    TickPad(DeltaTime);
    Super::PlayerTick(DeltaTime);

    if (AGulfCharacter* Hero=GetHero()) Hero->TickWeaponWheel(); else FPalmWeaponWheel::Guard(GetWorld(), false);
    SceneLighting.Tick(GetWorld(), DeltaTime);
    if(Screen!=EPalmScreen::Playing || !GetPawn()) return;

    // Only somebody who was here can leave: a game that starts in the background goes on. Nor does the black curtain stop, because the
    // city is made ready under it.
    const bool bFocus = FApp::HasFocus();
    bHadFocus |= bFocus;
    if (bHadFocus && !bFocus && !PlaysUnattended() && UPalmMapStage::Cover(this) <= 0.f)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_AWAY paused: another program is in front"));
        SetScreen(EPalmScreen::Pause);
        return;
    }
    if (CoastRun && !IsPaused() && (CoastRun->Ready() || UPalmMapStage::Cover(this)<=0.f))
        CoastRun->Tick(*this,DeltaTime);
    AudioClock+=DeltaTime;
    if(AudioClock>=0.16f){UpdateAudio(AudioClock);AudioClock=0;}
}

void APalmController::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    PalmSettings::Watch(*this);
    if (Screen==EPalmScreen::Map || (Trip && !IsPaused()))
        TickNavigation(IsPaused() ? FMath::Clamp(float(FApp::GetDeltaTime()),0.f,.08f) : DeltaSeconds);
    if (Screen==EPalmScreen::Map) return;
    if (!IsPaused()) return;
    if (AGulfCharacter* Hero=GetHero()) Hero->TickWeaponWheel(); else FPalmWeaponWheel::Guard(GetWorld(), false);

    // The row follows the mouse only while it moves, so that a mouse that lies still does not take the row from the arrow keys.
    float X=0.f, Y=0.f;
    if (!bShowMouseCursor || !GetMousePosition(X,Y) || MouseWas.Equals(FVector2D(X,Y),.5)) return;
    MouseWas=FVector2D(X,Y);
    int32 Side=1;
    const int32 Row=RowUnderMouse(Side);
    bOnBack=Row==MenuRows(Screen) && Screen!=EPalmScreen::Pause;
    if (Row>=0 && Row<MenuRows(Screen) && Row!=MenuRow) MoveRow(Row-MenuRow);
}
void APalmController::UpdateAudio(float Seconds)
{
    const FString Zone=District();

    const FName Ambient = Zone.IsEmpty() ? FName(NAME_None) : Zone==TEXT("SOUTH BEACH") || Zone==TEXT("ATLANTIC OCEAN") ? TEXT("amb_ocean_waves") :
        Zone==TEXT("SUNSET PIER") ? TEXT("amb_pier_fair") : Zone==TEXT("MARINA") || Zone==TEXT("BISCAYNE BAY") ? TEXT("amb_marina") :
        Zone==TEXT("PALM PARK") || Zone==TEXT("SOUTH POINTE PARK") ? TEXT("amb_park") :
        Zone==TEXT("BACK ALLEY") ? TEXT("amb_alley_hum") : TEXT("amb_city_traffic");
    APalmVehicle* Vehicle=Cast<APalmVehicle>(GetPawn());
    SetLoop(Ambience,AmbienceBefore,AmbientName,Ambient,Vehicle ? .18f : .37f);
    // By night neither people nor gulls are at the water.
    const bool bWater=Zone==TEXT("ATLANTIC OCEAN") || Zone==TEXT("SUNSET PIER") || Zone==TEXT("MARINA") || Zone==TEXT("BISCAYNE BAY");
    const FName Over = Zone.IsEmpty() || Zone==TEXT("BACK ALLEY") ? FName(NAME_None) : LightPhase==2 ? TEXT("amb_palm_wind") :
        Zone==TEXT("SOUTH BEACH") ? TEXT("amb_beach_crowd") : bWater ? TEXT("amb_seagulls") : TEXT("amb_palm_wind");
    SetLoop(Air,AirBefore,AirName,Over,Vehicle ? .08f : .17f);
    if(auto* Hero=Cast<AGulfCharacter>(GetPawn()); Hero && Hero->GetCharacterMovement()->IsMovingOnGround()){
        const float Speed=Hero->GetVelocity().Size2D(); WalkClock+=Speed*Seconds;
        if(Speed>35 && WalkClock>155) {
            WalkClock=0;
            UPalmSound::Play(this,StepSound(*Hero),Hero->GetActorLocation(),.28f);
        }
    }
}

#include "PalmNavigation.inl"
#include "PalmPad.inl"
