#include "PalmHitMarker.h"
#include "GulfCharacter.h"
#include "PalmController.h"
#include "PalmPed.h"
#include "PalmVehicle.h"
#include "PalmWeaponWheel.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/EngineTypes.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/UnrealType.h"
bool PalmClipLook();

DEFINE_LOG_CATEGORY_STATIC(LogPalmHitMarker, Log, All);

namespace
{

TAutoConsoleVariable<int32> CVarPalmHitMarker(TEXT("palm.HitMarker"), 0,
    TEXT("Hit markers while shooting. 1 = a cross at the middle of the picture for every bullet, rocket or grenade of the player ")
    TEXT("that hurts a person (bigger and red when it drops him) and for a bullet that lands on a car. 0 = the game as it was."),
    ECVF_Default);
TAutoConsoleVariable<float> CVarPalmHitMarkerBlastDelay(TEXT("palm.HitMarker.BlastDelay"), -1.f,
    TEXT("Seconds a rocket's or a grenade's hit marker waits before it shows. Below 0 = BlastDelay of DefaultPalmHitMarker.ini."),
    ECVF_Default);
bool GMarkerStartRead = false;

const TCHAR* MkWord(EPalmHitMarkerKind Kind)
{
    switch (Kind)
    {
    case EPalmHitMarkerKind::Car: return TEXT("car");
    case EPalmHitMarkerKind::Hit: return TEXT("hit");
    case EPalmHitMarkerKind::Down: return TEXT("down");
    default: return TEXT("none");
    }
}

FAutoConsoleCommandWithWorldAndArgs CmdPalmHitMarkerTest(TEXT("palm.HitMarker.Test"),
    TEXT("palm.HitMarker.Test [hit|down|car|blast|blastdown] [metres ahead] [metres to the right] [metres up]: raises the marker without a shot ")
    TEXT("(stills, a first look); with numbers: as a hit made without aiming at that place before him (his capsule's middle is 0 up). Nothing while palm.HitMarker is 0."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        UPalmHitMarker* Marker = World ? World->GetSubsystem<UPalmHitMarker>() : nullptr;
        if (!Marker) return;
        if (!UPalmHitMarker::Enabled())
        {
            UE_LOG(LogPalmHitMarker, Log, TEXT("PALM_HITMARKER test refused: palm.HitMarker is 0"));
            return;
        }
        const FString Word = Args.Num() > 0 ? Args[0].ToLower() : FString(TEXT("hit"));
        const bool bBlast = Word.StartsWith(TEXT("blast"));
        FVector Point = FVector::ZeroVector;
        const FVector* Where = nullptr;
        const APlayerController* PC = World->GetFirstPlayerController();
        const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
        if (Args.Num() > 1 && Pawn)
        {
            const FRotator Yaw(0., PC->GetControlRotation().Yaw, 0.);
            const double Ahead = FCString::Atod(*Args[1]), Aside = Args.Num() > 2 ? FCString::Atod(*Args[2]) : 0., Up = Args.Num() > 3 ? FCString::Atod(*Args[3]) : 0.;
            Point = Pawn->GetActorLocation() + Yaw.Vector() * (Ahead * 100.) + FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y) * (Aside * 100.) + FVector(0., 0., Up * 100.);
            Where = &Point;
        }
        Marker->Raise(Word.EndsWith(TEXT("down")) ? EPalmHitMarkerKind::Down : Word == TEXT("car") ? EPalmHitMarkerKind::Car : EPalmHitMarkerKind::Hit, bBlast, nullptr, Where);
    }));

