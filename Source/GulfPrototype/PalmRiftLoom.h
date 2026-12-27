#pragma once

#include <cmath>

// The hull halves only move in Y and Z. The cables share their hinge motion
// exactly, even during the small bounce. All distances are centimetres.
// No renderer dependency: the same solver runs in the standalone motion test.
namespace PalmRiftLoom
{
struct FPoint
{
    double Y = 0., Z = 0.;
    FPoint operator+(FPoint B) const { return {Y+B.Y,Z+B.Z}; }
    FPoint operator-(FPoint B) const { return {Y-B.Y,Z-B.Z}; }
    FPoint operator*(double K) const { return {Y*K,Z*K}; }
    double Length() const { return std::sqrt(Y*Y+Z*Z); }
};

struct FHinge
{
    double Out, Angle;
    FPoint Carry(int Half, double Inset, double Height) const
    {
        const double S = Half ? 1. : -1., A = -S*Angle;
        const double Arm = S*(Inset-248.);
        return {S*(248.+Out)+Arm*std::cos(A)-Height*std::sin(A),Arm*std::sin(A)+Height*std::cos(A)};
    }
};

inline FHinge Hinge(int Half, double Seconds, double Distance)
{
    const double U = Seconds-(Half ? .018 : 0.);
    if (U<=0. || Distance==0.) return {0.,0.};
    const double Phase = U/(Half ? .478 : .422);
    const double Open = Phase<1. ? Phase*Phase*(3.-2.*Phase) : 1.;
    const double Kick = std::sin(13.*U)*std::exp(-5.2*U);
    const double Lift = std::abs(std::sin(6.5*U))*std::exp(-3.1*U);
    return {Distance*(Open+.115*Kick),.048*Lift};
}

struct FRun
{
    double Depth, Height, Length, Share, Diameter;
};

// A pair of leads on each of the skirt studs, one through the ring gear.
// Different service loops exhaust their slack at different displacements.
inline constexpr FRun Runs[] = {
    {146., 84., 35., .43, 1.63},
    {146.,126., 46., .54, 2.02},
    { 92.,182., 54., .47, 1.37}
};
constexpr int Pairs = int(sizeof(Runs)/sizeof(*Runs)), Links = 7;
constexpr double Dt = 1./180.;

struct FLine
{
    FPoint Now[Links+1], Old[Links+1];
    double Span = 0.;
    void Lay(FPoint Seat, FPoint Joint, double Length)
    {
        Span = Length/Links;
        for (int I=0; I<=Links; ++I)
            Now[I] = Old[I] = Seat+(Joint-Seat)*(double(I)/Links);
    }
    void Step(FPoint Seat)
    {
        Old[0] = Now[0] = Seat;
        for (int I=1; I<=Links; ++I)
        {
            const FPoint Move = (Now[I]-Old[I])*.967;
            Old[I] = Now[I];
            Now[I] = Now[I]+Move+FPoint{0.,-980.*Dt*Dt};
        }
    }
    void Pull(bool Reverse)
    {
        for (int J=0; J<Links; ++J)
        {
            const int I = Reverse ? Links-J : J+1;
            const FPoint D = Now[I]-Now[I-1];
            const double L = D.Length();
            if (L<1.e-7) continue;
            const FPoint Fix = D*((1.-Span/L)*(I==1 ? 1. : .5));
            Now[I] = Now[I]-Fix;
            if (I!=1) Now[I-1] = Now[I-1]+Fix;
        }
    }
    void Recoil(double Side)
    {
        // Release the stored tension at the torn ends. The ferrules stay pinned.
        for (int I=Links-2; I<=Links; ++I)
            Old[I] = Old[I]-FPoint{Side*227.,Side*42.+28.}*(Dt*double(I-Links+3)/3.);
    }
    void StopAtShell(double Side, bool Free)
    {
        for (int I=1; I<=Links; ++I)
        {
            // The crimped section leaves its socket along the axis before
            // bending. Leave the unsupported end free to drop and swing.
            const double Clearance = Free ? Span*.79*(I<4 ? I : 4) : .6;
            if ((Now[I].Y-Now[0].Y)*Side>-Clearance) Now[I].Y = Now[0].Y-Side*Clearance;
        }
    }
};

struct FLoop
{
    FLine Line[2];
    FPoint BreakAt;
    bool Snapped = false;

    void Reset(const FRun& Spec)
    {
        Snapped = false;
        const double A = Spec.Length*Spec.Share, B = Spec.Length-A;
        // Intersection of the two radii gives the low point of a slack V.
        const double Along = (A*A-B*B+18.*18.)/36.;
        const FPoint Joint{Along-9.,Spec.Height-std::sqrt(A*A-Along*Along)};
        Line[0].Lay({-9.,Spec.Height},Joint,A);
        Line[1].Lay({ 9.,Spec.Height},Joint,B);
    }

    bool Solve(const FRun& Spec, const FHinge& Back, const FHinge& Front)
    {
        const FPoint A = Back.Carry(0,9.,Spec.Height), B = Front.Carry(1,9.,Spec.Height);
        const bool Snap = !Snapped && (B-A).Length() >= Spec.Length*1.025;
        if (Snap)
        {
            Snapped = true;
            BreakAt = Line[0].Now[Links];
            Line[0].Recoil(-1.);
            Line[1].Recoil( 1.);
        }
        Line[0].Step(A);
        Line[1].Step(B);
        for (int K=0; K<(Snapped ? 10 : 18); ++K)
        {
            for (int I=0; I<2; ++I)
            {
                Line[I].Pull((K&1)!=0);
                Line[I].StopAtShell(I ? 1. : -1.,Snapped);
            }
            if (!Snapped)
            {
                FPoint& Left = Line[0].Now[Links];
                FPoint& Right = Line[1].Now[Links];
                Left = Right = (Left+Right)*.5;
            }
        }
        return Snap;
    }
};

struct FLoom
{
    int Frame = 0;
    FLoop Loops[Pairs];
    void Reset()
    {
        Frame = 0;
        for (int I=0; I<Pairs; ++I) Loops[I].Reset(Runs[I]);
    }

    // Advance on game time, never wall time. A skipped render frame can
    // carry more than one release; each one still emits exactly one cue.
    int Advance(double T, const double (&Travel)[2])
    {
        int Mask = 0;
        while ((Frame+1)*Dt<=T && Frame<360)
        {
            const double At = (++Frame)*Dt;
            const FHinge Back = Hinge(0,At,Travel[0]), Front = Hinge(1,At,Travel[1]);
            for (int I=0; I<Pairs; ++I)
                if (Loops[I].Solve(Runs[I],Back,Front)) Mask |= 1<<I;
        }
        return Mask;
    }
};
}
