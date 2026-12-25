#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmLens.generated.h"

class APlayerController;
class SPalmLensVeil;

/** How one frame is to look. Whoever has the camera wishes it anew every frame. */
struct FPalmLensLook
{
    float FocusCm = 0.f;            // how far away it is sharp; 0: everything is
    float Blur = 0.f;               // how wide a far point of light becomes, as a share of the picture's width: .003 a little, .009 a long lens
    float Hand = 0.f;               // 0 on a tripod, 1 on a shoulder
    float Bars = 0.f;               // 0 none, 1 as wide as in the cinema, 2.39 : 1
    float Vignette = -1.f;          // below zero: as the look of the city has it
    float Gain = 1.f;               // more light, where what is filmed is in the shade
    bool bCut = false;              // the first frame of a new picture: nothing glides over from the last one
};

/** Puts the look on the picture after the game has placed its camera. It is switched off while nobody wants anything. */
UCLASS(Transient)
class UPalmLensModifier : public UCameraModifier
{
    GENERATED_BODY()
public:
    virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;
    virtual void ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PostProcessSettings) override;

    bool bPlain = false;            // on the player's own view while the film has the other half of the window (palm.Twin): the ground shakes in it, and that is all

private:
    float Fov = 80.f;
};

// The glass before the picture: where it is sharp, a hand that is not quite still, the ground that shakes after a blast, bars, black, a title, and time that runs
// slowly. palm.Lens 0 takes all of it away. Only here and in the weapon wheel is the speed of the world set, and the wheel goes first.
UCLASS()
class GULFPROTOTYPE_API UPalmLens : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Tick(float DeltaTime) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // in the pause it gives the time back and lifts the bars
    virtual void Deinitialize() override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmLens, STATGROUP_Tickables); }
    static UPalmLens* Of(const UWorld* World) { return World ? World->GetSubsystem<UPalmLens>() : nullptr; }

    /** Forgotten two frames later. */
    void Wish(const FPalmLensLook& Look);
    /** The picture has just gone back to the player's own camera: the bars go at once, too. */
    void Cut();
    /** The ground shakes: 1 as after a rocket. It comes as late as the sound does. */
    void Rumble(const FVector& Where, float Power, float Lasts = .7f);
    /** Real seconds. False: not now, or palm.Lens.Slow says no. */
    bool Slow(float Rate, float Seconds, const TCHAR* Why, float Back = .5f);
    /** From this much light back to what it is. */
    void Iris(float From, float Seconds);
    /** 1 black, 0 clear. Black stays until it is taken back. */
    void Fade(float To, float Seconds);
    void Title(const FString& Big, const FString& Small, float Seconds);

private:
    friend class UPalmLensModifier;
    struct FQuake { FVector Where = FVector::ZeroVector; float Power = 0.f, Lasts = .7f; double At = -100.; };

    double Clock = 0.;                  // real seconds, without the pauses
    float Step = 0.f;
    FPalmLensLook Look;
    uint64 LookFrame = 0;
    float Focus = 0.f, Bars = 0.f, Gain = 1.f;
    bool bSnap = false;
    bool bSharp = false;                // the frames come late: a picture with a little blur only goes without
    FQuake Quakes[4];
    int32 NextQuake = 0;
    uint32 Seen = 0;
    float IrisFrom = 1.f;
    double IrisAt = 0., IrisLasts = 0.;
    float Black = 0.f, BlackTo = 0.f, BlackPace = 0.f;
    FString Big, Small;
    double TitleAt = 0., TitleLasts = 0.;

    float SlowRate = 1.f;
    double SlowAt = 0., SlowFor = 0., SlowBack = 0.;
    bool bSlows = false, bOwes = false; // owes: the wheel was opened meanwhile and will put back the slow speed it found

    TWeakObjectPtr<UPalmLensModifier> Modifier, TwinModifier;
    TSharedPtr<SPalmLensVeil> Veil;

    bool HasLook() const;
    void Time(bool bGiveBack);
    void Give(const TCHAR* Why);
    void Draw(bool bAway);
    void Move(FMinimalViewInfo& View, bool bPlain);
    /** A page, a pause or the curtain is before the picture. */
    bool IsAway(const APlayerController* PC) const;
    /** The modifier works only while there is something to do. */
    void Works(const APlayerController* PC);
    void Put(const APlayerController* PC, TWeakObjectPtr<UPalmLensModifier>& Its, bool bPlain, bool bWork);
    /** The first frame of a picture has all that the second has. */
    void AtOnce();
};