FAutoConsoleCommand CmdPalmHitMarkerSet(TEXT("palm.HitMarker.Set"),
    TEXT("palm.HitMarker.Set <a name of DefaultPalmHitMarker.ini> <value>: changes that value until the game ends (a colour: R,G,B or R,G,B,A in 0..255). Nothing is saved."),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
    {
        if (Args.Num() < 2) return;
        UPalmHitMarkerSettings* Cfg = GetMutableDefault<UPalmHitMarkerSettings>();
        FProperty* Prop = Cfg->GetClass()->FindPropertyByName(FName(*Args[0]));
        bool bOk = false;
        if (FFloatProperty* AsFloat = CastField<FFloatProperty>(Prop)) { AsFloat->SetPropertyValue_InContainer(Cfg, FCString::Atof(*Args[1])); bOk = true; }
        else if (FIntProperty* AsInt = CastField<FIntProperty>(Prop)) { AsInt->SetPropertyValue_InContainer(Cfg, FCString::Atoi(*Args[1])); bOk = true; }
        else if (FBoolProperty* AsBool = CastField<FBoolProperty>(Prop)) { AsBool->SetPropertyValue_InContainer(Cfg, FCString::Atoi(*Args[1]) != 0); bOk = true; }
        else if (FStructProperty* AsStruct = CastField<FStructProperty>(Prop))
        {
            TArray<FString> Parts;
            Args[1].ParseIntoArray(Parts, TEXT(","));
            if (AsStruct->Struct == TBaseStructure<FColor>::Get() && Parts.Num() >= 3)
            {
                *AsStruct->ContainerPtrToValuePtr<FColor>(Cfg) = FColor(uint8(FMath::Clamp(FCString::Atoi(*Parts[0]), 0, 255)), uint8(FMath::Clamp(FCString::Atoi(*Parts[1]), 0, 255)),
                    uint8(FMath::Clamp(FCString::Atoi(*Parts[2]), 0, 255)), Parts.Num() > 3 ? uint8(FMath::Clamp(FCString::Atoi(*Parts[3]), 0, 255)) : uint8(255));
                bOk = true;
            }
        }
        UE_LOG(LogPalmHitMarker, Log, TEXT("PALM_HITMARKER set %s=%s ok=%d"), *Args[0], *Args[1], bOk ? 1 : 0);
    }));
}

bool UPalmHitMarker::Enabled()
{
    if (!GMarkerStartRead)
    {
        GMarkerStartRead = true;
        int32 Value = GetDefault<UPalmHitMarkerSettings>()->MarkerDefault;
        const bool bLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmHitMarker="), Value);
        CVarPalmHitMarker->Set(Value != 0 ? 1 : 0, bLine ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);
        UE_LOG(LogPalmHitMarker, Log, TEXT("PALM_HITMARKER start value=%d from=%s now=%d"), Value != 0 ? 1 : 0,
            bLine ? TEXT("command-line") : TEXT("config"), CVarPalmHitMarker.GetValueOnGameThread());
    }
    return CVarPalmHitMarker.GetValueOnGameThread() != 0;
}

void UPalmHitMarker::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    const bool bOn = Enabled();

    VariableHandle = CVarPalmHitMarker->OnChangedDelegate().AddUObject(this, &UPalmHitMarker::OnVariable);
    if (bOn) Bind();
}

void UPalmHitMarker::Deinitialize()
{
    Unbind(false);
    CVarPalmHitMarker->OnChangedDelegate().Remove(VariableHandle);
    Super::Deinitialize();
}

void UPalmHitMarker::OnVariable(IConsoleVariable*)
{
    const UWorld* World = GetWorld();
    if (!World || !World->HasBegunPlay()) return;
    if (Enabled()) Bind(); else Unbind(true);
}

void UPalmHitMarker::Bind()
{
    UWorld* World = GetWorld();
    if (bBound || !World) return;
    bBound = true;
    if (!White) White = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
    People = Cars = 0;
    bToldWatch = false;
    BoundAt = World->GetRealTimeSeconds();
    for (TActorIterator<AActor> It(World); It; ++It) Watch(*It);
    SpawnHandle = World->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateUObject(this, &UPalmHitMarker::Watch));
    DrawHandle = AHUD::OnHUDPostRender.AddUObject(this, &UPalmHitMarker::Draw);
    TickHandle = FWorldDelegates::OnWorldPostActorTick.AddUObject(this, &UPalmHitMarker::AfterActors);

    const UPalmHitMarkerSettings& Cfg = *GetDefault<UPalmHitMarkerSettings>();
    UE_LOG(LogPalmHitMarker, Log, TEXT("PALM_HITMARKER state=on people=%d cars=%d texture=%d build=b5 place=%d rim=%.1f body=%.0f/%.0f tight=%.0f near=%.0f maxmove=%.0f down=%d/%d"),
        People, Cars, White ? 1 : 0, Cfg.Place, Cfg.Rim, Cfg.BodyHalf, Cfg.BodyHalfBlast, Cfg.BodyTight, Cfg.BodyNear, Cfg.BodyMaxMove, Cfg.DownShape, Cfg.DownShapeBlast);
}

