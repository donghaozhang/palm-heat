// While they look for him the map in the corner shows where: the ground they go over by now, and for each of them a fan, which way he looks and from how far off he would
// know him. It ends at the walls, and it gets shorter when he crouches, in the dark, in the rain and among people; so one learns from it how to get past them.
#include "PalmSquad.h"
#include "GulfCharacter.h"
#include "PalmCityState.h"
#include "PalmController.h"
#include "PalmPed.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"
#include "PalmWantedNow.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "TextureResource.h"

namespace
{
TAutoConsoleVariable<int32> CVarSquadMap(TEXT("palm.Squad.Map"), 1, TEXT("0: while they look for him the map in the corner shows no more than a dot for each of the police (as before). 1: also which way each of them looks, how far off he would know him, and the ground on which they look"));
}

bool UPalmSquad::MapOn() { return SearchOn() && CVarSquadMap.GetValueOnGameThread() != 0; }

const TArray<UPalmSquad::FView>& UPalmSquad::Views(FVector2D& Around, float& Wide, float& Shown) const
{
    SightsAsked = GetWorld()->GetTimeSeconds();
    Around = SightsFrom;
    Wide = SightsWide;
    Shown = SightsShown;
    return Sights;
}

// Every frame while they look for him: one of them looks along his seven beams for the next wall, the others are only where they are.
void UPalmSquad::Scan(float DeltaSeconds, double Now)
{
    UWorld* const World = GetWorld();
    const APalmController* const PC = Cast<APalmController>(World->GetFirstPlayerController());
    const AGulfCharacter* const Hero = PC ? PC->GetHero() : nullptr;
    const bool bOn = bWasLost && Hero && Hero->IsSearching() && FMath::Abs(Now - SightsAsked) < 1. && MapOn();
    if (!bOn && SightsShown <= 0.f) return;
    SightsShown = FMath::FInterpConstantTo(SightsShown, bOn ? 1.f : 0.f, DeltaSeconds, bOn ? 1.6f : 4.f);
    if (!bOn)
    {
        if (SightsShown <= 0.f) Sights.Reset();
        return;
    }

    const FVector Last = Hero->GetLastKnownPosition();
    const double Gone = Now - LostAt, Left = FMath::Max(Hero->GetEscapeLeft(), 0.f);
    SightsFrom = FVector2D(Last);
    SightsWide = float(1200. + 3600. * Gone / FMath::Max(Gone + Left, 1.));         // farther and farther out, as they go
    if (Now >= SightsAt || Now < SightsAt - 1.)
    {
        SightsAt = Now + .25;
        const bool bFirst = Sights.IsEmpty();
        const TArray<FView> Old = MoveTemp(Sights);
        Sights.Reset();
        const auto Put = [&](const AActor& Who, float Wide)
        {
            const FView* const Had = Old.FindByPredicate([&Who](const FView& V) { return V.Who.Get() == &Who; });
            FView& New = Sights.Add_GetRef(Had ? *Had : FView());
            New.Who = &Who;
            New.Wide = Wide;
        };
        for (const FMan& M : Men) if (const APalmPed* const P = M.Ped.Get(); P && P->IsAvailable() && !P->IsHidden()) Put(*P, 60.f);
        const APawn* const Pawn = PC->GetPawn();
        for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(World))
            if (const APalmVehicle* const Car = Each.Get(); Car && Pawn && Car->IsResponding() && !Car->IsHidden() && Car->GetVehicleKind() == EPalmVehicleKind::Car && FVector::DistSquared(Car->GetActorLocation(), Pawn->GetActorLocation()) < FMath::Square(6200.)) Put(*Car, 70.f);
        if (bFirst && !Sights.IsEmpty()) UE_LOG(LogTemp, Display, TEXT("PALM_HUNT map views=%d men=%d known_from=%.0f wide=%.0f t=%.2f"), Sights.Num(), Men.Num(), KnownFrom(*Hero), SightsWide, Now);
    }
    if (Sights.IsEmpty()) return;

    const float Reach = float(KnownFrom(*Hero));
    SightsNext = (SightsNext + 1) % Sights.Num();
    for (int32 I = 0; I < Sights.Num(); ++I)
    {
        FView& V = Sights[I];
        const AActor* const Who = V.Who.Get();
        if (!Who) continue;
        const APalmPed* const Man = Cast<APalmPed>(Who);
        const FVector Here = Who->GetActorLocation(), Way = Man ? EyesOf(*Man) : Who->GetActorForwardVector();
        V.At = FVector2D(Here);
        V.Yaw = float(Way.Rotation().Yaw);
        V.Reach = V.bLooked ? FMath::FInterpTo(V.Reach, Reach, DeltaSeconds, 5.f) : Reach;
        const FEye* const E = Man ? Eyes.FindByPredicate([Man](const FEye& Each) { return Each.Ped.Get() == Man; }) : nullptr;
        V.Sure = FMath::FInterpTo(V.Sure, E ? E->Aware : 0.f, DeltaSeconds, 8.f);
        if (I == SightsNext || !V.bLooked)
        {
            V.bLooked = true;
            const FVector Eye = Here + FVector(0., 0., !Man ? 85. : Man->IsCrouched() ? 30. : 62.);
            const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmSquadMap), false, Who);
            for (int32 K = 0; K < FView::Beams; ++K)
            {
                FHitResult Hit;
                const FVector To = Eye + FRotator(0., V.Yaw + V.Wide * (2. * K / (FView::Beams - 1) - 1.), 0.).Vector() * V.Reach;
                V.Free[K] = World->LineTraceSingleByObjectType(Hit, Eye, To, FCollisionObjectQueryParams(ECC_WorldStatic), Query) ? Hit.Distance : V.Reach;
            }
        }
        for (int32 K = 0; K < FView::Beams; ++K) V.Far[K] = FMath::FInterpTo(V.Far[K], FMath::Min(V.Free[K], V.Reach), DeltaSeconds, 12.f);
    }
}

