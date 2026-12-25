#include "PalmLawn.h"

#include "PalmCityState.h"
#include "PalmEngineSetting.h"
#include "PalmQuality.h"

#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "LandscapeProxy.h"
#include "Misc/App.h"

namespace
{
TAutoConsoleVariable<int32> CVarLawn(TEXT("palm.Lawn"), 1,
    TEXT("1 = while a lawn fills the view near the camera, things are drawn with somewhat larger triangles (balanced quality only), 0 = as before, at once."), ECVF_Default);
TAutoConsoleVariable<float> CVarLawnMost(TEXT("palm.Lawn.Most"), 3.f,
    TEXT("How many points of the picture a side of a triangle may have at most while the view is full of lawn, by day; by night no more than 2. 1 = as before."), ECVF_Default);

// Where to look for grass: so many centimetres from the camera, over the ground, on so many lines that spread out over the width of the picture.
constexpr float Rings[] = {450.f, 600.f, 750.f, 900.f, 1100.f};
constexpr int32 Lines = 9;
constexpr float Farthest = 1400.f;      // from the camera itself, which may be high above it
constexpr float Few = .06f, Full = .5f; // of these places with grass: below the one nothing is done, from the other on all of it
constexpr float ByNight = 2.f;
constexpr float Step = .25f;            // of a point
constexpr float Every = .1f;            // seconds from one look to the next

FPalmEngineSetting Edge{TEXT("r.Nanite.MaxPixelsPerEdge")};
int32 Steps = 0;                        // taken now

FAutoConsoleCommandWithWorld CmdStatus(TEXT("palm.Lawn.Status"), TEXT("How much lawn is in view near the camera, and what is done about it."), FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
    if (const UPalmLawn* const Lawn = World ? World->GetSubsystem<UPalmLawn>() : nullptr) UE_LOG(LogTemp, Display, TEXT("PALM_LAWN %s"), *Lawn->Status());
}));
}

void UPalmLawn::GiveBack()
{
    Edge.Put(nullptr);
    Steps = 0;
}

float UPalmLawn::Plain()
{
    const FString Has = Edge.Has();
    return FCString::Atof(!Edge.Set.IsEmpty() && Has == Edge.Set ? *Edge.Was : *Has);
}

void UPalmLawn::Deinitialize()
{
    GiveBack();         // what was written to the renderer does not outlive the world
    Super::Deinitialize();
}

float UPalmLawn::Look(const FMinimalViewInfo& View)
{
    const FVector Eye = View.Location;
    const FMatrix Turned = FRotationMatrix(View.Rotation);
    const float Half = FMath::DegreesToRadians(FMath::Clamp(View.FOV, 5.f, 170.f)) * .5f;
    const double Wide = FMath::Tan(Half), High = Wide * 9. / 16.;
    TArray<FVector2D, TInlineAllocator<UE_ARRAY_COUNT(Rings) * Lines>> Open;        // places where no grass was found yet
    for (int32 Line = 0; Line < Lines; ++Line)
    {
        const double Angle = FMath::DegreesToRadians(View.Rotation.Yaw) + .9 * Half * (2. * Line / (Lines - 1) - 1.);
        for (const float Ring : Rings) Open.Emplace(Eye.X + Ring * FMath::Cos(Angle), Eye.Y + Ring * FMath::Sin(Angle));
    }
    const int32 All = Open.Num();
    int32 Green = 0;
    Groups = 0;
    const auto Near = [&Eye](const FBox& Box)
    {
        const double X = FMath::Max3(Box.Min.X - Eye.X, Eye.X - Box.Max.X, 0.), Y = FMath::Max3(Box.Min.Y - Eye.Y, Eye.Y - Box.Max.Y, 0.);
        return X * X + Y * Y < FMath::Square(double(Rings[UE_ARRAY_COUNT(Rings) - 1]));
    };
    for (const TWeakObjectPtr<ALandscapeProxy>& Each : Lands)
    {
        const ALandscapeProxy* const Land = Each.Get();
        if (!Land) continue;
        for (const UHierarchicalInstancedStaticMeshComponent* const Patch : Land->FoliageComponents)
        {
            if (!IsValid(Patch) || !Patch->IsRegistered() || !Near(Patch->Bounds.GetBox())) continue;
            // The engine keeps the tufts in groups of a few metres, and those in larger ones.
            const TSharedPtr<TArray<FClusterNode>, ESPMode::ThreadSafe> Tree = Patch->ClusterTreePtr;
            if (!Tree.IsValid() || Tree->IsEmpty()) continue;
            const FMatrix ToWorld = Patch->GetRenderMatrix();
            TArray<int32, TInlineAllocator<64>> Next = {0};
            while (!Next.IsEmpty() && !Open.IsEmpty())
            {
                const FClusterNode& Node = (*Tree)[Next.Pop(EAllowShrinking::No)];
                const FBox Box = FBox(FVector(Node.BoundMin), FVector(Node.BoundMax)).TransformBy(ToWorld);
                if (!Near(Box)) continue;
                if (Node.FirstChild >= 0)
                {
                    for (int32 Child = Node.FirstChild; Child <= Node.LastChild; ++Child) if (Tree->IsValidIndex(Child)) Next.Add(Child);
                    continue;
                }
                ++Groups;
                for (int32 I = Open.Num() - 1; I >= 0; --I)
                {
                    const FVector2D At = Open[I];
                    if (At.X < Box.Min.X || At.X > Box.Max.X || At.Y < Box.Min.Y || At.Y > Box.Max.Y) continue;
                    Open.RemoveAtSwap(I, EAllowShrinking::No);
                    const FVector Seen = Turned.InverseTransformVector(FVector(At.X, At.Y, Box.Min.Z) - Eye);
                    if (Seen.X > 0. && FMath::Abs(Seen.Y) < Wide * Seen.X && FMath::Abs(Seen.Z) < High * Seen.X && Seen.SizeSquared() < FMath::Square(Farthest)) ++Green;
                }
            }
        }
    }
    return float(Green) / float(All);
}

