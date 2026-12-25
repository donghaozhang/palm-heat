#include "PalmFace.h"

#include "GulfCharacter.h"
#include "PalmCityState.h"
#include "PalmFear.h"
#include "PalmPed.h"
#include "PalmVehicle.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

namespace
{
TAutoConsoleVariable<int32> CVarPalmFace(TEXT("palm.Face"), 1, TEXT("1 = who is near the lens has an expression: he smiles, pants, winces, is afraid. 0 = only his eyes, his lids and the jaw of who speaks move. At once."));
TAutoConsoleVariable<float> CVarPalmFaceMuch(TEXT("palm.Face.Much"), 1.f, TEXT("How strong the expressions are, 0 to 1.5. At once."));

// Where the muscles are in each of them, and how many seconds the way there takes.
struct FPalmMienKind { const TCHAR* Name; float At[FPalmExpression::Muscles]; float Takes; };
const FPalmMienKind PalmMiens[int32(EPalmMien::Num)] =
{
    //                 inner  outer  knit  squint corner  wide  bared pressed jaw    lids   lower
    { TEXT("calm"),  { 0.f,   0.f,   0.f,  0.f,   .04f,  0.f,  0.f,  0.f,   0.f,    0.f,   0.f  }, .42f },
    { TEXT("smile"), { .14f,  .20f,  0.f,  .70f,  .90f,  .18f, .06f, 0.f,   .014f,  .07f,  .45f }, .20f },
    { TEXT("stern"), { -.28f, -.12f, .45f, .25f,  -.18f, 0.f,  0.f,  .55f,  0.f,    .05f,  .25f }, .34f },
    { TEXT("tense"), { .18f,  -.08f, .55f, .22f,  -.22f, .14f, .04f, .25f,  .004f,  -.05f, .12f }, .26f },
    { TEXT("drive"), { -.10f, -.04f, .26f, .34f,  -.04f, 0.f,  0.f,  .22f,  0.f,    .06f,  .28f }, .40f },
    { TEXT("fear"),  { 1.f,   .38f,  .75f, 0.f,   -.60f, .42f, .04f, 0.f,   .125f,  -.38f, 0.f  }, .085f },
    { TEXT("shock"), { .75f,  .70f,  0.f,  0.f,   -.05f, .12f, 0.f,  0.f,   .060f,  -.34f, 0.f  }, .06f },
    { TEXT("pain"),  { -.45f, -.45f, 1.f,  1.f,   .02f,  1.f,  1.15f, 0.f,  .034f,  .97f,  1.f  }, .035f },     // behind dark glasses only the lower half of the face can tell
    { TEXT("spent"), { .42f,  .06f,  .30f, .16f,  -.14f, .10f, .06f, 0.f,   .040f,  .05f,  .10f }, .30f },
    { TEXT("gone"),  { .08f,  .04f,  0.f,  0.f,   -.08f, 0.f,  0.f,  0.f,   .040f,  0.f,   0.f  }, .50f }
};
// A brow is quicker than a mouth, and the lids are quicker than both.
constexpr float PalmMienTime[FPalmExpression::Muscles] = { .85f, .85f, .85f, 1.f, 1.15f, 1.1f, 1.f, 1.1f, .9f, .7f, .9f };
constexpr float PalmPupil = .36f;           // of the iris, as it is painted

#if !UE_BUILD_SHIPPING
int32 GPalmFaceTry = INDEX_NONE;            // everybody shows this one
FAutoConsoleCommand CmdPalmFaceTry(TEXT("palm.Face.Try"), TEXT("palm.Face.Try calm|smile|stern|tense|drive|fear|shock|pain|spent|gone: whoever is near the lens makes this face. Without a name: each his own again."),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
    {
        GPalmFaceTry = INDEX_NONE;
        for (int32 I = 0; I < int32(EPalmMien::Num); ++I) if (Args.Num() && Args[0] == PalmMiens[I].Name) GPalmFaceTry = I;
    }));
#endif
}

bool FPalmExpression::IsOn() { return CVarPalmFace.GetValueOnGameThread() != 0; }
const TCHAR* FPalmExpression::Name(EPalmMien Mien) { return Mien < EPalmMien::Num ? PalmMiens[int32(Mien)].Name : TEXT("none"); }

/** The same bookkeeping as in the chest (FPalmBody): so the mouth is open for as long as the chest heaves. */
float FPalmExpression::Panting(float Puff, float Speed, float Dt)
{
    return FMath::Clamp(Puff + (Speed > 430.f ? Dt / 7.f : Speed > 250.f ? Dt / 40.f : -Dt / 14.f), 0.f, 1.f);
}

