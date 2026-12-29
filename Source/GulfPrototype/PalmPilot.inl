// Driver assistance for the local player. The existing city planner suggests
// stick inputs. Road physics, signals, crashes and the player keep authority.
#include "PalmAuto.h"
#include "PalmAutoDrive.h"
#include "PalmMapBeach_Lanes.inl"
#include "PalmTripScreen.inl"

struct FPalmPilot
{
    FPalmAutoDrive Path;
    enum class EState : uint8 { Manual, Cruise, Hold, Arrived, TakeOver };
    EState State=EState::Manual;
    int32 Mode=0;
    FVector Destination=FVector::ZeroVector;
    double Travel=0., Still=0., NextReport=0., Time=0., ShowUntil=0.;
    FVector Last=FVector::ZeroVector;
    float Before=0.f;

    bool Active() const { return State==EState::Cruise || State==EState::Hold; }
    const TCHAR* RouteName(bool Chinese=false) const
    {
        switch (Mode)
        {
            case 1: return Chinese ? TEXT("海滨大道") : TEXT("STRIP");
            case 2: return Chinese ? TEXT("第二街") : TEXT("SECOND STREET");
            case 3: return Chinese ? TEXT("第三街") : TEXT("THIRD STREET");
            default:return Chinese ? TEXT("自由巡航") : TEXT("CRUISE");
        }
    }
    static const TCHAR* Status(EState S,bool Chinese)
    {
        switch (S)
        {
            case EState::Cruise: return Chinese ? TEXT("辅助驾驶") : TEXT("PILOT");
            case EState::Hold: return Chinese ? TEXT("等待通行") : TEXT("HOLD");
            case EState::Arrived: return Chinese ? TEXT("已抵达") : TEXT("ARRIVED");
            case EState::TakeOver: return Chinese ? TEXT("请接管") : TEXT("TAKE OVER");
            default: return Chinese ? TEXT("手动驾驶") : TEXT("MANUAL");
        }
    }
    void Change(APalmVehicle& V,EState To,const TCHAR* Reason)
    {
        State=To;
        ShowUntil=V.GetWorld()->GetTimeSeconds()+4.;
        const FLinearColor Glow=To==EState::TakeOver ? FLinearColor(2.6f,.18f,.008f) :
            To==EState::Arrived ? FLinearColor(.03f,1.45f,.28f) :
            To==EState::Hold ? FLinearColor(1.24f,.68f,.045f) :
            To==EState::Cruise ? FLinearColor(.008f,1.32f,2.7f) : FLinearColor::Black;
        PalmCalima::Indicator(V.Body,Glow);
        UE_LOG(LogTemp,Display,TEXT("PALM_PILOT id=%s state=%s cause=%s route=%s at=%.0f,%.0f kmh=%.1f travelled=%.2f s=%.2f"),
               *V.ModelId,Status(To,false),Reason,RouteName(),V.GetActorLocation().X,V.GetActorLocation().Y,V.GetSpeedKmh(),Travel*.01,Time);
    }
    static bool Eligible(const APalmVehicle& V)
    {
        const UPalmAuto* Bot=UPalmAuto::Of(V.GetWorld());
        return V.Driver && !V.IsBoarding() && V.IsPlayerControlled() && V.IsLocallyControlled() &&
               !(Bot && Bot->IsOn()) && V.WantsOutUntil<0. && !V.Road.Crash.bActive &&
               V.GetWheelDamage()<.48f && V.GetPowerFactor()>.67f;
    }
    // Use actual lanes on this map. Don't ship any sampled map coordinates.
    bool Select(const APalmVehicle& V)
    {
        Destination=FVector::ZeroVector;
        if (!Mode) { Path.Anywhere(); return true; }
        double Best=UE_BIG_NUMBER;
        const FVector2D From(V.GetActorLocation()),Look(V.GetActorForwardVector());
        for (const auto& L : PalmMapBeach::Lanes)
        {
            if (L.exit || L.entry || FCString::Stricmp(ANSI_TO_TCHAR(L.street),RouteName())!=0) continue;
            const FVector2D A(L.az*100.,L.ax*100.), B(L.bz*100.,L.bx*100.);
            const FVector2D On=(B-A).GetSafeNormal();
            const double Len=FVector2D::Distance(A,B);
            if (Len<5400.) continue;
            const FVector2D Right(-On.Y,On.X);
            const FVector2D Where=A+On*(Len*.62)+Right*155.;
            const double Range=FVector2D::Distance(From,Where);
            if (Range<4500.) continue;
            const double Back=FVector2D::DotProduct(Where-From,Look)<0. ? 32000. : 0.;
            const double Cost=Range+Back+8000.*(1.-FVector2D::DotProduct(On,Look));
            if (Cost>=Best) continue;
            Destination=FVector(Where.X,Where.Y,0.);
            Best=Cost;
        }
        if (Best==UE_BIG_NUMBER) return false;
        Path.To(Destination);
        return true;
    }
    void Engage(APalmVehicle& V)
    {
        Travel=Still=Time=NextReport=0.;
        Last=V.GetActorLocation();
        Before=V.GetBodyDamage();
        Path=FPalmAutoDrive();
        Path.bBold=false;
        Path.bLights=Path.bManners=Path.bRoom=true;
        Path.bRaces=false;
        if (!Eligible(V) || V.GetSignedSpeed() < -55.f || UPalmCrashFx::InAir(V))
            return Change(V,EState::TakeOver,TEXT("unavailable"));
        if (!Path.Begin(V) || !Select(V))
            return Change(V,EState::TakeOver,TEXT("no-route"));
        Change(V,EState::Cruise,TEXT("start"));
    }
    // A separate short-range sweep protects the corners when pulling out
    // from a kerb. The navigator sees farther down the curved lane.
    static double Clearance(APalmVehicle& V,double Speed)
    {
        FCollisionQueryParams Ignore(SCENE_QUERY_STAT(PalmPilotSweep),false,&V);
        Ignore.AddIgnoredActor(V.Driver.Get());
        const FVector Forward=V.GetActorForwardVector().GetSafeNormal2D();
        const double Face=V.Dimensions.X*.5;
        const FVector Start=V.GetActorLocation()+Forward*(Face-21.);
        const FVector End=Start+Forward*FMath::Clamp(135.+Speed*.32+Speed*Speed/1200.,160.,2150.);
        FHitResult Hit;
        const auto Slice=FCollisionShape::MakeBox(FVector(18.,V.Dimensions.Y*.47,30.));
        if (!V.GetWorld()->SweepSingleByChannel(Hit,Start,End,Forward.Rotation().Quaternion(),ECC_Pawn,Slice,Ignore)) return UE_BIG_NUMBER;
        return Hit.Distance;
    }
    FPalmTripScreen Display;
    void Draw(APalmVehicle& V)
    {
        const FColor Signal=State==EState::TakeOver ? FColor(255,106,71) :
            State==EState::Hold ? FColor(255,210,78) :
            State==EState::Arrived ? FColor(86,238,168) :
            Active() ? FColor(35,222,255) : FColor(204,216,229);
        Display.Paint(V,V.Body,V.ModelId,int32(State)+Mode*8,Status(State,false),RouteName(),
                      Active() ? Path.Preview() : TConstArrayView<FVector2D>(),Signal);
    }
    void Tick(APalmVehicle& V,float Dt)
    {
        if (!Active())
        {
            if (State!=EState::Manual && (V.GetWorld()->GetTimeSeconds()>ShowUntil || !V.Driver))
                Change(V,EState::Manual,TEXT("cleared"));
            return;
        }
        if (!Eligible(V) || V.GetBodyDamage()>Before+.012f || UPalmCrashFx::InAir(V))
            return Change(V,EState::TakeOver,TEXT("interrupted"));
        if (V.bBrake || FMath::Abs(V.Steering)>.075f || FMath::Abs(V.Throttle)>.075f)
            return Change(V,EState::Manual,TEXT("player"));
        const FVector Here=V.GetActorLocation();
        const double Dist=FVector::Dist2D(Here,Last);
        if (Dist>1400.) return Change(V,EState::TakeOver,TEXT("displaced"));
        Travel+=Dist;
        Last=Here;
        Time+=Dt;
        const double Speed=FMath::Max(0.,double(V.GetSignedSpeed()));
        Still=Speed<14. ? Still+Dt : 0.;
        bool Horn=false;
        const FVector2D Command=Path.Step(V,Dt,false,false,Horn);
        if (Path.GivesUp() || Still>32. || Command.ContainsNaN())
            return Change(V,EState::TakeOver,TEXT("blocked"));
        if (Mode && Path.IsThere(V))
            return Change(V,EState::Arrived,TEXT("stop"));
        const double Gap=Clearance(V,Speed);
        const double Limit=FMath::Min(1490.,FMath::Sqrt(FMath::Max(0.,Gap-86.)*980.));
        const double Ask=FMath::Min(Command.Y,(Limit-Speed)*.006);
        const bool Hold=Speed<24. && Ask<=.025;
        if (Hold && State==EState::Cruise) Change(V,EState::Hold,TEXT("yield"));
        if (!Hold && State==EState::Hold) Change(V,EState::Cruise,TEXT("continue"));
        V.Steering=float(FMath::Clamp(Command.X,-1.,1.));
        // No automatic reverse, handbrake turns or scripted nudges.
        V.Throttle=float(FMath::Clamp(Ask,-FMath::Clamp((Speed-5.)/65.,0.,1.),.65));
        V.bBrake=Hold;
        if (Time>=NextReport)
        {
            UE_LOG(LogTemp,Display,TEXT("PALM_PILOT_INPUT id=%s s=%.2f xy=%.1f,%.1f yaw=%.2f kmh=%.2f steer=%.3f pedal=%.3f hold=%d gap=%.1f m=%.2f damage=%.4f"),
                *V.ModelId,Time,Here.X,Here.Y,V.GetActorRotation().Yaw,V.GetSpeedKmh(),V.Steering,V.Throttle,int32(Hold),Gap>2200. ? -1. : Gap,Travel*.01,V.GetBodyDamage());
            NextReport=Time+.25;
        }
    }
};

