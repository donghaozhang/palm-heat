#include "PalmFarCrowd.h"
#include "PalmCityState.h"
#include "PalmLife.h"
#include "PalmMapBeachTraffic.h"
#include "PalmMapBeachWk.h"
#include "PalmRoster.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
TAutoConsoleVariable<int32> CVarFar(TEXT("palm.FarCrowd"), 40, TEXT("How many simple figures stroll on the pavements farther than sixty metres away, at night; fewer by day and in the rain. Near by they are replaced by the real people. 0 = none."));
TAutoConsoleVariable<float> CVarFarAhead(TEXT("palm.FarCrowd.Ahead"), .65f, TEXT("What part of the far walkers should be where the camera looks: those behind it are put down again far ahead, where nobody sees them come. 0 = they are all round, as before."));
TAutoConsoleVariable<int32> CVarFarMeet(TEXT("palm.FarCrowd.Meet"), 1, TEXT("1 = who comes nearer is replaced sooner, from 72 metres on, a woman only by a woman until sixty, by anybody of the real people who is out of sight; ")
    TEXT("while nobody is free he turns round and keeps his distance. 0 = from sixty metres on, and at forty-six he is gone in any case, as before."));
TAutoConsoleVariable<int32> CVarFarSeats(TEXT("palm.FarCrowd.Seats"), 36, TEXT("How many simple figures sit at the tables farther than about forty metres away in the evening; fewer by day, at dawn and in the rain. The real guests take their chairs over. 0 = none."));

TAutoConsoleVariable<int32> CVarFarRain(TEXT("palm.FarCrowd.Rain"), 1, TEXT("1 = in the rain most of the far walkers stay out, seven of ten under umbrellas, the others faster. 0 = a third of them, and no umbrellas, as before."));

constexpr double FarSwaps = 6000., FarEnds = 4600., FarDots = 13000., FarFaint = 16500., FarLimit = 26000.;     // where one of the real people takes his place; where he goes in any case; from where on one may come into sight, and rather does; and the end of it
constexpr double FarMeets = 7200., FarLast = 3400.;     // the first two of these with palm.FarCrowd.Meet
constexpr double FarHip = 91.;

struct FFarRing { double Z, X, Y, Wide, Deep; };      // the middle, and half of it to the side and to the front

// A body that stands: rings one above the other, closed at both ends.
void FarColumn(FPalmTiny& Shape, TConstArrayView<FFarRing> Rings, int32 Sides, int32 Slot)
{
    const auto At = [&](int32 R, int32 S)
    {
        const double Angle = 2. * UE_DOUBLE_PI * (S % Sides + .5) / Sides;
        return FVector(Rings[R].X + FMath::Cos(Angle) * Rings[R].Deep, Rings[R].Y + FMath::Sin(Angle) * Rings[R].Wide, Rings[R].Z);
    };
    for (int32 R = 0; R + 1 < Rings.Num(); ++R)
        for (int32 S = 0; S < Sides; ++S) Shape.Quad(At(R, S), At(R, S + 1), At(R + 1, S + 1), At(R + 1, S), Slot);
    const int32 Last = Rings.Num() - 1;
    for (int32 S = 0; S < Sides; ++S)
    {
        Shape.Tri(FVector(Rings[Last].X, Rings[Last].Y, Rings[Last].Z), At(Last, S), At(Last, S + 1), Slot);
        Shape.Tri(FVector(Rings[0].X, Rings[0].Y, Rings[0].Z), At(0, S + 1), At(0, S), Slot);
    }
}

