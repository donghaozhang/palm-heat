// Plays the game by itself from a text script: presses keys, moves the mouse, takes pictures, measures frame times, then
// quits. For tests nobody has to sit through; not in Shipping builds. docs/build.md tells how to run it out of sight.
//
//   UnrealEditor <project> -game -AgentMode -nosound -PalmPlaytest=tour [-PalmPlaytestOut=<folder>] [-PalmPlaytestMax=<seconds>]
//
// -PalmPlaytestQuit=3 stops the program three seconds after the last step instead of taking the city down piece by piece, which can last minutes.
// -PalmPlaytest= takes a file, or the name of one in Tools/Playtest. It starts when the black curtain of the opening is gone.
// One step per line, # starts a comment:
//   wait 2.5                     seconds of real time
//   down W LeftShift             press and hold; the names Unreal gives its keys: SpaceBar, LeftMouseButton, One, Escape...
//   up W LeftShift               let go
//   tap F                        both, a moment apart
//   mouse 600 -80 0.5            move the mouse by so much, in so many seconds
//   settle 600                   until the editor has compiled every shader and texture it waits for, so many seconds at most
//   shot street                  a picture: <folder>/street.png; "shotui street" also has what lies over the game's own drawing, as the opening picture does
//   measure driving 5            frame times over so many seconds, for the log and <folder>/results.json
//   run stat unit                a console command
//   rigcar X Y Z pitch yaw fov  a lens in the driven car frame (cm, forward / right / up from its ground plane). End with view.
//   rail X Y Z pitch yaw fov sec move the fixed camera during play, shortest turn, stop before a camera blocker
//   view X Y Z pitch yaw [fov]   look from a fixed place, to compare pictures; "view" alone gives the camera back
//   go X Y Z yaw                 put the player there
//   ramp X Y Z yaw 8 [900 600]   a board that rises by so many degrees that way, its low edge at that place, so long and so wide in cm, for what the town has no
//                                slope for. A last word names a material for it. "ramp" alone takes them all away
//   ped 900                      put the nearest free pedestrian so many centimetres ahead of the player, or of the car, face to face;
//                                "ped 900 officer" and "ped 900 swat" want one of the police
//   fresh                        a healthy player on foot without stars, and the car of the start back in its place. From a car he gets out by the door, on
//                                level open ground it is put on first. If that cannot be done it is a mistake, and all up to the next "fresh" is left out
//   axis Gamepad_LeftY 1 2       hold a stick so far, for so many seconds
//   drive X Y 70 [12]            the car he sits in goes to that place at so many km/h, steered as with a stick, and the next step begins there; on foot he
//                                walks to it. It gives up after so many seconds (12). Several of them in a row are a way through the town
//   ram 100 [6]                  the car he sits in goes for the nearest police car before its nose, at so many km/h, until it has hit something: the next step
//                                begins there, or after so many seconds
//   until seated 12              the next step begins once he sits at the wheel ("out": once he stands beside the car; "still": once what he moves has
//                                stopped), or after so many seconds. "out" is late unless he was at the wheel, F was pressed there and he stands by that car; after
//                                an "until seated" so are "still", "drive" and "ram" with him on foot, and "seated" if the last "out" has left him in the car
//   until arrived 60             require the current car to be stopped at the GPS destination, not merely stopped in traffic
//   until counter 3              require a visit to the clerk, record the cash before buying
//   until yardlong 3             check the same shopper equipped the vine and paid the price just once
//   until odometer 9 25.9        wait for the same vehicle to move 25.9 m from here, up to nine seconds
//   until cuff 12                wait for a real stationary foot hold to reach a quarter of the meter
//   until handle 18              wait for a real officer to hold the driver door, as seen on the pressure gauge
//   record drive                 keep what is heard from here on; "record" alone ends it and writes <folder>/drive.wav. Run with
//                                -NonRealtimeAudio instead of -nosound: the sound goes into the file, none comes out of the speakers
//   film drive                   a film of the window from here on; "film" alone ends it and writes <folder>/drive.mp4. Silent with -nosound
//   early                        as the first step: the script does not wait for the curtain, to see the opening itself
//   say text                     a line for the log
//   frontage 0 39800             dump visible mesh bounds and pedestrian sight lines along the avenue to the test folder
//   repeat 3 ... end             the steps between them, three times
// For whoever reads the log afterwards: each press of F, each "go" and "fresh" and each end of an "until" also says how he stood then (PALM_PLAYTEST key, go,
// fresh, state). Tools/Playtest/check_boarding.py tells an arrest in the middle of a step from a step that failed with these lines. They change nothing.
#include "GulfCharacter.h"
#include "PalmMap.h"
#include "PalmArmory.h"
#include "PalmController.h"
#include "PalmMapBeachMM.h"

#if WITH_EDITOR
#include "AssetCompilingManager.h"
#endif
#include "AudioMixerBlueprintLibrary.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Containers/Ticker.h"
#include "DynamicRHI.h"
#include "DynamicResolutionState.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "PalmAction.h"
#include "PalmClips.h"
#include "PalmPed.h"
#include "PalmPlaytestBack.h"
#include "PalmPoliceDoor.h"
#include "PalmPopulation.h"
#include "PalmRoster.h"
#include "PalmStagger.h"
#include "PalmVehicle.h"
#include "PalmMantisPawn.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#if __has_include("Misc/RunResult.h")
#include "Misc/RunResult.h"         // since 5.9
#endif
#include "RenderTimer.h"
#include "RHIStats.h"
#include "UnrealClient.h"

#include <cstdlib>

#if !UE_BUILD_SHIPPING

DEFINE_LOG_CATEGORY_STATIC(LogPalmPlaytest, Log, All);

namespace
{

// Out at once, with a status that says whether all of it went well. The engine's own way out forgets the status on the Mac, and writes the result file only
// after everything has been put away.
void Leave(bool bWell)
{
#if __has_include("Misc/RunResult.h")
    UE::RunResult::Write(bWell ? 0 : 1, bWell ? TEXT("ok") : TEXT("mistakes"));
#endif
    GLog->Flush();
#if PLATFORM_MAC
    _Exit(bWell ? 0 : 1);
#else
    FPlatformMisc::RequestExitWithStatus(true, bWell ? 0 : 1);
#endif
}

struct FPlayStep
{
    FString What;
    FString Rest;               // the line without its first word
    TArray<FString> Args;
    int32 Line = 0;

    double Number(int32 I, double Otherwise = 0.) const { return Args.IsValidIndex(I) ? FCString::Atod(*Args[I]) : Otherwise; }
};

class FPalmPlaytest
{
public:
    bool Load(const FString& Name)
    {
        FString File = Name;
        if (!FPaths::FileExists(File)) File = FPaths::ProjectDir() / TEXT("Tools/Playtest") / Name + TEXT(".txt");
        TArray<FString> Lines;
        if (!FFileHelper::LoadFileToStringArray(Lines, *File))
        {
            UE_LOG(LogPalmPlaytest, Error, TEXT("PALM_PLAYTEST no script %s"), *File);
            return false;
        }
        int32 At = 0;
        if (!Parse(Lines, At, 0)) return false;

        if (!FParse::Value(FCommandLine::Get(), TEXT("PalmPlaytestOut="), Folder)) Folder = FPaths::ProjectSavedDir() / TEXT("Playtest") / FPaths::GetBaseFilename(File);
        Folder = FPaths::ConvertRelativePathToFull(Folder);
        IFileManager::Get().MakeDirectory(*Folder, true);
        FParse::Value(FCommandLine::Get(), TEXT("PalmPlaytestMax="), Longest);
        Began = FApp::GetCurrentTime();
        UE_LOG(LogPalmPlaytest, Display, TEXT("PALM_PLAYTEST script %s steps=%d out=%s"), *File, Steps.Num(), *Folder);
        return true;
    }

    /**
     * Once a frame, before the world's own tick. False = the script is over. Its seconds are the game's: with -UseFixedTimeStep -FPS=60 every frame lasts a
     * sixtieth of them however long it takes to draw, and a film of it runs evenly on any machine. Only what it measures is by the clock on the wall.
     */
    bool Tick()
    {
        const double Now = FApp::GetCurrentTime(), Real = FPlatformTime::Seconds();
        UWorld* World = nullptr;
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
            if (Context.WorldType == EWorldType::Game && Context.World()) { World = Context.World(); break; }
        APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;

        if (SettleUntil <= 0. && Now - Began > Longest) return Finish(false, TEXT("took too long"));     // settling has its own limit
        if (!PC || !World->HasBegunPlay()) return true;
        if (!bReady)
        {
            if (UPalmMapStage::Cover(World) > 0.f && !(Steps.Num() && Steps[0].What == TEXT("early"))) return true;
            bReady = true;
            Until = Now;
            LastFrame = Real;
            FirstCar = APalmVehicle::FindNearest(Cast<ACharacter>(PC->GetPawn()), 1500.f);
            if (FirstCar.IsValid()) FirstPlace = FirstCar->GetActorTransform();
            UE_LOG(LogPalmPlaytest, Display, TEXT("PALM_PLAYTEST ready after %.1f s"), Now - Began);
        }

        if (!Measuring.IsEmpty()) Note(Real - LastFrame);
        LastFrame = Real;
        if (Dolly.Seconds > 0.) TrackCamera(*World, Now);
        if (MouseLeft > 0.) MoveMouse(*PC, FApp::GetDeltaTime());
        if (APalmVehicle* const Car = Cast<APalmVehicle>(PC->GetPawn())) { if (!Car->IsBoarding()) { bSat = true; SatIn = Car; } }
        else bStuck = false;
        if (DriveUntil > 0.) Steer(*PC, Now);
        if (!Awaited.IsEmpty()) Await(*PC, Now);
        for (int32 I = Sticks.Num() - 1; I >= 0; --I)
        {
            const bool bHeld = Now < Sticks[I].Until;
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(Sticks[I].Key, IE_Axis, bHeld ? Sticks[I].Far : 0.f));
            if (!bHeld) Sticks.RemoveAt(I);
        }

