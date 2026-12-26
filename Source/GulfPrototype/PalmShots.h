#pragma once

#include "CoreMinimal.h"
#include "PalmCarRig.h"

class AActor;
class FPalmGreens;
class UWorld;
struct FCollisionQueryParams;

// The ways to film somebody: where a camera may stand, how it goes along, and which of them suits the place and the moment. It thinks a few rays a frame and
// moves no camera itself; UPalmDirector does.
namespace PalmShots
{
// From Side on they are only in the pictures that PalmCut chooses: beside him, behind him, and for two of them the both, one over the other's shoulder, one alone,
// and the door of the car he gets into.
enum class EKind : uint8 { Kerb, Tele, Low, Nose, Crane, Shoulder, Push, Orbit, Drone, Mount, Wide, Side, Trail, Both, Over, Alone, Door, Path, Count };
const TCHAR* Name(EKind Kind);
/** Count, if there is none of that name. */
EKind Named(const FString& Word);
/** False: a switch of its own has put it away (palm.Shots.Mount, palm.Shots.Wide). */
bool Allowed(EKind Kind);

struct FShot
{
    EKind Kind = EKind::Kerb;
    // From him, as he is turned; in the world where it stands or goes a way of its own. Round him: how far, at which angle, how high.
    FVector From = FVector::ZeroVector, To = FVector::ZeroVector;
    FVector LookFrom = FVector::ZeroVector, LookTo = FVector::ZeroVector;   // a way of its own; for the others from him, as he is turned, and nothing where they look at him
    float FovFrom = 50.f, FovTo = 50.f;     // where bFits: the narrowest and the widest, and he fills his part of the picture
    float Seconds = 5.f, Blur = 0.f, Hand = 0.f;
    float Ahead = 0.f;                      // looks where he goes, so far before him, and not at him
    float Rest = 0.f;                       // so many seconds it stands at its beginning, before it goes
    bool bWorld = false, bFits = false;
    bool bWatches = false;                  // a way of its own, but it looks at him
    bool bStays = false;                    // it is not cut for as long as he keeps still
    // For PalmCut only.
    float Fill = 1.f;                       // where bFits: so much of the place round him; less is nearer
    float Mix = 0.f;                        // so far it looks from him towards the other one of the two
    float Prior = 0.f;                      // how well it would follow the last picture, before anybody has looked whether there is room for it
    int32 Size = INDEX_NONE;                // PalmCut::SizeOf
    float Tells = 0.f;                      // how well the one who is after him is to be seen in it as well: 0 not at all, 1 as well as he should be
    // One of the cameras for cars: that carries it, and From and To are where it would like to be.
    PalmCarRig::EMove Car = PalmCarRig::EMove::None;
    float Flank = 1.f, Likes = 0.f;         // 1 on his right, -1 on his left; so much rather than the others of its kind
    int32 Which = 0;                        // of the pictures that move has
};

/** What is known of him in this frame. */
struct FSubject
{
    TWeakObjectPtr<const AActor> Who;
    bool bCar = false;
    FVector At = FVector::ZeroVector, Going = FVector::ZeroVector;     // cm, cm a second
    double Yaw = 0., Turning = 0.;          // degrees, degrees a second
    FVector Push = FVector::ZeroVector;     // cm a second, every second: his pedals, and the bend
    FVector Half = FVector(35., 35., 92.);
    double Drop = 92.;                      // how far below him the ground is
    bool bChased = false;
    FVector Sun = FVector::ZeroVector;      // towards it; zero: there is none, or he is in the shade
    // For PalmCut only.
    TWeakObjectPtr<const AActor> With;      // whom he has to do with just now, or the car he gets into
    FVector Mate = FVector::ZeroVector;     // the heart of that one
    bool bTalks = false, bBoards = false, bLooks = false;       // the two have something to say to each other; he gets in or out; he stands and looks at something
    bool bSetsOff = false;                  // he has just sat down in his car, and has not got away yet
    bool bWrecked = false;                  // a blow has stopped his car, and he still sits in it
    bool bHides = false;                    // he has gone down in some corner while they look for him, and keeps still
    double Head = 70.;                      // how far his head is above At, for that picture
    float Tense = 0.f;                      // 0 a quiet walk, 1 all of them are after him
    FVector Hunter = FVector::ZeroVector;   // the nearest of those who are after him; zero: none of them is near
    FVector Meets = FVector::ZeroVector;    // where he is about to run into something and cannot help it any more; zero: he is not
    const TArray<FVector>* Lamps = nullptr; // after dark: those that burn within sight of him, wherever that list is kept. Nothing: it is day, or nobody knows
    const FPalmGreens* Greens = nullptr;    // the leaves round him, which no ray finds

