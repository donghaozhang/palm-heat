#include "PalmRiftTank.h"

#include "PalmCityState.h"
#include "PalmCrashFx.h"
#include "PalmPuffs.h"
#include "PalmSound.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace PalmRift
{
// Seconds after the pressure wave reaches the middle. Two crack fronts
// run in opposite directions, rather than flashing the silhouette at once.
constexpr double When[] = { .184, .074, 0., .103, .202, .303 };
constexpr double Height[] = { 38., 84., 117., 147., 188., 222. };
constexpr double Offset[] = { 154., 164., 166., 138., 127., 102. };
static_assert(UE_ARRAY_COUNT(When) == PalmRiftKit::Bands);
constexpr double Release = .313;

// One pool of reflected light follows the metal. Both forks emit light on
// their own, so a new burst on the lower track cannot steal the highlight
// from the fork that is climbing the turret.
static FVector Reflection(const FVector& Base, const FVector& Touch, double Side, double Age, double Delay)
{
    auto At = [&](int32 I) { return Base+FVector(-Side*Offset[I],0.,Height[I]); };
    constexpr double Seat = .034;
    if (Age<Seat)
    {
        // From a nose or tail hit run around the corner, never through
        // the solid hull. Keep the first frame at the actual stem tip.
        const FVector Middle = At(2), Corner(Middle.X,Touch.Y,Touch.Z);
        const double Across = (Corner-Touch).Size(), Along = (Middle-Corner).Size();
        const double Distance = FMath::Clamp((Age+Delay)/(Seat+Delay),0.,1.)*(Across+Along);
        if (Distance<Across) return FMath::Lerp(Touch,Corner,Distance/Across);
        return FMath::Lerp(Corner,Middle,(Distance-Across)/FMath::Max(Along,.001));
    }
    for (int32 I=3; I<PalmRiftKit::Bands; ++I)
    {
        if (Age>=When[I]) continue;
        const double Begin = I==3 ? Seat : When[I-1];
        return FMath::Lerp(At(I-1),At(I),(Age-Begin)/(When[I]-Begin));
    }
    return At(PalmRiftKit::Bands-1);
}
}

void FPalmRiftTank::Cue(UWorld& World, int32 Band)
{
    const double Rise = PalmRift::Height[Band];
    const double Width = PalmRift::Offset[Band];
    auto* Fx = UPalmCrashFx::In(&World);
    auto* Puffs = UPalmPuffs::In(&World);
    const FVector Origin = Dock.GetLocation();
    const int32 Cloud = Puffs ? Puffs->NewCloud() : 0;
    FRandomStream Toss(4221+Band);
    for (double Side : {Facing,-Facing})
    {
        const FVector At = Place(FVector(-Side*Width,0.,Rise));
        const FVector Normal(-Side,0.,0.);
        if (Fx)
        {
            const int32 Count = Side==Facing && (Band!=2 || Delay>.06) ? 10 : 6;
            for (double Fan : {-1.,1.})
            {
                const FVector Way = (Normal*.64+FVector(0.,Fan,Band<2 ? .15 : .85)).GetSafeNormal();
                Fx->Sparks(At,Axis(Way),385.f+Band*53.f,142.f,Count,float(Origin.Z));
            }
        }
        if (!Puffs) continue;
        for (int32 I=0; I<(Band==0 ? 7 : 3); ++I)
        {
            FPalmPuff P;
            const bool Low = Band==0;
            P.Cloud = Cloud;
            P.At = At+Axis(FVector(-Side*5.,Toss.FRandRange(-13.f,13.f),Low ? -29. : 0.));
            P.V = Axis(Normal*Toss.FRandRange(15.f,79.f)+FVector(0.,Toss.FRandRange(-130.f,130.f),
                Low ? 8. : Toss.FRandRange(25.f,86.f)));
            P.Width = Low ? 36.f : 21.f;
            P.Grow = Low ? 75.f : 48.f;
            P.Aspect = Low ? .48f : 1.f;
            P.Life = Toss.FRandRange(.65f,1.5f);
            P.Opacity = Low ? .23f : .155f;
            P.Dark = Low ? .025f : .41f;
            P.DarkTo = .095f;
            P.Rise = Low ? 9.f : 53.f;
            P.Drag = Low ? 2.6f : 1.75f;
            P.Floor = float(Origin.Z);
            Puffs->Add(P);
        }
    }
}

