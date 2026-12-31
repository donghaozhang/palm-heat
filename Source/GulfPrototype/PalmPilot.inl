// Driver assistance for the local player. The existing city planner suggests
// stick inputs. Road physics, signals, crashes and the player keep authority.
#include "PalmAuto.h"
#include "PalmAutoDrive.h"
#include "PalmMapBeachMM.h"
#include "PalmMapBeach_Lanes.inl"
#include "PalmTripScreen.inl"

struct FPalmPilot
{
    FPalmAutoDrive Path;
    enum class EState : uint8 { Manual, Cruise, Hold, Arrived, TakeOver, RearCheck, Reverse };
    EState State=EState::Manual;
    int32 Mode=0;
    FVector Destination=FVector::ZeroVector;
    double Travel=0., Still=0., NextReport=0., Time=0., ShowUntil=0.;
    FVector Last=FVector::ZeroVector;
    float Before=0.f;

    bool Recovering() const { return State==EState::RearCheck || State==EState::Reverse; }
    bool Active() const { return State==EState::Cruise || State==EState::Hold || Recovering(); }
    const TCHAR* RouteName(bool Chinese=false) const
    {
        switch (Mode)
        {
            case 4: return Chinese ? TEXT("地图选点") : TEXT("MAP PIN");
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
            case EState::RearCheck: return Chinese ? TEXT("检查车后") : TEXT("REAR CHECK");
            case EState::Reverse: return Chinese ? TEXT("倒车脱困") : TEXT("REVERSE");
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
            (To==EState::Hold || Recovering()) ? FLinearColor(1.24f,.68f,.045f) :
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
        const auto* PC=Cast<APalmController>(V.GetController());
        PalmMapBeachMM::FGuidance Trip;
        if (PC && PC->ReadTrip(Trip,false))
        {
            Mode=4;
            Destination=Trip.Stop;
            return !Trip.bArrived && Trip.Metres>=0 && Path.ToNavigationStop(Destination);
        }
        if (Mode==4) Mode=0;
        Destination=FVector::ZeroVector;
        if (!Mode) { Path.Anywhere(); return true; }
        double Best=UE_BIG_NUMBER;
        const FVector2D From(V.GetActorLocation());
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
            // The closest pin can be on the opposite carriageway, a
            // whole block beyond the first reachable kerb on this street.
            // Compare legal itineraries, including the approach to the stop.
            const double Cost=Path.KerbRouteCost(Where);
            if (Cost<0. || !FMath::IsFinite(Cost)) continue;
            if (Cost>=Best) continue;
            Destination=FVector(Where.X,Where.Y,0.);
            Best=Cost;
        }
        if (Best==UE_BIG_NUMBER) return false;
        UE_LOG(LogTemp,Display,TEXT("PALM_KERB id=%s street=%s cost_m=%.2f"),
               *V.ModelId,RouteName(),Best*.01);
        Path.To(Destination);
        return true;
    }
    // A normal pursuit look-ahead expects a clear lane ahead. From a
    // parking space a clear side gap and a tighter first arc are needed.
    double DepartAt=0.;
    bool bPullOut=false, bWaitingForGap=false;
    FVector2D LaneAlong=FVector2D::ZeroVector, Line=FVector2D::ZeroVector;
    void CheckKerb(const APalmVehicle& V)
    {
        DepartAt=Travel;
        bPullOut=bWaitingForGap=false;
        if (V.GetSpeedKmh()>3.f) return;
        const auto View=Path.Preview();
        if (View.Num()<3) return;
        const FVector2D Here(V.GetActorLocation()), Nose=FVector2D(V.GetActorForwardVector()).GetSafeNormal();
        double Least=UE_BIG_NUMBER;
        for (const auto& L : PalmMapBeach::Lanes)
        {
            if (L.exit || L.entry) continue;
            const FVector2D A(L.az*100.,L.ax*100.), B(L.bz*100.,L.bx*100.);
            const FVector2D Along=(B-A).GetSafeNormal();
            if (FVector2D::DotProduct(Nose,Along)<.966) continue;
            const double Ahead=FVector2D::DotProduct(Here-A,Along);
            if (Ahead<0. || Ahead+1900.>FVector2D::Distance(A,B)) continue;
            const FVector2D Nearest=A+Along*Ahead;
            const double Off=FVector2D::Distance(Here,Nearest);
            if (Off>=Least) continue;
            Least=Off;
            Line=Nearest;
            LaneAlong=Along;
            bPullOut=Off>FMath::Max(260.,double(L.width)*52.) && Off+V.Dimensions.Y*.5<=double(L.kerbRoom)*100.+12.;
        }
        if (!bPullOut) return;
        // Only join this lane if it is on the chosen route. A parallel
        // service road can be just as close as the one on the navigator.
        bPullOut=false;
        for (const FVector2D& P : View)
        {
            const double Ahead=FVector2D::DotProduct(P-Line,LaneAlong);
            if (Ahead>1900.) break;
            if (Ahead>=680. && FMath::Abs(FVector2D::CrossProduct(LaneAlong,P-Line))<65.)
            {
                bPullOut=bWaitingForGap=true;
                UE_LOG(LogTemp,Display,TEXT("PALM_DEPART id=%s state=prepare offset=%.1f"),*V.ModelId,Least);
                break;
            }
        }
    }
    bool RoomToJoin(APalmVehicle& V)
    {
        if (!bWaitingForGap) return true;
        FCollisionQueryParams Ignore(SCENE_QUERY_STAT(PalmPilotShoulder),false,&V);
        Ignore.AddIgnoredActor(V.Driver.Get());
        const FVector Along(LaneAlong.X,LaneAlong.Y,0.), At(Line.X,Line.Y,V.GetActorLocation().Z);
        // Check the lane alongside and the traffic approaching from behind.
        FHitResult Hit;
        const auto Side=FCollisionShape::MakeBox(FVector(28.,V.Dimensions.Y*.60,31.));
        if (V.GetWorld()->SweepSingleByChannel(Hit,At+Along*695.,At-Along*2260.,Along.Rotation().Quaternion(),ECC_Pawn,Side,Ignore))
            return false;
        bWaitingForGap=false;
        UE_LOG(LogTemp,Display,TEXT("PALM_DEPART id=%s state=gap s=%.2f"),*V.ModelId,Time);
        return true;
    }
    void Join(APalmVehicle& V,FVector2D& Command,double Speed)
    {
        const FVector2D To=Line-FVector2D(V.GetActorLocation());
        const FVector2D Nose=FVector2D(V.GetActorForwardVector()).GetSafeNormal();
        const double Lateral=FVector2D::CrossProduct(LaneAlong,To);
        const double Turn=FMath::RadiansToDegrees(FMath::Atan2(FVector2D::CrossProduct(LaneAlong,Nose),FVector2D::DotProduct(LaneAlong,Nose)));
        if ((FMath::Abs(Lateral)<33. && FMath::Abs(Turn)<5.) || Travel-DepartAt>1850.)
        {
            bPullOut=false;
            UE_LOG(LogTemp,Display,TEXT("PALM_DEPART id=%s state=release cm=%.1f yaw=%.2f m=%.2f"),*V.ModelId,Lateral,Turn,Travel*.01);
            return;
        }
        const double Aim=FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Lateral,353.)),-34.,34.);
        Command.X=FMath::Clamp((Aim-Turn)*.062-.69*double(V.Road.YawRate),-1.,1.);
        // Both the planner's brake and the normal front sweep remain in force.
        Command.Y=FMath::Min(Command.Y,(317.-Speed)*.006);
    }
    void ResetPath()
    {
        Path=FPalmAutoDrive();
        Path.bBold=false;
        Path.bLights=Path.bManners=Path.bRoom=true;
        Path.bRaces=false;
    }
    void Engage(APalmVehicle& V)
    {
        Travel=Still=Time=NextReport=0.;
        Last=V.GetActorLocation();
        Before=V.GetBodyDamage();
        Blocker.Reset();
        bTried=false;
        ResetPath();
        if (!Eligible(V) || V.GetSignedSpeed() < -55.f || UPalmCrashFx::InAir(V))
            return Change(V,EState::TakeOver,TEXT("unavailable"));
        // A walking landmark is not a legal vehicle stop. Do not switch
        // to free cruise or show a takeover warning when the car can stay.
        PalmMapBeachMM::FGuidance Trip;
        const auto* PC=Cast<APalmController>(V.GetController());
        if (PC && PC->ReadTrip(Trip,false) && Trip.bWalkOnly)
            return Change(V,EState::Manual,TEXT("walk"));
        if (!Path.Begin(V) || !Select(V))
            return Change(V,EState::TakeOver,TEXT("no-route"));
        CheckKerb(V);
        Change(V,EState::Cruise,TEXT("start"));
    }
    // A separate short-range sweep protects the corners when pulling out
    // from a kerb. The navigator sees farther down the curved lane.
    static double Clearance(APalmVehicle& V,double Speed,FHitResult& Hit)
    {
        FCollisionQueryParams Ignore(SCENE_QUERY_STAT(PalmPilotSweep),false,&V);
        Ignore.AddIgnoredActor(V.Driver.Get());
        const FVector Forward=V.GetActorForwardVector().GetSafeNormal2D();
        const double Face=V.Dimensions.X*.5;
        const FVector Start=V.GetActorLocation()+Forward*(Face-21.);
        const FVector End=Start+Forward*FMath::Clamp(135.+Speed*.32+Speed*Speed/1200.,160.,2150.);
        const auto Slice=FCollisionShape::MakeBox(FVector(18.,V.Dimensions.Y*.47,30.));
        if (!V.GetWorld()->SweepSingleByChannel(Hit,Start,End,Forward.Rotation().Quaternion(),ECC_Pawn,Slice,Ignore)) return UE_BIG_NUMBER;
        return Hit.Distance;
    }
    // A queue or a pedestrian is not an invitation to reverse. Require the
    // same physical obstruction directly under the stopped car's nose.
    TWeakObjectPtr<AActor> Blocker;
    double BlockedSince=0., CheckedAt=0., ClearSince=0., ReverseGoal=0.;
    FVector BackFrom=FVector::ZeroVector, BackNose=FVector::ZeroVector;
    bool bTried=false, bStopping=false;
    static bool FixedObstacle(const FHitResult& Hit)
    {
        const AActor* Who=Hit.GetActor();
        if (!IsValid(Who)) return false;
        if (const auto* Other=Cast<APalmVehicle>(Who))
            return !Other->IsInTraffic() && !Other->GetDriverCharacter() && !Other->IsBoarding() &&
                   !Other->bPatrolUnit && Other->GetSpeedKmh()<.5f;
        return !Who->IsA<APawn>() && Hit.GetComponent() &&
               Hit.GetComponent()->GetCollisionObjectType()==ECC_WorldStatic;
    }
    bool TryRecovery(APalmVehicle& V,const FHitResult& Hit,bool Stopped)
    {
        AActor* Obstacle=Stopped && V.GetSpeedKmh()<.4f && Hit.bBlockingHit && Hit.Distance<90. &&
            FixedObstacle(Hit) ? Hit.GetActor() : nullptr;
        if (!Obstacle || Blocker.Get()!=Obstacle)
        {
            Blocker=Obstacle;
            BlockedSince=Time;
            return false;
        }
        const FVector P=V.GetActorLocation();
        if (Time-BlockedSince<1.35 || (bTried && FVector::Dist2D(P,BackFrom)<2200.) ||
            (Mode && FVector::Dist2D(P,Destination)<850.)) return false;
        const int32 Lane=Path.RecoveryLane();
        if (Lane==INDEX_NONE) return false;
        const auto& L=PalmMapBeach::Lanes[Lane];
        const FVector2D A(L.az*100.,L.ax*100.), B(L.bz*100.,L.bx*100.);
        const FVector2D Along=(B-A).GetSafeNormal(), Here(P), Nose(V.GetActorForwardVector().GetSafeNormal2D());
        const double Half=V.Dimensions.X*.5;
        ReverseGoal=FMath::Clamp(V.Dimensions.X*1.25,485.,650.);
        // Stay within the same block and road. Keep the rear axle out of
        // the junction even when the space behind looks completely clear.
        const FVector2D End=Here-Nose*(ReverseGoal+Half);
        if (L.entry || L.exit || FVector2D::DotProduct(Along,Nose)<.94 ||
            FVector2D::DotProduct(End-A,Along)<160. || FVector2D::DotProduct(B-Here,Along)<Half+100. ||
            FMath::Abs(FVector2D::CrossProduct(Along,End-A))+V.Dimensions.Y*.5>L.kerbRoom*100.+30.) return false;
        BackFrom=P;
        BackNose=V.GetActorForwardVector().GetSafeNormal2D();
        CheckedAt=ClearSince=Time;
        bTried=true;
        bStopping=false;
        Blocker.Reset();
        Change(V,EState::RearCheck,TEXT("obstruction"));
        return true;
    }
    static double RearClearance(APalmVehicle& V)
    {
        FCollisionQueryParams Ignore(SCENE_QUERY_STAT(PalmPilotReverse),false,&V);
        Ignore.AddIgnoredActor(V.Driver.Get());
        const FVector Nose=V.GetActorForwardVector().GetSafeNormal2D();
        const FVector Hull=V.Hull->GetScaledBoxExtent();
        const FVector Tail=V.GetActorLocation()-Nose*(FMath::Max(Hull.X,V.Dimensions.X*.5)-16.);
        // Cover both rear corners, including pedestrians outside the centre
        // ray. Start on the bumper so an overlap means zero available room.
        const auto Box=FCollisionShape::MakeBox(FVector(16.,FMath::Max(Hull.Y,V.Dimensions.Y*.5)+14.,Hull.Z));
        FHitResult Hit;
        if (!V.GetWorld()->SweepSingleByChannel(Hit,Tail,Tail-Nose*1100.,Nose.Rotation().Quaternion(),ECC_Pawn,Box,Ignore))
            return 1100.;
        return Hit.bStartPenetrating ? 0. : Hit.Distance;
    }
    // Only this state may request reverse torque. Brake to rest before
    // changing direction, then rejoin from the actual position and heading.
    void Recover(APalmVehicle& V)
    {
        const double Backed=FVector::DotProduct(BackFrom-V.GetActorLocation(),BackNose);
        const double Remaining=ReverseGoal-Backed;
        const double Speed=FMath::Max(0.,-double(V.GetSignedSpeed()));
        const double StopRoom=Speed*.16+Speed*Speed/850.+6.;
        const double Rear=RearClearance(V);
        const bool Clear=Rear>FMath::Max(Remaining,StopRoom)+125.;
        const bool OffLine=FVector::DotProduct(BackNose,V.GetActorForwardVector())<.993;
        if (Remaining<=StopRoom || OffLine || Time-CheckedAt>=10.) bStopping=true;
        if (bStopping && V.GetSpeedKmh()<.2f)
        {
            if (OffLine || Remaining>85.) return Change(V,EState::TakeOver,TEXT("reverse-limit"));
            ResetPath();
            if (!Path.Begin(V) || (Mode==4 && !Path.ToNavigationStop(Destination)))
                return Change(V,EState::TakeOver,TEXT("resume-route"));
            if (Mode && Mode!=4) Path.To(Destination);
            CheckKerb(V);
            Still=0.;
            Change(V,EState::Cruise,TEXT("recovered"));
        }
        else if (!bStopping)
        {
            if (!Clear || FMath::Abs(V.Road.SteerAngle)>.025f)
            {
                ClearSince=Time;
                if (State==EState::Reverse) Change(V,EState::RearCheck,TEXT("rear-brake"));
                if (Time-CheckedAt>=6. && V.GetSpeedKmh()<.2f)
                    return Change(V,EState::TakeOver,TEXT("rear-blocked"));
            }
            else if (State==EState::RearCheck && Time-ClearSince>=.45 && V.GetSpeedKmh()<.2f)
                Change(V,EState::Reverse,TEXT("rear-clear"));
        }
        const bool Drive=State==EState::Reverse && !bStopping && Clear;
        V.Steering=0.f;
        V.Throttle=Drive ? float(FMath::Clamp((Speed-205.)*.007,-.50,0.)) : 0.f;
        V.bBrake=!Drive;
        if (Time>=NextReport || State==EState::Cruise)
        {
            UE_LOG(LogTemp,Display,TEXT("PALM_RECOVER id=%s s=%.2f backed_cm=%.1f rear_cm=%.1f v_cm_s=%.1f pedal=%.3f brake=%d damage=%.4f"),
                *V.ModelId,Time,Backed,Rear,V.GetSignedSpeed(),V.Throttle,int32(V.bBrake),V.GetBodyDamage());
            NextReport=Time+.20;
        }
    }
    FPalmTripScreen Display;
    void Draw(APalmVehicle& V)
    {
        const FColor Signal=State==EState::TakeOver ? FColor(255,106,71) :
            (State==EState::Hold || Recovering()) ? FColor(255,210,78) :
            State==EState::Arrived ? FColor(86,238,168) :
            Active() ? FColor(35,222,255) : FColor(204,216,229);
        const auto Trip=PalmMapBeachMM::Guidance(&V,false);
        const int32 DisplayMode=Trip.Instruction ? 4 : Mode;
        Display.Paint(V,V.Body,V.ModelId,int32(State)+DisplayMode*8,Status(State,false),
                      Trip.Instruction ? Trip.Instruction : RouteName(),
                      Trip.Line,Signal,Trip.bStop ? &Trip.Stop : nullptr,Trip.Metres);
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
        if (Recovering()) return Recover(V);
        const double Speed=FMath::Max(0.,double(V.GetSignedSpeed()));
        Still=Speed<14. ? Still+Dt : 0.;
        bool Horn=false;
        const bool bGap=RoomToJoin(V);
        FVector2D Command=bGap ? Path.Step(V,Dt,false,false,Horn) : FVector2D(0.,-1.);
        if (bGap && bPullOut) Join(V,Command,Speed);
        if (Path.GivesUp() || Still>32. || Command.ContainsNaN())
            return Change(V,EState::TakeOver,TEXT("blocked"));
        if (Mode && Path.IsThere(V))
            return Change(V,EState::Arrived,TEXT("stop"));
        FHitResult Front;
        const double Gap=Clearance(V,Speed,Front);
        const double Limit=FMath::Min(1490.,FMath::Sqrt(FMath::Max(0.,Gap-86.)*980.));
        const double Ask=FMath::Min(Command.Y,(Limit-Speed)*.006);
        const bool Hold=Speed<24. && Ask<=.025;
        if (TryRecovery(V,Front,Hold)) return Recover(V);
        if (Hold && State==EState::Cruise) Change(V,EState::Hold,bGap ? TEXT("yield") : TEXT("traffic"));
        if (!Hold && State==EState::Hold) Change(V,EState::Cruise,TEXT("continue"));
        V.Steering=float(FMath::Clamp(Command.X,-1.,1.));
        // A normal yield or stop must never turn braking into reverse.
        V.Throttle=float(FMath::Clamp(Ask,-FMath::Clamp((Speed-5.)/65.,0.,1.),.65));
        V.bBrake=Hold;
        if (Time>=NextReport)
        {
            UE_LOG(LogTemp,Display,TEXT("PALM_PILOT_INPUT id=%s s=%.2f xy=%.1f,%.1f yaw=%.2f kmh=%.2f steer=%.3f pedal=%.3f hold=%d gap=%.1f m=%.2f damage=%.4f"),
                *V.ModelId,Time,Here.X,Here.Y,V.GetActorRotation().Yaw,V.GetSpeedKmh(),V.Steering,V.Throttle,int32(Hold),Gap>2200. ? -1. : Gap,Travel*.01,V.GetBodyDamage());
            NextReport=Time+.25;
        }
    }
    bool HasStop() const { return Mode != 0 && (Active() || State==EState::Arrived); }

    static void ResetDestination(APalmVehicle& V)
    {
        if (auto* P=V.Pilot.Get())
        {
            P->Mode=0;
            P->Destination=FVector::ZeroVector;
            if (P->State!=EState::Manual) P->Change(V,EState::Manual,TEXT("map"));
            P->Display.Next=-1.;
        }
    }

    static PalmMapBeachMM::FGuidance ForHUD(const APalmVehicle* Vehicle, bool bChinese)
    {
        PalmMapBeachMM::FGuidance Out;
        const FPalmPilot* P = Vehicle ? Vehicle->Pilot.Get() : nullptr;
        if (!P || !Vehicle->Driver || Vehicle->IsBoarding() || (!P->Active() && P->State!=EState::Arrived)) return Out;
        if (P->Active()) Out.Line = P->Path.MapPreview();
        Out.Road = P->RouteName(bChinese);
        Out.bStop = P->HasStop();
        Out.bArrived = P->State==EState::Arrived;
        if (Out.bStop) Out.Stop = P->Destination;
        return Out;
    }
};

