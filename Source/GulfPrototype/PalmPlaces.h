#pragma once

#include "CoreMinimal.h"

class APawn;

namespace PalmPlaces
{
    // Capture addresses when the map pauses. Never chase a moving car after
    // choosing it. The street router resolves the actual roadside stop.
    struct FPlace
    {
        FString Id, Label;
        FVector At;
        uint32 Colour;
        bool Saved=false;

        // Snapshot for the paused map only. Never use a preview as the live
        // trip until the player confirms that specific destination.
        TArray<FVector2D> DriveLine = {};
        FVector Parking = FVector::ZeroVector;
        int32 DriveMetres = INDEX_NONE;
        bool bOfferWalk = false; // confirm walks, the separate pilot button still drives
        FVector2D Approach() const
        {
            FVector2D Point(At);
            // Keep the two parked cars in front of the shop clear. Only
            // move the road approach, never the entrance or walking goal.
            if (Id==TEXT("armory")) Point.Y+=1450.;
            return Point;
        }
    };
    void Read(const APawn& Pawn, TArray<FPlace>& Out);

    // Shared by the HUD and mouse hit testing, in viewport pixels.
    struct FLayout
    {
        float X, Y, Scale;
        int32 Count;
        static constexpr float Row=49.f, Width=312.f, First=83.f;
        explicit FLayout(float W, float H, int32 N):Count(N)
        {
            const float Map=FMath::Min(.84f*H,.62f*W), Margin=(W-Map)*.5f;
            const float Height=First+N*Row+104.f;
            Scale=FMath::Min3((Margin-6.f)/(Width+26.f), Map/Height, H/805.f);
            X=W-.5f*(Margin+Width*Scale);
            Y=.5f*(H-Height*Scale);
        }
        int32 Hit(float MouseX,float MouseY, bool& Save, bool& Assist) const
        {
            Save=Assist=false;
            if (Scale<=0) return INDEX_NONE;
            const float U=(MouseX-X)/Scale, V=(MouseY-Y)/Scale-First;
            if (U<0 || U>=Width || V<0) return INDEX_NONE;
            if (V<Count*Row)
            {
                Save=U>=Width-39;
                return FMath::FloorToInt(V/Row);
            }
            if (V>=Count*Row+9 && V<Count*Row+51 && U>=12 && U<Width-12)
            {
                Assist=U>Width*.5f;
                return Count;
            }
            return INDEX_NONE;
        }
    };
}