void UPalmLawn::Tick(float DeltaTime)
{
    const UWorld* const World = GetWorld();
    const APlayerController* const PC = World ? World->GetFirstPlayerController() : nullptr;
    const APlayerCameraManager* const Camera = PC ? PC->PlayerCameraManager.Get() : nullptr;
    const float Plainly = Plain();
    const float ByDay = FMath::Clamp(CVarLawnMost.GetValueOnGameThread(), 1.f, 4.f);
    // With a fixed step, for films, no frame can come late.
    const bool bMay = CVarLawn.GetValueOnGameThread() != 0 && Camera && ByDay > Plainly && PalmQuality::Tier() == PalmQuality::Balanced && !FApp::UseFixedTimeStep();
    if (!bMay)
    {
        if (Steps > 0) GiveBack();
        Share = 0.f;
        NextLook = 0.f;
        return;
    }
    if ((NextLook -= DeltaTime) > 0.f) return;
    NextLook = Every;
    if ((NextLands -= Every) <= 0.f)
    {
        NextLands = 2.f;
        Lands.Reset();
        for (TActorIterator<ALandscapeProxy> It(World); It; ++It) Lands.Add(*It);
    }

    const double From = FPlatformTime::Seconds();
    Share = Look(Camera->GetCameraCacheView());
    Took = float(1.e6 * (FPlatformTime::Seconds() - From));
    TookMost = FMath::Max(TookMost, Took);

    const float Most = FMath::Lerp(ByDay, FMath::Min(ByDay, ByNight), FMath::Clamp(PalmCity::Dark(World), 0.f, 1.f));
    const float Aim = FMath::SmoothStep(Few, Full, Share) * FMath::Max(Most - Plainly, 0.f) / Step;
    // Two steps at a time at most, and with some room between up and down, so that nobody who stands still has it going back and forth.
    const int32 Was = Steps;
    if (Aim > Steps + .6f) Steps += Aim > Steps + 1.6f ? 2 : 1;
    else if (Steps > 0 && (Aim < Steps - .9f || Aim <= 0.f)) Steps -= Aim < Steps - 1.9f ? 2 : 1;
    if (Steps == Was) return;
    if (Steps <= 0) GiveBack();
    else Edge.Put(*FString::Printf(TEXT("%.2f"), Plainly + Step * Steps));
}

FString UPalmLawn::Status() const
{
    return FString::Printf(TEXT("share=%.2f points=%s plain=%.2f lands=%d groups=%d us=%.0f most_us=%.0f"), Share, *Edge.Has(), Plain(), Lands.Num(), Groups, Took, TookMost);
}
