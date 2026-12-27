#pragma once

#include "CoreMinimal.h"
#include "GulfCharacter.h"
#include "PalmWeaponFit.h"
#include "Engine/World.h"

// The centre of a burst and the aiming preview use the same line. Only
// FireOnce chooses pellet spread, spends ammo, makes noise or applies damage.
struct FPalmShotLine
{
    struct FPath
    {
        FVector From, End;
        bool Hit = false, Cover = false;
    };

    FPalmShotLine(const AGulfCharacter& Shooter, FVector Eye, const FVector& Forward)
        : World(Shooter.GetWorld()), Params(SCENE_QUERY_STAT(PalmArcadeShot), false, &Shooter)
    {
        Shoulder = Shooter.GetActorLocation() + FVector(0., 0., Shooter.IsCrouched() ? 24. : 43.);
        Reticle = Eye;
        if (!Shooter.IsFirstPerson())
            Reticle += Forward * FMath::Max(0., FVector::DotProduct(Shooter.GetActorLocation() - Eye, Forward));
        Muzzle = Shoulder;
        Fitted = FPalmWeaponFit::MuzzlePoint(Shooter, Muzzle) &&
                 FVector::DistSquared(Muzzle, Shoulder) < 190.*190.;
        if (!Fitted) Muzzle = Shoulder;
        Jammed = Fitted && World->LineTraceSingleByChannel(Jam, Shoulder, Muzzle, ECC_Visibility, Params);
    }

    FPath Resolve(const FVector& Direction, FHitResult& Out) const
    {
        if (Jammed)
        {
            Out = Jam;
            return {Shoulder, Out.ImpactPoint, true, !Cast<ACharacter>(Out.GetActor())};
        }

        const FVector Far = Reticle + Direction * 11500.;
        const bool Found = World->LineTraceSingleByChannel(Out, Reticle, Far, ECC_Visibility, Params);
        const FVector At = Found ? FVector(Out.ImpactPoint) : Far;
        // At arm's length the lens can see a point behind the muzzle.
        // Check from the shoulder instead of sending a tracer backwards.
        const bool TooClose = FVector::DotProduct(At - Muzzle, Direction) <= 0.;
        const FVector From = TooClose ? Shoulder : Muzzle;
        FHitResult Earlier;
        if (World->LineTraceSingleByChannel(Earlier, From, At, ECC_Visibility, Params))
        {
            const FVector Point = Earlier.ImpactPoint;
            // A different panel far down the street is ordinary parallax.
            // Warn only about solid geometry close to the player's hands.
            const bool Near = FVector::DistSquared(Point, Shoulder) < 330.*330.;
            const bool Stops = Near && !Cast<ACharacter>(Earlier.GetActor()) &&
                (TooClose || FVector::DistSquared(Point, At) > 24.*24.);
            Out = Earlier;
            return {From, Point, true, Stops};
        }
        return {From, At, Found, TooClose && Found && !Cast<ACharacter>(Out.GetActor())};
    }

    FVector Muzzle;
    bool Fitted = false, Jammed = false;

private:
    UWorld* World;
    FCollisionQueryParams Params;
    FVector Shoulder, Reticle;
    FHitResult Jam;
};
