#include "PalmSquadTalk.h"
#include "GulfCharacter.h"
#include "PalmPed.h"
#include "PalmSound.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

namespace
{
TAutoConsoleVariable<int32> CVarSquadTalk(TEXT("palm.Squad.Talk"), 1, TEXT("0: the police only shout, without words, and shoot whether he has a gun out or not"));

constexpr double Between = 2.2, Urgent = .8, Again = 9., Heard = 3000.;

struct FSaying { const TCHAR* Name; bool bUrgent; const TCHAR* Words[3]; };
const FSaying Sayings[] = {
    { TEXT("Stop"), false, { TEXT("Stop right there!"), TEXT("Police! Don't move!") } },
    { TEXT("DropIt"), false, { TEXT("Drop the gun!"), TEXT("Gun down, now!") } },
    { TEXT("HandsUp"), true, { TEXT("Hands where I can see them!"), TEXT("Stay still. I'm coming to you.") } },
    { TEXT("Left"), false, { TEXT("Go round the left!") } },
    { TEXT("Right"), false, { TEXT("Go round the right!") } },
    { TEXT("CoverMe"), false, { TEXT("Reloading, cover me!"), TEXT("I'm out, cover me!") } },
    { TEXT("ManDown"), true, { TEXT("Officer down!") } },
    { TEXT("Grenade"), true, { TEXT("Grenade! Get back!") } },
    { TEXT("Lost"), false, { TEXT("I lost him. Spread out!") } },
    { TEXT("Search"), false, { TEXT("Check behind those cars.") } },
    { TEXT("Nothing"), false, { TEXT("Nothing here.") } },
    { TEXT("There"), true, { TEXT("There he is!") } },
    { TEXT("Away"), false, { TEXT("He's driving off!") } },
    { TEXT("Backup"), false, { TEXT("We need more units here!") } },
    { TEXT("WhatWasThat"), false, { TEXT("What was that?") } },
    { TEXT("Back"), true, { TEXT("Get back!") } } };
static_assert(UE_ARRAY_COUNT(Sayings) == int32(EPalmLine::Num), "One row for each line");
}

bool FPalmSquadTalk::On() { return CVarSquadTalk.GetValueOnGameThread() != 0; }

bool FPalmSquadTalk::Say(APalmPed& Who, AGulfCharacter& Hero, EPalmLine Line)
{
    if (!On() || !Who.IsAvailable()) return false;
    const FSaying& Its = Sayings[int32(Line)];
    double& Said = SaidAt[int32(Line)];
    const double Now = Who.GetWorld()->GetTimeSeconds();
    if (Now < LastAt + (Its.bUrgent ? Urgent : Between) || (Said > 0. && Now < Said + Again)) return false;
    // In a car he listens to the one at his door, and the words of that one stay until he has read them.
    if ((!Hero.IsPlayerControlled() && Line != EPalmLine::Away) || Who.bAtCar) return false;
    if (FVector::DistSquared2D(Who.GetActorLocation(), Hero.GetActorLocation()) > (Line == EPalmLine::Away ? 4. : 1.) * Heard * Heard) return false;
    LastAt = Said = Now;

    int32 Ways = 0;
    while (Ways < UE_ARRAY_COUNT(Its.Words) && Its.Words[Ways]) ++Ways;
    Hero.Feedback(Who.ContextLabel() + TEXT(": ") + Its.Words[FMath::RandHelper(Ways)], 1.9f);
    // The same few recordings for all of them: each has his own height, so one can tell them apart.
    UPalmSound::Play(&Who, Who.GetRole() == EPalmRole::Swat ? TEXT("swat_shout") : TEXT("cop_shout"), Who.GetActorLocation() + FVector(0., 0., 60.), .6f, .94f + .02f * (Who.GetRosterIndex() % 7));
    if (Hero.GetWantedLevel() < 2 && Who.GetVelocity().SizeSquared2D() < 25.) Who.Motion.Gesture(TEXT("Talk"));        // not with a gun up: it would come down
    UE_LOG(LogTemp, Display, TEXT("PALM_SQUAD says man=%d line=%s t=%.2f"), Who.GetRosterIndex(), Its.Name, Now);
    return true;
}
