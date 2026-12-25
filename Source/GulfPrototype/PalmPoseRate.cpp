#include "PalmPoseRate.h"

#include "PalmCityState.h"
#include "PalmPed.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "SkeletalRenderPublic.h"
#include "UnrealClient.h"

namespace
{
TAutoConsoleVariable<int32> CVarPose(TEXT("palm.Pose"), 1, TEXT("1 = people get new poses as often as one can see it: by the camera, the distance and what they do. 0 = by the distance to the player only, as before."));
TAutoConsoleVariable<float> CVarPoseNear(TEXT("palm.Pose.Near"), 15.f, TEXT("Metres within which everybody in the picture moves in every frame. The other distances go with it."));
TAutoConsoleVariable<float> CVarPoseAway(TEXT("palm.Pose.Away"), 5.f, TEXT("Poses a second for people who are not in the picture."));
TAutoConsoleVariable<float> CVarPoseCoarse(TEXT("palm.Pose.Coarse"), 12.f, TEXT("Metres from which on people wear a model one step coarser than their size in the picture asks for. 0 = nobody does."));

constexpr float Rest = 1.f;             // seconds he would wait if nobody called him: we always do, long before
constexpr double Body = 130.;           // about him, with an umbrella

struct FMan
{
    TWeakObjectPtr<APalmPed> Ped;
    TWeakObjectPtr<USkeletalMeshComponent> Worn;
    double NotedAt = 0.;                // by the clock of the world
    double PosedAt = 0.;                // by the real one
    double ShownAt = 0.;                // when he came into the picture, by the clock of the world
    float Dist = 0.f;                   // to the player
    int32 Every = 0;                    // frames from pose to pose; 0: not in our hands
    uint32 Slot = 0;                    // his turn among those who are due as often as he
    bool bSits = false, bStirs = false, bBusy = false;
    bool bNear = false;                 // in the picture, or about to be
    bool bShown = false;                // in the picture itself
    bool bBehind = false;               // though something stands before him: nothing of him has been drawn for a while. Whoever the traced reflections show, to 38 metres or so, always counts as drawn
    bool bHeld = false;                 // his clothes wait for him
    bool bCoarse = false;               // and are of a simpler cut
};

struct FEye
{
    FVector At = FVector::ZeroVector, Fwd = FVector::ForwardVector, Right = FVector::RightVector, Up = FVector::UpVector;
    double Half = .7, Aspect = 16. / 9.;

