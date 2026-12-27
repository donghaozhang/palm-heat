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
    bool bReleased = false;
    bool bFirst = false;
    bool bHidden = false;
    bool bStill = false;

    static constexpr float Lower = .79f;
    FVector Stance() const;
    void Leave(AGulfCharacter& Who, bool bAbort);
    friend class AGulfCharacter;
};
