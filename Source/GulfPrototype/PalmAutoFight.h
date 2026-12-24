#pragma once

#include "CoreMinimal.h"
#include "PalmAutoNet.h"
#include "PalmSquadCover.h"

class AGulfCharacter;
class APalmPed;
class APlayerController;

// A fight with the police while he plays by himself, as a player fights: down behind a parked car, up and out past its end, two or three shots, down again,
// a new magazine, and another car when they come round this one. It only says what he wants; UPalmAuto presses the keys, so his bullets go where he looks.
class FPalmAutoFight
{
public:
    enum class EStage : uint8 { Goes, Low, Out, Shoots, Back, Done, Lost };

    /** False: nobody to shoot at from here, or no car to hide behind. bAnyhow: he was asked to, and does without the car. */
    bool Begin(const AGulfCharacter& Hero, double Clock, bool bAnyhow);
    FPalmAutoWish Step(const AGulfCharacter& Hero, const APlayerController& PC, double Clock);
    /** He does not get to his place. */
    void Stuck(const AGulfCharacter& Hero, double Clock);
    /** What he is at does not run out in a pause. */
    void Shift(double Seconds) { BeganAt += Seconds; Since += Seconds; NextShot += Seconds; }
    EStage At() const { return Stage; }
    /** He sits behind his car for a while and gets his breath back: time for a picture of him from beside the road. */
    bool MayFilm() const { return bRests; }

private:
    struct FFoe { TWeakObjectPtr<const APalmPed> Ped; FVector At = FVector::ZeroVector; double Away = 0.; };
    struct FSpoilt { FVector At; double Until; };

    EStage Stage = EStage::Done;
    FPalmCover Cover;                                       // Behind is empty: he has none
    TArray<FFoe, TInlineAllocator<8>> Foes;                 // the nearest first
    TArray<FSpoilt, TInlineAllocator<8>> Spoilt;            // cars that did not hide him
    TWeakObjectPtr<const APalmPed> Target;
    double BeganAt = 0., Since = 0., LooksAt = 0., NextShot = 0., Rest = 0., SeenFor = 0., Limit = 0., AimedAt = 0., NobodyFrom = -1., CoverAt = 0.;
    float HealthAt = 100.f, Phase = 0.f;
    int32 Moves = 0, Rounds = 0, Shots = 0, Burst = 0, Fallen = 0, Gun = 0;
    bool bAnyhowToo = false, bDraws = false, bReloads = false;
    bool bRests = false, bRested = false;                   // once in a fight
    bool bLobs = false, bLobbed = false;                    // a grenade this time; one is enough for one fight
    double LobbedAt = -1.;
    FVector Was = FVector::ZeroVector;

    void Turn(EStage To, double Clock) { Stage = To; Since = Clock; }
    void Look(const AGulfCharacter& Hero);
    /** Behind which car now. */
    bool Take(const AGulfCharacter& Hero, double Clock);
    void MoveOn(const AGulfCharacter& Hero, double Clock, const TCHAR* Why);
    void End(const AGulfCharacter& Hero, EStage How, double Clock, const TCHAR* Why);
    /** Far enough off, and nobody near who has nothing to do with it. */
    static bool MayLob(const AGulfCharacter& Hero, const FVector& At);
    static bool Sees(const AGulfCharacter& Hero, const FVector& From, const FFoe& Foe);
    /** The nearest one he could hit from there. */
    const FFoe* Pick(const AGulfCharacter& Hero, const FVector& From) const;
};