    bool Sees(const FVector& P, double Margin) const
    {
        const double H = FMath::Min(Half + Margin, 1.48), V = FMath::Min(FMath::Atan(FMath::Tan(Half) / Aspect) + Margin, 1.48);
        const FVector To = P - At;
        const double Ahead = FVector::DotProduct(To, Fwd);
        // The distance to each side of the picture, against the size of a man.
        return Ahead > -Body && FMath::Abs(FVector::DotProduct(To, Right)) * FMath::Cos(H) - Ahead * FMath::Sin(H) < Body
            && FMath::Abs(FVector::DotProduct(To, Up)) * FMath::Cos(V) - Ahead * FMath::Sin(V) < Body;
    }
};

struct FTally { int32 Frames = 0, Posed = 0, Woken = 0; double Seconds = 0., Cpu = 0.; };

struct FStreet
{
    TWeakObjectPtr<UWorld> World;
    TArray<FMan> Men;
    FEye Eye;
    bool bEye = false;
    uint32 Frame = 0, Slots = 0;
    double Smooth = 1. / 60., Beat = 1. / 60.;      // seconds a frame takes
    double Turn = 0.;                               // radians the camera turns in a frame, of late
    FVector Drift = FVector::ZeroVector;            // and how far it goes
    FTally Now, Last;                               // the second that runs, and the one before
    double LateMost = 0.;                           // milliseconds since the last pose of one who came into the picture, the worst since the last line
    int32 Cuts = 0;
    int32 Seen = 0, Behind = 0, Whole = 0;
    double SayAt = 0.;
};
FStreet Street;
FDelegateHandle Handle;

float AsBefore(float Dist, bool bSits)
{
    float Interval = 0.f;
    if (Dist > 17000.f) Interval = .22f;
    else if (Dist > 9000.f) Interval = 1.f / 15.f;
    else if (Dist > 4200.f) Interval = 1.f / 30.f;
    if (bSits) Interval = FMath::Max(Interval, Dist > 6000.f ? .2f : Dist > 2500.f ? 1.f / 15.f : 0.f);        // who sits hardly moves
    return Interval;
}

/** His clothes follow him by themselves whenever he gets a pose. Left to tick, they would hand the same bones to the renderer in every frame. */
void Hold(FMan& Man, bool bHold)
{
    USkeletalMeshComponent* const Worn = Man.Worn.Get();
    const APalmPed* const Ped = Man.Ped.Get();
    if (!Worn || !Ped) { Man.bHeld = false; return; }
    if (bHold)
    {
        Man.bHeld = true;
        if (Worn->IsComponentTickEnabled()) Worn->SetComponentTickEnabled(false);
    }
    else if (Man.bHeld)
    {
        Worn->SetComponentTickEnabled(Ped->GetMesh()->IsComponentTickEnabled());        // not if the crowd has put him away
        Man.bHeld = false;
    }
}

/** Takes effect with his next pose. Nothing is built anew for it. */
void Cut(FMan& Man, float Far)
{
    USkeletalMeshComponent* const Worn = Man.Worn.Get();
    if (!Worn) return;
    const float From = CVarPoseCoarse.GetValueOnGameThread();
    const bool bWant = From > 0.f && Far > (Man.bCoarse ? From * .88f : From);
    if (!bWant && !Man.bCoarse) return;
    Man.bCoarse = bWant;
    ILODSyncInterface& Cloth = *Worn;           // only what is drawn: what is kept in memory stays, so that he can come near again
    Cloth.SetForceRenderedLOD(bWant && Worn->MeshObject ? FMath::Min(Worn->MeshObject->MinDesiredLODLevel + 1, Worn->GetNumLODs() - 1) : INDEX_NONE);
}

void LetGo(FMan& Man, float Interval)
{
    Hold(Man, false);
    Cut(Man, 0.f);
    const APalmPed* const Ped = Man.Ped.Get();
    if (Ped && (Man.Every != 0 || Ped->GetMesh()->GetComponentTickInterval() == Rest))
    {
        Ped->GetMesh()->SetComponentTickIntervalAndCooldown(0.f);
        Ped->GetMesh()->SetComponentTickInterval(Interval);
    }
    Man.Every = 0;
}

void LetAllGo()
{
    for (FMan& Man : Street.Men) LetGo(Man, AsBefore(Man.Dist, Man.bSits));
    Street = FStreet();
}

bool LookThrough(const UWorld& World, FEye& Eye)
{
    const APlayerController* const PC = World.GetFirstPlayerController();
    const APlayerCameraManager* const Lens = PC ? PC->PlayerCameraManager.Get() : nullptr;
    if (!Lens) return false;
    const FMinimalViewInfo& View = Lens->GetCameraCacheView();
    const FRotationMatrix Axes(View.Rotation);
    Eye.At = View.Location;
    Eye.Fwd = Axes.GetUnitAxis(EAxis::X); Eye.Right = Axes.GetUnitAxis(EAxis::Y); Eye.Up = Axes.GetUnitAxis(EAxis::Z);
    Eye.Half = FMath::DegreesToRadians(FMath::Clamp(double(View.FOV), 3., 150.) * .5);
    if (const FViewport* const Port = GEngine && GEngine->GameViewport ? GEngine->GameViewport->Viewport : nullptr)
        if (const FIntPoint Size = Port->GetSizeXY(); Size.X > 0 && Size.Y > 0) Eye.Aspect = double(Size.X) / Size.Y;
    if (const ULocalPlayer* const Man = PC->GetLocalPlayer(); Man && Man->Size.X > 0. && Man->Size.Y > 0.) Eye.Aspect *= Man->Size.X / Man->Size.Y;       // the part of the window that is his: with palm.Twin 1 two cameras share it
    return true;
}

int32 FramesFor(float PerSecond)
{
    return FMath::Clamp(FMath::RoundToInt(1. / (FMath::Max(PerSecond, .5f) * Street.Beat)), 1, 60);
}

/** Frames from pose to pose. Far: metres from the camera, as the usual lens would show him. True: as it is. */
int32 EveryFor(const FMan& Man, bool bStill, float Far, float True, float Near)
{
    if (!Man.bNear)
    {
        if (True < 5.f) return 1;
        const float Away = FMath::Max(CVarPoseAway.GetValueOnGameThread(), 1.f);
        return FramesFor(True < Near ? FMath::Max(30.f, Away) : True < Near * 1.7f ? 2.f * Away : True < 60.f ? Away : .5f * Away);       // a low sun lays the shadows of those behind us into the picture
    }
    if (Man.bBehind && Far > Near * .6f) return FramesFor(Far < Near * 6.7f ? 10.f : 4.f);
    if (Far < Near) return bStill && Man.bSits && Far > Near * .55f ? FramesFor(30.f) : 1;
    if (Man.bBusy) return Far < Near * 1.7f ? 1 : FramesFor(Far < Near * 6.7f ? 30.f : 15.f);
    if (bStill) return FramesFor(Far < Near * 2.f ? 20.f : Far < Near * 3.7f ? 10.f : Far < Near * 6.7f ? 5.f : 3.f);
    return FramesFor(Far < Near * 2.f ? 30.f : Far < Near * 3.7f ? 20.f : Far < Near * 6.7f ? 15.f : Far < Near * 11.f ? 8.f : 4.5f);
}

void Say()
{
    const FTally& T = Street.Last;
    const float Frames = FMath::Max(T.Frames, 1);
    UE_LOG(LogTemp, Display, TEXT("PALM_POSE on=%d people=%d posed_per_frame=%.1f every_frame=%d in_picture=%d behind=%d outside=%d woken=%d late_ms=%.0f cuts=%d frame_ms=%.1f cost_ms=%.3f"),
        CVarPose.GetValueOnGameThread(), Street.Men.Num(), T.Posed / Frames, Street.Whole, Street.Seen, Street.Behind, Street.Men.Num() - Street.Seen, T.Woken, Street.LateMost, Street.Cuts,
        T.Seconds * 1000. / Frames, T.Cpu * 1000. / Frames);
    Street.LateMost = 0.;
    Street.Cuts = 0;
}

FAutoConsoleCommand Report(TEXT("palm.Pose.Report"), TEXT("Writes a line to the log: how many people there are and how many of them got a new pose in a frame of the last second."), FConsoleCommandDelegate::CreateStatic(&Say));

// Before anybody ticks. The camera is where the last picture was taken from.
void Pass(UWorld* World, ELevelTick Kind, float)
{
    if (!World || World != Street.World.Get() || Kind == LEVELTICK_PauseTick) return;
    if (CVarPose.GetValueOnGameThread() <= 0) { LetAllGo(); return; }
    const double Began = FPlatformTime::Seconds(), Real = World->GetRealTimeSeconds(), Clock = World->GetTimeSeconds();
    ++Street.Frame;

    const double Took = FApp::UseFixedTimeStep() ? FApp::GetFixedDeltaTime() : FMath::Clamp(double(World->DeltaRealTimeSeconds), .004, .022);     // a slow picture must not make more work for itself
    Street.Smooth += (Took - Street.Smooth) * .05;
    if (FMath::Abs(Street.Smooth - Street.Beat) > .12 * Street.Beat) Street.Beat = Street.Smooth;

    FEye Eye;
    const bool bEye = LookThrough(*World, Eye);
    bool bCut = !bEye || !Street.bEye;
    if (!bCut)
    {
        const double Turned = FMath::Acos(FMath::Clamp(FVector::DotProduct(Eye.Fwd, Street.Eye.Fwd), -1., 1.));
        const FVector Went = Eye.At - Street.Eye.At;
        bCut = Turned > .6 || Went.SizeSquared() > FMath::Square(500.) || FMath::Abs(Eye.Half - Street.Eye.Half) > .12;
        Street.Turn = bCut ? 0. : FMath::Max(Turned, Street.Turn * .8);
        Street.Drift = bCut ? FVector::ZeroVector : Went;
    }
    if (bCut && bEye && Street.bEye) ++Street.Cuts;
    Street.Eye = Eye;
    Street.bEye = bEye;

    const FPalmCityState& City = PalmCity::Now(World);
    const float Finer = City.bFilmed || City.bSlow ? 1.4f : 1.f;        // a film is looked at more closely
    const float Near = FMath::Clamp(CVarPoseNear.GetValueOnGameThread(), 2.f, 200.f) * Finer;
    const double Margin = FMath::Min(.09 + 5. * Street.Turn, .7);
    const double Zoom = FMath::Tan(Eye.Half) / .84;             // 1 for the usual picture of 80 degrees
    const FVector Soon = Street.Drift * 6.;
    FEye Ahead = Eye;
    Ahead.At += Soon;
    Street.Seen = Street.Behind = Street.Whole = 0;
    int32 Posed = 0;

    for (int32 I = Street.Men.Num() - 1; I >= 0; --I)
    {
        FMan& Man = Street.Men[I];
        APalmPed* const Ped = Man.Ped.Get();
        USkeletalMeshComponent* const Mesh = Ped ? Ped->GetMesh() : nullptr;
        if (!Mesh) { Street.Men.RemoveAtSwap(I, EAllowShrinking::No); continue; }
        if (!Mesh->IsComponentTickEnabled()) { Man.Every = 0; Man.bNear = Man.bShown = false; continue; }       // put away by the crowd
        if (!Ped->IsAvailable() || Mesh->IsSimulatingPhysics() || Clock - Man.NotedAt > 1.2)                    // hurt, limp or in a fight: as if we were not there
        {
            LetGo(Man, AsBefore(Man.Dist, false));
            Man.PosedAt = Real;
            ++Posed; ++Street.Whole;
            continue;
        }

        const FVector At = Ped->GetActorLocation();
        const float True = FVector::Dist(At, Eye.At) * .01;
        const bool bShown = !bEye || Eye.Sees(At, 0.), bWasNear = Man.bNear;
        Man.bNear = bShown || Eye.Sees(At, Margin) || (!Soon.IsNearlyZero(5.) && Ahead.Sees(At, Margin));
        Street.Seen += bShown ? 1 : 0;
        if (bShown && !Man.bShown && Man.Every > 1) Street.LateMost = FMath::Max(Street.LateMost, (Real - Man.PosedAt - World->DeltaRealTimeSeconds) * 1000.);
        if (bShown && !Man.bShown) Man.ShownAt = Clock;         // who has just come in was not drawn before, and yet nothing hides him
        Man.bShown = bShown;
        const bool bWasBehind = Man.bBehind;
        Man.bBehind = bShown && Man.Worn.IsValid() && Clock - FMath::Max(Man.ShownAt, double(Man.Worn->GetLastRenderTimeOnScreen())) > .4;
        Street.Behind += bShown && Man.bBehind ? 1 : 0;

        const bool bStill = !Man.bBusy && !Man.bStirs && (Man.bSits || Ped->GetVelocity().SizeSquared() < 25.);
        const int32 Every = EveryFor(Man, bStill, True * float(Zoom), True, Near);
        const USkeletalMesh* const Clothes = Man.Worn.IsValid() ? Man.Worn->GetSkeletalMeshAsset() : nullptr;
        Hold(Man, !(Man.bNear && Every == 1 && Clothes && Clothes->HasActiveClothingAssets()));         // cloth that swings needs its own tick
        if (Man.bHeld)      // his clothes would find this out in their own tick: without it new bones are not sent on. Nobody needs them of one who has no picture, no reflection and no shadow
            Man.Worn->bRecentlyRendered = !Ped->IsHidden() && (Man.bNear || Man.Worn->bVisibleInRayTracing || Clock - Man.Worn->GetLastRenderTime() < 1.);

        const bool bWake = Man.Every == 0 || (Man.bNear && (!bWasNear || bCut || (bWasBehind && !Man.bBehind)));
        if (Every == 1)
        {
            if (Man.Every != 1 || Mesh->GetComponentTickInterval() > 0.f) Mesh->SetComponentTickIntervalAndCooldown(0.f);
            Man.PosedAt = Real;
            ++Posed; ++Street.Whole;
        }
        else if (bWake || (Street.Frame + Man.Slot) % uint32(Every) == 0)
        {
            Mesh->SetComponentTickIntervalAndCooldown(0.f);         // now, with all the time since the last one
            Mesh->SetComponentTickInterval(Rest);                   // and then not until we say so
            Man.PosedAt = Real;
            ++Posed;
            Street.Now.Woken += bWake ? 1 : 0;
        }
        else if (Mesh->GetComponentTickInterval() != Rest) Mesh->SetComponentTickInterval(Rest);
        if (Every == 1 || Man.PosedAt == Real) Cut(Man, (Man.bNear ? True * float(Zoom) : True * 1.5f) / Finer);
        Man.Every = Every;
    }

    FTally& T = Street.Now;
    ++T.Frames;
    T.Posed += Posed;
    T.Seconds += World->DeltaRealTimeSeconds;
    T.Cpu += FPlatformTime::Seconds() - Began;
    if (T.Seconds >= 1.) { Street.Last = T; T = FTally(); }
    if (Street.SayAt <= 0.) Street.SayAt = Real + 5.;
    if (Real >= Street.SayAt) { Street.SayAt = Real + 20.; Say(); }
}
}

