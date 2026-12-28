// boomtest [-v scene]   The lens behind the Mantis beside walls, before and after, in a made-up yard. Built by run.sh with the game's own headers.
// Every scene is driven twice in the same way: with the boom as it was (palm.Mantis.Boom 0) and with PalmMantisBoom.h.
#include "PalmCrawler.h"
#include "PalmMantisBoom.h"
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

struct FBox { FVector Lo, Hi, V; bool bCar = false; double Round = 0.; };      // Round: a post of that radius about the middle of the box
struct FYard
{
    std::vector<FBox> Boxes;
    std::function<double(double, double)> Floor = [](double, double) { return 0.; };
    double T = 0.;

    static double Out(double X, double Lo, double Hi) { return std::max(Lo - X, X - Hi); }
    double Gap(const FVector& P, bool bCars, const FBox** Who = nullptr) const
    {
        double Best = 1.e9;
        for (const FBox& B : Boxes)
        {
            if (B.bCar != bCars) continue;
            const FVector Q = P - B.V * T;
            const double Dz = Out(Q.Z, B.Lo.Z, B.Hi.Z);
            double D;
            if (B.Round > 0.)
            {
                const double Dr = std::hypot(Q.X - .5 * (B.Lo.X + B.Hi.X), Q.Y - .5 * (B.Lo.Y + B.Hi.Y)) - B.Round;
                D = std::min(0., std::max(Dr, Dz)) + std::hypot(std::max(0., Dr), std::max(0., Dz));
            }
            else
            {
                const double Dx = Out(Q.X, B.Lo.X, B.Hi.X), Dy = Out(Q.Y, B.Lo.Y, B.Hi.Y);
                D = std::min(0., std::max({ Dx, Dy, Dz })) + FVector(std::max(0., Dx), std::max(0., Dy), std::max(0., Dz)).Size();
            }
            if (D < Best) { Best = D; if (Who) *Who = &B; }
        }
        return Best;
    }
    // A ball along a line, as the engine does it: how much of the way is free, below 0 where it starts inside something.
    double Sweep(const FVector& A, const FVector& B, bool bCars, FVector* Moves, double Ball = 24.) const
    {
        const FVector Way = B - A;
        const double Long = Way.Size();
        const FBox* Who = nullptr;
        if (Gap(A, bCars, &Who) < Ball - .01) { if (Moves && Who) *Moves = Who->V; return -1.; }
        for (double S = 0.; S < Long;)
        {
            const double D = Gap(A + Way * (S / Long), bCars, &Who) - Ball;
            if (D < .02) { if (Moves && Who) *Moves = Who->V; return S / Long; }
            S += D;
        }
        return 1.;
    }
};

// The tank as APalmMantisPawn moves it: the drive, the floor under six patches of track, the turret towards the sight.
struct FTank
{
    PalmCrawler::FDrive Gear;
    FVector Foot;
    double Heading = 0., Pitch = 0., Roll = 0., Azimuth = 0., Sight = 0., Elevation = -3.85;