// Slots: the cloth, the skin, the hair. He looks along X; the ground is at 0.
FPalmTiny FarUpper(bool bWoman, bool bDress, bool bSleeves)
{
    FPalmTiny Out;
    if (!bWoman) FarColumn(Out, TArray<FFarRing>{{80., 0., 0., 18., 14.}, {104., 0., 0., 16.5, 11.5}, {128., .5, 0., 19.5, 12.5}, {142., 0., 0., 20.5, 11.5}, {150., -1., 0., 11., 7.}}, 8, 0);
    else if (!bDress) FarColumn(Out, TArray<FFarRing>{{80., 0., 0., 18.5, 14.}, {106., 0., 0., 13.5, 9.5}, {126., 1.5, 0., 16., 12.5}, {139., 0., 0., 17., 10.}, {147., -1., 0., 9., 6.}}, 8, 0);
    else FarColumn(Out, TArray<FFarRing>{{50., 0., 0., 24.5, 26.}, {70., 0., 0., 21.5, 19.5}, {88., 0., 0., 18.5, 13.5}, {106., 0., 0., 13., 9.5}, {126., 1.5, 0., 15.5, 12.5}, {139., 0., 0., 16., 9.5}, {146., -1., 0., 9., 6.}}, 8, 0);
    const double Up = bWoman ? -3. : 0.;
    FarColumn(Out, TArray<FFarRing>{{144. + Up, 0., 0., 5.5, 5.5}, {156. + Up, 1.5, 0., 5.8, 6.6}, {162. + Up, 2., 0., 7.2, 8.8}, {169. + Up, 1.5, 0., 7.4, 9.}, {176. + Up, 0., 0., 4.5, 6.}}, 8, 1);
    if (bWoman) FarColumn(Out, TArray<FFarRing>{{138., -7.5, 0., 7.5, 3.}, {152., -6., 0., 8.6, 5.}, {164., -3., 0., 8.8, 8.5}, {172., -1., 0., 7.4, 9.2}, {176.5, -1., 0., 3.5, 5.}}, 7, 2);
    else FarColumn(Out, TArray<FFarRing>{{158., -5.5, 0., 6.6, 4.}, {168., -2., 0., 8.1, 9.}, {174., -.5, 0., 7.2, 9.}, {179., -.5, 0., 3.5, 5.}}, 7, 2);
    const double Broad = bWoman ? 18.5 : 23.;
    for (const double Which : {-1., 1.})
    {
        FarColumn(Out, TArray<FFarRing>{{bSleeves ? 100. : 122., -1., Which * (Broad + 3.), 4.6, 5.2}, {141. + Up, -.5, Which * (Broad - 1.5), 5.4, 5.8}, {146. + Up, -.5, Which * (Broad - 5.), 4., 4.5}}, 6, 0);
        FarColumn(Out, TArray<FFarRing>{{80., 7., Which * (Broad + 3.5), 3., 4.}, {88., 5., Which * (Broad + 4.), 3.3, 4.}, {108., 0., Which * (Broad + 3.5), 3.8, 4.2}, {124., -1., Which * (Broad + 2.), 4., 4.4}}, 6, 1);
    }
    return Out;
}

// One leg, down from the hip. Slots: the cloth or the skin, the shoe.
FPalmTiny FarOneLeg(bool bBare)
{
    FPalmTiny Out;
    const double Thin = bBare ? .8 : 1.;
    FarColumn(Out, TArray<FFarRing>{{-84., -1., 0., 5.6 * Thin, 6. * Thin}, {-62., -1.5, 0., 6.2 * Thin, 7. * Thin}, {-44., .5, 0., 6.6 * Thin, 7. * Thin}, {-14., 0., 0., 8.4, 8.4}, {-1., 0., 0., 6.5, 6.}}, 7, 0);
    FarColumn(Out, TArray<FFarRing>{{-91., 5., 0., 4.8, 13.5}, {-86., 4., 0., 4.6, 12.}, {-81., -1.5, 0., 4.2, 6.}}, 7, 1);
    return Out;
}

// The leg of one who sits: forward from the hip and down from the knee.
FPalmTiny FarBentLeg()
{
    FPalmTiny Out;
    Out.Loft(TArray<FPalmTiny::FRing>{{-7.f, 1.f, 8.2f, 8.f}, {4.f, 1.f, 8.6f, 8.6f}, {38.f, 1.f, 6.6f, 6.8f}, {47.f, -.5f, 5.6f, 5.6f}}, 7, 0);
    FarColumn(Out, TArray<FFarRing>{{-48., 41., 0., 5.4, 5.8}, {-26., 41.5, 0., 6., 6.6}, {-2., 42., 0., 5.8, 6.}}, 7, 0);
    FarColumn(Out, TArray<FFarRing>{{-54., 47., 0., 4.8, 13.5}, {-49., 46., 0., 4.6, 12.}, {-45., 41., 0., 4.2, 6.}}, 7, 1);
    return Out;
}

// The umbrella over one who walks in the rain, all of one paint. Its stick stands on the ground beside the middle of him, so that it opens by its width.
FPalmTiny FarUmbrella()
{
    FPalmTiny Out;
    FarColumn(Out, TArray<FFarRing>{{186., 0., 0., 57., 57.}, {194., 0., 0., 51., 51.}, {203., 0., 0., 36., 36.}, {209., 0., 0., 17., 17.}, {211.5, 0., 0., 2., 2.}}, 8, 0);
    FarColumn(Out, TArray<FFarRing>{{112., 0., 0., 1.3, 1.3}, {190., 0., 0., 1.3, 1.3}}, 4, 0);
    return Out;
}

struct FFarLook { bool bWoman, bDress, bSleeves; FLinearColor Cloth; int32 Skin, Hair, Legs; };
const FFarLook FarLooks[] = {
    {false, false, false, {.62f, .60f, .54f}, 0, 0, 1},      // cream shirt, dark trousers
    {true,  true,  false, {.55f, .10f, .06f}, 1, 1, 2},      // a coral dress
    {false, false, true,  {.05f, .19f, .22f}, 1, 0, 0},      // teal, light trousers
    {true,  false, false, {.60f, .42f, .10f}, 0, 2, 1},      // yellow
    {false, false, false, {.035f, .045f, .08f}, 0, 1, 0},    // navy
    {true,  true,  false, {.45f, .48f, .55f}, 0, 0, 2},      // a pale dress
};
constexpr int32 FarSeated[] = {0, 2, 3, 4};        // of the looks above those without a skirt
bool HasRoof(int32 Walker) { return Walker * 7 % 10 < 7; }      // an umbrella of his own
}