void UPalmHitMarker::Unbind(bool bActors)
{
    if (!bBound) return;
    bBound = false;
    if (UWorld* World = GetWorld())
    {
        World->RemoveOnActorSpawnedHandler(SpawnHandle);
        if (bActors)
            for (TActorIterator<AActor> It(World); It; ++It)
                if (It->IsA<APalmPed>() || It->IsA<APalmVehicle>())
                {
                    It->OnTakePointDamage.RemoveDynamic(this, &UPalmHitMarker::OnPoint);
                    It->OnTakeRadialDamage.RemoveDynamic(this, &UPalmHitMarker::OnRadial);
                }
    }
    AHUD::OnHUDPostRender.Remove(DrawHandle);
    FWorldDelegates::OnWorldPostActorTick.Remove(TickHandle);
    Pending.Reset();
    Kind = EPalmHitMarkerKind::None;
    Wait = 0.;
    UE_LOG(LogPalmHitMarker, Log, TEXT("PALM_HITMARKER state=off"));
}

void UPalmHitMarker::Watch(AActor* Actor)
{
    if (!Actor) return;
    const bool bPerson = Actor->IsA<APalmPed>();
    if (!bPerson && !Actor->IsA<APalmVehicle>()) return;
    Actor->OnTakePointDamage.AddUniqueDynamic(this, &UPalmHitMarker::OnPoint);
    Actor->OnTakeRadialDamage.AddUniqueDynamic(this, &UPalmHitMarker::OnRadial);
    ++(bPerson ? People : Cars);
}

bool UPalmHitMarker::ByPlayer(const AController* InstigatedBy, const AActor* Causer) const
{
    const UWorld* World = GetWorld();
    const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
    if (!PC) return false;
    if (InstigatedBy == PC) return true;

    const APalmController* Palm = Cast<APalmController>(PC);
    const AGulfCharacter* Hero = Palm ? Palm->GetHero() : nullptr;
    return Hero && Causer && (Causer == Hero || Causer->GetOwner() == Hero);
}

void UPalmHitMarker::OnPoint(AActor* DamagedActor, float Damage, AController* InstigatedBy, FVector HitLocation, UPrimitiveComponent*, FName, FVector,
    const UDamageType*, AActor* DamageCauser)
{
    if (Damage > 0.f && Enabled() && ByPlayer(InstigatedBy, DamageCauser)) Hurt(DamagedActor, false, HitLocation);
}

void UPalmHitMarker::OnRadial(AActor* DamagedActor, float Damage, const UDamageType*, FVector Origin, const FHitResult&, AController* InstigatedBy,
    AActor* DamageCauser)
{
    if (Damage > 0.f && Enabled() && GetDefault<UPalmHitMarkerSettings>()->bBlasts && ByPlayer(InstigatedBy, DamageCauser)) Hurt(DamagedActor, true, Origin);
}

void UPalmHitMarker::Hurt(AActor* Victim, bool bBlast, const FVector& Where)
{

    if (!Victim || Victim->IsHidden()) return;

    const UWorld* World = GetWorld();
    const APalmController* PC = World ? Cast<APalmController>(World->GetFirstPlayerController()) : nullptr;
    const AGulfCharacter* Hero = PC ? PC->GetHero() : nullptr;
    const bool bWorld = !(Hero && Hero->IsAiming());
    if (Cast<APalmPed>(Victim))
    {

        Pending.AddUnique(Victim);
        bPendingBlast = bBlast;
        bPendingWorld = bWorld;
        PendingAt = Where;
        ++Hits;
        Raise(EPalmHitMarkerKind::Hit, bBlast, Victim, bWorld ? &Where : nullptr);
    }
    else if (const APalmVehicle* Car = Cast<APalmVehicle>(Victim))
    {

        if (!bBlast && GetDefault<UPalmHitMarkerSettings>()->bCars && Car->GetVehicleKind() == EPalmVehicleKind::Car)
        {
            ++CarHits;
            Raise(EPalmHitMarkerKind::Car, false, Victim, bWorld ? &Where : nullptr);
        }
    }
}