    void Step(double Gas, double Hand, bool bBrake, double Dt, const FYard& Yard)
    {
        const int N = std::clamp(int(std::ceil(Dt * 90.)), 1, 14);
        const double H = Dt / N;
        for (int I = 0; I < N; ++I)
        {
            const auto Go = Gear.Advance({ Gas, Hand, bBrake }, H);
            const double Turn = Go.Turn * 180. / PalmCrawler::Pi, Mid = FMath::DegreesToRadians(Heading + Turn * .5);
            const FVector Next = Foot + FVector(std::cos(Mid), std::sin(Mid), 0.) * Go.Travel;
            Heading = FMath::UnwindDegrees(Heading + Turn);
            const double C = std::cos(FMath::DegreesToRadians(Heading)), S = std::sin(FMath::DegreesToRadians(Heading));
            double Z[6];
            for (int K = 0; K < 6; ++K)
            {
                const double X = (K / 2 - 1) * 212., Y = K % 2 ? 130. : -130.;
                Z[K] = Yard.Floor(Next.X + X * C - Y * S, Next.Y + X * S + Y * C);
            }
            const double Slope = (Z[4] + Z[5] - Z[0] - Z[1]) / 848., Bank = (Z[1] + Z[3] + Z[5] - Z[0] - Z[2] - Z[4]) / 780.;
            double Top = -1.e9;
            for (int K = 0; K < 6; ++K) Top = std::max(Top, Z[K] - (K / 2 - 1) * 212. * Slope - (K % 2 ? 130. : -130.) * Bank);
            const double Tp = std::atan(Slope), Tr = -std::atan(Bank), Blend = 1. - std::exp(-H * 16.);
            Pitch += (Tp - Pitch) * Blend; Roll += (Tr - Roll) * Blend;
            const double Up = std::max(Top + .75 + 212. * std::fabs(Tp - Pitch) + 130. * std::fabs(Tr - Roll), Foot.Z - 245. * H);
            Foot = FVector(Next.X, Next.Y, Up);
            Azimuth = FMath::UnwindDegrees(Azimuth + FMath::Clamp(FMath::FindDeltaAngleDegrees(Azimuth, Sight), -84. * H, 84. * H));
        }
    }
    // Where the gun points at: the camera has no part in it.
    FVector Aim(const FYard& Yard, double Far) const
    {
        const double A = FMath::DegreesToRadians(Heading + Azimuth), E = FMath::DegreesToRadians(Elevation + 3.205);
        const FVector Way(std::cos(A) * std::cos(E), std::sin(A) * std::cos(E), std::sin(E));
        const FVector Mouth = Foot + FVector(std::cos(A) * 149., std::sin(A) * 149., 185.) + Way * 407.;
        return Mouth + Way * (Far * FMath::Clamp(std::fabs(Yard.Sweep(Mouth, Mouth + Way * Far, false, nullptr, 8.)), 0., 1.));
    }
};

struct FLook { FVector At; double Pitch, Yaw, Fov; };
struct FPixel { double U = 0., V = 0., Deep = 0.; bool bSeen = false; };
static void Axes(const FLook& L, FVector& F, FVector& R, FVector& U)
{
    const double P = FMath::DegreesToRadians(L.Pitch), Y = FMath::DegreesToRadians(L.Yaw);
    F = FVector(std::cos(P) * std::cos(Y), std::cos(P) * std::sin(Y), std::sin(P));
    R = FVector(-std::sin(Y), std::cos(Y), 0.);
    U = FVector(-std::sin(P) * std::cos(Y), -std::sin(P) * std::sin(Y), std::cos(P));
}
// The sight as the HUD draws it: a point of the world on a picture of 3840 by 2160. It is hidden near the edge.
static FPixel Project(const FLook& L, const FVector& W)
{
    FVector F, R, U; Axes(L, F, R, U);
    const FVector D = W - L.At;
    FPixel P; P.Deep = FVector::DotProduct(D, F);
    const double K = 1920. / std::tan(FMath::DegreesToRadians(L.Fov * .5));
    P.U = 1920. + K * FVector::DotProduct(D, R) / P.Deep; P.V = 1080. - K * FVector::DotProduct(D, U) / P.Deep;
    P.bSeen = P.Deep > 1. && P.U >= 70. && P.U <= 3770. && P.V >= 80. && P.V <= 2080.;
    return P;
}
static FVector Unproject(const FLook& L, float U0, float V0, double Deep)
{
    FVector F, R, U; Axes(L, F, R, U);
    const double K = 1920. / std::tan(FMath::DegreesToRadians(L.Fov * .5));
    return L.At + F * Deep + R * ((U0 - 1920.) / K * Deep) + U * ((1080. - V0) / K * Deep);
}