    FVector Heart() const { return At + FVector(0., 0., bCar ? 35. : 42.); }
    /** Where he will be in so many seconds, round the corner if he is turning, and how he will be turned. */
    FVector Soon(double In, double* OutYaw = nullptr) const;
    bool Moves() const { return Going.SizeSquared2D() > FMath::Square(bCar ? 260. : 60.); }
    /** Where he goes; where he looks, while he stands. */
    FVector Faces() const { return Moves() ? Going.GetSafeNormal2D() : FRotator(0., Yaw, 0.).Vector(); }
};

/** What the last pictures were, so that the next is another. */
struct FBefore
{
    EKind Last = EKind::Count, Earlier = EKind::Count;
    FVector Way = FVector::ZeroVector;      // from him to the last camera, flat
    double Side = 0.;                       // which side of his way it was on; 0 where it does not matter
    int32 Misses = 0;                       // so many times in a row there was no place at all
    double Wish = 0., Left = 0.;            // asked for by name: from which side, 1 his right, -1 his left, 0 either; and for so many seconds more
    // For PalmCut only.
    FVector From = FVector::ZeroVector;     // as Way, with its height
    double Flow = 0.;                       // how he goes through that picture: 1 to the right, -1 to the left, 0 towards the camera or away from it
    double Hand = 0.;                       // the side of the two on which the cameras stay; 0: not yet
    int32 Size = INDEX_NONE, SizeBefore = INDEX_NONE;       // of the last picture, and of the one before it
    int32 Place = 0;                        // so many pictures this scene has had
    double Whole = 100.;                    // seconds since the whole place was to be seen
    bool bReacts = false;                   // something has happened: his face is next
    int32 Backs = 0;                        // so many of the last ones in a row have shown him from behind
    int32 Runs = 0, Feet = 0;               // since he has been running from them on foot: so many pictures, and so many of those by his feet
    int32 Cuts = 0, UsedAt[int32(EKind::Count)] = {};       // so many so far, and which of them was the last of each kind
};

struct FPlan
{
    TArray<FShot, TInlineAllocator<8>> Tries;
    int32 At = 0, Sample = 0, Blocked = 0;
    float Score = 0.f, Best = -100.f;
    FShot Chosen;
    double Lead = 0., Made = 0.;            // so many seconds until it is wanted; when it was begun
    FString By;                             // what was in the way first, for the log
    bool bBegun = false, bReady = false;
    bool bCuts = false;                     // chosen by PalmCut: the likeliest first, and Prior counts instead of the old points
    bool bHurry = false;                    // the picture that runs is over: the first good one will do
    FShot Spare;                            // the second best, if the best is gone by the time it is wanted
    float SpareIs = -100.f;
    int32 Wants = INDEX_NONE;               // the size that is next in this scene
    bool Found() const { return Best > -50.f; }
    /** A cut to it is better than none. */
    bool Worth() const;
};

/** palm.Shots.Weight. */
bool IsHeavy();
/** palm.Shots.Leaves: a camera high up keeps out of the crowns along the pavement. */
bool Leaves();
/** palm.Shots.Beats: what a chase is told with. */
bool Beats();
/** The pictures that suit him now, in no order. Why: what has just changed (turn, stop, go), or nothing. */
void Offer(FPlan& Plan, const FSubject& Him, const FBefore& Before, const TCHAR* Why, double Lead, EKind Only = EKind::Count);
/** Tries them out with at most so many rays. True: it has done. */
bool Think(FPlan& Plan, const FSubject& Him, const FBefore& Before, int32 Rays);
/** The gutter beside the lanes, from there aside: no plants grow there and nobody has put a table there. False: there is none. */
bool Kerbside(const FVector& From, const FVector& Aside, double Nearest, double Farthest, FVector& Out);

/** Carries one picture from its beginning to its end. */
class FRig
{
public:
    void Begin(const FShot& Shot, const FSubject& Him);
    /** After Begin: it looks ahead, too, and says "ahead" before something comes between, and "near" when something stands right before the lens. */
    void Cuts() { bCutting = true; }
    /** The camera stays where it is and he goes on as somebody else: he has got into his car, or out of it. */
    void Hands(const FSubject& Him);
    /** He goes on as somebody else in the same place: the lens turns to that one without a jerk. */
    void Eases() { Gliding = 1.; }
    /** So many more seconds from now: at least, or exactly. */
    void Holds(double Seconds) { More = FMath::Max(More, Clock + Seconds - Its.Seconds - Its.Rest); }
    void Ends(double Seconds) { More = Clock + Seconds - Its.Seconds - Its.Rest; }
    /** Real seconds. Nothing, or why the picture is over; it can go on for a moment all the same, unless he is gone. */
    const TCHAR* Tick(const FSubject& Him, float Step, FVector& OutAt, FRotator& OutWay, float& OutFov);
    const FShot& Shot() const { return Its; }
    double Age() const { return Clock; }
    double Left() const { return Its.Seconds + Its.Rest + More - Clock; }
    /** How far away it has to be sharp: he, or what a way of its own looks at. */
    float Sharp() const { return float(Away); }
    /** Seconds, all in all, in which something was between, and in which something right before the lens had much of the picture. */
    double Hidden() const { return Behind; }
    double Crowded() const { return Before; }
    /** One of the cameras for cars writes to the log how it went. Why: what ended it, or nothing at its beginning. */
    void Say(const TCHAR* Why) const { if (Its.Car != PalmCarRig::EMove::None && Frame > 0) Crane.Say(Its, Clock, Why); }
    /** It begins while that one still feels a blow: it goes on in this one. */
    void After(const FRig& Last) { Blow = Last.Blow; Struck = Last.Struck; }

private:
    FShot Its;
    double Clock = 0., Yaw = 0., High = 0., Unseen = 0., Tight = 0., Reach = 1., Away = 1000.;
    FVector Lead = FVector::ZeroVector, Stood = FVector::ZeroVector;
    FRotator Aim = FRotator::ZeroRotator;
    float Fov = 50.f;
    int32 Frame = 0;
    bool bPassing = false;                  // somebody drives by between them
    bool bCutting = false;
    double Behind = 0., Before = 0., Crowd = 0., Gliding = 0., More = 0.;
    double Sunk = 0.;                       // seconds in which a low wall has hidden his wheels
    double AboutFace = 0.;                  // seconds since he has turned his back on it
    double Lost = 0.;                       // seconds since he has gone out of the picture
    double Leafy = 0.;                      // seconds in which a crown right before the lens has had much of the picture
    int32 Blocked = 0;                      // so many looks ahead in a row found something between
    uint32 Close = 0;                       // the points of the picture with something right before the lens
    TWeakObjectPtr<const AActor> Fellow;    // in a picture of two: the other one, and where his heart is. It stays with him when the first one has turned to somebody else
    FVector FellowAt = FVector::ZeroVector, FellowOff = FVector::ZeroVector;
    PalmCarRig::FCrane Crane;
    // The others that go along with a car have a weight as well (palm.Shots.Weight): m behind and outside of where they would be, degrees behind his nose; so much nearer
    // for want of room, 0 to 1; and round what stands in the way.
    PalmDriveRig::FSpring Hangs, Sways, Turns, Short;
    PalmDriveRig::FDodge Round;
    PalmDriveRig::FBlow Blow;               // his car has run into something: the picture stops with it, goes up to it, stays there and comes back
    int32 Struck = INDEX_NONE;              // the last of its blows that has been felt

    const TCHAR* Carry(const FSubject& Him, float Step, FVector& OutAt, FRotator& OutWay, float& OutFov);
    void Knock(const FSubject& Him, float Step, FVector& OutAt, FRotator& OutWay, float& OutFov);
    bool Sees(const FSubject& Him, const UWorld& World, const FCollisionQueryParams& Query, const FVector& Up, double In) const;
};
}