void FPalmRiftTank::Heat(UWorld& World, double Age)
{
    const float Night = PalmCity::Dark(&World);
    double Bright = 0.;
    for (int32 I=0; I<PalmRiftKit::Bands; ++I)
    {
        const double T = Age-PalmRift::When[I];
        if (T<0.) continue;
        if (!(Hot & (1<<I)))
        {
            Hot |= 1<<I;
            Cue(World,I);
        }
        const bool Live = T<1.71;
        for (int32 L=0; L<2; ++L)
        {
            auto* Part = Parts[PalmRiftKit::Heat+2*I+L].Get();
            if (Part && Part->GetVisibleFlag()!=Live) Part->SetVisibility(Live);
        }
        if (!Live) continue;
        const double White = FMath::Exp(-8.9*T);
        const double Red = FMath::Exp(-2.44*T)*(1.-FMath::SmoothStep(1.05,1.71,T));
        if (auto* Skin = Edge[I].Get())
        {
            const FLinearColor Steel(float(104.*White+27.*Red),float(46.*White+2.5*Red),float(9.*White+.21*Red));
            Skin->SetVectorParameterValue(TEXT("Glow"),Steel*FMath::Lerp(1.f,.075f,Night));
        }
        Bright = FMath::Max(Bright,White);
    }
    if (auto* Light = Flash.Get())
    {
        const double Peak = FMath::Max(Bright,FMath::Exp(-19.*(Age+Delay)));
        const bool Show = Peak>.015;
        if (Show)
        {
            const FVector Leading = PalmRift::Reflection(FVector::ZeroVector,Relative(Contact),Facing,Age,Delay);
            Light->SetWorldLocation(Place(Leading+FVector(-Facing*28.,0.,6.)));
            const double Day = 1.-double(Night);
            // The seam is emissive. Limit the reflected spill to preserve
            // the first hairline, the green stems and the painted stripes.
            Light->SetIntensity(float(Peak*FMath::Lerp(.16,5.8,Day*Day)));
        }
        if (Light->GetVisibleFlag()!=Show) Light->SetVisibility(Show);
    }
}

void FPalmRiftTank::Quiet()
{
    if (Flash.IsValid()) Flash->SetVisibility(false);
    for (int32 I=PalmRiftKit::Heat; I<PalmRiftKit::Count; ++I)
        if (auto* Part = Parts[I].Get()) Part->SetVisibility(false);
}

void FPalmRiftTank::Debris(double Age)
{
    UInstancedStaticMeshComponent* Pool = Flakes.Get();
    if (!Pool || Age<.08) return;
    TArray<FTransform> Transforms;
    const int32 Count = Pool->GetInstanceCount();
    Transforms.Reserve(Count);
    FRandomStream Throw(7107);
    // Sample the ballistic arcs at absolute world time. The first bounce
    // loses horizontal speed as well as height, even with skipped frames.
    for (int32 I=0; I<Count; ++I)
    {
        const double Side = I%3==2 ? -Facing : Facing;
        const double T = Age-Throw.FRandRange(.09f,.39f);
        const double Size = Throw.FRandRange(.36f,1.28f);
        const double H = Throw.FRandRange(87.f,183.f);
        const double V = Throw.FRandRange(29.f,200.f);
        const double X = Throw.FRandRange(21.f,76.f);
        const double Y = Throw.FRandRange(-202.f,202.f);
        const double Spin = Throw.FRandRange(-21.f,21.f);
        const double Yaw = Throw.FRandRange(-3.14f,3.14f);
        if (T<0.)
        {
            Transforms.Emplace(FQuat::Identity,Dock.GetLocation(),FVector(.001));
            continue;
        }
        const double G = 980.;
        const double Speed = FMath::Sqrt(V*V+2.*G*H);
        const double Land = (Speed+V)/G;
        const double Bounce = Speed*.26;
        const double DT = FMath::Clamp(T-Land,0.,2.*Bounce/G);
        const double Along = FMath::Min(T,Land)+.42*DT;
        const double Z = T<Land ? H+T*(V-.5*G*T) : DT*(Bounce-.5*G*DT);
        const double Turn = Spin*Along*(1.-FMath::SmoothStep(Land,Land+2.*Bounce/G,T));
        const FQuat Attitude = FQuat(FVector::UpVector,Yaw+.31*Spin*Along)*FQuat(FVector::RightVector,Turn);
        const FVector P = Place(FVector(-Side*(165.+X*Along),Y*Along,Z+Size*.95));
        Transforms.Emplace(Basis()*Attitude,P,FVector(Size));
    }
    Pool->BatchUpdateInstancesTransforms(0,Transforms,true,false,true);
    if (!Pool->GetVisibleFlag()) Pool->SetVisibility(true);
}