        while (Now >= Until && !Waiting())
        {
            if (!Measuring.IsEmpty()) Tell();
            if (Next >= Steps.Num() && !Filming.IsEmpty()) { Film(FString(), Now); continue; }     // a film nobody stopped: whole, then the end
            if (Next >= Steps.Num()) return Finish(bGood, bGood ? TEXT("done") : TEXT("done, with mistakes"));
            Do(Steps[Next++], *World, *PC, Now);
        }
        return true;
    }

private:
    TArray<FPlayStep> Steps;
    FString Folder;
    double Longest = 420., Began = 0., Until = 0., LastFrame = 0.;
    int32 Next = 0;
    bool bReady = false, bGood = true;

    FString Picture;            // asked for and not on the disk yet
    double PictureUntil = 0., FilmUntil = 0.;   // the second is for a film, and real time
    double FilmBegan = 0., FilmLook = 0., FilmTold = 0.;
    bool bFilmPart = false;     // its unfinished file has been seen
    double SettleBegan = 0., SettleUntil = 0., SettleTold = 0., Busy = 0.;
    double MouseLeft = 0.;      // seconds
    FVector2D Mouse = FVector2D::ZeroVector;
    TWeakObjectPtr<ACameraActor> Fixed;
    struct FCameraMove
    {
        double Start = 0., Seconds = 0.;
        FVector From = FVector::ZeroVector, To = FVector::ZeroVector;
        FQuat First = FQuat::Identity, Last = FQuat::Identity;
        float Wide = 90.f, Tight = 90.f;
    } Dolly;

    // A test camera only. Does not steer, possess, hide actors, slow the
    // game down or consume any input. Its start clock is the playtest clock.
    void TrackCamera(UWorld& World, double Now)
    {
        ACameraActor* Lens = Fixed.Get();
        if (!Lens) { Dolly.Seconds = 0.; return; }
        const double Alpha = FMath::Clamp((Now-Dolly.Start) / Dolly.Seconds, 0., 1.);
        // Short acceleration / braking ramps with constant travel between.
        constexpr double Feather = .16;
        const double T = (Alpha < Feather ? .5 * Alpha * Alpha / Feather :
            Alpha > 1.-Feather ? 1.-Feather-.5 * (1.-Alpha)*(1.-Alpha)/Feather : Alpha-.5*Feather) / (1.-Feather);
        const FVector NextPoint = FMath::Lerp(Dolly.From,Dolly.To,T);
        FHitResult Hit;
        if (World.SweepSingleByChannel(Hit,Lens->GetActorLocation(),NextPoint,FQuat::Identity,
            ECC_Camera,FCollisionShape::MakeSphere(4.f),FCollisionQueryParams(SCENE_QUERY_STAT(PalmRail),false,Lens)))
        {
            UE_LOG(LogPalmPlaytest,Display,TEXT("PALM_PLAYTEST rail blocked fraction=%.3f by=%s"),Alpha,*GetNameSafe(Hit.GetActor()));
            Dolly.Seconds = 0.;
            return;
        }
        Lens->SetActorLocationAndRotation(NextPoint,FQuat::Slerp(Dolly.First,Dolly.Last,T));
        Lens->GetCameraComponent()->SetFieldOfView(FMath::Lerp(Dolly.Wide,Dolly.Tight,float(T)));
        if (Alpha >= 1.)
        {
            UE_LOG(LogPalmPlaytest,Display,TEXT("PALM_PLAYTEST rail complete seconds=%.2f"),Dolly.Seconds);
            Dolly.Seconds = 0.;
        }
    }
    TWeakObjectPtr<APalmVehicle> FirstCar;
    FTransform FirstPlace;
    FVector RoomAt = FVector::ZeroVector;           // where "fresh" has put the car he sat in
    FTransform CalmLast;
    double CalmFrom = 0., CalmUntil = 0.;
    FVector2D DriveTo = FVector2D::ZeroVector, DriveFrom = FVector2D::ZeroVector;
    double DrivePace = 0., DriveBegan = 0., DriveUntil = 0.;        // km/h; no time: he goes nowhere
    int32 DriveLine = 0;
    bool bRam = false;          // not to a place: into a police car
    FPalmPlaytestBack Jam;      // from a car that will not move
    double RamFast = 0.;        // the fastest he was on the way there
    FVector AwaitOrigin = FVector::ZeroVector;
    TWeakObjectPtr<APalmVehicle> AwaitCar;
    double AwaitRange = 0.;
    FString Awaited;            // what the next step waits for
    double AwaitBegan = 0., AwaitUntil = 0.;
    int32 AwaitLine = 0;
    FString AwaitName;          // "until seated 12 Ronin": in that one and no other
    bool bSat = false;          // he was seen at the wheel, and has not got out or pressed F on foot since
    bool bWheel = false;        // the script has put him into a car: what it does next is meant for the car
    bool bAsked = false;        // F was pressed at that wheel: only then is it he who gets out, and not somebody who takes him out
    bool bStuck = false;        // an "until out" has ended with him still in the car, and he has not been on foot since
    TWeakObjectPtr<APalmVehicle> SatIn;
    TWeakObjectPtr<const AGulfCharacter> Shopper;
    int32 CounterCash = INDEX_NONE;
    TSharedPtr<const FPalmMantisPark> Parking;
    TWeakObjectPtr<AGulfCharacter> TankDriver;
    uint32 TankRestarts = 0;
    struct FStick { FKey Key; float Far; double Until; };
    TArray<FStick> Sticks;
    FString Recording, Filming;
    TArray<TWeakObjectPtr<AActor>> Ramps;

    FString Measuring;
    TArray<double> Frames;
    double Game = 0., Render = 0., Rhi = 0., Gpu = 0., Draws = 0., Triangles = 0., Sharp = 0., LeastSharp = 0.;
    TArray<FString> Results;

    // A wedge out of one cube: its upper face starts at the place and rises, the rest of it is under that face down to the ground.
    void Ramp(const FPlayStep& Step, UWorld& World)
    {
        if (Step.Args.Num() < 5)
        {
            for (const TWeakObjectPtr<AActor>& Old : Ramps) if (Old.IsValid()) Old->Destroy();
            Ramps.Reset();
            return;
        }
        UStaticMesh* const Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
        const double Slope = FMath::Clamp(double(Step.Number(4)), 0., 60.), Long = FMath::Max(10., double(Step.Number(5, 900.))), Wide = FMath::Max(10., double(Step.Number(6, 600.)));
        const double Thick = Long * FMath::Tan(FMath::DegreesToRadians(Slope)) + 30.;
        const FRotator Lies(Slope, Step.Number(3), 0.);
        const FVector Edge(Step.Number(0), Step.Number(1), Step.Number(2));
        AStaticMeshActor* const Made = Cube ? World.SpawnActor<AStaticMeshActor>(Edge + Lies.RotateVector(FVector(Long * .5, 0., -Thick * .5)), Lies) : nullptr;
        if (!Made) { UE_LOG(LogPalmPlaytest, Warning, TEXT("PALM_PLAYTEST ramp: line %d could not be built"), Step.Line); return; }
        Made->SetMobility(EComponentMobility::Movable);
        UStaticMeshComponent* const Mesh = Made->GetStaticMeshComponent();
        Mesh->SetStaticMesh(Cube);
        Mesh->SetCollisionProfileName(TEXT("BlockAll"));
        if (Step.Args.IsValidIndex(7)) if (UMaterialInterface* const Coat = LoadObject<UMaterialInterface>(nullptr, *Step.Args[7])) Mesh->SetMaterial(0, Coat);
        Made->SetActorScale3D(FVector(Long, Wide, Thick) / 100.);
        Ramps.Add(Made);
        UE_LOG(LogPalmPlaytest, Display, TEXT("PALM_PLAYTEST ramp of %.1f degrees, %.0f by %.0f cm, top at %.0f"), Slope, Long, Wide, Edge.Z + Long * FMath::Sin(FMath::DegreesToRadians(Slope)));
    }

