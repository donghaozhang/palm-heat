#pragma once

#include "CoreMinimal.h"
#include "Misc/Paths.h"
#include "Misc/PackageName.h"

// Keep the physical body ID for seats, glass, wheel datums and deformation.
// The badge is a separate identity, used only for these six coachwork IDs.
namespace PalmCoachLine
{
struct FVariant
{
    const TCHAR* Kit;
    const TCHAR* Body;
    const TCHAR* Badge;
    float SteeringAtRest;
    float Motor, Limit, Stop, Grip; // cm/s^2, cm/s, cm/s^2, cm/s^2
};

inline constexpr FVariant Specials[] = {
    {TEXT("Solano"), TEXT("Meteora"), TEXT("Solano LM"), -7.f, 908.f, 5700.f, 1300.f, 1215.f},
    {TEXT("Cinder"), TEXT("Scythe"), TEXT("Cinder R"), 10.f, 991.f, 5310.f, 1395.f, 1260.f},
    {TEXT("Sable"), TEXT("Vespera"), TEXT("Sable 88"), -5.f, 808.f, 5790.f, 1190.f, 1110.f}
};

inline const FVariant* Identify(const FString& Id)
{
    for (const FVariant& Option : Specials)
        if (Id == Option.Kit) return &Option;
    return nullptr;
}

inline bool HasKit(const FVariant& Option)
{
    const FString Path = FPaths::ProjectDir() / TEXT("Resources/PalmDetail") / FString(Option.Kit) + TEXT(".phc");
    if (!FPaths::FileExists(Path)) return false;
    const FString Body(Option.Body);
    const FString Prefix = TEXT("/Game/PalmVehicles/") + Body + TEXT("/SM_") + Body;
    for (const TCHAR* Piece : {TEXT("_Cabin"), TEXT("_Door_L"), TEXT("_Door_R"),
                               TEXT("_Wheel_FL"), TEXT("_Wheel_FR"), TEXT("_Wheel_RL"), TEXT("_Wheel_RR")})
        if (!FPackageName::DoesPackageExist(Prefix + Piece)) return false;
    return true;
}
}
