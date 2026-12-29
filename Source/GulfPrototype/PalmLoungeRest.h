#pragma once

#include "CoreMinimal.h"

class AGulfCharacter;
class UPrimitiveComponent;
struct FMinimalViewInfo;

// Owned by the player. Only the selected seat is ignored by his capsule on
// the measured path. Both chairs still block everyone else and camera rays.
struct FPalmLoungeRest
{
    bool Active() const { return Time >= 0.f; }
    static UPrimitiveComponent* Nearby(const AGulfCharacter& Who);
    bool Sit(AGulfCharacter& Who);
    void Stand();
    void Move(float Value);
    void Tick(AGulfCharacter& Who, float Dt);
    void Abort(AGulfCharacter& Who);
    void Frame(const AGulfCharacter& Who, FMinimalViewInfo& View) const;
    // On foot: the shoulder camera keeps to the room's side of the linen too.
    void KeepIn(const AGulfCharacter& Who, FVector& Lens);

private:
    TWeakObjectPtr<UPrimitiveComponent> Chair;
    FTransform Seat = FTransform::Identity;
    FVector Start = FVector::ZeroVector;
    float StartYaw = 0.f;
    float Turn = 0.f;
    float Align = 0.f;
    float Time = -1.f;
    float Look = 0.f;
    float Tilt = 0.f;
    bool bUp = false;
    bool bReleased = false;     // no key to walk with has been down for a moment since he sat down
    bool bHeld = false;
    bool bFirst = false;
    bool bHidden = false;
    bool bStill = false;
    bool bAsked = false;            // up again, pressed in the first instant
    bool bOut = false;              // he rises facing away from the chair
    // Where he really stood: ankles from the capsule (Z from the floor) and pelvis.
    FVector HomeLeft = FVector::ZeroVector;
    FVector HomeRight = FVector::ZeroVector;
    FVector Last = FVector::ZeroVector;
    float HomeHip = 0.f;
    float Relax = 0.f;
    float Lead = 0.f;
    float Stuck = 0.f;

    // KeepIn, this frame and the one before: the lens as the arm left it, and
    // how far it was moved into the room.
    uint64 KeptFrame = 0;
    FVector FreeNow = FVector::ZeroVector;
    FVector FreeWas = FVector::ZeroVector;
    double InNow = 0.;
    double InWas = 0.;
    bool bKept = false;

    static constexpr float Lower = .95f;
    FVector Stance() const;
    void Rise();
    bool Exit(const AGulfCharacter& Who, FVector& From, FVector& Out) const;
    void Leave(AGulfCharacter& Who, bool bAbort);
    friend class AGulfCharacter;
};