void FPalmJolt::Step(const APalmVehicle* Car, bool bHeard, double Now, float Dt)
{
    const float Goes = Car ? Car->GetSpeedKmh() : 0.f, Lost = Car ? Rode - Goes : 0.f;       // brakes take four off it in that time
    const float This = FMath::Clamp(.45f + Lost / 50.f, .65f, 1.25f);
    if (Car && (bHeard || Lost > 14.f) && Now > At + .5) { At = Now; Much = This; }
    else if (Now < At + .15) Much = FMath::Max(Much, This);          // the street may hear it before the wheels have stopped
    Rode = !Car ? 0.f : FMath::Max(Goes, FMath::Lerp(Goes, Rode, FMath::Exp(-Dt / .1f)));
}

/** What he has reason to show just now, and how much of it. */
EPalmMien FPalmExpression::Judge(const FCase& Case, double Now, float& OutMuch)
{
    OutMuch = 1.f;
    const AGulfCharacter* const Hero = Cast<AGulfCharacter>(Case.Who);
    const APalmPed* const Ped = Cast<APalmPed>(Case.Who);
    if (!Case.bAlive) return EPalmMien::Gone;
    if (Hero)
    {
        FVector From;
        const float Hurt = Hero->HurtShown(From);
        if (Hurt > HurtWas + .12f) { Hurts = Now + .36 + .3 * Hurt; HurtMuch = FMath::Clamp(.72f + .5f * Hurt, 0.f, 1.f); }       // there in a tenth of a second, held for some four, and then it goes
        HurtWas = Hurt;
    }
    // In a crash the fright comes first, whatever it has cost him.
    if (Case.Since < .7f + .9f * Case.Jolt) { OutMuch = Case.Jolt; return EPalmMien::Shock; }
    if (Now < Hurts) { OutMuch = HurtMuch; return EPalmMien::Pain; }
    if (Ped && Now >= NextLook)
    {
        NextLook = Now + .12;
        const UPalmFear* const Fear = UPalmFear::Of(Ped->GetWorld());
        EPalmPose Pose = EPalmPose::None;
        float Rush = 0.f;
        bAfraid = Fear && Fear->PoseOf(*Ped, false, Pose, Rush);
        bPanics = bAfraid && (Rush > 1.7f || PalmPose::Frights(Pose));      // who catches his breath already, or telephones, is only worried
    }
    if (Case.bBang && Startled < 0.) Startled = Now + .5;
    else if (!Case.bBang && Now > Startled) Startled = -1.;
    const bool bOfficer = Ped && Ped->IsOfficer();
    if (Now < Startled) { OutMuch = bOfficer ? .5f : Hero ? .6f : 1.f; return EPalmMien::Shock; }
    if (bPanics) return EPalmMien::Fear;
    if (bAfraid) { OutMuch = .9f; return EPalmMien::Tense; }
    if (Case.Car)
    {
        if (Hero && Hero->GetWantedLevel() > 0) { OutMuch = FMath::Min(1.f, .55f + .15f * Hero->GetWantedLevel()); return EPalmMien::Tense; }
        OutMuch = Case.Car->GetSpeedKmh() > 9.f ? 1.f : .55f;
        return EPalmMien::Drive;
    }
    if (Hero && Hero->IsAiming()) { OutMuch = .9f; return EPalmMien::Drive; }
    if (Hero && Hero->GetWantedLevel() > 0 && !Hero->IsSearching()) { OutMuch = FMath::Min(1.f, .5f + .15f * Hero->GetWantedLevel()); return EPalmMien::Tense; }
    // They meet with a smile. It fades to a trace of one while they talk, and comes back now and then and at the end.
    if (Case.bTalks && !bTalked) { Smiles = Now + FMath::FRandRange(1.6f, 2.8f); Frowns = Now + FMath::FRandRange(.12f, .3f); }
    else if (!Case.bTalks && bTalked) Smiles = Now + FMath::FRandRange(.7f, 1.4f);
    else if (Case.bTalks && Now > Again) Smiles = Now + FMath::FRandRange(.9f, 2.f);
    if (Smiles > Again - 1.) Again = Smiles + FMath::FRandRange(1.5f, 4.5f);
    bTalked = Case.bTalks;
    if (Now > Frowns && (Case.bTalks || Now < Smiles))
    {
        OutMuch = (Now < Smiles ? 1.f : .30f) * (bOfficer ? .30f : Hero ? .75f : 1.f);
        if (!bOfficer || Now < Smiles) return EPalmMien::Smile;
    }
    OutMuch = 1.f;
    return bOfficer ? EPalmMien::Stern : EPalmMien::Calm;
}