    bool Parse(const TArray<FString>& Lines, int32& At, int32 Depth)
    {
        static const TSet<FString> Known = { TEXT("wait"), TEXT("down"), TEXT("up"), TEXT("mouse"), TEXT("shot"), TEXT("shotui"), TEXT("measure"),
            TEXT("run"), TEXT("view"), TEXT("go"), TEXT("say"), TEXT("settle"), TEXT("ped"), TEXT("axis"), TEXT("drive"), TEXT("ram"), TEXT("until"), TEXT("record"), TEXT("film"), TEXT("early"), TEXT("ramp"), TEXT("frontage"), TEXT("rail"), TEXT("rigcar") };
        while (At < Lines.Num())
        {
            FPlayStep Step;
            Step.Line = ++At;
            FString Text = Lines[At - 1];
            int32 Hash;
            if (Text.FindChar(TEXT('#'), Hash)) Text.LeftInline(Hash);
            Text.TrimStartAndEndInline();
            if (Text.IsEmpty()) continue;
            Text.ParseIntoArrayWS(Step.Args);
            Step.What = Step.Args[0].ToLower();
            Step.Args.RemoveAt(0);
            Step.Rest = Text.Mid(Step.What.Len()).TrimStart();

            if (Step.What == TEXT("end"))
            {
                if (Depth) return true;
                return Wrong(Step, TEXT("no repeat for this end"));
            }
            if (Step.What == TEXT("repeat"))
            {
                const int32 First = Steps.Num(), Times = FMath::Clamp(int32(Step.Number(0, 1.)), 0, 1000);
                if (!Parse(Lines, At, Depth + 1)) return false;
                const TArray<FPlayStep> Body(Steps.GetData() + First, Steps.Num() - First);
                Steps.SetNum(First);
                if (int64(Body.Num()) * Times > 100000) return Wrong(Step, TEXT("too many steps"));
                for (int32 I = 0; I < Times; ++I) Steps.Append(Body);
                continue;
            }
            if (Step.What == TEXT("tap"))
            {
                FPlayStep Hold; Hold.What = TEXT("wait"); Hold.Args = { TEXT("0.08") }; Hold.Line = Step.Line;
                Step.What = TEXT("down"); Steps.Add(Step); Steps.Add(Hold);
                Step.What = TEXT("up");
            }
            if (Step.What == TEXT("fresh"))
            {
                Step.What = TEXT("fresh room"); Steps.Add(Step);
                Step.What = TEXT("fresh calm"); Steps.Add(Step);
                Step.What = TEXT("fresh out"); Steps.Add(Step); Steps.Add(Step);     // twice: somebody may have stood at the door
                Step.What = TEXT("fresh down"); Steps.Add(Step);
                Step.What = TEXT("fresh car"); Steps.Add(MoveTemp(Step));
                continue;
            }
            if (!Known.Contains(Step.What)) return Wrong(Step, TEXT("unknown step"));
            if (Step.What == TEXT("down") || Step.What == TEXT("up"))
                for (const FString& Key : Step.Args)
                    if (!FKey(*Key).IsValid()) return Wrong(Step, *(TEXT("no key ") + Key));
            if (Step.What == TEXT("axis") && (Step.Args.Num() < 3 || !FKey(*Step.Args[0]).IsAxis1D())) return Wrong(Step, TEXT("want an axis, how far and how long"));
            if (Step.What == TEXT("rigcar"))
            {
                if (Step.Args.Num()!=6) return Wrong(Step,TEXT("want local X Y Z pitch yaw FOV"));
                for (int32 I=0; I<6; ++I)
                    if (!Step.Args[I].IsNumeric() || !FMath::IsFinite(Step.Number(I)))
                        return Wrong(Step,TEXT("use numeric camera coordinates"));
                if (Step.Number(5)<15. || Step.Number(5)>125.)
                    return Wrong(Step,TEXT("camera FOV out of range"));
            }
            if (Step.What == TEXT("rail") && (Step.Args.Num()!=7 || Step.Number(6) <= 0. ||
                Step.Number(5) < 15. || Step.Number(5) > 125.))
                return Wrong(Step, TEXT("want X Y Z pitch yaw FOV and a positive move duration"));
            if (Step.What == TEXT("drive") && Step.Args.Num() < 3) return Wrong(Step, TEXT("want X, Y and how fast"));
            if (Step.What == TEXT("ram") && !Step.Args.Num()) return Wrong(Step, TEXT("want how fast"));
            if (Step.What == TEXT("until") && (!Step.Args.Num() || (Step.Args[0] != TEXT("seated") && Step.Args[0] != TEXT("out") && Step.Args[0] != TEXT("still") && Step.Args[0] != TEXT("handle") &&
                Step.Args[0] != TEXT("odometer") && Step.Args[0] != TEXT("cuff") && Step.Args[0] != TEXT("arrived") &&
                Step.Args[0] != TEXT("counter") && Step.Args[0] != TEXT("yardlong"))))
                return Wrong(Step, TEXT("until seated, out, still, handle, cuff, odometer, arrived, counter or yardlong"));
            if (Step.What == TEXT("until") && Step.Args[0] == TEXT("odometer") &&
                (Step.Args.Num() != 3 || Step.Number(1,0.) <= 0. || Step.Number(2,0.) <= 0.))
                return Wrong(Step, TEXT("until odometer <seconds> <metres>"));
            Steps.Add(MoveTemp(Step));
        }
        return !Depth || Wrong(FPlayStep(), TEXT("a repeat without its end"));
    }

