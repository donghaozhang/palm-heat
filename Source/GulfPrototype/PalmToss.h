#pragma once

#include "CoreMinimal.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"

// Only for the in-game arcade lob. The dots stop at the first obstacle
// or timer, so a bounce is never mistaken for a promised resting point.
struct FPalmToss
{
    static constexpr float Radius = 8.f;
    static constexpr float Lifetime = 1.8f;
    static FVector Velocity(const FVector& Direction)
    {
        return Direction * 1250. + FVector(0.,0.,340.);
    }

    FVector Start, Way;
    bool Clear = false;

    explicit FPalmToss(const ACharacter& Hero)
    {
        Way=Hero.GetControlRotation().Vector();
        const FVector Chest=Hero.GetActorLocation()+FVector(0.,0.,Hero.bIsCrouched?20.:42.);
        Start=Chest+Way*72.;
        const FCollisionQueryParams Q(SCENE_QUERY_STAT(PalmLobRelease),false,&Hero);
        Clear=!Hero.GetWorld()->SweepTestByChannel(Chest,Start,FQuat::Identity,ECC_WorldDynamic,
            FCollisionShape::MakeSphere(Radius),Q);
    }

    bool Preview(const ACharacter& Hero, TArray<FVector, TInlineAllocator<48>>& Points) const
    {
        if (!Clear) return false;
        Points.Add(Start);
        const FCollisionQueryParams Q(SCENE_QUERY_STAT(PalmLobPreview),false,&Hero);
        const FVector V=Velocity(Way);
        for (int32 I=1;I<=36;++I)
        {
            const double T=double(Lifetime)*I/36.;
            const FVector Next=Start+V*T+FVector(0.,0.,.5*Hero.GetWorld()->GetGravityZ()*T*T);
            FHitResult Hit;
            if (Hero.GetWorld()->SweepSingleByChannel(Hit,Points.Last(),Next,FQuat::Identity,
                ECC_WorldDynamic,FCollisionShape::MakeSphere(Radius),Q))
            {
                Points.Add(Hit.Location);
                return true;
            }
            Points.Add(Next);
        }
        return false;
    }
};