void UPalmFarCrowd::Deinitialize()
{
    Holder = nullptr;        // it goes with the world, and so do the chairs
    Sitters.Reset();
    Clear();
    Super::Deinitialize();
}

void UPalmFarCrowd::Clear()
{
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    Shapes.Reset();
    Paints.Reset();
    Walkers.Reset();
    if (UPalmLife* const Life = UPalmLife::Of(GetWorld())) for (const FSitter& Each : Sitters) Life->GiveBack(Each.Seat);
    Sitters.Reset();
    Near.Reset();
    for (FPalmSwarm& Each : Bodies) Each = FPalmSwarm();
    for (FPalmSwarm& Each : Legs) Each = FPalmSwarm();
    for (FPalmSwarm& Each : Laps) Each = FPalmSwarm();
    for (FPalmSwarm& Each : Roofs) Each = FPalmSwarm();
    bRoofs = false;
    bReady = bFailed = false;
    BuildSeconds = 0.;
}

bool UPalmFarCrowd::Build()
{
    static_assert(UE_ARRAY_COUNT(FarLooks) == Looks);
    const double From = FPlatformTime::Seconds();
    // The paints: two skins, three heads of hair, the legs (light, dark, bare) and the shoes; then the cloth of each look.
    if (!Holder)
    {
        Holder = PalmTinyHolder(*GetWorld());
        for (const FLinearColor& Tint : {FLinearColor(.50f, .27f, .17f), FLinearColor(.17f, .08f, .045f), FLinearColor(.02f, .014f, .01f), FLinearColor(.07f, .035f, .015f), FLinearColor(.36f, .22f, .09f),
            FLinearColor(.50f, .44f, .33f), FLinearColor(.03f, .04f, .06f), FLinearColor(.40f, .21f, .13f), FLinearColor(.05f, .035f, .025f)}) Paints.Add(PalmTinyPaint(this, Tint, .8f));
        for (const FFarLook& Look : FarLooks) Paints.Add(PalmTinyPaint(this, Look.Cloth, .85f));
        for (const FLinearColor& Tint : {FLinearColor(.012f, .013f, .017f), FLinearColor(.015f, .035f, .11f), FLinearColor(.42f, .06f, .035f)}) Paints.Add(PalmTinyPaint(this, Tint, .3f));       // umbrellas, wet
        bFailed = !Holder || Paints.Contains(nullptr);
        if (bFailed) UE_LOG(LogTemp, Warning, TEXT("PALM_FAR none: the paint is not there"));
        return false;
    }
    FEye View;
    Eye(View);
    constexpr int32 Each = Most / Looks, EachSits = MostSit / SitLooks;
    static_assert(UE_ARRAY_COUNT(FarSeated) == SitLooks);
    const int32 Which = Shapes.Num();
    if (Which < Looks)
    {
        const FFarLook& Look = FarLooks[Which];
        UMaterialInterface* const Slots[] = {Paints[9 + Which], Paints[Look.Skin], Paints[2 + Look.Hair]};
        Shapes.Add(FarUpper(Look.bWoman, Look.bDress, Look.bSleeves).Make(this, Slots));
        bFailed = !Bodies[Which].Start(Holder, Shapes.Last(), Each + (MakeArrayView(FarSeated).Contains(Which) ? EachSits : 0), false, View.At);
    }
    else if (Which < Looks + LegKinds)
    {
        const int32 Kind = Which - Looks;
        int32 Wear = 0;
        for (const FFarLook& Look : FarLooks) Wear += Look.Legs == Kind;
        UMaterialInterface* const Slots[] = {Paints[5 + Kind], Paints[8]};
        Shapes.Add(FarOneLeg(Kind == 2).Make(this, Slots));
        bFailed = !Legs[Kind].Start(Holder, Shapes.Last(), Each * 2 * Wear, false, View.At);
    }
    else if (Which < Looks + LegKinds + SitKinds)
    {
        const int32 Kind = Which - Looks - LegKinds;       // light and dark, as of those who walk
        UMaterialInterface* const Slots[] = {Paints[5 + Kind], Paints[8]};
        Shapes.Add(FarBentLeg().Make(this, Slots));
        bFailed = !Laps[Kind].Start(Holder, Shapes.Last(), MostSit, false, View.At);
    }
    else if (Which < Looks + LegKinds + SitKinds + RoofKinds)
    {
        const int32 Kind = Which - Looks - LegKinds - SitKinds;
        UMaterialInterface* const Slots[] = {Paints[9 + Looks + Kind]};
        Shapes.Add(FarUmbrella().Make(this, Slots));
        bFailed = !Roofs[Kind].Start(Holder, Shapes.Last(), FMath::DivideAndRoundUp(Most, RoofKinds), false, View.At);
        if (!bFailed) Roofs[Kind].Show(false);
    }
    else
    {
        Walkers.SetNum(Most);
        Sitters.SetNum(MostSit);
        for (int32 I = 0; I < Most; ++I)
        {
            Walkers[I].Size = FMath::FRandRange(.93f, 1.05f);
            Walkers[I].Step = FMath::FRandRange(0.f, 6.f);
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_FAR start figures=%d strips=%d ms=%.1f"), Most, PalmBeachWalk::StripCount(), BuildSeconds * 1000.);
        return true;
    }
    if (bFailed) UE_LOG(LogTemp, Warning, TEXT("PALM_FAR none: shape %d could not be built"), Which);
    PalmCity::Did(TEXT("far crowd shape"));
    BuildSeconds += FPlatformTime::Seconds() - From;
    return false;
}

bool UPalmFarCrowd::Eye(FEye& Out) const
{
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    FRotator Looking;
    float Fov = 80.f;
    if (!PC || !PalmBeachWalk::View(*PC, Out.At, Looking, Fov)) return false;
    Out.Ahead = Looking.Vector();
    const double Half = FMath::DegreesToRadians(FMath::Clamp(double(Fov), 5., 120.) * .5);
    Out.Cone = Half + .12;
    Out.Zoom = FMath::Tan(Half) / .84;      // 1 for the usual picture of 80 degrees
    return true;
}

FVector UPalmFarCrowd::Ground(const FWalker& Him)
{
    return Him.From + Him.Along * Him.U + FVector(-Him.Along.Y, Him.Along.X, 0.) * Him.Side + FVector(0., 0., Him.Long > 1. ? Him.Rise * Him.U / Him.Long : 0.);
}

// A new way for him: out of the picture, or so far off that he is a few dots.
bool UPalmFarCrowd::Place(FWalker& Him, const FEye& Eye, bool bAnywhere, bool bBeach, double Now)
{
    const double Swaps = CVarFarMeet.GetValueOnGameThread() != 0 ? FarMeets : FarSwaps;
    const int32 Times = bAhead ? 10 : 6, Picky = bAhead ? Times : bAnywhere && CVarFarAhead.GetValueOnGameThread() > 0.f ? 4 : 0;
    for (int32 Try = 0; Try < Times; ++Try)
    {
        const TArray<int32>& From = bBeach && Sand.Num() && (Near.IsEmpty() || FMath::FRand() < .4f) ? Sand : Near;
        FVector A, B;
        float Half = 0.f;
        bool bSand = false;
        if (From.IsEmpty() || !PalmBeachWalk::Strip(From[FMath::RandHelper(From.Num())], A, B, Half, bSand)) continue;
        Him.From = A;
        Him.Along = (B - A).GetSafeNormal2D();
        Him.Long = FVector::Dist2D(A, B);
        Him.Rise = B.Z - A.Z;
        Him.U = FMath::FRandRange(130., Him.Long - 130.);
        Him.bSand = bSand;
        Him.Dir = FMath::RandBool() ? 1.f : -1.f;
        Him.Side = Him.Dir * FMath::FRandRange(.1f, .7f) * FMath::Clamp(Half, 0.f, 110.f);       // everybody keeps to the right
        const FVector To = Ground(Him) + FVector(0., 0., 90.) - Eye.At;
        const double Away = To.Size(), Far = Away * Eye.Zoom, Cos = FVector::DotProduct(To, Eye.Ahead) / FMath::Max(Away, 1.);
        const bool bInPicture = Cos > FMath::Cos(FMath::Min(Eye.Cone, 3.));
        if (Away < 3000. || Far < Swaps + 700. || Far > FarLimit - 1500. || (!bAnywhere && bInPicture && Far < (bAhead ? FarFaint : FarDots)) || (!bInPicture && Cos < .2 && FMath::FRand() < .7f)) continue;
        if (Try < Picky && !bInPicture) continue;
        const FVector Spot = Ground(Him);
        const bool bOccupied = UPalmRoster::People(GetWorld()).ContainsByPredicate([&Spot](const TWeakObjectPtr<ACharacter>& Each) { const ACharacter* const Real = Each.Get(); return Real && FVector::DistSquared2D(Real->GetActorLocation(), Spot) < FMath::Square(160.); })
            || Walkers.ContainsByPredicate([this, &Him, &Spot](const FWalker& Each) { return &Each != &Him && Each.bOn && FVector::DistSquared2D(Ground(Each), Spot) < FMath::Square(110.); });
        if (bOccupied) continue;
        Him.Pace = FMath::FRandRange(98.f, 158.f);
        Him.Yaw = float((Him.Along * Him.Dir).Rotation().Yaw);
        Him.bStands = FMath::FRand() < (bSand ? .85f : .22f);
        Him.Swing = 0.f;
        Him.RunsUntil = 0.;
        Him.Next = Now + FMath::FRandRange(6.f, 30.f);
        Him.bOn = true;
        Him.bWith = false;
        return true;
    }
    return false;
}

void UPalmFarCrowd::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    const int32 Count = FMath::Clamp(CVarFar.GetValueOnGameThread(), 0, Most);
    const int32 Chairs = FMath::Clamp(CVarFarSeats.GetValueOnGameThread(), 0, MostSit);
    if ((Count == 0 && Chairs == 0) || !PalmBeachWalk::Active())
    {
        if (Holder) Clear();
        return;
    }
    if (bFailed || !Black.Look(World)) return;
    if (!bReady)
    {
        if (!Black.bGround || !Black.Build([this] { return bFailed || Build(); }) || bFailed) return;
        bReady = true;
    }
    if (World->IsPaused()) return;
    FEye View;
    if (!Eye(View)) return;
    const uint64 Began = FPlatformTime::Cycles64();
    const double Now = World->GetTimeSeconds();
    const float Dt = FMath::Min(DeltaSeconds, .1f);
    const FPalmCityState& City = PalmCity::Now(World);
    const bool bCut = Black.bNow || FVector::DistSquared(View.At, EyeWas) > FMath::Square(3000.);
    EyeWas = View.At;
    if (Now >= NextNear || bCut)
    {
        NextNear = Now + 1.;
        Near.Reset();
        Sand.Reset();
        for (int32 I = 0; I < PalmBeachWalk::StripCount(); ++I)
        {
            FVector A, B;
            float Half = 0.f;
            bool bSand = false;
            if (PalmBeachWalk::Strip(I, A, B, Half, bSand) && (bSand || FVector::DistSquared2D(A, B) > FMath::Square(900.)) && FMath::PointDistToSegmentSquared(FVector(View.At.X, View.At.Y, A.Z), A, B) < FMath::Square(FarLimit * .8)) (bSand ? Sand : Near).Add(I);
        }
        if (City.Late > .35f) Share = FMath::Max(.4f, Share - .06f);
        else if (City.Late < .1f) Share = FMath::Min(1.f, Share + .03f);
    }
    PalmCity::Since(World, SeenEvents, [this, Now](const FPalmEvent& Event)
    {
        if (Event.Kind != EPalmEvent::Shot && Event.Kind != EPalmEvent::Blast && Event.Kind != EPalmEvent::Collapse) return;
        for (FWalker& Him : Walkers)
        {
            const FVector From = Him.bOn ? Ground(Him) - Event.Where : FVector::ZeroVector;
            if (!Him.bOn || From.SizeSquared2D() > FMath::Square(Event.Kind == EPalmEvent::Shot ? 11000. : 17000.)) continue;
            if (Now > Him.RunsUntil) Him.Dir = FVector::DotProduct(From, Him.Along) >= 0. ? 1.f : -1.f;
            Him.RunsUntil = FMath::Max(Him.RunsUntil, Now + 6. + Him.Step);
            Him.bStands = false;
        }
        for (FSitter& Him : Sitters)
            if (Him.Seat != INDEX_NONE && FVector::DistSquared2D(Him.At, Event.Where) < FMath::Square(12000.)) Him.LowUntil = Now + 14. + 6. * FMath::FRand();
    });

    // Many in the evening and at night, some by day, few before the sun is up.
    const float Hours = City.bWeather && City.Hour > 2.f && City.Hour < 7.f ? .3f : FMath::Lerp(City.bWeather && City.Hour < 16.f ? .6f : .85f, 1.f, PalmCity::Dark(World));
    const bool bRainy = CVarFarRain.GetValueOnGameThread() != 0;
    const int32 Want = FMath::RoundToInt(Count * Hours * Share * FMath::Lerp(1.f, bRainy ? .85f : .35f, FMath::Clamp(City.Rain, 0.f, 1.f)));
    if (const bool bWas = bWet; bWas != (bWet = bRainy && City.Rain > (bWas ? .08f : .2f)) && bWet) WetSince = Now;
    bool bOpen = false;
    const double Cone = FMath::Cos(FMath::Min(View.Cone, 3.));
    const bool bMeet = CVarFarMeet.GetValueOnGameThread() != 0;
    const double Swaps = bMeet ? FarMeets : FarSwaps;
    int32 Seen = 0, Behind = INDEX_NONE;
    int32 Tries = bCut ? Most : 2, Taken[Looks] = {}, LegTaken[LegKinds] = {};
    for (int32 I = 0; I < Walkers.Num(); ++I)
    {
        FWalker& Him = Walkers[I];
        FWalker* const Mate = I % 4 == 1 ? &Walkers[I - 1] : nullptr;      // every fourth may go with the one before him
        if (Him.bWith && (!Mate || !Mate->bOn)) Him.bWith = false;         // from now on by himself
        FVector P = Ground(Him);
        if (Him.bOn)
        {
            // Along the strip and back again, with a rest now and then.
            const bool bRuns = Now < Him.RunsUntil;
            if (Him.bWith)
            {
                Him.U = Mate->U;
                Him.Dir = Mate->Dir;
                Him.bStands = Mate->bStands;
                Him.RunsUntil = Mate->RunsUntil;
            }
            else
            {
                if (Now > Him.Next)
                {
                    Him.bStands = !Him.bStands && !bRuns && (Him.bSand || FMath::FRand() < .6f);
                    if (Him.bSand) Him.Next = Now + (Him.bStands ? FMath::FRandRange(20.f, 60.f) : FMath::FRandRange(2.f, 3.f));       // the ways on the beach are short
                    else Him.Next = Now + (Him.bStands ? FMath::FRandRange(5.f, 14.f) : FMath::FRandRange(12.f, 45.f));
                }
                if (!Him.bStands) Him.U += Him.Dir * (bRuns ? 400. : bWet && !HasRoof(I) ? Him.Pace * 1.35 : double(Him.Pace)) * Dt;
                if (bRuns && (Him.Dir > 0.f ? Him.U > Him.Long - 120. : Him.U < 120.))
                {
                    // The end of the way, and he does not run back to where the bang was.
                    Him.RunsUntil = 0.;
                    Him.bStands = true;
                    Him.Next = Now + FMath::FRandRange(12.f, 25.f);
                }
                else if (Him.U < 120.) Him.Dir = 1.f;
                else if (Him.U > Him.Long - 120.) Him.Dir = -1.f;
                Him.U = FMath::Clamp(Him.U, 0., Him.Long);
            }
            P = Ground(Him);
            const float Goes = Him.bStands ? 0.f : bRuns ? 400.f : Him.bWith ? Mate->Pace : bWet && !HasRoof(I) ? Him.Pace * 1.35f : Him.Pace;
            Him.Step = FMath::Fmod(Him.Step + Goes * Dt / (bRuns ? 230.f : 142.f) * 2.f * UE_PI, 2.f * UE_PI);
            Him.Swing = FMath::FInterpTo(Him.Swing, Goes <= 0.f ? 0.f : bRuns ? 40.f : 23.f, Dt, 6.f);
            const float Faces = float((Him.Along * Him.Dir).Rotation().Yaw) + (Him.bStands ? (I % 2 ? 80.f : -80.f) : 0.f);        // two who stand look at each other
            Him.Yaw += FMath::Clamp(float(FMath::FindDeltaAngleDegrees(Him.Yaw, Faces)), -240.f * Dt, 240.f * Dt);

            const FVector To = P + FVector(0., 0., 90.) - View.At;
            const double Away = To.Size(), Far = Away * View.Zoom;
            const bool bInPicture = FVector::DotProduct(To, View.Ahead) > Away * Cone;
            if (bInPicture) ++Seen;
            else if (!Him.bWith && !(I % 4 == 0 && Walkers.IsValidIndex(I + 1) && Walkers[I + 1].bWith)) Behind = I;
            if (Count == 0) Him.bOn = false;        // switched off while the chairs are still in use: at once, in the picture too
            else if (Far < Swaps)
            {
                if (!bInPicture || bCut) Him.bOn = false;
                else if (Now >= NextSwap)
                {
                    NextSwap = Now + .1;
                    const FVector Way = Him.Along * Him.Dir;
                    const bool bWoman = FarLooks[I % Looks].bWoman;
                    if (bMeet ? PalmBeachWalk::StandIn(World, P, Way, bWoman, 3500., Far < FarSwaps) != nullptr : PalmBeachWalk::TakeOver(World, P, Way, bWoman)) { ++Swapped; Him.bOn = false; }
                    else if (bMeet)
                    {
                        NextSwap = Now + .25;
                        if (Far < FarSwaps && !Him.bWith && FVector::DotProduct(Way, To) < 0. && (Him.Dir > 0.f ? Him.U : Him.Long - Him.U) > 600.)
                        {
                            Him.Dir = -Him.Dir;
                            Him.Pace = 170.f;
                            Him.bStands = false;
                            Him.Next = Now + 20.;
                            ++Turned;
                        }
                    }
                }
                if (Him.bOn && Far < (bMeet ? FarLast : FarEnds)) { ++Vanished; Him.bOn = false; }
            }
            else if (Far > FarLimit || (!bInPicture && Far > FarLimit * .7) || (I >= Want && (!bInPicture || Far > FarDots))) Him.bOn = false;
        }
        if (!Him.bOn && I < Want && Tries > 0)
        {
            --Tries;
            if (Mate && Mate->bOn && !Mate->bStands && I % 8 == 1 && FVector::Dist(Ground(*Mate), View.At) * View.Zoom > (bCut ? Swaps : FarDots))
            {
                const FWalker Kept = Him;
                Him = *Mate;
                Him.Size = Kept.Size;
                Him.Step = Kept.Step;
                Him.Side = Mate->Side + (Mate->Side > 0. ? -66. : 66.);
                Him.bWith = true;
            }
            else Place(Him, View, bCut, PalmCity::Dark(World) < .6f && City.Rain < .15f, Now);
            P = Ground(Him);
        }

        // To the shapes.
        const int32 Look = I % Looks, Kind = FarLooks[Look].Legs, Body = Taken[Look]++, First = LegTaken[Kind];
        LegTaken[Kind] += 2;
        FPalmSwarm& Roof = Roofs[I % RoofKinds];
        if (!Him.bOn) { Bodies[Look].Park(Body); Legs[Kind].Park(First); Legs[Kind].Park(First + 1); if (bRoofs) Roof.Park(I / RoofKinds); Him.Roof = bWet && HasRoof(I) ? 1.f : 0.f; continue; }
        // Each opens it in his own time when it begins; two who go together share one; who runs for his life lets go of it.
        const bool bHas = HasRoof(I) && !(Him.bWith && HasRoof(I - 1));
        Him.Roof = FMath::Clamp(Him.Roof + (bWet && bHas && Now >= Him.RunsUntil && Now > WetSince + (I * 7 % 11) * .5 ? Dt : -Dt) * 2.2f, 0.f, 1.f);
        bOpen |= Him.Roof > .02f;
        if (bRoofs)
        {
            if (Him.Roof <= .02f) Roof.Park(I / RoofKinds);
            else if (Roof.At.IsValidIndex(I / RoofKinds)) Roof.At[I / RoofKinds] = FTransform(FRotator(-4., Him.Yaw, 0.), P + FRotator(0., Him.Yaw, 0.).RotateVector(FVector(10., 13., 0.)) * Him.Size, FVector(FMath::Max(.12f, Him.Roof), FMath::Max(.12f, Him.Roof), 1.f) * Him.Size);
        }
        const double Angle = Him.Swing * FMath::Sin(Him.Step), Size = Him.Size;
        P.Z -= FarHip * Size * (1. - FMath::Cos(FMath::DegreesToRadians(Angle)));        // so that the feet stay on the ground
        const FQuat Turn = FRotator(0., Him.Yaw, 0.).Quaternion();
        if (Bodies[Look].At.IsValidIndex(Body)) Bodies[Look].At[Body] = FTransform(FRotator(Him.Swing > 30.f ? -7. : 0., Him.Yaw, 0.), P, FVector(Size));
        for (const int32 Which : {0, 1})
            if (Legs[Kind].At.IsValidIndex(First + Which))
                Legs[Kind].At[First + Which] = FTransform(FRotator(Which ? Angle : -Angle, Him.Yaw, 0.), P + Turn.RotateVector(FVector(0., Which ? 8.5 : -8.5, FarHip)) * Size, FVector(Size));
    }
    if (const float Ahead = CVarFarAhead.GetValueOnGameThread(); Behind != INDEX_NONE && !bCut && Now >= NextTurn && Seen < Want * Ahead)
    {
        const FWalker Kept = Walkers[Behind];
        bAhead = true;
        const bool bDone = Kept.bOn && Place(Walkers[Behind], View, false, PalmCity::Dark(World) < .6f && City.Rain < .15f, Now);
        bAhead = false;
        if (!bDone) Walkers[Behind] = Kept;
        NextTurn = Now + (bDone ? .3 : 1.5);
    }
    Sit(View, FMath::RoundToInt(Chairs * Hours * Share * FMath::Lerp(1.f, .5f, FMath::Clamp(City.Rain, 0.f, 1.f))), bCut, Now, Dt, Taken);
    for (FPalmSwarm& Each : Bodies) Each.Flush();
    for (FPalmSwarm& Each : Legs) Each.Flush();
    for (FPalmSwarm& Each : Laps) Each.Flush();
    if (bRoofs) for (FPalmSwarm& Each : Roofs) Each.Flush();
    if (bOpen != bRoofs)       // from the next frame on, when their places are known
    {
        bRoofs = bOpen;
        for (FPalmSwarm& Each : Roofs) Each.Show(bRoofs);
    }
    Cycles += FPlatformTime::Cycles64() - Began;
    ++Frames;
    if (Now < NextWord) return;
    NextWord = Now + 30.;
    Report();
}