// Onto the canvas of the map, inside its rim. Place: from metres in the city to where that is on it.
void PalmWantedNow::Sweeps(UCanvas& Canvas, const UWorld* World, TConstArrayView<FVector2D> Rim, TFunctionRef<FVector2D(double, double)> Place, const FVector2D& Origin, float Scale)
{
    const UPalmSquad* const Squad = UPalmSquad::Of(World);
    if (!Squad || !Canvas.DefaultTexture) return;
    FVector2D Around;
    float Wide = 0.f, Shown = 0.f;
    const TArray<UPalmSquad::FView>& Views = Squad->Views(Around, Wide, Shown);
    if (Shown <= 0.f) return;

    struct FCorner { FVector2D At; float Strong; };
    TArray<FCanvasUVTri> Tris;
    Tris.Reserve(240 + 20 * Views.Num());
    const auto Put = [&](const FCorner& A, const FCorner& B, const FCorner& C, const FLinearColor& Ink)
    {
        constexpr int32 Most = 24;
        FCorner P[Most], Q[Most];
        double In[Most];
        P[0] = A; P[1] = B; P[2] = C;
        int32 Num = 3;
        for (int32 Side = 0; Side < Rim.Num(); ++Side)
        {
            const FVector2D From = Rim[Side], Edge = Rim[(Side + 1) % Rim.Num()] - From;
            int32 Off = 0;
            for (int32 I = 0; I < Num; ++I) { In[I] = Edge.X * (P[I].At.Y - From.Y) - Edge.Y * (P[I].At.X - From.X); Off += In[I] < 0.; }
            if (Off == 0) continue;                             // so it is with nearly all of them
            if (Off == Num || Num + Off > Most) return;
            int32 N = 0;
            for (int32 I = 0; I < Num; ++I)
            {
                const int32 Was = (I + Num - 1) % Num;
                if ((In[Was] < 0.) != (In[I] < 0.))
                {
                    const double T = In[Was] / (In[Was] - In[I]);
                    Q[N++] = {FMath::Lerp(P[Was].At, P[I].At, T), FMath::Lerp(P[Was].Strong, P[I].Strong, float(T))};
                }
                if (In[I] >= 0.) Q[N++] = P[I];
            }
            if (N < 3) return;
            Num = N;
            for (int32 I = 0; I < N; ++I) P[I] = Q[I];
        }
        const auto Shade = [&](const FCorner& K) { FLinearColor Out = Ink; Out.A = K.Strong * Shown; return Out; };
        for (int32 I = 2; I < Num; ++I)
        {
            FCanvasUVTri& T = Tris.AddDefaulted_GetRef();
            T.V0_Pos = Origin + P[0].At * Scale; T.V1_Pos = Origin + P[I - 1].At * Scale; T.V2_Pos = Origin + P[I].At * Scale;
            T.V0_Color = Shade(P[0]); T.V1_Color = Shade(P[I - 1]); T.V2_Color = Shade(P[I]);
        }
    };
    const auto Strip = [&](const FCorner& A, const FCorner& B, const FCorner& C, const FCorner& D, const FLinearColor& Ink) { Put(A, B, C, Ink); Put(A, C, D, Ink); };     // round about

    // The ground: a rim that fades inwards, so that one still sees the streets.
    const FLinearColor Red(FColor(255, 84, 92)), Blue(FColor(150, 200, 255)), Amber(FColor(255, 196, 64));
    constexpr int32 Parts = 40;
    const auto Ring = [&](int32 I, double Radius, float Strong)
    {
        const double A = 2. * UE_DOUBLE_PI * I / Parts;
        return FCorner{Place((Around.X + FMath::Cos(A) * Radius) * .01, (Around.Y + FMath::Sin(A) * Radius) * .01), Strong};
    };
    for (int32 I = 0; I < Parts; ++I)
    {
        Strip(Ring(I, .7 * Wide, 0.f), Ring(I, Wide, .3f), Ring(I + 1, Wide, .3f), Ring(I + 1, .7 * Wide, 0.f), Red);
        Strip(Ring(I, Wide, .8f), Ring(I, Wide + 45., .8f), Ring(I + 1, Wide + 45., .8f), Ring(I + 1, Wide, .8f), Red);
    }
    for (const UPalmSquad::FView& V : Views)
    {
        if (!V.Who.IsValid() || V.Reach <= 0.f) continue;
        const bool bDoubts = V.Sure > .3f;              // somebody is there, he thinks
        const auto Corner = [&](int32 K, double Share)
        {
            const double Aside = 2. * K / (UPalmSquad::FView::Beams - 1) - 1., A = FMath::DegreesToRadians(V.Yaw + V.Wide * Aside), Far = V.Far[K] * Share;
            const float Strong = (bDoubts ? .82f : .64f) * float((1. - .85 * Far / V.Reach) * (1. - .45 * FMath::Abs(Aside)));
            return FCorner{Place((V.At.X + FMath::Cos(A) * Far) * .01, (V.At.Y + FMath::Sin(A) * Far) * .01), Strong};
        };
        for (int32 K = 0; K + 1 < UPalmSquad::FView::Beams; ++K)
        {
            Put(Corner(K, 0.), Corner(K, .5), Corner(K + 1, .5), bDoubts ? Amber : Blue);
            Strip(Corner(K, .5), Corner(K, 1.), Corner(K + 1, 1.), Corner(K + 1, .5), bDoubts ? Amber : Blue);
        }
    }
    if (Tris.IsEmpty()) return;
    FCanvasTriangleItem Item(Tris, Canvas.DefaultTexture->GetResource());
    Item.BlendMode = SE_BLEND_Translucent;
    Canvas.DrawItem(Item);
}