void APalmVehicle::TogglePilot()
{
    if (!Driver || IsBoarding() || !ActorHasTag(TEXT("PalmEV"))) return;
    if (!Pilot) Pilot=MakeShared<FPalmPilot>();
    if (Pilot->Active()) Pilot->Change(*this,FPalmPilot::EState::Manual,TEXT("toggle"));
    else Pilot->Engage(*this);
}

void APalmVehicle::NextPilotRoute()
{
    if (!Driver || IsBoarding() || !ActorHasTag(TEXT("PalmEV"))) return;
    if (!Pilot) Pilot=MakeShared<FPalmPilot>();
    Pilot->Mode=(Pilot->Mode+1)%4;
    if (Pilot->Active()) Pilot->Engage(*this);
    else Pilot->Change(*this,FPalmPilot::EState::Manual,TEXT("choose"));
}

FString APalmVehicle::PilotHint(bool Chinese) const
{
    if (!Driver || IsBoarding() || !ActorHasTag(TEXT("PalmEV"))) return FString();
    const auto Mode=Pilot ? Pilot->State : FPalmPilot::EState::Manual;
    if (Mode==FPalmPilot::EState::Manual && GetSpeedKmh()>2.8f && (!Pilot || GetWorld()->GetTimeSeconds()>Pilot->ShowUntil))
        return FString();
    const TCHAR* Name=Pilot ? Pilot->RouteName(Chinese) : Chinese ? TEXT("自由巡航") : TEXT("CRUISE");
    const bool bAuto=Pilot && Pilot->Active();
    const TCHAR* Cmd=bAuto ? (Chinese ? TEXT("Y 接管  ·  N 换线") : TEXT("Y Cancel  ·  N Route"))
                           : (Chinese ? TEXT("Y 辅助驾驶  ·  N 路线") : TEXT("Y Pilot  ·  N Route"));
    return FString::Printf(TEXT("%s   /   %s     %.0f km/h     %s"),FPalmPilot::Status(Mode,Chinese),Name,GetSpeedKmh(),Cmd);
}