struct FInput { double Gas = 0., Hand = 0., Mouse = 0.; bool bBrake = false, bScope = false; };       // Mouse: degrees a second
struct FScene { std::string Name, Says; double Long; FVector Foot; double Heading; FYard Yard; std::function<FInput(double)> Do; };
struct FSum
{
    double Step = 0., Own = 0., Pull = 0., Bob = 0., Nod = 0., Kick = 0., Rest = 0., Least = 1.e9, Aim = 0.;
    int In = 0, Turns = 0, Lost = 0, Late = 0, Swept = 0;
};

static void Run(const FScene& S, double Hz, FSum Sum[2], bool bTell)
{
    std::vector<FVector> Aims[2]; std::vector<bool> Seen[2];
    for (int New = 0; New < 2; ++New)
    {
        FYard Yard = S.Yard; FTank Tank; Tank.Foot = S.Foot; Tank.Heading = S.Heading;
        Tank.Foot.Z = Yard.Floor(S.Foot.X, S.Foot.Y) + .75;
        FPalmMantisBoom Boom; float Old = -1.f; const double Dt = 1. / Hz;
        FSum& R = Sum[New]; FVector P1, P2; double Reach1 = 0., High1 = 0., Pitch1 = 0., Bob1 = 0., Bob2 = 0., Peak = 0., Quiet = 0.; int Way = 1; bool bWas = false;
        for (int N = 0; N * Dt < S.Long; ++N)
        {
            const FInput In = S.Do(N * Dt);
            Yard.T = N * Dt;
            if (std::fabs(In.Mouse) > 0.) Tank.Sight = FMath::UnwindDegrees(Tank.Sight + In.Mouse * Dt);
            Tank.Step(In.Gas, In.Hand, In.bBrake, Dt, Yard);
            const double Pace = FMath::Clamp(std::fabs(Tank.Gear.Speed) / PalmCrawler::Top, 0., 1.), Yaw = Tank.Heading + Tank.Azimuth;
            const double Lift = In.bScope ? 30. : 285.; float Want = In.bScope ? 155.f : float(1120. + Pace * 99.);
            const double A = FMath::DegreesToRadians(Yaw), Full = Want;
            FLook Now; double Reach, Bow = 0.;
            if (New)
            {
                FPalmMantisBoom::FAsk Ask;
                const double H = FMath::DegreesToRadians(Tank.Heading);
                Ask.Foot = Tank.Foot; Ask.Drift = FVector(std::cos(H), std::sin(H), 0.) * Tank.Gear.Speed; Ask.Yaw = Yaw;
                Ask.Spin = Tank.Gear.YawRate * 180. / PalmCrawler::Pi; Ask.Slew = FMath::FindDeltaAngleDegrees(Tank.Azimuth, Tank.Sight);
                Ask.Want = Want; Ask.Lift = Lift; Ask.bScope = In.bScope; if (In.bScope) Ask.Rise = 0.;
                Now.At = Boom.Move(Ask, Dt, [&](const FVector& X, const FVector& Y, bool bCars, FVector* V) { return Yard.Sweep(X, Y, bCars, V); });
                Reach = Boom.Reach; Bow = Boom.Bow(); R.Swept = std::max(R.Swept, Boom.Swept); R.Late = Boom.Late;
            }
            else
            {
                const FVector Eye = Tank.Foot + FVector(0., 0., 288.), Arm(-std::cos(A), -std::sin(A), Lift / Want);
                const float Whole = Want;
                for (bool bCars : { false, true })
                {
                    const double F = Yard.Sweep(Eye, Eye + Arm * Whole, bCars, nullptr);
                    if (F < 1.) Want = std::min(Want, std::max(0.f, float(std::max(0., F)) * Whole - 10.f));
                }
                Old = Old < 0.f || Want < Old ? Want : Old + (Want - Old) * float(FMath::Clamp(Dt * (In.bScope ? 12. : 4.3), 0., 1.));
                Now.At = Eye + Arm * Old; Reach = Old;
            }
            const double Space = FMath::SmoothStep(175., 745., Reach), Near = Tank.Elevation + (In.bScope ? 1.2 : 1.6);
            Now.Pitch = In.bScope ? Near : Near + (-16.4 + FMath::Clamp((Tank.Elevation + 3.8) * .6, -4.3, 13.) - Near) * Space - Bow;
            Now.Yaw = Yaw; Now.Fov = In.bScope ? 37. : 70. + Pace * 5.;

            if (Yard.Gap(Now.At, false) < 10. || Yard.Gap(Now.At, true) < 10.) ++R.In;           // the near plane
            const FVector Aim = Tank.Aim(Yard, 5000.);
            const FPixel Px = Project(Now, Aim);
            if (Px.bSeen) R.Aim = std::max(R.Aim, (Unproject(Now, float(Px.U), float(Px.V), Px.Deep) - Aim).Size());
            Aims[New].push_back(Aim); Seen[New].push_back(Px.bSeen);
            const double Bob = Now.At.Z - Lift * Reach / Full;     // without what the boom itself does
            const double High = Now.At.Z - Tank.Foot.Z;
            if (N > 1 && In.bScope == bWas)
            {
                R.Step = std::max(R.Step, (Now.At - P1).Size()); R.Own = std::max(R.Own, std::hypot(Reach - Reach1, High - High1)); R.Pull = std::max(R.Pull, std::fabs(Reach - Reach1));
                R.Bob = std::max(R.Bob, std::fabs(Bob - 2. * Bob1 + Bob2)); R.Nod = std::max(R.Nod, std::fabs(Now.Pitch - Pitch1));
                R.Kick = std::max(R.Kick, (Now.At - P1 * 2. + P2).Size());
                const bool bStill = !In.bScope && !In.Gas && !In.Hand && !In.Mouse && std::fabs(Tank.Gear.Speed) < .01 && std::fabs(Tank.Gear.YawRate) < .0001 &&
                    std::fabs(FMath::FindDeltaAngleDegrees(Tank.Azimuth, Tank.Sight)) < .001;
                Quiet = bStill ? Quiet + Dt : 0.;
                if (Quiet > 5.) R.Rest = std::max(R.Rest, (Now.At - P1).Size());
                if (Way >= 0 && Reach > Peak) Peak = Reach; else if (Way <= 0 && Reach < Peak) Peak = Reach;
                else if (std::fabs(Reach - Peak) > 60.) { const int To = Reach > Peak ? 1 : -1; if (To != Way) ++R.Turns; Way = To; Peak = Reach; }
            }
            else { Peak = Reach; Quiet = 0.; Bob1 = Bob2 = Bob; }
            R.Least = std::min(R.Least, Reach);
            if (bTell && N % std::max(1, int(Hz / 15.)) == 0) std::printf("%s %5.2f yaw %7.1f reach %6.1f free %6.1f soon %6.1f lens %7.1f %7.1f %6.1f pitch %6.2f\n", New ? "new" : "old", N * Dt, Yaw, Reach,
                New ? Boom.Hard : Want, New ? Boom.Least : 0., Now.At.X, Now.At.Y, Now.At.Z, Now.Pitch);
            P2 = P1; P1 = Now.At; Reach1 = Reach; High1 = High; Pitch1 = Now.Pitch; Bob2 = Bob1; Bob1 = Bob; bWas = In.bScope;
        }
    }
    for (size_t I = 0; I < Aims[0].size(); ++I)
    {
        Sum[1].Aim = std::max(Sum[1].Aim, (Aims[0][I] - Aims[1][I]).Size());
        if (Seen[0][I] && !Seen[1][I]) ++Sum[1].Lost;
    }
}