void UPalmHitMarker::Raise(EPalmHitMarkerKind NewKind, bool bBlast, const AActor* Victim, const FVector* Where)
{
    const UPalmHitMarkerSettings& Cfg = *GetDefault<UPalmHitMarkerSettings>();
    const bool bDownNow = Kind == EPalmHitMarkerKind::Down;
    const bool bHolding = Kind != EPalmHitMarkerKind::None && (Age < (bDownNow ? Cfg.HoldDown : Cfg.HoldHit) || Frames < (bDownNow ? Cfg.FramesDown : Cfg.FramesHit));

    if (!(bHolding && NewKind < Kind))
    {
        const float Asked = CVarPalmHitMarkerBlastDelay.GetValueOnGameThread();

        const bool bSameBurst = bBlast && bBlastShown && Kind != EPalmHitMarkerKind::None && Frames == 0;
        if (!bSameBurst) Wait = bBlast ? FMath::Max(0.f, Asked >= 0.f ? Asked : Cfg.BlastDelay) : 0.;
        if (Kind == EPalmHitMarkerKind::None) Side = 0;
        Kind = NewKind; bBlastShown = bBlast; Age = 0.; Frames = 0;
        bAtWorld = Where != nullptr;
        if (Where) MarkAt = *Where;
    }
    ++Raised;
    UE_LOG(LogPalmHitMarker, Log, TEXT("PALM_HITMARKER frame=%llu kind=%s blast=%d victim=%s shown=%s place=%s"), (unsigned long long)GFrameCounter,
        MkWord(NewKind), bBlast ? 1 : 0, Victim ? *Victim->GetName() : TEXT("test"), MkWord(Kind), Where ? TEXT("hit") : TEXT("middle"));
}

void UPalmHitMarker::Settle()
{
    if (Pending.Num() == 0) return;
    const bool bDown = GetDefault<UPalmHitMarkerSettings>()->bDown;
    for (const TWeakObjectPtr<AActor>& Item : Pending)
    {
        const APalmPed* Ped = Cast<APalmPed>(Item.Get());
        if (Ped && !Ped->IsHidden() && !Ped->IsAvailable() && bDown) { ++Downs; Raise(EPalmHitMarkerKind::Down, bPendingBlast, Ped, bPendingWorld ? &PendingAt : nullptr); }
    }
    Pending.Reset();
}

void UPalmHitMarker::AfterActors(UWorld* World, ELevelTick, float)
{
    if (World != GetWorld()) return;
    Settle();

    if (!bToldWatch && World->GetRealTimeSeconds() - BoundAt >= 20.)
    {
        bToldWatch = true;
        UE_LOG(LogPalmHitMarker, Log, TEXT("PALM_HITMARKER watching people=%d vehicles=%d"), People, Cars);
    }
}

