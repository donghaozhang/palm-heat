#include "PalmLoadPose.h"

// View presentation only. Damage, door checks, muzzle obstruction and
// projectile paths keep using the game's authoritative shot/toss queries.
void AGulfCharacter::FitFirstPerson()
{
    UStaticMesh* Item=Equipment->GetStaticMesh();
    if (!Item || !bFirstPerson || bBailout || !GetWorld()) return;
    const double Now=GetWorld()->GetTimeSeconds();
    const double Move=FMath::Clamp(GetVelocity().Size2D()/520.,0.,1.);
    const double Sway=FMath::Sin(1.67*Now)*.082+Move*.52*FMath::Sin(9.6*Now);
    const double Lift=FMath::Cos(1.67*Now)*.113+Move*.5*FMath::Cos(19.2*Now);
    if (bBlade)
        BladeView(Now);
    else if (bGrenadeHand)
    {
        const FBoxSphereBounds Box=Item->GetBounds();
        const double Size=8.68/FMath::Max(1.,Box.BoxExtent.GetMax()*2.);
        const double Age=Lob.Age(Now);
        const double Wind=FMath::SmoothStep(0.,FPalmLobClock::Wind,Age)*
            (1.-FMath::SmoothStep(FPalmLobClock::Wind,FPalmLobClock::LetGo,Age));
        const double Cast=FMath::SmoothStep(FPalmLobClock::Wind,FPalmLobClock::LetGo,Age)*
            (1.-FMath::SmoothStep(FPalmLobClock::LetGo,FPalmLobClock::Follow,Age));
        const double Follow=FMath::SmoothStep(FPalmLobClock::LetGo,FPalmLobClock::Follow,Age)*
            (1.-FMath::SmoothStep(FPalmLobClock::Follow,FPalmLobClock::Catch,Age));
        const FRotator Turn(3.+16.*Wind-15.*Cast,81.+7.*Wind-22.*Cast,8.-23.*Wind+18.*Cast);
        const FVector Palm(32.-10.*Wind+24.*Cast,12.+Sway+8.*Wind-8.*Cast,
            -9.63+Lift+12.*Wind+8.*Cast-22.*Follow);
        Equipment->SetRelativeTransform(FTransform(Turn,Palm-Turn.RotateVector(Box.Origin*Size),FVector(Size)));
        ViewGrip->SetRelativeLocationAndRotation(Palm,Turn);
        return;
    }
    else
    {
        if (bHolstered || !PalmArmory::IsSlot(Slot)) return;
        const FBoxSphereBounds Box=Item->GetBounds();
        constexpr double Length[]={20.,24.,62.,86.,98.,130.};
        static_assert(UE_ARRAY_COUNT(Length)==PalmArmory::Classics);
        const bool Classic=Slot<PalmArmory::Classics;
        const bool Short=PalmArmory::Sidearm(Slot);
        const double Scale=Classic?Length[Slot]/FMath::Max(1.,Box.BoxExtent.Y*2.):1.;
        const double Height=Classic?(Box.Origin.Z+Box.BoxExtent.Z)*Scale:PalmPierArms::SightHeight(Slot);
        // Keep the stock in front of the near plane and let the arms follow
        // the same blend as the actual camera instead of snapping on RMB.
        const double Back=(Box.Origin.Y+Box.BoxExtent.Y)*Scale;
        const double Ahead=FMath::Max(Short?36.:42.,Back+15.);
        const double Slide=FMath::SmoothStep(0.,1.,double(AimView));
        const double Hip=1.-Slide;
        const double Age=Now-ShotAt;
        const double Kick=(Slot==ShotSlot && Age>=0. && Age<.52)?
            (1.-FMath::Exp(-Age*76.))*FMath::Exp(-Age*13.)*FMath::Cos(Age*11.):0.;
        const double Weight=PalmArmory::Shells(Slot)?1.42:Slot==PalmArmory::Support?.69:1.;
        const double Progress=ReloadEnds>Now?1.-(ReloadEnds-Now)/FMath::Max(.01,double(CurrentReloadSpan())):0.;
        const FPalmLoadPose Pose=FPalmLoadPose::At(Slot,Progress);
        const double Load=Slot==5?0.:Pose.Present;
        const double HipDrop=Short?4.26:4.83;
        const double Hand=Short?10.4:12.74;
        const double Rest=Hip*.93+.07;
        FVector At(Ahead-2.8*Hip-3.2*Kick*Weight,
            Hand*Hip+Rest*Sway,
            -Height-.63-HipDrop*Hip+Rest*Lift+Kick*Weight*.7);
        if (Slot==5) At+=FVector(0.,6.5,-3.);
        if (Slot==PalmArmory::Marksman)
        {
            // Centre the eye on the hollow optic when seated. Keep the
            // cheek off the eyepiece during the lift, reload and recoil.
            At.Z+=Slide*(Height+.63-14.96);
        }
        const FRotator Turn(-1.3*Hip+Kick*Weight*(Short?7.7:5.8),
            90.-Hip*(Short?6.1:7.8)+Sway*Rest*.68,
            -Hip*4.18+Kick*2.);
        FQuat Orientation=Turn.Quaternion();
        if (Load>0.)
        {
            // Work across the lens so that the stock travels outboard,
            // away from the eye. Leave the gameplay muzzle query alone.
            const bool Aft=Slot==PalmArmory::Triple;
            const double Tap=Pose.Thump;
            const FVector Show(Ahead+(Aft?7.:1.)+Tap*1.27,
                (Short?6.84:Aft?2.3:8.5)+Sway-1.2*Pose.Lock,
                (Short?-5.6:Aft?-4.62:-6.24)+Lift+Tap*1.14-Pose.Withdraw*.85);
            At=FMath::Lerp(At,Show,Load);
            const FRotator Side(-14.-5.*Pose.Withdraw+Tap*2.7,
                (Short?46.:Aft?58.:51.)+5.*Pose.Lock,
                (Short?11.6:Aft?2.1:7.86)+Tap*2.74-Pose.Lock*4.3);
            Orientation=FQuat::Slerp(Orientation,Side.Quaternion(),Load);
        }
        if (const auto* Gallery=FPalmArmory::Find(GetWorld());
            Gallery && !Gallery->Feed.Live() && Gallery->OnLine(GetActorLocation()))
        {
            // Let the item and the gloved grip hinge together out of the way
            // of the print. The movement ends exactly at the live interlock.
            using EFeed=FPalmRangeFeed::EPhase;
            const auto& Feed=Gallery->Feed;
            const double Elapsed=Now-Feed.Since;
            const double Low=Feed.Phase==EFeed::Collect?FMath::SmoothStep(0.,.4,Elapsed):
                Feed.Phase==EFeed::Return?1.-FMath::SmoothStep(Feed.Travel-.5,Feed.Travel,Elapsed):1.;
            const FVector Pivot(19.,9.,-14.);
            const FQuat Down=FRotator(-16.*Low,6.*Low,-7.*Low).Quaternion();
            At=Pivot+Down.RotateVector(At-Pivot)+FVector(-1.,2.4,-4.7)*Low;
            Orientation=Down*Orientation;
        }
        Equipment->SetRelativeTransform(FTransform(Orientation,At,FVector(Scale)));
        if (ViewSupport && ViewSupport->GetStaticMesh())
        {
            const FVector Offset(Pose.Side,-Pose.Along,Pose.Up);
            // Rotate around the palm. Keep the sleeve headed towards the
            // player's left elbow while the receiver swings underneath it.
            const auto Cuff=FRotator(-1.,87.,-1.4).Quaternion();
            const FQuat Grip=FQuat::Slerp(Orientation,Cuff,Load*.79);
            ViewSupport->SetRelativeLocationAndRotation(At+Orientation.RotateVector(Offset),Grip);
            if (ViewCarrier && ViewCarrier->GetStaticMesh())
            {
                const FPalmLoadPose Home=FPalmLoadPose::At(Slot,.68);
                const FVector Root(Home.Side,-Home.Along,Home.Up);
                const FVector Shift=Pose.Withdraw>0.?Offset-Root:FVector::ZeroVector;
                // A pistol magazine is wholly inside the opaque grip at
                // rest. Long-arm magazines stay visible when seated.
                ViewCarrier->SetHiddenInGame(Short && Pose.Withdraw<=0.);
                ViewCarrier->SetRelativeLocationAndRotation(At+Orientation.RotateVector(Shift),Orientation);
            }
        }
    }
    ViewGrip->SetRelativeLocationAndRotation(Equipment->GetRelativeLocation(),Equipment->GetRelativeRotation());
}