static FBox Wall(double X0, double X1, double Y0, double Y1, double Z0, double Z1) { FBox B; B.Lo = FVector(X0, Y0, Z0); B.Hi = FVector(X1, Y1, Z1); return B; }
static FBox Post(double X, double Y, double R, double H) { FBox B = Wall(X - R, X + R, Y - R, Y + R, -50., H); B.Round = R; return B; }

static std::vector<FScene> Scenes()
{
    std::vector<FScene> All;
    const auto Add = [&](const char* Name, const char* Says, double Long, std::vector<FBox> Boxes, std::function<FInput(double)> Do) -> FScene&
    {
        FScene S; S.Name = Name; S.Says = Says; S.Long = Long; S.Heading = 180.; S.Yard.Boxes = std::move(Boxes); S.Do = std::move(Do);
        All.push_back(S); return All.back();
    };
    const auto Turn = [](double T, double From, double Degrees, double Rate) { return T >= From && T < From + std::fabs(Degrees) / Rate ? (Degrees > 0. ? Rate : -Rate) : 0.; };
    const auto Mouse = [](double M) { FInput I; I.Mouse = M; return I; };
    const FBox House = Wall(100., 2400., -2600., -420., -50., 1500.), Shop = Wall(100., 2400., -2600., -420., -50., 520.);

    Add("corner", "gun round a tall corner, 180 degrees and back", 8., { House }, [=](double T) { return Mouse(Turn(T, .5, -179., 84.) + Turn(T, 4.2, 179., 84.)); });
    Add("shop", "the same corner, one storey", 8., { Shop }, [=](double T) { return Mouse(Turn(T, .5, -179., 84.) + Turn(T, 4.2, 179., 84.)); });
    Add("slowhand", "the same corner, the hand slower than the turret", 13., { House }, [=](double T) { return Mouse(Turn(T, .5, -179., 35.) + Turn(T, 7., 179., 35.)); });
    Add("flick", "a quarter turn asked for in a tenth of a second, and back", 6., { House }, [=](double T) { return Mouse(Turn(T, 1., -170., 1700.) + Turn(T, 3.6, 95., 950.)); });
    Add("both", "hull and gun turn the same way", 6., { Wall(-2400., -100., -2600., -420., -50., 1500.) }, [=](double T) { FInput I = Mouse(Turn(T, .5, 170., 84.)); I.Hand = T > .5 && T < 2.4 ? 1. : 0.; return I; });
    Add("pillars", "along a wall with pillars, the gun 14 degrees to one side", 8.,
        [] { std::vector<FBox> B{ Wall(-9000., 3000., -900., -300., -50., 1500.) }; for (int I = 0; I < 25; ++I) B.push_back(Wall(-9000. + I * 480., -8940. + I * 480., -300., -238., -50., 1500.)); return B; }(),
        [=](double T) { FInput I = Mouse(Turn(T, .2, -14., 70.)); I.Gas = T > .6 ? 1. : 0.; return I; });
    Add("posts", "driving past a row of posts, the gun swinging round", 9.,
        [] { std::vector<FBox> B; for (int I = 0; I < 12; ++I) B.push_back(Post(1500. - I * 700., -450., 17., 900.)); return B; }(),
        [=](double T) { FInput I = Mouse(Turn(T, 1., -170., 60.) + Turn(T, 5., 170., 60.)); I.Gas = T > .5 ? .45 : 0.; return I; });
    Add("away", "off the wall: back beside it, then out into the open", 7., { House }, [=](double T) { FInput I = Mouse(Turn(T, .1, -40., 84.) + Turn(T, 4., 40., 60.)); I.Gas = T > 2.2 ? .8 : 0.; return I; });
    Add("backing", "backing towards a wall", 4.5, { Wall(2300., 2600., -900., 900., -50., 1500.) }, [=](double T) { FInput I; I.Gas = T > .3 && T < 3. ? -1. : 0.; I.bBrake = T > 3.2; return I; });
    Add("kerb", "over a kerb of 15 cm and down again", 7., {}, [=](double T) { FInput I; I.Gas = T > .3 && T < 5.5 ? .4 : 0.; return I; })
        .Yard.Floor = [](double X, double) { return X < -700. && X > -1500. ? 15. : 0.; };
    Add("ramp", "up a ramp of 12 in 100 at full speed", 6., {}, [=](double T) { FInput I; I.Gas = T > .3 ? 1. : 0.; return I; })
        .Yard.Floor = [](double X, double) { return X < -900. ? std::min(400., (-900. - X) * .12) : 0.; };
    Add("awning", "slowly under an awning that clears the turret by a hand's breadth", 6., { Wall(-900., -500., -320., 320., 272., 292.) }, [=](double T) { FInput I; I.Gas = T > .3 ? .35 : 0.; return I; });
    {
        FBox Van = Wall(2300., 2900., -125., 125., 0., 385.); Van.bCar = true; Van.V = FVector(-820., 0., 0.);
        Add("canopy", "through under a canopy three and a half metres high", 6., { Wall(-1500., -600., -320., 320., 350., 372.) }, [=](double T) { FInput I; I.Gas = T > .3 ? .5 : 0.; return I; });
        Add("van", "a tall van closes in from behind", 2.4, { Van }, [=](double) { return FInput(); });
    }
    Add("still", "standing with a wall close behind", 10., { Wall(520., 900., -900., 900., -50., 1500.) }, [=](double T) { return Mouse(Turn(T, .5, 25., 60.)); });
    Add("scope", "looks through the sight beside the wall and out again", 6., { House }, [=](double T) { FInput I = Mouse(Turn(T, .3, -45., 84.)); I.bScope = T > 2. && T < 3.5; return I; });
    return All;
}