    /** It cannot go on from here: a mistake, and nothing up to the next "fresh" is played on a false start. */
    void Abandon(const FPlayStep& Step, APlayerController& PC, const TCHAR* Why)
    {
        bGood = Wrong(Step, Why);
        PC.InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::SpaceBar, IE_Released, 0.f));
        const int32 From = Next;
        while (Next < Steps.Num() && Steps[Next].What != TEXT("fresh room")) ++Next;
        UE_LOG(LogPalmPlaytest, Error, TEXT("PALM_PLAYTEST script line %d: %d steps left out, on to step %d"), Step.Line, Next - From, Next);
    }

    /** How the body of a car lies. The box round it is another matter: the springs carry the body. */
    static FTransform ModelOf(const APalmVehicle& Car)
    {
        TInlineComponentArray<USceneComponent*> Parts;
        Car.GetComponents(Parts);
        for (const USceneComponent* Part : Parts) if (Part->GetFName() == TEXT("VehicleModel")) return Part->GetComponentTransform();
        return Car.GetActorTransform();
    }

    void TellFirstCar(int32 Line, const TCHAR* When) const
    {
        const APalmVehicle* const Car = FirstCar.Get();
        if (!Car) return;
        const FVector At = Car->GetActorLocation(), Lies = ModelOf(*Car).GetLocation();
        const FRotator Box = Car->GetActorRotation(), Tilt = ModelOf(*Car).Rotator();
        UE_LOG(LogPalmPlaytest, Display, TEXT("PALM_PLAYTEST firstcar line=%d when=%s place=%.1f,%.1f,%.1f yaw=%.1f pitch=%.1f roll=%.1f model_z=%.1f model_pitch=%.1f model_roll=%.1f awake=%d"), Line, When,
            At.X, At.Y, At.Z, Box.Yaw, Box.Pitch, Box.Roll, Lies.Z, Tilt.Pitch, Tilt.Roll, Car->IsActorTickEnabled() ? 1 : 0);
    }

    /** Level ground under the open sky with nothing on it, room for the car and for both doors. Not where the car of the start belongs. */
    bool FindRoom(const APalmVehicle& Car, FVector& Out) const
    {
        const UWorld* const World = Car.GetWorld();
        const auto* const Box = Cast<UPrimitiveComponent>(Car.GetRootComponent());
        if (!World || !Box) return false;
        const FVector Half = Box->CalcBounds(FTransform::Identity).BoxExtent, At = Car.GetActorLocation();
        const FQuat Way(FRotator(0., Car.GetActorRotation().Yaw, 0.));
        FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmPlaytestRoom), false, &Car);
        if (Car.GetDriverCharacter()) Query.AddIgnoredActor(Car.GetDriverCharacter());
        const FVector Room(Half.X + 250., Half.Y + 200., 150.);
        for (double Far = 600.; Far <= 6000.; Far += 300.) for (int32 I = 0; I < 16; ++I)
        {
            const FVector Middle = At + FRotator(0., I * 22.5, 0.).Vector() * Far;
            if (FirstCar.IsValid() && FVector::Dist2D(Middle, FirstPlace.GetLocation()) < 1200.) continue;
            double Low = MAX_dbl, High = -MAX_dbl;
            bool bLevel = true;
            for (int32 X = -2; X <= 2 && bLevel; ++X) for (int32 Y = -1; Y <= 1 && bLevel; ++Y)
            {
                const FVector P = Middle + Way.RotateVector(FVector(X * .5 * Room.X, Y * Room.Y, 0.));
                FHitResult Floor;
                bLevel = World->LineTraceSingleByObjectType(Floor, P + FVector(0., 0., 1500.), P - FVector(0., 0., 600.), FCollisionObjectQueryParams(ECC_WorldStatic), Query) &&
                    !Floor.bStartPenetrating && Floor.ImpactNormal.Z > .995 && Floor.ImpactPoint.Z < At.Z + 60.;
                Low = FMath::Min(Low, Floor.ImpactPoint.Z); High = FMath::Max(High, Floor.ImpactPoint.Z);
                bLevel = bLevel && High - Low < 8.;
            }
            if (!bLevel || World->OverlapBlockingTestByChannel(FVector(Middle.X, Middle.Y, High + 20. + Room.Z), Way, ECC_Pawn, FCollisionShape::MakeBox(FVector3f(Room)), Query)) continue;
            Out = FVector(Middle.X, Middle.Y, High + Half.Z + 5.);
            return true;
        }
        return false;
    }

    static bool Wrong(const FPlayStep& Step, const TCHAR* Why)
    {
        UE_LOG(LogPalmPlaytest, Error, TEXT("PALM_PLAYTEST script line %d: %s"), Step.Line, Why);
        return false;
    }

    void SurveyStreet(UWorld& World, double Low, double High) const
    {
        // Only on an explicit development playtest command. No camera,
        // actor, material, hit response or asset changes.
        FString Bounds = TEXT("actor\tmesh\tcx\tcy\tcz\tsx\tsy\tsz\tx\ty\tz\tyaw\tmaterial\n");
        for (TActorIterator<AActor> It(&World); It; ++It)
        {
            if (It->IsHidden()) continue;
            TInlineComponentArray<UStaticMeshComponent*> Parts;
            It->GetComponents(Parts);
            for (const auto* Part : Parts)
            {
                if (!Part || !Part->IsVisible() || !Part->GetStaticMesh()) continue;
                const FVector C = Part->Bounds.Origin, E = Part->Bounds.BoxExtent, P = Part->GetComponentLocation();
                if (C.X+E.X < -5000. || C.X-E.X > 6500. || C.Y+E.Y < Low || C.Y-E.Y > High ||
                    C.Z-E.Z > 1750. || C.Z+E.Z < -15. || E.GetMax() < 18.) continue;
                Bounds += FString::Printf(TEXT("%s\t%s\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t%s\n"),
                    *It->GetName(),*Part->GetStaticMesh()->GetName(),C.X,C.Y,C.Z,E.X,E.Y,E.Z,P.X,P.Y,P.Z,
                    Part->GetComponentRotation().Yaw,*GetNameSafe(Part->GetMaterial(0)));
            }
        }
        FString Rays = TEXT("y\tz\tx\tactor\tcomponent\n");
        const FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmStreetSurvey),true);
        for (double Y=Low; Y<=FMath::Min(High,Low+50000.); Y+=30.)
            for (double Z : {65.,150.,245.,320.,465.,820.})
            {
                FHitResult Hit;
                if (!World.LineTraceSingleByChannel(Hit,FVector(625.,Y,Z),FVector(5600.,Y,Z),ECC_Visibility,Params)) continue;
                Rays += FString::Printf(TEXT("%.0f\t%.0f\t%.1f\t%s\t%s\n"),Y,Z,Hit.ImpactPoint.X,
                    *GetNameSafe(Hit.GetActor()),*GetNameSafe(Hit.GetComponent()));
            }
        const bool Saved = FFileHelper::SaveStringToFile(Bounds,*(Folder / TEXT("frontage.tsv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
            && FFileHelper::SaveStringToFile(Rays,*(Folder / TEXT("street-rays.tsv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        UE_LOG(LogPalmPlaytest,Display,TEXT("PALM_PLAYTEST frontage saved=%d"),int32(Saved));
    }

    void Do(const FPlayStep& Step, UWorld& World, APlayerController& PC, double Now)
    {
        if (Step.What == TEXT("frontage")) { SurveyStreet(World,Step.Number(0),Step.Number(1,40000.)); return; }
        const bool bDown = Step.What == TEXT("down");
        if (bDown || Step.What == TEXT("up"))
        {
            // The pad sends F only in gameplay. On the map this same button clears a pin.
            const auto* Palm = Cast<APalmController>(&PC);
            const bool PadInteract = Palm && Palm->GetScreen()==EPalmScreen::Playing && Step.Args.Contains(TEXT("Gamepad_FaceButton_Top"));
            if (bDown && (Step.Args.Contains(TEXT("F")) || PadInteract))
            {
                UE_LOG(LogPalmPlaytest, Display, TEXT("PALM_PLAYTEST key line=%d F %s"), Step.Line, *Standing(PC));
                const auto* const Car = Cast<APalmVehicle>(PC.GetPawn());
                const bool bIn = Car != nullptr;
                Parking.Reset();
                TankDriver.Reset();
                if (!bIn) bAsked = false;
                else if (!Car->IsBoarding())
                {
                    bAsked = true;
                    if (const auto* Tank = Cast<APalmMantisPawn>(Car); Tank && bSat && SatIn.Get() == Tank)
                    {
                        Parking = Tank->ObserveParking();
                        TankDriver = Cast<AGulfCharacter>(Tank->GetDriverCharacter());
                        if (TankDriver.IsValid()) TankRestarts = TankDriver->GetRestarts();
                    }
                }
                if (!bIn) TellFirstCar(Step.Line, TEXT("key"));
                bSat &= bIn;
                bWheel = !bIn && (bWheel || APalmVehicle::FindNearest(Cast<ACharacter>(PC.GetPawn())));       // in the car it lets him out; beside one it is to put him in
            }
            for (const FString& Key : Step.Args)
                PC.InputKey(FInputKeyEventArgs::CreateSimulated(FKey(*Key), bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
        }
        else if (Step.What == TEXT("wait")) Until = Now + Step.Number(0);
        else if (Step.What == TEXT("mouse"))
        {
            Mouse = FVector2D(Step.Number(0), Step.Number(1));
            MouseLeft = FMath::Max(.01, Step.Number(2, .3));
            Until = Now + MouseLeft;
        }
        else if (Step.What == TEXT("shot") || Step.What == TEXT("shotui"))
        {
            Picture = Folder / FPaths::MakeValidFileName(Step.Rest, TEXT('-')) + TEXT(".png");
            PictureUntil = Now + 60.;                                   // a busy disk can take that long
            IFileManager::Get().Delete(*Picture, false, true, true);
            FScreenshotRequest::RequestScreenshot(Picture, Step.What == TEXT("shotui"), false);
        }
        else if (Step.What == TEXT("measure"))
        {
            Measuring = Step.Args.Num() ? Step.Args[0] : TEXT("frames");
            Until = Now + Step.Number(1, 3.);
            Frames.Reset();
            Game = Render = Rhi = Gpu = Draws = Triangles = Sharp = 0.;
            LeastSharp = 1000.;
        }
        else if (Step.What == TEXT("run"))
        {
            // The engine first, then the player's own commands: slomo and the like.
            if (!GEngine->Exec(&World, *Step.Rest) && PC.ConsoleCommand(Step.Rest, false).Contains(TEXT("not recognized")))
            {
                bGood = false;
                Wrong(Step, TEXT("the console does not know this command"));
            }
        }
        else if (Step.What == TEXT("rigcar"))
        {
            // The steering, throttle and ride are unchanged. Only the
            // playtest view rides on the suspension with the car body.
            auto* Vehicle=Cast<APalmVehicle>(PC.GetPawn());
            auto* Frame=Vehicle ? Cast<USceneComponent>(Vehicle->GetDefaultSubobjectByName(TEXT("VehicleModel"))) : nullptr;
            if (!Frame || !Frame->IsRegistered() || Vehicle->IsBoarding())
            {
                bGood=Wrong(Step,TEXT("rigcar requires a seated driver"));
                return;
            }
            const FVector Offset(Step.Number(0),Step.Number(1),Step.Number(2));
            const FRotator Facing(Step.Number(3),Step.Number(4),0.);
            auto* Lens=World.SpawnActor<ACameraActor>(Frame->GetComponentLocation(),Frame->GetComponentRotation());
            if (!Lens || !Lens->AttachToComponent(Frame,FAttachmentTransformRules::SnapToTargetNotIncludingScale))
            {
                if (Lens) Lens->Destroy();
                bGood=Wrong(Step,TEXT("cannot attach camera to car"));
                return;
            }
            Lens->GetRootComponent()->SetRelativeLocationAndRotation(Offset,Facing);
            Lens->GetCameraComponent()->SetFieldOfView(float(Step.Number(5)));
            Lens->GetCameraComponent()->bConstrainAspectRatio=false;
            Dolly.Seconds=0.;
            if (Fixed.IsValid()) Fixed->Destroy();
            Fixed=Lens;
            PC.SetViewTarget(Lens);
            if (PC.PlayerCameraManager) PC.PlayerCameraManager->SetGameCameraCutThisFrame();
            UE_LOG(LogPalmPlaytest,Display,TEXT("PALM_CAR_RIG line=%d car=%s local=%s degrees=%.1f,%.1f fov=%.1f"),
                   Step.Line,*Vehicle->GetBodyKey(),*Offset.ToString(),Facing.Pitch,Facing.Yaw,Step.Number(5));
        }
        else if (Step.What == TEXT("rail"))
        {
            ACameraActor* Lens = Fixed.Get();
            if (!Lens || PC.GetViewTarget() != Lens || Lens->GetAttachParentActor() || Dolly.Seconds > 0.)
            {
                bGood = false;
                Wrong(Step,TEXT("rail needs an idle fixed view"));
                return;
            }
            Dolly.From = Lens->GetActorLocation();
            Dolly.To = FVector(Step.Number(0),Step.Number(1),Step.Number(2));
            Dolly.First = Lens->GetActorQuat();
            Dolly.Last = FRotator(Step.Number(3),Step.Number(4),0.).Quaternion();
            Dolly.Wide = Lens->GetCameraComponent()->FieldOfView;
            Dolly.Tight = float(Step.Number(5));
            Dolly.Start = Now;
            Dolly.Seconds = Step.Number(6);
        }
        else if (Step.What == TEXT("view"))
        {
            Dolly.Seconds = 0.;
            if (Fixed.IsValid()) Fixed->Destroy();
            if (Step.Args.Num() < 5) PC.SetViewTarget(PC.GetPawn());
            else if (ACameraActor* Camera = World.SpawnActor<ACameraActor>(FVector(Step.Number(0), Step.Number(1), Step.Number(2)),
                FRotator(Step.Number(3), Step.Number(4), 0.)))
            {
                Camera->GetCameraComponent()->SetFieldOfView(Step.Number(5, 90.));
                Camera->GetCameraComponent()->bConstrainAspectRatio = false;
                PC.SetViewTarget(Camera);
                Fixed = Camera;
            }
            if (PC.PlayerCameraManager) PC.PlayerCameraManager->SetGameCameraCutThisFrame();        // else the first picture of the new place is smeared
        }
        else if (Step.What == TEXT("go"))
        {
            const FRotator Facing(0., Step.Number(3), 0.);
            if (const APawn* Pawn = PC.GetPawn())       // after an arrest it is he who goes and not his car: the next round looks for it here in vain
                UE_LOG(LogPalmPlaytest, Display, TEXT("PALM_PLAYTEST go line=%d moves=%s to=%.0f,%.0f,%.0f %s"), Step.Line, Cast<APalmVehicle>(Pawn) ? TEXT("car") : TEXT("him"),
                    Step.Number(0), Step.Number(1), Step.Number(2), *Standing(PC));
            APawn* const Goes = PC.GetPawn();
            if (bWheel && !Cast<APalmVehicle>(Goes) && !Step.Args.Contains(TEXT("him"))) bGood = Wrong(Step, TEXT("go: he should be in a car and is not, only he was moved (\"go X Y Z yaw him\" if that is meant)"));
            if (!Goes || !Goes->TeleportTo(FVector(Step.Number(0), Step.Number(1), Step.Number(2)), Facing)) bGood = Wrong(Step, TEXT("go: something is in the way there, nothing was moved"));
            PC.SetControlRotation(Facing);
        }
        else if (Step.What == TEXT("settle"))
        {
            SettleBegan = Busy = Now;
            SettleUntil = Now + Step.Number(0, 600.);
        }
        else if (Step.What == TEXT("ramp")) Ramp(Step, World);
        else if (Step.What == TEXT("ped")) BringPed(Step, World, PC);
        else if (Step.What == TEXT("fresh room"))
        {
            TellFirstCar(Step.Line, TEXT("start"));         // before any car is moved or woken: this is how the steps before have left it
            PC.InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F, IE_Released, 0.f));
            auto* const Car = Cast<APalmVehicle>(PC.GetPawn());
            if (!Car) return;
            FVector Room;
            if (!FindRoom(*Car, Room) || !Car->TeleportTo(Room, FRotator(0., Car->GetActorRotation().Yaw, 0.))) return Abandon(Step, PC, TEXT("fresh: no open ground for the car he sits in"));
            Car->SetActorTickEnabled(true);
            PC.InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::SpaceBar, IE_Pressed, 1.f));         // it may have been on its way
            UE_LOG(LogPalmPlaytest, Display, TEXT("PALM_PLAYTEST room line=%d for=%s to=%.0f,%.0f,%.0f"), Step.Line, *Car->GetDisplayName().Replace(TEXT(" "), TEXT("_")), Room.X, Room.Y, Room.Z);
            RoomAt = Room; CalmFrom = Now + 1.; CalmUntil = Now + 10.; CalmLast = ModelOf(*Car);
            Until = Now + .1;
        }
        else if (Step.What == TEXT("fresh calm"))
        {
            const auto* const Car = Cast<APalmVehicle>(PC.GetPawn());
            const FTransform Lies = Car ? ModelOf(*Car) : FTransform::Identity;
            const bool bStill = !Car || (Car->GetSpeedKmh() < 1.f && (Lies.GetLocation() - CalmLast.GetLocation()).Size() < .3 && Lies.GetRotation().AngularDistance(CalmLast.GetRotation()) < .003);
            CalmLast = Lies;
            if (!bStill) CalmFrom = Now + 1.;           // a whole second without moving
            if (Car && Now < CalmFrom && Now < CalmUntil) { --Next; Until = Now + .1; return; }
            PC.InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::SpaceBar, IE_Released, 0.f));
            if (!Car) return;
            const FRotator Tilt = Lies.Rotator();
            if (Now < CalmFrom || FVector::Dist2D(Car->GetActorLocation(), RoomAt) > 300. || FMath::Abs(Car->GetActorLocation().Z - RoomAt.Z) > 60. || FMath::Abs(Tilt.Pitch) > 4. || FMath::Abs(Tilt.Roll) > 4.)
                Abandon(Step, PC, TEXT("fresh: the car he sits in does not come to rest on open ground"));
        }
        else if (Step.What == TEXT("fresh out"))
        {
            PC.InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F, IE_Released, 0.f));
            if (!Cast<APalmVehicle>(PC.GetPawn())) return;
            PC.InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F, IE_Pressed, 1.f));        // the key and not TryExit: it brakes a car that still rolls
            Until = Now + 7.;
        }
        else if (Step.What == TEXT("fresh down"))
        {
            PC.InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F, IE_Released, 0.f));
            if (!Cast<AGulfCharacter>(PC.GetPawn())) return Abandon(Step, PC, TEXT("fresh: he is still in the car"));
            // The three grenades he begins with: the parts of a string of scripts before this one have thrown them.
            if (auto* Hero = Cast<AGulfCharacter>(PC.GetPawn()))
                while (Hero->GetGrenades() < 3) Hero->AddPickup(TEXT("ammo"));
            // Knocked out here and let out of the clinic: the game's own way back, so nothing in here has to know what a new life resets.
            UE_LOG(LogPalmPlaytest, Display, TEXT("PALM_PLAYTEST fresh line=%d knocks him out on purpose %s"), Step.Line, *Standing(PC));
            UGameplayStatics::ApplyDamage(PC.GetPawn(), 1.e6f, nullptr, nullptr, nullptr);
            Until = Now + 5.5;
        }
        else if (Step.What == TEXT("fresh car"))
        {
            bSat = bWheel = bAsked = bStuck = false;
            Parking.Reset();
            TankDriver.Reset();
            TellFirstCar(Step.Line, TEXT("before"));       // asleep and tilted, it shows here: from the next line on it is awake again
            const bool bBack = FirstCar.IsValid() && !FirstCar->GetDriverCharacter() && !FirstCar->IsBoarding();
            if (bBack)
            {
                FirstCar->SetActorTransform(FirstPlace, false, nullptr, ETeleportType::TeleportPhysics);
                FirstCar->SetActorTickEnabled(true);        // it may sleep with its body still tilted: awake its springs lay it down, and it goes to sleep by itself
            }
            UE_LOG(LogPalmPlaytest, Display, TEXT("PALM_PLAYTEST fresh line=%d first_car=%s back=%d %s"), Step.Line,
                FirstCar.IsValid() ? *FirstCar->GetDisplayName().Replace(TEXT(" "), TEXT("_")) : TEXT("none"), bBack ? 1 : 0, *Standing(PC));
            TellFirstCar(Step.Line, TEXT("fresh"));
            if (!bBack || !Cast<AGulfCharacter>(PC.GetPawn())) Abandon(Step, PC, TEXT("fresh: he is not on foot, or the car of the start is not back in its place"));
        }
        else if (Step.What == TEXT("axis")) Sticks.Add({ FKey(*Step.Args[0]), float(Step.Number(1)), Now + Step.Number(2) });
        else if (Step.What == TEXT("drive"))
        {
            DriveTo = FVector2D(Step.Number(0), Step.Number(1));
            DriveFrom = PC.GetPawn() ? FVector2D(PC.GetPawn()->GetActorLocation()) : DriveTo;
            DrivePace = Step.Number(2);
            bRam = false;
            DriveBegan = Now;
            DriveUntil = Now + Step.Number(3, 12.);
            Jam.Begin();
            DriveLine = Step.Line;
            Steer(PC, Now);
        }
        else if (Step.What == TEXT("ram"))
        {
            DrivePace = Step.Number(0);
            bRam = true;
            RamFast = 0.;
            DriveBegan = Now;
            DriveUntil = Now + Step.Number(1, 6.);
            DriveLine = Step.Line;
            Steer(PC, Now);
        }
        else if (Step.What == TEXT("until"))
        {
            Awaited = Step.Args[0];
            bWheel |= Awaited == TEXT("seated");
            if (Awaited == TEXT("odometer"))
            {
                AwaitCar = Cast<APalmVehicle>(PC.GetPawn());
                AwaitOrigin = AwaitCar.IsValid() ? AwaitCar->GetActorLocation() : FVector::ZeroVector;
                AwaitRange = Step.Number(2,0.) * 100.;
            }
            AwaitBegan = Now;
            AwaitUntil = Now + Step.Number(1, 12.);
            AwaitLine = Step.Line;
            AwaitName = Awaited == TEXT("seated") && Step.Args.IsValidIndex(2) ? Step.Args[2] : FString();
        }
        else if (Step.What == TEXT("record")) Record(Step.Rest, World, Now);
        else if (Step.What == TEXT("film")) Film(Step.Rest, Now);
        else if (Step.What == TEXT("say")) UE_LOG(LogPalmPlaytest, Display, TEXT("PALM_PLAYTEST say %s"), *Step.Rest);
    }

    /** The nearest police car before his nose. One that stands comes before those that go. */
    static const APalmVehicle* Police(const APalmVehicle& Car)
    {
        const FVector At = Car.GetActorLocation(), Way = Car.GetActorForwardVector().GetSafeNormal2D();
        const APalmVehicle* Best = nullptr;
        double Least = 24000.;
        for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(Car.GetWorld()))
        {
            const APalmVehicle* const V = Each.Get();
            if (!V || V == &Car || V->IsHidden() || !V->IsResponding()) continue;
            const FVector To = V->GetActorLocation() - At;
            const double Far = To.Size2D(), Ahead = To | Way, Cost = Far + (V->GetSpeedKmh() > 12.f ? 12000. : 0.);
            if (Far > 12000. || Cost > Least || Ahead < 250. || Ahead < .8 * Far) continue;
            Least = Cost;
            Best = V;
        }
        return Best;
    }

    /** The stick for this frame on the way to DriveTo. There, or past it, or too late: it is let go, and the next step's turn comes. */
    void Steer(APlayerController& PC, double Now)
    {
        const auto Push = [&PC](const FKey& Key, double Far)
        {
            const double Dead = .25;        // of the stick, as DefaultInput.ini has it
            PC.InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Axis, float(FMath::Abs(Far) < .01 ? 0. : FMath::Sign(Far) * (Dead + (1. - Dead) * FMath::Min(1., FMath::Abs(Far))))));
        };
        const APawn* const Pawn = PC.GetPawn();
        const APalmVehicle* const Car = Cast<APalmVehicle>(Pawn);
        if (bRam && Car)
        {
            const APalmVehicle* const Cop = Police(*Car);
            DriveTo = FVector2D(Cop ? Cop->GetActorLocation() : Car->GetActorLocation() + Car->GetActorForwardVector() * 5000.);
            RamFast = FMath::Max(RamFast, double(Car->GetSpeedKmh()));
        }
        const FVector2D Left = Pawn ? DriveTo - FVector2D(Pawn->GetActorLocation()) : FVector2D::ZeroVector;
        // Into something: much of his pace is gone at once.
        const bool bEnds = bRam ? !Car || (RamFast > 20. && Car->GetSpeedKmh() < .65 * RamFast) : Left.Size() < (Car ? 450. : 90.) || FVector2D::DotProduct(Left, DriveTo - DriveFrom) <= 0.;
        const bool bEmpty = !Car && (bRam || bWheel);           // walked there, or never went: no drive
        const bool bThere = bEnds && !bEmpty;
        if (!Pawn || bEnds || Now >= DriveUntil)
        {
            Push(EKeys::Gamepad_LeftX, 0.);
            Push(EKeys::Gamepad_LeftY, 0.);
            DriveUntil = 0.;
            Until = Now;
            if (bEmpty) UE_LOG(LogPalmPlaytest, Warning, TEXT("PALM_PLAYTEST line %d: he is not in a car, nothing was driven"), DriveLine);
            UE_LOG(LogPalmPlaytest, Display, TEXT("PALM_PLAYTEST drive line=%d %s after=%.2f at=%s kmh=%.0f"), DriveLine, bThere ? TEXT("there") : TEXT("late"), Now - DriveBegan,
                Pawn ? *Pawn->GetActorLocation().ToCompactString() : TEXT("-"), Car ? Car->GetSpeedKmh() : 0.f);
            UE_LOG(LogPalmPlaytest, Display, TEXT("PALM_PLAYTEST state line=%d drive %s %s"), DriveLine, bThere ? TEXT("there") : TEXT("late"), *Standing(PC));
            return;
        }
        double To = FMath::RadiansToDegrees(FMath::Atan2(Left.Y, Left.X));
        if (!Car)       // his stick is as the camera is turned
        {
            const double Off = FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(double(PC.GetControlRotation().Yaw), To));
            Push(EKeys::Gamepad_LeftX, FMath::Sin(Off));
            Push(EKeys::Gamepad_LeftY, FMath::Cos(Off));
            return;
        }
        // Into the bend with less gas, and a foot on the brake only where he is much too fast. Turning tells it too much before the nose points there.
        const double Fast = Car->GetSpeedKmh();
        bool bGivesUp = false;
        const FPalmPlaytestBack::EDo Do = bRam ? FPalmPlaytestBack::EDo::Drive : Jam.Next(Now, Fast, Now - DriveBegan > .5, bGivesUp);
        if (bGivesUp) UE_LOG(LogPalmPlaytest, Display, TEXT("PALM_PLAYTEST drive line=%d backs times=%d side=%.0f at=%s"), DriveLine, Jam.Times, Jam.Side, *Pawn->GetActorLocation().ToCompactString());
        if (Do == FPalmPlaytestBack::EDo::Back)         // the wheels the other way: his nose comes round to the side he wants to go by
        {
            Push(EKeys::Gamepad_LeftX, -.6 * Jam.Side);
            Push(EKeys::Gamepad_LeftY, -1.);
            return;
        }
        if (!bRam && Jam.Times)
        {
            const FVector2D Way = (DriveTo - DriveFrom).GetSafeNormal(), Past = Left + FVector2D(-Way.Y, Way.X) * Jam.Shift();
            To = FMath::RadiansToDegrees(FMath::Atan2(Past.Y, Past.X));
        }
        const double Off = FMath::FindDeltaAngleDegrees(double(Car->GetActorRotation().Yaw), To + (Do == FPalmPlaytestBack::EDo::Round ? Jam.Side * FPalmPlaytestBack::Aside : 0.));
        const double Turning = Car->GetVelocity().Size2D() > 100. ? FMath::FindDeltaAngleDegrees(double(Car->GetActorRotation().Yaw), double(Car->GetVelocity().Rotation().Yaw)) : 0.;
        const double Want = (Do == FPalmPlaytestBack::EDo::Round ? FMath::Min(DrivePace, FPalmPlaytestBack::RoundPace) : DrivePace) * FMath::GetMappedRangeValueClamped(FVector2D(12., 60.), FVector2D(1., .5), FMath::Abs(Off));
        Push(EKeys::Gamepad_LeftX, FMath::Clamp((Off + .25 * Turning) / 20., -1., 1.));
        Push(EKeys::Gamepad_LeftY, Fast < Want ? FMath::Clamp((Want - Fast) / 10., .15, 1.) : Fast > Want + 8. ? -FMath::Clamp((Fast - Want) / 25., .2, 1.) : 0.);
    }

    /** How he stands at this moment: why a key or a wait may have come to nothing. It only looks. */
    static FString Standing(const APlayerController& PC)
    {
        const APawn* const Pawn = PC.GetPawn();
        UWorld* const World = PC.GetWorld();
        if (!Pawn || !World) return TEXT("pawn=none");
        const double Now = World->GetTimeSeconds();
        const auto* const Car = Cast<APalmVehicle>(Pawn);
        const auto* const Hero = Cast<AGulfCharacter>(Car ? Car->GetDriverCharacter() : Pawn);
        // On his way in he is still the pawn: the car that has him for its driver says so.
        FString Boards = Car && Car->IsBoarding() ? Car->GetDisplayName() : FString();
        float Cuff = 0.f;
        if (!Car)
        {
            for (const auto& Each : UPalmRoster::Cars(World))
                if (const APalmVehicle* V = Each.Get(); V && V->IsBoarding() && V->GetDriverCharacter() == Pawn) Boards = V->GetDisplayName();
            for (const auto& Who : UPalmRoster::People(World))
                if (const auto* Officer = Cast<APalmPed>(Who.Get()); Officer && !Officer->IsHidden()) Cuff = FMath::Max(Cuff, Officer->ArrestPressure(Now));
        }
        // "reach": the car F would take. "near": the nearest one that would do within thirty metres, and how far off its middle is.
        const APalmVehicle* const Reach = Hero && !Car ? APalmVehicle::FindNearest(Hero) : nullptr;
        const APalmVehicle* const Near = Reach ? Reach : Hero && !Car ? APalmVehicle::FindNearest(Hero, 3000.f) : nullptr;
        const FVector At = Pawn->GetActorLocation();
        return FString::Printf(TEXT("car=%s boards=%s walks_to_it=%d reach=%s near=%s near_m=%.1f dead=%d down=%d unsteady=%.2f cuff=%.2f wanted=%d restarts=%u at=%.0f,%.0f,%.0f t=%.3f"),
            Car ? *Car->GetDisplayName().Replace(TEXT(" "), TEXT("_")) : TEXT("-"), Boards.IsEmpty() ? TEXT("-") : *Boards.Replace(TEXT(" "), TEXT("_")),
            Hero && Hero->IsBoardWalking() ? 1 : 0, Reach ? *Reach->GetDisplayName().Replace(TEXT(" "), TEXT("_")) : TEXT("-"),
            Near ? *Near->GetDisplayName().Replace(TEXT(" "), TEXT("_")) : TEXT("-"), Near ? FVector::Dist2D(Near->GetActorLocation(), At) * .01 : -1.,
            Hero && Hero->IsDead() ? 1 : 0, Hero && PalmStagger::IsDown(*Hero) ? 1 : 0, Hero ? PalmStagger::Unsteady(*Hero) : 0.f, Cuff,
            Hero ? Hero->GetWantedLevel() : 0, Hero ? Hero->GetRestarts() : 0u, At.X, At.Y, At.Z, Now);
    }

    /** What the script waits for has come, or it is too late for it: the next step's turn. */
    void Await(const APlayerController& PC, double Now)
    {
        const APawn* const Pawn = PC.GetPawn();
        const APalmVehicle* const Car = Cast<APalmVehicle>(Pawn);
        bool bCome = false;
        if (Awaited == TEXT("odometer"))
        {
            bCome = Car && Car == AwaitCar.Get() && FVector::DistSquared2D(Car->GetActorLocation(),AwaitOrigin) >= AwaitRange * AwaitRange;
        }
        else if (Awaited == TEXT("arrived"))
        {
            const auto* Palm = Cast<APalmController>(&PC);
            PalmMapBeachMM::FGuidance Trip;
            bCome = Car && SatIn.Get()==Car && Palm && Palm->ReadTrip(Trip,false) &&
                    Trip.bStop && Trip.bArrived && Car->GetSpeedKmh()<2.f;
        }
        else if (Awaited == TEXT("counter"))
        {
            const auto* Visitor = Cast<AGulfCharacter>(Pawn);
            bCome = Visitor && !Visitor->IsBeanInHand() && FPalmArmory::CanTrade(*Visitor);
            Shopper = bCome ? Visitor : nullptr;
            CounterCash = bCome ? Visitor->GetCash() : INDEX_NONE;
        }
        else if (Awaited == TEXT("yardlong"))
        {
            const auto* Visitor = Cast<AGulfCharacter>(Pawn);
            bCome = Visitor && Visitor==Shopper.Get() && Visitor->IsBeanInHand() &&
                    CounterCash-Visitor->GetCash()==PalmArmory::Stock[PalmArmory::Bean].Price;
            if (bCome)
                UE_LOG(LogPalmPlaytest,Display,TEXT("PALM_PLAYTEST equipped yardlong before=%d after=%d"),CounterCash,Visitor->GetCash());
        }
        else if (Awaited == TEXT("cuff"))
        {
            if (Pawn && !Car) for (const auto& Who : UPalmRoster::People(Pawn->GetWorld()))
            {
                const auto* Officer = Cast<APalmPed>(Who.Get());
                if (Officer && !Officer->IsHidden() && Officer->ArrestPressure(Pawn->GetWorld()->GetTimeSeconds()) >= .25f)
                {
                    bCome = true;
                    break;
                }
            }
        }
        else if (Awaited == TEXT("handle"))
        {
            // Never move an officer to the car or alter the countdown. A
            // short brush alone is not enough to start the next input.
            if (Car) for (const auto& Who : UPalmRoster::People(Car->GetWorld()))
            {
                const auto* Officer = Cast<APalmPed>(Who.Get());
                if (Officer && !Officer->IsHidden() && FPalmPoliceDoor::Pressure(*Officer, *Car) >= .15f)
                {
                    bCome = true;
                    break;
                }
            }
        }
        else if (Awaited == TEXT("seated")) bCome = Car && !Car->IsBoarding();
        else if (Awaited == TEXT("out")) bCome = Pawn && !Car;
        else bCome = Car ? Car->GetSpeedKmh() < 2.f : Pawn && Pawn->GetVelocity().Size() < 50.;
        if (!bCome && Now < AwaitUntil) return;
        if (!bCome && (Awaited==TEXT("arrived") || Awaited==TEXT("counter") || Awaited==TEXT("yardlong")))
        {
            bGood = false;
            UE_LOG(LogPalmPlaytest,Error,TEXT("PALM_PLAYTEST failed assertion line=%d %s"),AwaitLine,*Awaited);
        }
        const bool bOut = Awaited == TEXT("out");
        // A normal car persists. The driving pawn of the Mantis instead
        // returns the parked tank and is destroyed inside the F handler.
        // Only accept a handover witnessed on that exact drive, with the
        // same living driver beside it and no intervening clinic restart.
        bool bHisOwn = bSat && bAsked && Pawn && SatIn.IsValid() && FVector::Dist2D(Pawn->GetActorLocation(), SatIn->GetActorLocation()) < 1000.;
        if (bOut && Parking)
        {
            bHisOwn = bSat && bAsked && !Car && Pawn && TankDriver.Get() == Pawn && Parking->OnFoot.Get() == Pawn
                && !TankDriver->IsDead() && TankDriver->GetRestarts() == TankRestarts
                && Pawn->GetActorEnableCollision() && !Pawn->IsHidden() && !Pawn->GetAttachParentActor()
                && FVector::Dist2D(Pawn->GetActorLocation(), Parking->ParkedAt) < 1000.
                && FVector::Dist(Pawn->GetActorLocation(), Parking->LandedAt) < 100.;
            UE_LOG(LogPalmPlaytest, Display, TEXT("PALM_PLAYTEST parked line=%d handover=%d"), AwaitLine, int32(bHisOwn));
            Parking.Reset();
            TankDriver.Reset();
        }
        if (bCome && (Car ? bStuck && Awaited == TEXT("seated") : bOut ? !bHisOwn : bWheel && Awaited == TEXT("still")))           // it ends as soon as ever, but it is no pass
        {
            bCome = false;
            UE_LOG(LogPalmPlaytest, Warning, TEXT("PALM_PLAYTEST line %d: he was not in a car, nothing was tried"), AwaitLine);
        }
        if (bCome && !AwaitName.IsEmpty() && Car->GetDisplayName().Replace(TEXT(" "), TEXT("_")) != AwaitName)
        {
            bCome = false;
            UE_LOG(LogPalmPlaytest, Warning, TEXT("PALM_PLAYTEST line %d: he sits in %s and not in %s"), AwaitLine, *Car->GetDisplayName(), *AwaitName);
        }
        if (bOut) { bSat = bAsked = false; bWheel = bStuck = Car != nullptr; }        // still in it: what comes next is meant for the car
        UE_LOG(LogPalmPlaytest, Display, TEXT("PALM_PLAYTEST until line=%d %s %s after=%.2f"), AwaitLine, *Awaited, bCome ? TEXT("there") : TEXT("late"), Now - AwaitBegan);
        UE_LOG(LogPalmPlaytest, Display, TEXT("PALM_PLAYTEST state line=%d %s %s %s"), AwaitLine, *Awaited, bCome ? TEXT("there") : TEXT("late"), *Standing(PC));
        Awaited.Reset();
        Until = Now;
    }

    void BringPed(const FPlayStep& Step, UWorld& World, APlayerController& PC)
    {
        APawn* Pawn = PC.GetPawn();
        const APalmPopulation* People = APalmPopulation::Find(&World);
        APalmPed* Ped = Pawn && People && Step.Args.Num() < 2 ? People->Closest(Pawn->GetActorLocation(), 1.e6f) : nullptr;
        if (Pawn && Step.Args.Num() > 1)
        {
            const EPalmRole Wanted = Step.Args[1] == TEXT("swat") ? EPalmRole::Swat : EPalmRole::Officer;
            double Best = MAX_dbl;
            for (TActorIterator<APalmPed> It(&World); It; ++It)
            {
                const double Far = FVector::DistSquared(It->GetActorLocation(), Pawn->GetActorLocation());
                if (It->GetRole() == Wanted && It->IsAvailable() && Far < Best) { Best = Far; Ped = *It; }
            }
        }
        if (!Ped)
        {
            UE_LOG(LogPalmPlaytest, Warning, TEXT("PALM_PLAYTEST line %d: nobody to bring"), Step.Line);
            return;
        }
        const FVector Ahead = Pawn->GetActorForwardVector().GetSafeNormal2D();
        const FVector Place = PalmAction::Floor(&World, Pawn->GetActorLocation() + Ahead * Step.Number(0, 900.), 94.f, Pawn);
        const bool bThere = Ped->TeleportTo(Place, (-Ahead).Rotation());
        UE_LOG(LogPalmPlaytest, Display, TEXT("PALM_PLAYTEST ped %s at %s%s"), *Ped->GetName(), *Place.ToCompactString(), bThere ? TEXT("") : TEXT(", no room there"));
    }

    void Record(const FString& Name, UWorld& World, double Now)
    {
        if (!World.GetAudioDeviceRaw()) return;                         // run without sound: there is nothing to wait for
        if (!Recording.IsEmpty())
        {
            Picture = Folder / Recording + TEXT(".wav");                // waited for like a picture
            PictureUntil = Now + 60.;
            IFileManager::Get().Delete(*Picture, false, true, true);
            UAudioMixerBlueprintLibrary::StopRecordingOutputToAnyPath(&World, EAudioRecordingExportType::WavFile, Recording, Folder);
            Recording.Reset();
        }
        else if (!Name.IsEmpty())
        {
            Recording = FPaths::MakeValidFileName(Name, TEXT('-'));
            UAudioMixerBlueprintLibrary::StartRecordingOutput(&World, 60.f);
        }
    }

    /** The next one may begin while the last is still on its way to the disk. */
    void Film(const FString& Name, double Now)
    {
        if (!Filming.IsEmpty())
        {
            Picture = Folder / Filming + TEXT(".mp4");                  // waited for like a picture; it has its name once it is whole
            FilmBegan = FPlatformTime::Seconds();
            FilmUntil = FilmBegan + 3060.;                              // by the clock on the wall, as PalmFilmMac counts: 1500 for this one, 1500 for one before it, and a minute
            FilmLook = FilmTold = FilmBegan;
            bFilmPart = false;
            PalmClips::Stop();
            Filming.Reset();
        }
        if (Name.IsEmpty()) return;
        Filming = FPaths::MakeValidFileName(Name, TEXT('-'));
        const FString File = Folder / Filming + TEXT(".mp4");
        IFileManager::Get().Delete(*File, false, true, true);
        if (!PalmClips::Start(File)) Filming.Reset();
        else UE_LOG(LogPalmPlaytest, Display, TEXT("PALM_PLAYTEST films %s"), *Filming);
    }

    void MoveMouse(APlayerController& PC, double Frame)
    {
        const double Part = FMath::Min(1., Frame / MouseLeft);
        const FVector2D Move = Mouse * Part;
        Mouse -= Move;
        MouseLeft = Part < 1. ? MouseLeft - Frame : 0.;
        PC.InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseX, IE_Axis, float(Move.X)));
        PC.InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseY, IE_Axis, float(Move.Y)));
    }

    /** The next step waits for the picture: it shows this moment, not the one after. */
    bool Waiting()
    {
        if (SettleUntil > 0.)
        {
            const double Now = FApp::GetCurrentTime();
            int32 Left = 0;
#if WITH_EDITOR
            Left = FAssetCompilingManager::Get().GetNumRemainingAssets();
#endif
            if (Left) Busy = Now;
            if (Left && Now >= SettleTold)
            {
                UE_LOG(LogPalmPlaytest, Display, TEXT("PALM_PLAYTEST settling, %d to compile"), Left);
                SettleTold = Now + 10.;
            }
            if (Now < SettleUntil && Now - Busy < 3.) return true;      // the work comes in waves
            UE_LOG(LogPalmPlaytest, Display, TEXT("PALM_PLAYTEST settled after %.1f s, %d left"), Now - SettleBegan, Left);
            Longest += Now - SettleBegan;
            SettleUntil = 0.;
            LastFrame = FPlatformTime::Seconds();
        }
        if (DriveUntil > 0. || !Awaited.IsEmpty()) return true;
        if (Picture.IsEmpty()) return false;
        if (IFileManager::Get().FileSize(*Picture) <= 0)
        {
            if (const double Wall = FPlatformTime::Seconds(); FilmUntil > 0. && Wall >= FilmLook)
            {
                FilmLook = Wall + 1.;
                const bool bPart = IFileManager::Get().FileExists(*FPaths::Combine(FPaths::GetPath(Picture), TEXT(".") + FPaths::GetCleanFilename(Picture) + TEXT(".part")));     // PalmFilmMac's name for it
                if (bFilmPart && !bPart && IFileManager::Get().FileSize(*Picture) <= 0) FilmUntil = Wall;       // thrown away, not renamed: it is lost, nothing more will come
                bFilmPart |= bPart;
                if (!PalmClips::IsBusy() && IFileManager::Get().FileSize(*Picture) <= 0) FilmUntil = Wall;       // nothing is on its way any more: it never began, or was gone too soon to be seen
                if (Wall >= FilmTold + 60.)
                {
                    FilmTold = Wall;
                    UE_LOG(LogPalmPlaytest, Display, TEXT("PALM_PLAYTEST waits for the film, %.0f s so far"), Wall - FilmBegan);
                }
            }
            if (FilmUntil > 0. ? FPlatformTime::Seconds() < FilmUntil : FApp::GetCurrentTime() < PictureUntil) return true;
            bGood = false;
            UE_LOG(LogPalmPlaytest, Error, TEXT("PALM_PLAYTEST no picture %s"), *Picture);
        }
        else UE_LOG(LogPalmPlaytest, Display, TEXT("PALM_PLAYTEST shot %s"), *Picture);
        Picture.Reset();
        FilmUntil = 0.;
        LastFrame = FPlatformTime::Seconds();                           // writing it is not the game's frame time
        return false;
    }

    void Note(double Frame)
    {
        Frames.Add(Frame * 1000.);
        Game += FPlatformTime::ToMilliseconds(GGameThreadTime);
        Render += FPlatformTime::ToMilliseconds(GRenderThreadTime);
        Rhi += FPlatformTime::ToMilliseconds(GRHIThreadTime);
        Gpu += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
        Draws += GNumDrawCallsRHI[0];
        Triangles += GNumPrimitivesDrawnRHI[0];
        // How much of the picture's width and height is really drawn: the console's own number, or what the engine picks when it may choose.
        static const IConsoleVariable* const Asked = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
        FDynamicResolutionStateInfos Infos;
        GEngine->GetDynamicResolutionCurrentStateInfos(Infos);
        const double Drawn = Infos.Status == EDynamicResolutionStatus::Enabled ? 100. * Infos.ResolutionFractionApproximations[GDynamicPrimaryResolutionFraction] :
            Asked ? double(Asked->GetFloat()) : 100.;
        Sharp += Drawn;
        LeastSharp = FMath::Min(LeastSharp, Drawn);
    }

    void Tell()
    {
        const int32 Count = FMath::Max(1, Frames.Num());
        Frames.Sort();
        double Sum = 0.;
        int32 Long = 0;
        for (const double Ms : Frames) { Sum += Ms; Long += Ms > 50.; }
        auto Part = [this](double P) { return Frames.Num() ? Frames[FMath::Min(Frames.Num() - 1, int32(P * Frames.Num()))] : 0.; };
        const FString Line = FString::Printf(TEXT("{\"name\": \"%s\", \"fps\": %.1f, \"ms\": %.1f, \"ms95\": %.1f, \"ms99\": %.1f, \"worst\": %.1f, \"over50ms\": %d, ")
            TEXT("\"game\": %.1f, \"render\": %.1f, \"rhi\": %.1f, \"gpu\": %.1f, \"draws\": %.0f, \"triangles\": %.0f, \"sharp\": %.0f, \"least_sharp\": %.0f, \"memory_mb\": %.0f, \"objects\": %d}"),
            *Measuring.ReplaceCharWithEscapedChar(), Sum > 0. ? 1000. * Frames.Num() / Sum : 0., Sum / Count, Part(.95), Part(.99), Part(1.), Long,
            Game / Count, Render / Count, Rhi / Count, Gpu / Count, Draws / Count, Triangles / Count, Sharp / Count, Frames.Num() ? LeastSharp : 0.,
            FPlatformMemory::GetStats().UsedPhysical / 1048576., GUObjectArray.GetObjectArrayNumMinusAvailable());
        Results.Add(Line);
        UE_LOG(LogPalmPlaytest, Display, TEXT("PALM_PLAYTEST measure %s"), *Line);
        Measuring.Reset();
        Save();                                                         // now, in case the rest of the script crashes
    }

    void Save() const
    {
        FFileHelper::SaveStringToFile(TEXT("[\n") + FString::Join(Results, TEXT(",\n")) + TEXT("\n]\n"), *(Folder / TEXT("results.json")),
            FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    }

    bool Finish(bool bWell, const TCHAR* How)
    {
        Save();
        UE_LOG(LogPalmPlaytest, Display, TEXT("PALM_PLAYTEST %s, step %d of %d, %.1f s"), How, Next, Steps.Num(), FApp::GetCurrentTime() - Began);
        float Rest = .1f;
        const bool bQuick = FParse::Value(FCommandLine::Get(), TEXT("PalmPlaytestQuit="), Rest);
        if (bWell && !bQuick) { FPlatformMisc::RequestExitWithStatus(false, 0); return false; }     // after a mistake always the quick way: the slow one says 0 on a Mac
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([bWell, Since = FPlatformTime::Seconds(), Told = FPlatformTime::Seconds()](float) mutable
        {
            // The films the game takes by itself may still wait for a busy disk. In PalmClips::Finish the game would stand still for them, and after four minutes the engine takes it for hung.
            const bool bAll = PalmClips::Rests();
            if (const double Wall = FPlatformTime::Seconds(); !bAll && Wall - Since < 3060.)
            {
                // The script is through, and what the city does from here on is no part of the test: it stands still, and the log with it.
                if (UWorld* const World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr) UGameplayStatics::SetGamePaused(World, true);
                if (Wall >= Told + 60.) { Told = Wall; UE_LOG(LogPalmPlaytest, Display, TEXT("PALM_PLAYTEST waits for the last films, %.0f s so far"), Wall - Since); }
                return true;
            }
            PalmClips::Finish();
            if (bWell && (!bAll || PalmClips::Lost())) UE_LOG(LogPalmPlaytest, Error, TEXT("PALM_PLAYTEST ends as a mistake: %d films lost, %s"), PalmClips::Lost(), bAll ? TEXT("none left") : TEXT("some never got done"));
            Leave(bWell && bAll && !PalmClips::Lost());        // a film that was lost after the last step is a mistake too
            return false;
        }), FMath::Max(.1f, Rest));
        return false;
    }
};

FDelayedAutoRegisterHelper GPalmPlaytestStart(EDelayedRegisterRunPhase::EndOfEngineInit, []
{
    FString Name;
    if (!IsRunningGame() || !FParse::Value(FCommandLine::Get(), TEXT("PalmPlaytest="), Name)) return;
    const TSharedRef<FPalmPlaytest> Test = MakeShared<FPalmPlaytest>();
    if (!Test->Load(Name)) return Leave(false);
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Test](float) { return Test->Tick(); }));
});

}

#endif