// Those at the tables. Their chairs are lent by UPalmLife, whose own guests may take them over.
void UPalmFarCrowd::Sit(const FEye& Eye, int32 Want, bool bCut, double Now, float Dt, TArrayView<int32> Taken)
{
    UPalmLife* const Life = UPalmLife::Of(GetWorld());
    if (!Life) return;
    const double Cone = FMath::Cos(FMath::Min(Eye.Cone, 3.));
    int32 Tries = Black.bNow ? MostSit : bCut ? 14 : 1, OfKind[SitKinds] = {};
    for (int32 I = 0; I < Sitters.Num(); ++I)
    {
        FSitter& Him = Sitters[I];
        const auto InPicture = [&Eye, Cone](const FVector& At) { const FVector To = At + FVector(0., 0., 80.) - Eye.At; return FVector::DotProduct(To, Eye.Ahead) > To.Size() * Cone; };
        if (Him.Seat != INDEX_NONE)
        {
            const double Far = FVector::Dist(Him.At, Eye.At) * Eye.Zoom;
            const bool bSeen = InPicture(Him.At);
            if (!Life->IsLent(Him.Seat) || Far < 2300. || (!bSeen && (Far < 4000. || Far > 19000.)) || (I >= Want && (Want == 0 || !bSeen || Far > FarDots)))
            {
                Life->GiveBack(Him.Seat);
                Him.Seat = INDEX_NONE;
            }
        }
        if (Him.Seat == INDEX_NONE && I < Want && Tries > 0)
        {
            --Tries;
            const double Least = (bCut ? 3000. : 4500.) / Eye.Zoom;
            const int32 Seat = Life->LendSeat(Eye.At, Least, 17000. / Eye.Zoom, HashCombineFast(GetTypeHash(++SeatNo), GetTypeHash(I)), Him.At, Him.Yaw, Him.Height);
            if (Seat != INDEX_NONE && !bCut && InPicture(Him.At) && FVector::Dist(Him.At, Eye.At) * Eye.Zoom < FarDots) Life->GiveBack(Seat);
            else if (Seat != INDEX_NONE)
            {
                Him.Seat = Seat;
                Him.Low = 0.f;
                Him.LowUntil = 0.;
                ++SatDown;
            }
        }
        const int32 Look = FarSeated[I % SitLooks], Kind = FarLooks[Look].Legs % SitKinds, Body = Taken[Look]++, First = OfKind[Kind];
        OfKind[Kind] += 2;
        if (Him.Seat == INDEX_NONE) { Bodies[Look].Park(Body); Laps[Kind].Park(First); Laps[Kind].Park(First + 1); continue; }
        Him.Low = FMath::FInterpTo(Him.Low, Now < Him.LowUntil ? 1.f : 0.f, Dt, 4.f);
        // He leans to and fro a little, and turns to the others.
        const double Mine = Now * .5 + I * 1.7, Yaw = Him.Yaw + 9. * FMath::Sin(Mine * .7) * FMath::Sin(Mine * .23), Lean = 3. + 2.5 * FMath::Sin(Mine) - 52. * Him.Low;
        const FVector Lap = Him.At + FVector(0., 0., Him.Height + 9.) - FRotator(0., Him.Yaw, 0.).Vector() * 6.;
        const FQuat Back = FRotator(Lean, Yaw, 0.).Quaternion(), Turn = FRotator(0., Him.Yaw, 0.).Quaternion();
        if (Bodies[Look].At.IsValidIndex(Body)) Bodies[Look].At[Body] = FTransform(Back, Lap - Back.RotateVector(FVector(0., 0., FarHip)));
        for (const int32 Which : {0, 1})
            if (Laps[Kind].At.IsValidIndex(First + Which)) Laps[Kind].At[First + Which] = FTransform(Turn, Lap + Turn.RotateVector(FVector(0., Which ? 9. : -9., 0.)));
    }
}