int main(int C, char** V)
{
    const std::string Tell = C > 2 && !std::strcmp(V[1], "-v") ? V[2] : "";
    int Bad = 0;
    for (const double Hz : { 60., 30., 20. })
    {
        std::printf("\n%.0f frames a second      cm in one frame: lens | of its own accord | bob | kick   degrees | in walls | to and fro | late | shortest | at rest | sight off, lost | sweeps\n", Hz);
        for (const FScene& S : Scenes())
        {
            if (!Tell.empty() && (Tell != S.Name || Hz != 60.)) continue;
            FSum R[2]; Run(S, Hz, R, !Tell.empty());
            for (int N = 0; N < 2; ++N)
                std::printf("%-9s %s  %7.1f %7.1f %6.2f %7.1f  %5.2f  %3d %3d %3d %7.0f  %.4f  %.5f %d  %d\n", N ? "" : S.Name.c_str(), N ? "after " : "before", R[N].Step, R[N].Own, R[N].Bob, R[N].Kick, R[N].Nod,
                    R[N].In, R[N].Turns, R[N].Late, R[N].Least, R[N].Rest, R[N].Aim, R[N].Lost, R[N].Swept);
            const bool bJumps = R[0].Pull > 50., bBobs = R[0].Bob > 3.;
            std::string Why;
            if (bJumps && R[1].Own > .5 * R[0].Own) Why += " lens-step";
            if (bBobs && R[1].Bob > .5 * R[0].Bob) Why += " bob";
            if (R[1].In) Why += " in-a-wall";
            if (R[0].Turns > 4 && R[1].Turns * 2 > R[0].Turns) Why += " to-and-fro";
            if (R[1].Rest > R[0].Rest + 1.e-3) Why += " restless";
            if (R[1].Aim > 1. || R[1].Lost) Why += " sight";
            if (!Why.empty()) { ++Bad; std::printf("          FAIL%s\n", Why.c_str()); }
        }
    }
    std::printf("\n%s\n", Bad ? "FAILED" : "all scenes pass");
    return Bad ? 1 : 0;
}