void UPalmHitMarker::Draw(AHUD* HUD, UCanvas*)
{
    const UWorld* World = GetWorld();
    if (!HUD || !World || HUD->GetWorld() != World) return;
    Settle();
    if (Kind == EPalmHitMarkerKind::None) return;
    const UPalmHitMarkerSettings& Cfg = *GetDefault<UPalmHitMarkerSettings>();

    const APalmController* PC = Cast<APalmController>(HUD->GetOwningPlayerController());
    const AGulfCharacter* Hero = PC ? PC->GetHero() : nullptr;

    if (FPalmWeaponWheel::Holds() || (Hero && Hero->IsWeaponWheelOpen())) { Kind = EPalmHitMarkerKind::None; return; }

    if (Wait > 0.) { Wait -= FApp::GetDeltaTime(); return; }

    const bool bDownNow = Kind == EPalmHitMarkerKind::Down;
    const float Hold = bDownNow ? Cfg.HoldDown : Cfg.HoldHit;
    const bool bHold = Age < Hold || Frames < (bDownNow ? Cfg.FramesDown : Cfg.FramesHit);
    const float Past = bHold ? 0.f : float(Age - Hold);
    if (Past >= Cfg.Fade) { Kind = EPalmHitMarkerKind::None; return; }

    if (White && HUD->bShowHUD && PC && PC->GetScreen() == EPalmScreen::Playing && PC->ShowsOverlay() && !PalmClipLook() && Hero && !Hero->IsDead())
    {
        int32 W = 0, H = 0;
        PC->GetViewportSize(W, H);
        if (const ULocalPlayer* const Man = PC->GetLocalPlayer(); Man && Man->Size.X > 0. && Man->Size.Y > 0.) { W = FMath::RoundToInt32(W * Man->Size.X); H = FMath::RoundToInt32(H * Man->Size.Y); }      // the part of the window that is his: with palm.Twin 1 two cameras share it

        const float S = FMath::Clamp(FMath::Min(W / 1400.f, H / 850.f), .55f, 1.55f);
        const float Alpha = 1.f - Past / FMath::Max(.01f, Cfg.Fade);
        const float Pop = FMath::Lerp(Cfg.Pop, 1.f, FMath::Clamp(float(Age) / FMath::Max(.01f, Cfg.PopSeconds), 0.f, 1.f));
        const float K = S * Pop * (bDownNow ? Cfg.DownScale : 1.f);
        const float Length = Cfg.Length * K, Thick = FMath::Max(3.f, Cfg.Thickness * K), Rim = FMath::Max(1.f, Cfg.Rim * S);

        const int32 Shape = bDownNow ? FMath::Clamp(bBlastShown ? Cfg.DownShapeBlast : Cfg.DownShape, 0, 2) : 0;

        const float Radius = bBlastShown && Shape != 1 ? Cfg.BlastRadius * S * Pop : Cfg.Radius * K;
        const bool bDusk = Cfg.bDuskFill && PC->GetLightPhase() == 1;
        const FLinearColor Fill = FLinearColor::FromSRGBColor(bDownNow ? Cfg.DownColor : Kind == EPalmHitMarkerKind::Car ? Cfg.CarColor : bDusk ? Cfg.HitColorDusk : Cfg.HitColor);
        const FLinearColor Edge = FLinearColor::FromSRGBColor(Cfg.RimColor);
        float Cx = W * .5f, Cy = H * .5f;

        const float Reach = (Radius + Length * .5f + Thick * .5f) * (FMath::Max(1.f, Cfg.Pop) / FMath::Max(.01f, Pop)) * (Shape == 2 ? 1.f : .7072f) + Rim;

        const bool bReticle = FPalmWeaponWheel::Enabled() && Hero->GetEquippedSlot() == 6;
        if (Cfg.Place == 1 && bAtWorld && !bReticle)
        {

            FVector2D Seen(0., 0.);
            if (PC->ProjectWorldLocationToScreen(MarkAt, Seen, false))
            {
                Cx = FMath::Clamp(float(Seen.X), W * .5f * (1.f - Cfg.BoxX), W * .5f * (1.f + Cfg.BoxX));
                Cy = FMath::Clamp(float(Seen.Y), H * .5f * (1.f - Cfg.BoxY), H * .5f * (1.f + Cfg.BoxY));
            }
        }
        bool bMoved = false;
        LastHalf = 0.f; LastEye = 0.f;

        if (Cfg.ClearBody >= 0.f && bAtWorld && !bReticle && PC->GetPawn() == Hero && !Hero->IsFirstPerson())
        {

            const UCapsuleComponent* Capsule = Hero->GetCapsuleComponent();
            FVector Eye;
            FRotator Look;
            PC->GetPlayerViewPoint(Eye, Look);
            const FVector Right = FRotationMatrix(Look).GetUnitAxis(EAxis::Y), Mid = Hero->GetActorLocation();
            const float Wide = bBlastShown ? Cfg.BodyHalfBlast : Cfg.BodyHalf;
            float Half = Wide > 0.f ? Wide : Capsule->GetScaledCapsuleRadius();
            const float Tall = Capsule->GetScaledCapsuleHalfHeight();

            LastEye = float(FVector::Dist(Eye, Mid));
            if (Cfg.BodyTight > 0.f && Cfg.BodyNear > 0.f && Half > Cfg.BodyTight)
                Half = Cfg.BodyTight + (Half - Cfg.BodyTight) * FMath::Clamp(LastEye / Cfg.BodyNear, 0.f, 1.f);
            LastHalf = Half;
            float X0 = 0.f, X1 = 0.f, Y0 = 0.f, Y1 = 0.f;
            bool bSeen = true;
            for (int32 I = 0; I < 4 && bSeen; ++I)
            {
                FVector2D Corner(0., 0.);
                bSeen = PC->ProjectWorldLocationToScreen(Mid + Right * ((I & 1) ? Half : -Half) + FVector(0., 0., (I & 2) ? Tall : -Tall), Corner, false);
                const float X = float(Corner.X), Y = float(Corner.Y);
                if (I == 0) { X0 = X1 = X; Y0 = Y1 = Y; }
                else { X0 = FMath::Min(X0, X); X1 = FMath::Max(X1, X); Y0 = FMath::Min(Y0, Y); Y1 = FMath::Max(Y1, Y); }
            }
            const float Pad = Reach + Cfg.ClearBody * S;
            if (bSeen && Side != 2 && Cx > X0 - Pad && Cx < X1 + Pad && Cy > Y0 - Pad && Cy < Y1 + Pad)
            {
                const bool bFirst = Side == 0;
                if (bFirst) Side = Cx >= (X0 + X1) * .5f ? 1 : -1;
                const float To = Side > 0 ? X1 + Pad : X0 - Pad;

                if (Cfg.BodyMaxMove > 0.f && FMath::Abs(To - Cx) > Cfg.BodyMaxMove * S * (bFirst ? 1.f : 1.5f)) Side = 2;
                else { Cx = To; bMoved = true; }
            }
        }
        Cx = FMath::RoundToFloat(FMath::Clamp(Cx, Reach + 4.f, FMath::Max(Reach + 4.f, W - Reach - 4.f)));
        Cy = FMath::RoundToFloat(FMath::Clamp(Cy, Reach + 4.f, FMath::Max(Reach + 4.f, H - Reach - 4.f)));
        LastX = int32(Cx); LastY = int32(Cy);
        if (bMoved) ++Moved;

        const float Outer = Radius + Length * .5f, Inner = FMath::Clamp(Cfg.DownInner * S, 0.f, FMath::Max(0.f, Outer - Thick));
        const float LongLength = Shape == 1 ? Outer - Inner : Length, LongRadius = Shape == 1 ? (Outer + Inner) * .5f : Radius;
        const int32 Bars = Shape == 2 ? 8 : 4;
        for (int32 Pass = 0; Pass < 2; ++Pass)
            for (int32 I = 0; I < Bars; ++I)
            {

                const float Deg = I < 4 ? 45.f + 90.f * I : 90.f * (I - 4), Rad = FMath::DegreesToRadians(Deg), Grow = Pass == 0 ? Rim : 0.f;
                const float Far = I < 4 ? LongRadius : Radius, Long = I < 4 ? LongLength : Length;
                const float X = Cx + FMath::Cos(Rad) * Far, Y = Cy + FMath::Sin(Rad) * Far;
                FLinearColor Color = Pass == 0 ? Edge : Fill;
                Color.A *= Alpha;

                HUD->DrawTexture(White, X - Long * .5f - Grow, Y - Thick * .5f - Grow, Long + 2.f * Grow, Thick + 2.f * Grow,
                    0.f, 0.f, 1.f, 1.f, Color, BLEND_Translucent, 1.f, false, Deg, FVector2D(.5f, .5f));
            }
        ++Drawn;
    }

    Age += FApp::GetDeltaTime();
    ++Frames;
}

FString UPalmHitMarker::GetStateLine() const
{
    return FString::Printf(TEXT("on=%d bound=%d people=%d cars=%d kind=%d blast=%d age=%.3f frames=%d raised=%d drawn=%d hits=%d downs=%d carhits=%d wait=%.3f place=%d world=%d at=%d,%d moved=%d side=%d half=%.1f eye=%.0f shape=%d/%d"),
        Enabled() ? 1 : 0, bBound ? 1 : 0, People, Cars, int32(Kind), bBlastShown ? 1 : 0, Age, Frames, Raised, Drawn, Hits, Downs, CarHits, FMath::Max(0., Wait),
        GetDefault<UPalmHitMarkerSettings>()->Place, bAtWorld ? 1 : 0, LastX, LastY, Moved, Side, LastHalf, LastEye,
        GetDefault<UPalmHitMarkerSettings>()->DownShape, GetDefault<UPalmHitMarkerSettings>()->DownShapeBlast);
}

FString UPalmHitMarker::StateLine(const UObject* WorldContext)
{
    const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
    const UPalmHitMarker* Marker = World ? World->GetSubsystem<UPalmHitMarker>() : nullptr;
    return Marker ? Marker->GetStateLine() : FString(TEXT("none"));
}
