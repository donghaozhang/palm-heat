#include "PalmCarPart.h"

#include "GulfCharacter.h"
#include "PalmController.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"
#include "PalmViews.h"

#include "HAL/IConsoleManager.h"
#include "StaticMeshSceneProxy.h"

namespace
{
TAutoConsoleVariable<int32> CVarCarStays(TEXT("palm.CarStays"), 1, TEXT("1 = no part of the car he sits in, gets into or out of is left out because something hid it in the frame before, while a camera is near. 0 = as the engine does it. Followed while playing."));

constexpr double HisNear = 800., HisLeft = 1500.;           // how near a car stands to him to be his, and how far off it is no longer
constexpr double EyeNear = 1000., EyeLeft = 1400.;          // from the camera to its end
constexpr int32 PartsAtOnce = 8;                            // in a frame, but at a cut

class FPalmCarPartProxy final : public FStaticMeshSceneProxy
{
public:
    explicit FPalmCarPartProxy(UStaticMeshComponent* Part) : FStaticMeshSceneProxy(Part, false) {}
    virtual SIZE_T GetTypeHash() const override { static size_t Unique; return reinterpret_cast<size_t>(&Unique); }
    virtual bool CanBeOccluded() const override { return false; }
};
}

bool UPalmCarPart::Stay(bool bWants)
{
    if (bStays == bWants) return false;
    bStays = bWants;
    MarkRenderStateDirty();
    return true;
}

FPrimitiveSceneProxy* UPalmCarPart::CreateStaticMeshSceneProxy(Nanite::FMaterialAudit& NaniteMaterials, bool bCreateNanite)
{
    // Nanite looks a second time in the same frame at what was hidden in the one before: nothing is missing there.
    if (!bStays || bCreateNanite) return Super::CreateStaticMeshSceneProxy(NaniteMaterials, bCreateNanite);
    return ::new FPalmCarPartProxy(this);
}

const APalmVehicle* UPalmCarStays::Whose(const UWorld& World) const
{
    const APalmController* const PC = Cast<APalmController>(World.GetFirstPlayerController());
    if (!PC) return nullptr;
    if (const APalmVehicle* const Drives = Cast<APalmVehicle>(PC->GetPawn())) return Drives;
    const AGulfCharacter* const Hero = PC->GetHero();
    if (!Hero) return nullptr;
    const FVector Here = Hero->GetActorLocation();
    const APalmVehicle* Best = nullptr;
    double Near = FMath::Square(HisNear);
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(&World))
    {
        const APalmVehicle* const One = Each.Get();
        if (!One || One->IsHidden()) continue;
        const double Far = FVector::DistSquared(One->GetActorLocation(), Here);
        if (One->IsBoarding() && Far < FMath::Square(HisLeft)) return One;
        if (!One->IsInTraffic() && One->GetSpeedKmh() < 3.f && Far < Near) { Near = Far; Best = One; }
    }
    // The one he has just left keeps it while he is near, or it would go to and fro between two that stand side by side.
    if (const APalmVehicle* const Was = His.Get(); Was && !Was->IsHidden() && FVector::DistSquared(Was->GetActorLocation(), Here) < FMath::Square(HisLeft)) return Was;
    return Best;
}

void UPalmCarStays::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const UWorld* const World = GetWorld();
    PalmViews::FPicture Eyes[2];
    const int32 Many = PalmViews::Of(*World, Eyes);
    if (Many == 0) return;
    const bool bCut = FVector::DistSquared(Eyes[0].At, EyeWas) > FMath::Square(600.);
    EyeWas = Eyes[0].At;
    const double Now = World->GetTimeSeconds();
    if (!bCut && Now < NextLook) return;

    His = Whose(*World);
    const APalmVehicle* Wants = CVarCarStays.GetValueOnGameThread() != 0 ? His.Get() : nullptr;
    if (Wants)
    {
        double Off = UE_DOUBLE_BIG_NUMBER;
        for (int32 I = 0; I < Many; ++I) Off = FMath::Min(Off, FVector::Dist(Eyes[I].At, Wants->GetActorLocation()) - Wants->GetHullExtentOld().X);
        if (Off > (Told.Get() == Wants ? EyeLeft : EyeNear)) Wants = nullptr;
    }

    int32 Left = bCut ? MAX_int32 : PartsAtOnce;
    if (Told.Get() != Wants || !Wants)
    {
        while (Left > 0 && Parts.Num())
            if (UPalmCarPart* const Part = Parts.Pop(EAllowShrinking::No).Get(); Part && Part->Stay(false)) --Left;
        if (Parts.Num()) return;
        if (Told.Get() != Wants) UE_LOG(LogTemp, Display, TEXT("PALM_CARSTAYS car=%s t=%.2f"), Wants ? *Wants->GetName() : TEXT("-"), Now);
        Told = Wants;
    }
    if (Wants)
    {
        // Doors, wheels, panes, lamps: what is hung on it later, too.
        TInlineComponentArray<UPalmCarPart*> All(Wants);
        for (UPalmCarPart* const Part : All)
        {
            if (Left <= 0) return;
            if (!Part->IsRegistered() || !Part->Stay(true)) continue;
            Parts.Add(Part);
            --Left;
        }
    }
    NextLook = Now + .25;
}