void FPalmExpression::Step(const FCase& Case, double Now, float Dt)
{
    if (!bSeeded)
    {
        bSeeded = true;
        FRandomStream His(GetTypeHash(Case.Who ? Case.Who->GetFName() : NAME_None));
        Uneven = His.FRandRange(.07f, .17f) * (His.FRand() < .5f ? -1.f : 1.f);
        Clock = His.FRandRange(0.f, 90.f);
        Breath = His.FRand();
        NextWhim = Now + FMath::FRandRange(1.5f, 5.f);
    }
    Clock += Dt;
    float Share = 1.f;
    EPalmMien To = Judge(Case, Now, Share);
#if !UE_BUILD_SHIPPING
    if (GPalmFaceTry != INDEX_NONE) { To = EPalmMien(GPalmFaceTry); Share = 1.f; }
#endif
    if (To != Is)
    {
        // Fright and pain are there at once. They leave slowly, whatever comes after them.
        const bool bSharp = Is == EPalmMien::Pain || Is == EPalmMien::Fear || Is == EPalmMien::Shock;
        Slow = bSharp && PalmMiens[int32(To)].Takes > .1f ? FMath::Max(.34f, PalmMiens[int32(To)].Takes) : PalmMiens[int32(To)].Takes;
        Is = To;
    }
    Much = Share;
    const float Strong = FMath::Clamp(CVarPalmFaceMuch.GetValueOnGameThread(), 0.f, 1.5f);
    const bool bSharp = To == EPalmMien::Pain || To == EPalmMien::Fear || To == EPalmMien::Shock;
    float Goal[Muscles];
    for (int32 I = 0; I < Muscles; ++I) Goal[I] = FMath::Lerp(PalmMiens[0].At[I], PalmMiens[int32(To)].At[I], Much);

    // Out of breath: the mouth stays open, further with every breath out, the brows go up in the middle.
    const float Pants = To == EPalmMien::Spent ? 1.f : Case.bAlive ? FMath::SmoothStep(.12f, .75f, Case.Puff) : 0.f;
    Breath += Dt * FMath::Lerp(.245f, .72f, Pants);
    Breath -= FMath::FloorToFloat(Breath);
    const float Out = Breath < .42f ? .5f - .5f * FMath::Cos(PI * Breath / .42f) : .5f + .5f * FMath::Cos(PI * (Breath - .42f) / .58f);       // 0 empty, 1 the chest is full
    if (Pants > 0.f)
    {
        if (!bSharp) for (int32 I = 0; I < Opens; ++I) Goal[I] = FMath::Lerp(Goal[I], PalmMiens[int32(EPalmMien::Spent)].At[I], .85f * Pants);
        Goal[Opens] += Pants * (.040f + .088f * Out) * (To == EPalmMien::Pain ? .3f : 1.f);
        Goal[Bared] += .12f * Pants * Out;
        Goal[Pressed] *= 1.f - Pants;
    }
    // The blow itself shuts his eyes and bares his teeth. Then he sees what has happened.
    if (To == EPalmMien::Shock && Case.Since < 3.f)
    {
        Goal[Opens] += .055f;
        const float Winces = 1.f - FMath::SmoothStep(.12f, .28f, Case.Since);
        const float Shuts[Muscles] = { -.35f, -.35f, 1.f, 1.f, 0.f, .9f, 1.05f, 0.f, .026f, .98f, 1.f };
        for (int32 I = 0; I < Muscles; ++I) Goal[I] = FMath::Lerp(Goal[I], Shuts[I], Winces);
    }

    if (Case.bAlive)
    {
        // Who speaks purses his lips for one sound and draws them wide for the next, and his brows go up with the word that matters.
        if (Case.bSays)
        {
            if (Case.Sound != LastSound) { LastSound = Case.Sound; Shape = FMath::FRandRange(-.62f, .48f); }
            if (Now >= NextBeat)
            {
                NextBeat = Now + FMath::FRandRange(.5f, 1.4f);
                BeatEnds = Now + FMath::FRandRange(.16f, .42f);
                BeatIn = FMath::FRandRange(.10f, .50f);
                BeatOut = FMath::FRandRange(.05f, .45f);
            }
            Goal[Wide] += Shape;
            Goal[Pressed] *= .3f;
            if (!bSharp && Now < BeatEnds) { Goal[Inner] += BeatIn; Goal[Outer] += BeatOut; }
        }
        // And without a reason: every few seconds he presses his lips, lifts a brow, draws a corner of the mouth in or narrows his eyes. In between nothing rests quite.
        else if (!bSharp && Now >= NextWhim)
        {
            NextWhim = Now + FMath::FRandRange(2.2f, 6.5f);
            WhimEnds = Now + FMath::FRandRange(.35f, 1.1f);
            Whim = FMath::RandRange(0, 4);
            WhimMuch = FMath::FRandRange(.35f, .75f);
        }
        if (!bSharp && Now < WhimEnds)
        {
            if (Whim == 0) Goal[Pressed] += WhimMuch;
            else if (Whim == 1) { Goal[Outer] += WhimMuch * .7f; Goal[Inner] += WhimMuch * .45f; }
            else if (Whim == 2) { Goal[Corner] += WhimMuch * .4f; Goal[Pressed] += WhimMuch * .5f; }
            else if (Whim == 3) { Goal[Squint] += WhimMuch * .7f; Goal[Knit] += WhimMuch * .4f; }
            else { Goal[Wide] -= WhimMuch * .55f; Goal[Pressed] += WhimMuch * .3f; }
        }
        Goal[Inner] += .10f * FMath::PerlinNoise1D(Clock * .43f);
        Goal[Outer] += .09f * FMath::PerlinNoise1D(Clock * .37f + 17.f);
        Goal[Corner] += .08f * FMath::PerlinNoise1D(Clock * .31f + 41.f);
        Goal[Knit] += .08f * FMath::Max(0.f, FMath::PerlinNoise1D(Clock * .29f + 63.f));
        // Fear trembles.
        if (To == EPalmMien::Fear) { Goal[Opens] += .016f * FMath::Sin(Clock * 41.f) * FMath::PerlinNoise1D(Clock * 1.7f) + .03f * Out; Goal[Corner] += .10f * FMath::PerlinNoise1D(Clock * 7.f); }
    }

    for (int32 I = 0; I < Muscles; ++I)
    {
        const float Takes = Case.bSays && (I == Wide || I == Pressed) ? .055f : (I == Inner || I == Outer) && Now < BeatEnds ? FMath::Min(Slow, .09f) : I == Opens && Pants > .3f ? FMath::Min(Slow, .12f) : Slow * PalmMienTime[I];
        FMath::CriticallyDampedSmoothing(At[I], By[I], Goal[I] * Strong, 0.f, Dt, Takes);
    }
    // Blood goes to the face of who has run, and it takes a while to leave it. In the dark the pupils are wide, and in a fright.
    Blood = FMath::Lerp(FMath::Max(Pants, To == EPalmMien::Pain ? .45f : 0.f), Blood, FMath::Exp(-Dt / 1.6f));
    Cross = FMath::Lerp(FMath::Clamp(FMath::Atan2(3.35f, FMath::Max(Case.Far, 20.f)), 0.f, .11f), Cross, FMath::Exp(-Dt / .05f));
    const float Wider = FMath::Lerp(.80f, 1.36f, PalmCity::Dark(Case.Who)) * (To == EPalmMien::Fear || To == EPalmMien::Shock ? 1.15f : 1.f);
    Pupil = FMath::Lerp(FMath::Loge(PalmPupil) / FMath::Loge(FMath::Clamp(PalmPupil * Wider, .16f, .66f)) - 1.f, Pupil, FMath::Exp(-Dt / .45f));

    Flesh = FVector4(Cross, Pupil, Blood * FMath::Min(Strong, 1.f), Uneven + (Now < WhimEnds && (Whim == 1 || Whim == 2) ? 1.6f * Uneven : 0.f));
    Brow = FVector4(At[Inner], At[Outer], FMath::Clamp(At[Knit], 0.f, 1.2f), FMath::Clamp(At[Squint], 0.f, 1.2f));
    Mien = FVector4(FMath::Clamp(At[Corner], -1.f, 1.2f), FMath::Clamp(At[Wide], -1.f, 1.2f), FMath::Clamp(At[Bared], 0.f, 1.2f), FMath::Clamp(At[Pressed], 0.f, 1.2f));
    Jaw = FMath::Clamp(At[Opens], 0.f, .18f);
    Lid = FMath::Clamp(At[Lids], -.42f, 1.f);
    Low = FMath::Clamp(At[Lower], 0.f, 1.f);
}
