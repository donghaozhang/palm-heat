#pragma once

#include "CoreMinimal.h"

class AGulfCharacter;
class APalmPed;

enum class EPalmLine : uint8 { Stop, DropIt, HandsUp, Left, Right, CoverMe, ManDown, Grenade, Lost, Search, Nothing, There, Away, Backup, WhatWasThat, Back, Num };

/**
 * What the police call out, for the line under the picture; the voice is one of the few shouts there are. One at a time, and none of them again too soon.
 * One of these belongs to UPalmSquad. palm.Squad.Talk 0: they only shout, as before.
 */
struct FPalmSquadTalk
{
    static bool On();
    /** False: somebody else has only just called, or he has said so a moment ago, or he is too far off to be heard. */
    bool Say(APalmPed& Who, AGulfCharacter& Hero, EPalmLine Line);
    void Reset() { *this = FPalmSquadTalk(); }

private:
    double LastAt = -100.;
    double SaidAt[int32(EPalmLine::Num)] = {};
};