void FPalmRiftTank::Flex(UWorld& World, double T)
{
    using namespace PalmRiftLoom;
    auto* Rubber = Sleeves.Get();
    auto* Wire = Copper.Get();
    if (!Rubber || !Wire) return;
    const int32 Mask = Loom.Advance(T,Travel);
    Broken |= Mask;
    const FVector Origin = Dock.GetLocation();
    TArray<FTransform> Lengths, Strands;
    Lengths.Reserve(Rubber->GetInstanceCount());
    Strands.Reserve(Wire->GetInstanceCount());
    auto Tube = [](const FVector& A, const FVector& B, double Width)
    {
        const FVector D = B-A;
        return FTransform(FQuat::FindBetweenNormals(FVector::UpVector,D.GetSafeNormal()),(A+B)*.5,
                          FVector(Width,Width,D.Size()+.32*Width)*.01);
    };
    for (int32 I=0; I<Pairs; ++I)
    {
        const auto& Spec = Runs[I];
        const auto& Loop = Loom.Loops[I];
        for (double Side : {-1.,1.})
        {
            auto Position = [&](PalmRiftLoom::FPoint P)
            {
                return Place(FVector(Side*Spec.Depth,P.Y,P.Z));
            };
            if (Mask&(1<<I))
            {
                if (auto* Fx = UPalmCrashFx::In(&World))
                    Fx->Sparks(Position(Loop.BreakAt),Axis(FVector(.85*Side,.46*Side,.24)),
                               262.f,84.f,9,float(Origin.Z));
            }
            for (const FLine& Lead : Loop.Line)
            {
                for (int32 J=1; J<=Links; ++J)
                    Lengths.Add(Tube(Position(Lead.Now[J-1]),Position(Lead.Now[J]),Spec.Diameter));
                for (double Bias : {-1.,1.})
                {
                    if (!Loop.Snapped)
                    {
                        Strands.Emplace(FQuat::Identity,Origin,FVector(.001));
                        continue;
                    }
                    const FVector Tip = Position(Lead.Now[Links]);
                    const FVector Tangent = (Tip-Position(Lead.Now[Links-1])).GetSafeNormal();
                    const FVector Core = Tip+Tangent*(2.31+Bias*.57)+Axis(FVector(Bias*.81,0.,-.41));
                    Strands.Add(Tube(Tip,Core,.44));
                }
            }
        }
    }
    Rubber->BatchUpdateInstancesTransforms(0,Lengths,true,false,true);
    if (!Rubber->GetVisibleFlag()) Rubber->SetVisibility(true);
    if (Broken)
    {
        Wire->BatchUpdateInstancesTransforms(0,Strands,true,false,true);
        if (!Wire->GetVisibleFlag()) Wire->SetVisibility(true);
    }
    if (Mask)
        UE_LOG(LogTemp,Display,TEXT("PALM_RIFT cables dt=%.3f snapped=%d total=%d"),T,Mask,Broken);
}

void FPalmRiftTank::Tick(double Now)
{
    if (!Busy() || !Foundation()) return;
    auto* World = Foundation()->GetWorld();
    if (!World) return;
    const double Age = Now-Start-Delay;
    const double T = Age-PalmRift::Release;
    const FVector Mid = Place(FVector(0.,0.,118.));
    auto Beat = [&](int32 Bit,double At)
    {
        if (Age<At || (Beats & Bit)) return false;
        Beats |= Bit;
        return true;
    };
    if (Beat(1,-Delay))
    {
        if (auto* Fx = UPalmCrashFx::In(World))
            Fx->Sparks(Contact,Axis(FVector(-.72*Facing,.32,.61)),540.f,179.f,18,float(Dock.GetLocation().Z));
    }
    if (Beat(2,.068)) UPalmSound::Play(World,TEXT("metal_crunch"),Mid,.61f,1.19f);
    // At low rates the last front and the release can share a frame.
    Heat(*World,Age);
    if (Beat(4,PalmRift::Release))
    {
        UPalmSound::Play(World,TEXT("car_crash_heavy"),Mid,.69f,.69f);
        for (int32 I=0; I<2; ++I)
            if (auto* Part = Parts[PalmRiftKit::TearAft+I].Get()) Part->SetVisibility(true);
        UE_LOG(LogTemp,Display,TEXT("PALM_RIFT release dt=%.3f bands=%d"),Now-Start,Hot);
    }
    if (Beat(8,.828)) UPalmSound::Play(World,TEXT("impact_metal"),Mid-Axis(FVector(0.,18.,60.)),.46f,.58f);
    if (Beat(16,1.055)) UPalmSound::Play(World,TEXT("shell_drop"),Mid-Axis(FVector(156.*Facing,34.,106.)),.27f,.74f);
    if (Beat(32,1.288)) UPalmSound::Play(World,TEXT("shell_drop"),Mid-Axis(FVector(180.*Facing,-37.,110.)),.19f,1.13f);

    Debris(Age);
    if (T>=0.)
    {
        for (int32 I=0; I<2; ++I)
        {
            const auto Pose = PalmRiftLoom::Hinge(I,T,Travel[I]);
            Bank(I,Pose.Out,Pose.Angle);
        }
        Flex(*World,T);
    }
    if (Age>=2.16)
    {
        Quiet();
        for (int32 I=0; I<2; ++I) Bank(I,Travel[I],0.);
        bResting = true;
        UE_LOG(LogTemp,Display,TEXT("PALM_RIFT settled dt=%.3f ends=%.1f,%.1f gap=%.1f bands=%d cues=%d"),
            Now-Start,Travel[0],Travel[1],Travel[0]+Travel[1],Hot,Beats);
    }
}
