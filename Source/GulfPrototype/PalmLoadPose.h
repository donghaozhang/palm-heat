#pragma once

#include "PalmArmoryStock.h"

// Pure view-space choreography. The gameplay clock owns ammo and can
// cancel at any instant. Sampling this track has no persistent side effects.
struct FPalmLoadPose
{
    double Present=0., Reach=0., Withdraw=0., Clear=0., Thump=0., Lock=0.;
    double Along=0., Up=0., Side=0.;

    static constexpr double Ease(double A, double B, double Time)
    {
        const double T=Time<=A?0.:Time>=B?1.:(Time-A)/(B-A);
        return T*T*(3.-2.*T);
    }

    static constexpr bool Split(int S)
    {
        return S==PalmArmory::Marksman || S==PalmArmory::Triple || S==PalmArmory::Support;
    }

    // The hand starts under the furniture. Reach for the heel of the
    // grip on a pistol, behind the grip on a bullpup or ahead of it on
    // the other long arms. Bring the hand outboard before moving aft.
    static FPalmLoadPose At(int Slot,double Time)
    {
        FPalmLoadPose P;
        const bool Small=PalmArmory::Sidearm(Slot);
        const bool Heavy=Slot==PalmArmory::Support;
        const bool Bull=Slot==PalmArmory::Triple;
        const bool Twin=Slot==PalmArmory::Twin;
        const bool Wheel=Slot==1;
        const bool Move=Split(Slot) || (Small && !Wheel);
        const double In=Ease(.035,.245,Time);
        const double Out=Ease(.715,.962,Time);
        P.Present=Ease(0.,.268,Time)*(1.-Ease(.738,1.,Time));
        P.Reach=In-Out;
        P.Clear=4.*P.Reach*(1.-P.Reach);
        P.Withdraw=Ease(.25,.426,Time)-Ease(.445,.669,Time);
        P.Thump=Ease(.639,.683,Time)-Ease(.683,.755,Time);
        P.Lock=Ease(.749,.836,Time)-Ease(.836,.95,Time);
        const double X=Small?-.6:Heavy?31.:Bull?14.7:Slot==2?17.:22.;
        const double Z=Small?-6.32:Heavy?2.4:Bull?-4.1:Twin?.74:Slot==4?.32:1.57;
        const double Well=Small?(Wheel?3.38:-1.12):Heavy?16.65:Bull?-13.71:
            Slot==PalmArmory::Marksman?11.:Slot==2?8.:Twin?8.85:11.72;
        const double Base=Small?(Wheel?2.95:-6.85):Heavy?-11.78:Bull?-5.7:
            Slot==PalmArmory::Marksman?-5.36:Slot==2?-8.62:Twin?3.27:Slot==3?-7.8:-1.68;
        const double Travel=Heavy?42.:Small && !Wheel?29.:38.;
        P.Along=X+(Well-X)*P.Reach;
        P.Up=Z+(Base-Z)*P.Reach-(Small?3.5:8.)*P.Clear;
        P.Side=-(Small?1.87:.23)-(Bull?11.:6.25)*P.Clear;
        if (!Move) P.Side-=(Wheel || Twin?6.12:1.7)*P.Reach;
        if (Heavy) P.Side-=4.28*P.Reach;
        P.Up-=P.Withdraw*Travel;
        P.Side-=Ease(.32,.411,Time)*(1.-Ease(.466,.58,Time))*6.5;
        return P;
    }
};