void UPalmFarCrowd::Report()
{
    int32 Sit = 0;
    for (const FSitter& Each : Sitters) Sit += Each.Seat != INDEX_NONE;
    int32 On = 0, Seen = 0, Open = 0;
    FEye View;
    const bool bEye = Eye(View);
    for (const FWalker& Each : Walkers)
    {
        On += Each.bOn;
        Open += Each.bOn && Each.Roof > .5f;
        const FVector To = Ground(Each) - View.At;
        Seen += bEye && Each.bOn && FVector::DotProduct(To, View.Ahead) > To.Size() * FMath::Cos(FMath::Min(View.Cone, 3.));
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_FAR on=%d sit=%d (sat down so far %d) before_the_camera=%d replaced_by_people=%d vanished_near_by=%d strips=%d share=%.2f ms=%.3f turned_round=%d rain=%d umbrellas=%d"), On, Sit, SatDown, Seen, Swapped, Vanished, Near.Num(), Share, Frames ? FPlatformTime::ToMilliseconds64(Cycles) / Frames : 0., Turned, bWet, Open);
    Cycles = 0;
    Frames = 0;
}

static FAutoConsoleCommandWithWorldAndArgs GPalmFarReport(TEXT("palm.FarCrowd.Report"), TEXT("One line: how many of the far figures there are, how many were replaced by real people, and what they cost a frame."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World) { if (UPalmFarCrowd* const Far = World ? World->GetSubsystem<UPalmFarCrowd>() : nullptr) Far->Report(); }));