void PalmPoseRate::Note(APalmPed& Ped, USkeletalMeshComponent* Worn, float Dist, bool bSits, bool bStirs, bool bBusy)
{
    UWorld* const World = Ped.GetWorld();
    if (CVarPose.GetValueOnGameThread() <= 0 || !World)
    {
        if (Street.Men.Num() && Street.World.Get() == World) LetAllGo();
        Ped.GetMesh()->SetComponentTickInterval(AsBefore(Dist, bSits));
        return;
    }
    if (!Handle.IsValid()) Handle = FWorldDelegates::OnWorldPreActorTick.AddStatic(&Pass);
    if (Street.World.Get() != World) { Street = FStreet(); Street.World = World; }
    FMan* Man = Street.Men.FindByPredicate([&Ped](const FMan& Each) { return Each.Ped.Get() == &Ped; });
    if (!Man)
    {
        Man = &Street.Men.AddDefaulted_GetRef();
        Man->Ped = &Ped;
        Man->Slot = Street.Slots++;
    }
    if (Man->Worn.Get() != Worn) { Hold(*Man, false); Man->Worn = Worn; }
    Man->NotedAt = World->GetTimeSeconds();
    Man->Dist = Dist;
    Man->bSits = bSits;
    Man->bStirs = bStirs;
    Man->bBusy = bBusy;
}