void PalmMapBeachMM::CancelPilot(APalmVehicle& Vehicle)
{
    FPalmPilot::ResetDestination(Vehicle);
}

PalmMapBeachMM::FGuidance PalmMapBeachMM::Guidance(const APawn* Pawn, bool bChinese)
{
    FGuidance Trip;
    const auto* PC=Pawn ? Cast<APalmController>(Pawn->GetController()) : nullptr;
    if (PC && PC->ReadTrip(Trip,bChinese)) return Trip;
    return FPalmPilot::ForHUD(Cast<APalmVehicle>(Pawn),bChinese);
}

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
    if (auto* PC=Cast<APalmController>(GetController())) PC->ForgetTrip();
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
    const auto* PC=Cast<APalmController>(GetController());
    PalmMapBeachMM::FGuidance Trip;
    const TCHAR* Name=(PC && PC->ReadTrip(Trip,Chinese)) ? Trip.Road :
        Pilot ? Pilot->RouteName(Chinese) : Chinese ? TEXT("自由巡航") : TEXT("CRUISE");
    const bool bAuto=Pilot && Pilot->Active();
    const TCHAR* Cmd=bAuto ? (Chinese ? TEXT("Y 接管  ·  N 换线") : TEXT("Y Cancel  ·  N Route"))
                           : (Chinese ? TEXT("Y 辅助驾驶  ·  N 路线") : TEXT("Y Pilot  ·  N Route"));
    if (PC && PC->UsesPad())
        Cmd=bAuto ? (Chinese ? TEXT("下 接管  ·  右 换线") : TEXT("Down Cancel  ·  Right Route"))
                  : (Chinese ? TEXT("下 辅助驾驶  ·  右 路线") : TEXT("Down Pilot  ·  Right Route"));
    if (UsingConsole())
        Cmd=PC && PC->UsesPad() ? (Chinese?TEXT("下  接管 / 辅助"):TEXT("Down  Pilot"))
                              : (Chinese?TEXT("Y  接管 / 辅助"):TEXT("Y  Pilot"));
    return FString::Printf(TEXT("%s   /   %s     %.0f km/h     %s"),FPalmPilot::Status(Mode,Chinese),Name,GetSpeedKmh(),Cmd);
}
