#pragma once

#include "CoreMinimal.h"

class ACharacter;
class APalmVehicle;

// What a face shows. Who is near the lens smiles while he talks, pants when he has run, shuts his eyes and bares his teeth when he is hit, is afraid of a gun; an officer keeps a straight face, and he who
// is hunted has a hard one. A crash shuts his eyes and then opens them wide, and his mouth. Between two of them the face goes over: pain and fright are there in a tenth of a second and leave slowly, and the brows are a little ahead of the mouth. At rest nothing in it
// stands quite still either.
// The figures have no bones and no shapes for it. Eleven numbers say where the muscles are; the paints of skin, brows and beard move by them (Brow, Mien and Flesh in M_PalmFace, M_PalmLash, M_PalmHairSoft).
//   palm.Face 0     only the jaw of who speaks and the lids move, as before
enum class EPalmMien : uint8 { Calm, Smile, Stern, Tense, Drive, Fear, Shock, Pain, Spent, Gone, Num };

/** What throws a car about throws the one at its wheel about. Told once a frame, whether a lens is near him or not: a crash the street has heard, or speed that is gone within a tenth of a second. */
struct FPalmJolt
{
    double At = -1.e6;
    float Much = 0.f;                           // 1: some thirty kilometres an hour gone at once
    void Step(const APalmVehicle* Car, bool bHeard, double Now, float Dt);
private:
    float Rode = 0.f;
};

/** The face of one of them. UPalmGaze has one for each body it looks after, and writes down what comes out. */
struct FPalmExpression
{
    struct FCase
    {
        const ACharacter* Who = nullptr;
        const APalmVehicle* Car = nullptr;      // he sits in
        bool bAlive = true;
        bool bSays = false;                     // he speaks now
        bool bTalks = false;                    // or somebody with him
        bool bBang = false;                     // he has just heard one
        float Far = 1000.f;                     // to what he looks at, centimetres
        float Puff = 0.f;                       // 0 rested, 1 out of breath
        float Sound = 0.f;                      // how far the jaw goes for the sound he makes: a new one, a new shape of the lips
        float Jolt = 0.f;                       // how hard the car he sits or sat in was last thrown about,
        float Since = 1.e3f;                    // and how many seconds ago
    };
    /** One frame on. */
    void Step(const FCase& Case, double Now, float Dt);

    // For the paints, in their order.
    FVector4 Flesh = FVector4(0., 0., 0., 0.);      // how far the eyes turn towards each other, the pupils, blood and sweat, how uneven
    FVector4 Brow = FVector4(0., 0., 0., 0.);       // inner ends up, outer ends up, drawn together, cheeks up
    FVector4 Mien = FVector4(0., 0., 0., 0.);       // corners up, wide, upper lip up, pressed
    float Jaw = 0.f, Lid = 0.f, Low = 0.f;          // on top of what speech and eyes want: radians; 1 shut, below 0 wide open; the lower lid
    EPalmMien Is = EPalmMien::Calm;

    /** palm.Face. */
    static bool IsOn();
    /** How out of breath: run or rest for so long. */
    static float Panting(float Puff, float Speed, float Dt);
    static const TCHAR* Name(EPalmMien Mien);

    enum { Inner, Outer, Knit, Squint, Corner, Wide, Bared, Pressed, Opens, Lids, Lower, Muscles };

private:
    EPalmMien Judge(const FCase& Case, double Now, float& OutMuch);

    float At[Muscles] = {}, By[Muscles] = {};     // where each is, and how fast it goes
    float Much = 1.f, Slow = .3f;                   // of this mien, and how long the way to it takes
    double Hurts = -1., Startled = -1., NextLook = 0., Smiles = -1., Again = 0., Frowns = 0., NextBeat = 0., BeatEnds = 0., NextWhim = 0., WhimEnds = 0.;
    float HurtWas = 0.f, HurtMuch = 0.f, LastSound = 0.f, Shape = 0.f, BeatIn = 0.f, BeatOut = 0.f;
    int32 Whim = 0;
    float WhimMuch = 0.f;
    bool bAfraid = false, bPanics = false, bTalked = false, bSeeded = false;
    float Uneven = 0.f, Clock = 0.f, Breath = 0.f, Blood = 0.f, Cross = 0.f, Pupil = 0.f;
};
