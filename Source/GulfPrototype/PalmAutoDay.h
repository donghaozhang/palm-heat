#pragma once

#include "CoreMinimal.h"
#include "PalmAutoNet.h"

class AGulfCharacter;
class APalmPed;

enum class EPalmErrand : uint8 { Beach, Sunset, Cone, Friend, Sights, Coins, Music, Fares, Cruise, Race, Rob, Trouble, Num };

// What he does with his day while he plays by himself: one errand after the other, whatever he has not done for a while and is not far off. Those on foot
// this does step by step, saying where to and what to look at; the others belong to UPalmAuto, which has the car and the guns.
class FPalmAutoDay
{
public:
    enum class EStage : uint8 { Thinks, Acts, Done, Failed };

    bool bStreet = true;            // he listens to the musicians and takes pictures, too
    bool bRaces = true;             // and now and then he wants to see what a car can do
    bool bLively = true;            // rather what is near than what is far, not one drive after the other, and a stop on a long way
    bool bClock = true;             // the sunset while the sun goes down, and in the rain rather in a car than on the beach
    bool bPatient = false;          // at first and after every drive two things on foot, before he looks for a car again
    bool bEase = false;             // once he has turned to something he does not turn again for a few degrees
    int32 Walked = 0, Missed = 0;   // since then: what he has done on foot, and what came to nothing
    bool WantsWalk() const { return bPatient && Walked < 2 && Missed < 3; }
    /** He begins, or has just got out of a car. */
    void Afresh() { What = EPalmErrand::Beach; Stage = EStage::Done; Walked = Missed = 0; }
    /** He goes to a car without an errand: then for a drive, not only to get out of it again. */
    void Drives() { What = EPalmErrand::Cruise; Stage = EStage::Done; }

    /** What he feels like now. bTrouble: he may break the peace. */
    EPalmErrand Next(const AGulfCharacter& Hero, const FPalmAutoNet& Net, double Clock, bool bTrouble, double& OutScore) const;
    void Did(EPalmErrand What, double Clock);
    /** The police were after him: that was trouble enough for a while. */
    void Upset() { Calm = 0; }

    void Begin(EPalmErrand What, const AGulfCharacter& Hero, double Clock);
    FPalmAutoWish Step(const AGulfCharacter& Hero, FPalmAutoNet& Net, double Clock);
    void Stuck(const AGulfCharacter& Hero, FPalmAutoNet& Net, double Clock);
    void Shift(double Seconds) { BeganAt += Seconds; ActAt += Seconds; PauseAt += Seconds; }

    EStage At() const { return Stage; }
    EPalmErrand Which() const { return What; }
    /** He stands and looks at something: the picture stays behind him. */
    bool KeepsView() const { return Stage == EStage::Acts && Acts.IsValidIndex(Now) && Acts[Now].Do == EAct::Stands && Acts[Now].Pose == EPalmPose::None; }

    /** For the film: whom he has to do with just now, or nobody; he stands and looks at something; and a number that is another as soon as he begins something new. */
    const AActor* Talks(const FVector& From) const;
    bool Looks() const { return Stage == EStage::Acts && Acts.IsValidIndex(Now) && Acts[Now].Do == EAct::Stands; }
    int32 Count() const { return Now * 8 + Pauses; }
    /** He has not found his way yet. */
    bool Ponders() const { return Stage == EStage::Thinks || (Stage == EStage::Acts && Acts.IsValidIndex(Now) && !bReady && (Acts[Now].Do == EAct::Follows || Acts[Now].Do == EAct::Together)); }
    /** How far to the place where he will stop, cm; very large if he does not. */
    double Rest(const FVector& From, const FPalmAutoNet& Net) const;

    static bool IsOnFoot(EPalmErrand What) { return What < EPalmErrand::Fares; }
    static bool IsInCar(EPalmErrand What) { return What == EPalmErrand::Fares || What == EPalmErrand::Cruise || What == EPalmErrand::Race; }
    static const TCHAR* Name(EPalmErrand What);
    static bool Named(const FString& Text, EPalmErrand& Out);
    /** What he thinks when he sets out. */
    static const TCHAR* Line(EPalmErrand What);

private:
    // Follows: over the net to a node. Direct: straight to a place. Shore: on towards the sea until his feet are wet. Meets, Buys: at Whom. Together: some way
    // on, at a walk. Towers: he finds the tallest thing about and then looks at it. Listens: to Whom, who plays.
    enum class EAct : uint8 { Follows, Direct, Shore, Stands, Meets, Buys, Together, Bye, Towers, Listens };
    struct FAct
    {
        EAct Do = EAct::Stands;
        int32 Node = INDEX_NONE;
        FVector At = FVector::ZeroVector;
        FRotator From = FRotator::ZeroRotator, To = FRotator::ZeroRotator;      // where he looks, and where at the end
        float Seconds = 0.f;
        bool bSlow = false, bSoft = false;                                      // soft: without this one the errand is still done
        EPalmPose Pose = EPalmPose::None;                                       // while he stands
    };

    EPalmErrand What = EPalmErrand::Beach, Before = EPalmErrand::Num, Earlier = EPalmErrand::Num;     // now; the last one; the one before that
    EStage Stage = EStage::Done;
    TArray<FAct, TInlineAllocator<8>> Acts;
    int32 Now = 0, Tries = 0, Calm = 0;
    bool bReady = false, bAsked = false, bTapped = false, bStaysTurned = false;
    double BeganAt = 0., ActAt = 0., Limit = 0.;
    double PauseAt = 0., PauseEnds = 0., PauseYaw = 0.;     // on a long way he stops for a moment
    int32 Pauses = 0;
    double Last[int32(EPalmErrand::Num)] = {-1.e4, -1.e4, -1.e4, -1.e4, -1.e4, -1.e4, -1.e4, -1.e4, -1.e4, -1.e4, -1.e4, -1.e4};
    FPalmAutoWay Way;
    TWeakObjectPtr<const APalmPed> Whom;
    FVector Mark = FVector::ZeroVector, Start = FVector::ZeroVector;

    bool Plan(const AGulfCharacter& Hero, const FPalmAutoNet& Net);
    bool Seaside(const AGulfCharacter& Hero, const FPalmAutoNet& Net);
    void GoTo(const AGulfCharacter& Hero, const FPalmAutoNet& Net, const FVector& Place);
    void Turn(double Clock);
    /** He stands there for a moment, on his way to something else. */
    bool Pause(const AGulfCharacter& Hero, double Left, double Clock);
    void Give(double Clock, const TCHAR* Why);
};
