#pragma once

#include "CoreMinimal.h"

/** palm.Mantis.Boom: how the lens behind the Mantis keeps clear of the walls around it.
 *  The turret takes the lens round with it, eleven metres out and sixteen metres a second at the end of the boom. Before, a corner
 *  was noticed in the frame in which the boom ran into it: the lens leapt up to seven metres in one frame and set out again as soon as there was room.
 *
 *  Now the boom is tried ahead of time, where hull and turret will have taken it. What it meets there is spread over the frames
 *  until then. Whatever stands in the way at this very moment still counts at once, so the lens is never in a wall.
 *  It moves along its own boom and a little upwards. Only past a thin post that stays in the boom does it go beside it, less than a metre, and back again.
 *  No more than Stride in one frame, in, down and to the side together. Direction and gun are not its business.
 *  Under a roof just above the turret the boom has no way up and back. It lies down for it, ahead of time, and stays as long as it was.
 *  Backwards under one it comes in short of the edge first, and goes below with the tank.
 *  Right beside a wall it keeps so short that it gets round in such steps, whichever way the gun swings off.
 *
 *  The world comes in as a function, so Tools/TankCam/boomtest.cpp runs this very code:
 *  double Sweep(From, To, bCars, FVector* Moves)    how much of the way is free, 0 to 1; below 0: it starts inside something. */
struct FPalmMantisBoom
{
    static constexpr double Roof = 210.;            // inside the box that the turret itself keeps free
    static constexpr double Eye = 288.;             // where the boom begins, above the tracks
    static constexpr double Skin = 10.;             // left between the ball and what it touches
    static constexpr double Near = 270.;            // a guess alone brings the lens no nearer: behind the tail and not into it
    static constexpr double Brim = 290.;            // so short does it get down before the edge of a roof it backs under
    static constexpr double Sill = 6.;              // so far above the roof of the turret lies the boom that is quite level
    static constexpr double Stay = .5;              // seconds that it stays down after a roof: the next edge is not far
    static constexpr double Grace = 1.;             // seconds that something may stand between a lens that is free and the tank
    static constexpr double Blink = .8;             // seconds in which it waits for what is gone again, and does not get shorter for it
    static constexpr double Swing = 1.5;            // seconds over which a turret that turns by hand is thought to stop
    static constexpr double Hold = .3;              // seconds before it sets out again
    static constexpr double Inward = 1900.;         // cm/s at most, for what is still more than a tenth of a second away
    static constexpr double Outward = 560.;         // cm/s at most, on the way out
    static constexpr int32 Looks = 4;
    static constexpr double Soon[Looks] = { .16, .34, .54, .76 };
    static constexpr double Stride = 31.;           // cm in one frame at most, for what can be seen coming

    struct FAsk
    {
        FVector Foot = FVector::ZeroVector;         // where the tracks stand
        FVector Drift = FVector::ZeroVector;        // cm/s over the ground
        double Yaw = 0., Spin = 0.;                 // of the lens, degrees; the hull's part of it, degrees a second
        double Slew = 0., Traverse = 84.;           // degrees that the turret still has to go, and how fast it can
        double Want = 1120., Lift = 285.;           // the whole boom: back and up from the eye
        double Rise = 80.;                          // how much higher it may be where it has to be short
        bool bScope = false;
        bool bPeek = false;                         // palm.Mantis.Peek: come in slowly where a low roof keeps hiding the hull
    };

    double Reach = -1.;                             // the boom now, cm over the ground; below 0: begin anew
    double Hard = 0., Least = 0.;                   // what is free now; what will be, as far as it can tell
    double Lifted = 0.;                             // how much higher than on the straight boom the lens is
    double Aside = 0.;                              // beside the boom, to the right, while it comes in past a post
    double Ducked = 0.;                             // how much lower than usual it hangs under a roof
    int32 Late = 0, Swept = 0;                      // times it came too late and had to leap; sweeps in this frame

    void Cut() { Reach = -1.; }

    template <class TSweep> FVector Move(const FAsk& Asked, double Dt, TSweep&& Sweep)
    {
        Dt = FMath::Clamp(Dt, 0., .1);
        Swept = 0;
        FAsk A = Asked;
        if (A.bScope || Reach < 0.) Loft = 0.;
        A.Lift += Loft;
        if (A.bPeek && !A.bScope) Peek(A, Dt, Sweep); else NighV = 0.;
        // Few frames a second: each may move the lens no further, so it has to begin sooner.
        Beat = Reach < 0. ? Dt : Beat + (Dt - Beat) * .1;
        const double Far0 = FMath::Clamp(Beat * 80., 1., 2.1);
        double Time[Looks]; for (int32 I = 0; I < Looks; ++I) Time[I] = Soon[I] * Far0;
        const double Quick = Dt > 0. ? Stride / Dt : 1.e5;
        const bool bNew = Reach < 0. || FVector::DistSquared(A.Foot, Last) > 420. * 420.;
        Last = A.Foot;

        // The eye rides over the kerbs on a soft spring. The hull may jump a hand's breadth in one frame there.
        const double Level = A.Foot.Z + Eye;
        if (bNew) { EyeZ = Level; EyeV = Pull = Raise = RaiseV = Rate = Row = Duck = DuckV = Blind = 0.; Lain = 9.; Idle = 9.; bQuick = false; Yaw0 = A.Yaw - A.Spin * Dt; }
        else
        {
            Spring(EyeZ, EyeV, Level, 8., Dt);
            const double Slack = 24. + 26. * FMath::Clamp(Reach / A.Want, 0., 1.);
            EyeZ = FMath::Clamp(EyeZ, Level - Slack, Level + Slack);
        }
        if (Dt > 0.)
        {
            const double Turned = FMath::FindDeltaAngleDegrees(Yaw0, A.Yaw) / Dt - A.Spin;
            Rate += (FMath::Clamp(Turned, -A.Traverse, A.Traverse) - Rate) * (1. - FMath::Exp(-Dt * 34.));
        }
        Yaw0 = A.Yaw;

        if (A.bScope) Raise = RaiseV = 0.;

        // Up from the turret first, then back. Under something low the boom begins lower instead of inside it.
        const FVector Base = A.Foot + FVector(0., 0., Roof);
        const double Top = EyeZ + Raise;
        ++Swept;
        const double Way = Sweep(Base, FVector(Base.X, Base.Y, Top), false, nullptr);
        const auto Below = [&](double F) { return F < 0. ? EyeZ : F < 1. ? FMath::Min(EyeZ, Base.Z + FMath::Max(0., F * (Top - Base.Z) - 2.)) : Top; };
        double Begins = Below(Way), Bent = 0.;
        if (!A.bScope)
        {
            // A roof comes: the foot of the boom is on its way down before, and not in a hurry to go up again.
            double To = Begins, In = .05;
            if (!bNew && A.Drift.Size2D() > 25.) for (const double T : { .15, .32 })
            {
                const FVector At = Base + A.Drift * (T * Far0);
                ++Swept;
                const double F = Sweep(At, FVector(At.X, At.Y, Top), false, nullptr);
                if (F >= 0. && Below(F) < To - 2.) { To = Below(F); In = T * Far0; break; }
            }
            const double Was = bNew ? Begins - EyeZ : Stem, Goal = To - EyeZ;
            const double Now = Goal < Was ? FMath::Max(Goal, Was - FMath::Min(1.15 * (Was - Goal) / In, .7 * Quick) * Dt)
                : FMath::Min(Goal, FMath::Min(Was + .5 * Stride, FMath::Max(Goal + (Was - Goal) * FMath::Exp(-Dt * .2), Was + 20. * Dt)));
            Stem = FMath::Min(Now, Begins - EyeZ);
            if (!bNew) Bent = Stem - Was;
            Begins = EyeZ + Stem;
        }
        const FVector From(Base.X, Base.Y, Begins);

        struct FTry { double X, Y, Z, Yaw, End, Whole, Room; bool bCars, bInside; };
        constexpr int32 MaxTries = 48;
        FTry Tries[MaxTries];
        int32 Tried = 0;
        bool bInside = false;
        double Low = A.bScope ? 0. : Duck;              // this much lower ends the boom that is tried
        const auto Free = [&](const FVector& At, double Yaw, double Begin, bool bCars, double More, FVector* Moves)
        {
            const double End = EyeZ + A.Lift - Low;
            Begin = FMath::Min(Begin, End);
            const FVector Arm = Behind(Yaw) * A.Want + FVector(0., 0., End - Begin);
            const double Whole = A.Want + More;
            const FVector Start(At.X, At.Y, Begin);
            // The same boom is asked for more than once in a frame. The answer is the same, so one sweep does.
            if (!Moves) for (int32 I = 0; I < Tried; ++I)
            {
                const FTry& Old = Tries[I];
                if (Old.X == At.X && Old.Y == At.Y && Old.Z == Begin && Old.Yaw == Yaw && Old.End == End && Old.Whole == Whole && Old.bCars == bCars) { bInside = Old.bInside; return Old.Room; }
            }
            ++Swept;
            const double F = Sweep(Start, Start + Arm * (Whole / A.Want), bCars, Moves);
            bInside = F < 0.;
            const double Room = F < 0. ? (bCars ? Whole : 0.) : F >= 1. ? Whole : FMath::Max(0., F * Whole - Skin);
            if (!Moves && Tried < MaxTries) Tries[Tried++] = { At.X, At.Y, Begin, Yaw, End, Whole, Room, bCars, bInside };
            return Room;
        };
        const double Pace = A.Drift.Size2D();
        const bool bMoves = FMath::Abs(A.Slew) > .3 || FMath::Abs(A.Spin) > .8 || FMath::Abs(Rate) > 1.5 || Pace > 25.;
        // The hull will not drive through what is in front of it.
        double Go = 9.;
        if (Pace > 25. && !bNew && !A.bScope)
        {
            const double Far = Pace * Time[Looks - 1] + 330.;
            ++Swept;
            const FVector Keel(From.X, From.Y, A.Foot.Z + 150.);
            const double F = Sweep(Keel, Keel + A.Drift * (Far / Pace), false, nullptr);
            if (F < 1.) Go = FMath::Max(0., F * Far - 330.) / Pace;
        }
        const auto Then = [&](double T)
        {
            // The turret goes where the sight already points. A slow hand is never ahead of it: then the pace of the last frames counts.
            const double Known = FMath::Clamp(A.Slew, -A.Traverse * T, A.Traverse * T), Likely = Rate * Swing * (1. - FMath::Exp(-T / Swing));
            const double Turn = Known * Likely >= 0. && FMath::Abs(Likely) > FMath::Abs(Known) ? Likely : Known;
            const FVector At = From + A.Drift * FMath::Min(T, Go);
            double Room = Free(At, A.Yaw + A.Spin * T + Turn, From.Z, false, 0., nullptr);
            if (bInside) Room = Free(At, A.Yaw + A.Spin * T + Turn, Base.Z, false, 0., nullptr);
            return Room;
        };
        const auto There = [&](double T, double Out)    // where the lens will be then, with the boom so long
        {
            const double Known = FMath::Clamp(A.Slew, -A.Traverse * T, A.Traverse * T), Likely = Rate * Swing * (1. - FMath::Exp(-T / Swing));
            const double Turn = Known * Likely >= 0. && FMath::Abs(Likely) > FMath::Abs(Known) ? Likely : Known, End = EyeZ + A.Lift - Low, Begin = FMath::Min(From.Z, End);
            const FVector At = From + A.Drift * FMath::Min(T, Go);
            return FVector(At.X, At.Y, Begin) + (Behind(A.Yaw + A.Spin * T + Turn) * A.Want + FVector(0., 0., End - Begin)) * (Out / A.Want);
        };
        bool bHeld = false;                             // something keeps the lens from coming down: then nobody may count on it
        double Open[Looks] = {};                       // how long the boom may be then, as it hangs in the open
        double Deep = 0., Due = 9.;                     // how far it has to come down, and in how many seconds
        const auto Plan = [&](double T) { return bHeld || Deep <= Duck ? Duck : Duck + (Deep - Duck) * FMath::Clamp(T / FMath::Max(Due, .01), 0., 1.); };
        const double Duck0 = Duck;
        double Brink = 1.e9;                            // no longer than that, before the edge of a roof behind
        const auto Height = [&](double Down, double Begin, double Part) { const double End = EyeZ + A.Lift - Down, B = FMath::Min(Begin, End); return B + (End - B) * Part; };
        if (A.bScope) Duck = DuckV = 0.;
        else
        {
            // High the boom is blocked, level it is free: that is a roof. Anything else is not, and it gets shorter as ever.
            const double Flat = FMath::Max(0., EyeZ + A.Lift - Base.Z - Sill);
            const auto Try = [&](double T, double Down) { Low = Down; return Then(T); };
            const auto Needs = [&](double T, double Least0, double* Told = nullptr)
            {
                const double High = Try(T, Least0);
                if (Told) *Told = High;
                if (High > A.Want - 1.) return Least0;
                const double Best = Try(T, Flat);
                if (Best < High + 150.) return Least0;
                return Flat;
            };
            Deep = Needs(0., 0.);
            if (Deep > 0.) Due = 0.;
            if (bMoves && !bNew)
            {
                double Before = 0.;
                for (int32 I = 0; I < Looks * 2 && Deep < Flat; ++I)
                {
                    // Twice as often as for the length: an edge is quickly past.
                    const double Last0 = I < 2 ? 0. : Time[I / 2 - 1], T = I % 2 ? Time[I / 2] : .5 * (Last0 + Time[I / 2]);
                    const double More = Needs(T, Deep, I % 2 ? &Open[I / 2] : nullptr);
                    if (More > Deep + 1.)
                    {
                        if (Due > 8.)
                        {
                            const double Mid = .5 * (Before + T);
                            Due = Try(Mid, 0.) < A.Want - 1. ? Before : Mid;
                        }
                        else if (Deep <= Duck + 1.) Due = Before;
                        Deep = More;
                    }
                    Before = T;
                }
            }
            // Backwards under a roof the lens goes first, and high above it. It has to be down before the edge, so it comes in short of the
            // edge in good time, goes down there and leads the way below.
            const FVector Tail = Behind(A.Yaw);
            const double Back = FVector::DotProduct(A.Drift, Tail);
            Gain += ((bNew || Dt <= 0. ? 0. : FMath::Clamp((Back - Back0) / Dt, 0., 500.)) - Gain) * .5;
            Back0 = Back;
            const bool bWas = bShort;
            bShort = bAbove = false;
            if (Back > 12. && Back > .7 * A.Drift.Size2D() && !bNew && Flat > 60.)
            {
                double Edge = 1.e9;
                for (int32 I = 0; I < 6; ++I)
                {
                    Low = Flat * I / 5.;
                    const double Room = Free(From, A.Yaw, From.Z, false, 0., nullptr);
                    if (Room < A.Want - 1.) Edge = FMath::Min(Edge, Room);
                }
                // The edge is known. Is it a roof, and does the hull get below it?
                if (Edge < 1.e8)
                {
                    const double Soon0 = FMath::Min(Back + 1.4 * Gain, FMath::Max(Back, 520.));     // it still gathers speed
                    const FVector Below0 = Tail * (Edge + 160.), At = Base + Below0;
                    ++Swept;
                    Low = Flat;
                    if ((Go > 8. || Go * Back > Edge + 160.) && Sweep(At, FVector(At.X, At.Y, EyeZ + 85.), false, nullptr) < 1. && Free(From + Below0, A.Yaw, Base.Z, false, 0., nullptr) > 600.)
                    {
                        const double Step = Quick * .9, Fall = (72. + .26 * FMath::Min(Reach, Brim) - Duck * Reach / A.Want) / (.6 * Step) + .15;
                        const double Come = FMath::Max(0., Reach - Brim) / Step + .15;
                        if (Duck < Flat - 4.)
                        {
                            if (Reach < Edge - 4.)
                            {
                                const double Left = (Edge - Reach) / Soon0;
                                if (Left < Fall || Duck > 1.) { Deep = Flat; Due = FMath::Min(Due, FMath::Max(.05, .7 * Left)); }
                            }
                            else if (Duck > .9 * Flat) { Deep = Flat; Due = .05; }
                            else { Deep = Duck; bAbove = true; Verge = Edge; }    // it hangs above the roof still: all of a frame for the way in, and none for the way down
                            bShort = (Edge - Brim) / Soon0 < (Come + Fall) * (bWas ? 1.5 : 1.);
                            if (bShort) Brink = FMath::Clamp(Edge - 12., 90., Brim);
                        }
                        else Deep = Flat;
                    }
                }
            }
            Lain = Deep > 0. ? 0. : Lain + Dt;
            const double Was = Duck;
            if (Deep > Duck)
            {
                if (bNew) Duck = Deep;
                else
                {
                    // Down a little early. Where the boom is short already there is no hurry.
                    const double In = FMath::Max(Due - .08, Reach < Near + 60. ? .3 : .03);
                    Spring(Duck, DuckV, bShort ? Deep + 14. : Deep, FMath::Clamp(4.6 / In, 5.5, 26.), Dt);
                    const double Most = FMath::Clamp(1.12 * (Deep - Was) / In, 60., FMath::Min(1000., (Dt > 1.5 * Beat ? .55 : .7) * Quick) / (EyeZ + A.Lift - Duck < Begins + 30. ? 1. : FMath::Clamp(Reach / A.Want, .2, 1.)));
                    if (Duck > Was + Most * Dt) { Duck = Was + Most * Dt; DuckV = Most; }
                    if (Duck > Deep) { Duck = Deep; DuckV = 0.; }
                }
            }
            else if (Duck > Deep && Lain > Stay)
            {
                // Up again only where it can get up all the way: a roof may still hang between here and there.
                bool bWay = true;
                for (const double Part : { .3, .65, 1. }) if (bWay) { Low = Duck + (Deep - Duck) * Part; bWay = Free(From, A.Yaw, From.Z, false, 0., nullptr) >= FMath::Min(Reach, A.Want - 1.); }
                if (bWay)
                {
                    Spring(Duck, DuckV, Deep, 2.7, Dt);
                    if (Duck < Was - .8 * Stride) { Duck = Was - .8 * Stride; DuckV = -.8 * Quick; }
                }
                else DuckV *= FMath::Exp(-Dt * 18.);
            }
            // Never into something by it, down or up again. Then the boom gets shorter, as everywhere.
            if (Duck != Was)
            {
                const double Keep = bNew ? 0. : Reach;
                const auto Fits = [&](double Down) { Low = Down; return FMath::Min(Free(From, A.Yaw, From.Z, false, 0., nullptr), Free(From, A.Yaw, From.Z, true, 0., nullptr)); };
                const double Now = Fits(Duck);
                if (Duck < Was ? Now < Keep + 1. && Now < A.Want - 1. : Now < FMath::Min(Keep, Fits(Was)) - 1.) { bHeld = Duck > Was; Duck = Was; DuckV = 0.; }
                // It has to get all the way. A roof behind, with the lens above it, lets nobody through: short first, then down.
                else if (Duck > Was && Due > 0.) for (const double Part : { 1., .3, .65 }) if (Fits(Was + (Deep - Was) * Part) < Keep - 1.) { bHeld = true; Duck = Was; DuckV *= FMath::Exp(-Dt * 18.); break; }
            }
        }
        Low = Duck;

        FVector Moves = FVector::ZeroVector;
        const double Wall = Free(From, A.Yaw, From.Z, false, 0., nullptr);
        const double Car = Free(From, A.Yaw, From.Z, true, 0., nullptr);
        Hard = Least = FMath::Min(A.Want, FMath::Min(Wall, Car));

        // Right beside a wall the boom keeps so short that it gets round in small steps, whenever and whichever way the gun swings off.
        double Spare = A.Want;
        if (!A.bScope)
        {
            const int32 Count = bNew ? Sides : FMath::Clamp(int32(Beat * 120.), 2, 6);
            if (bNew) for (double& Away : Aways) Away = 0.;
            for (int32 I = 0; I < Count; ++I, Turn0 = (Turn0 + 1) % Sides)
                Aways[Turn0] = Free(From, A.Yaw + (Turn0 % 2 ? -1. : 1.) * A.Traverse * Swings[Turn0 / 2] * Far0, From.Z, false, 0., nullptr) - A.Want;
            for (int32 I = 0; I < Sides; ++I)
            {
                // One alone is a post: that is passed.
                const int32 Mate = I + 2 < Sides ? I + 2 : I - 2;
                if (Aways[I] < -1. && Aways[Mate] < -1.) Spare = FMath::Min(Spare, A.Want + Aways[I] + Stride * (FMath::Max(1., (Swings[I / 2] * Far0 - .1) / FMath::Max(Beat, .008) - 70. * Beat)));
            }
            Spare = FMath::Max(Spare, Near);
        }

        if (bNew || A.bScope)
        {
            // A cut, or the sight: there the player wants to be at once, and is glad to come back quickly.
            Reach = bNew ? FMath::Min(Hard, Spare) : Hard < Reach ? Hard : Hard + (Reach - Hard) * FMath::Exp(-Dt * 12.);
            Pull = Aside = Dodge = 0.; bQuick = A.bScope; Idle = 9.;
            return Lens0 = Lens(A, From);
        }

        const double Was = Reach;
        // What the way down takes of a frame, the way in has to leave.
        const double Fell = FMath::Abs(Height(Duck, Begins, Reach / A.Want) - Height(Duck0, Begins - Bent, Reach / A.Want)), Side = FMath::Max(8., Stride - .55 * Fell) / FMath::Max(Dt, .001);
        double Best = Reach, BestV = Pull;
        bool bAsked = false, bStay = false;
        // Something leaves only At of the boom, In seconds from now.
        const auto Ask = [&](double At, double In)
        {
            Least = FMath::Min(Least, At);
            bStay |= At < Was + 40.;
            if (At > Was - 1.) return;
            double X = Was, V = Pull;
            Spring(X, V, At, FMath::Clamp(4.6 / (In + .06), 5.5, 26.), Dt);
            // No faster than it takes to be there a little early. A spring alone would hurry at first and dawdle at the end.
            const double Most = FMath::Min(1.12 * (Was - At) / FMath::Max(In, .02), FMath::Min(Inward, Side));
            // No time to gather speed where it takes all there is.
            if (X < Was - Most * Dt || (Was - At) > .7 * Side * In) { X = Was - Most * Dt; V = -Most; }
            if (!bAsked || X < Best) { Best = X; BestV = V; }
            bAsked = true;
        };

        const auto Floor = [&](double In) { return Near * FMath::Clamp((In / Far0 - .1) / .25, 0., 1.); };
        bool bPasses = false;                           // what comes between is gone in a moment, and the lens itself meets nothing
        if (bMoves)
        {
            // Follow the lens on its way, as long as its boom is now. A thin post stands between two looks, but the lens runs into it.
            double Hit = -1., Meets = A.Want, T0 = 0.;
            FVector One = Lens(A, From);
            for (int32 I = 0; I < Looks && Hit < 0.; ++I)
            {
                const double T = Time[I]; Low = Plan(T);
                const FVector Two = There(T, Was);
                ++Swept;
                const double F = Sweep(One, Two, false, nullptr);
                if (F < 1.)
                {
                    Hit = T0 + (T - T0) * FMath::Max(0., F);
                    const double Swift = FMath::Max(50., (Two - One).Size() / (T - T0));
                    for (const double S : { Hit + 14. / Swift, Hit + 45. / Swift }) { Low = Plan(S); Meets = FMath::Min(Meets, Then(S)); }
                }
                One = Two; T0 = T;
            }
            double Rooms[Looks];
            int32 Shut = 0;
            for (int32 I = 0; I < Looks; ++I)
            {
                Low = Plan(Time[I]);
                Rooms[I] = Deep + Duck > 0. ? Then(Time[I]) : Open[I];
                if (Rooms[I] < Was - 30.) ++Shut;
            }
            bPasses = Hit < 0. && Shut <= 1 && Rooms[Looks - 1] >= Was - 30. && (Hard >= Was - 25. || Blind + (Rooms[0] < Was - 30. ? Time[1] : Time[0]) < Blink);
            if (Hit >= 0. && Meets < Was) Ask(FMath::Max(Meets, FMath::Min(Floor(Hit), Hard)), Hit);
            double Before = 0.;
            bool bFound = false;
            // It is passing at this very moment: to come in now would be to run into it.
            if (Hit < 0. && Hard < Was - 25. && Rooms[0] >= Was - 30. && Blind + Time[0] < Blink) bPasses = true;
            if (!bPasses) for (const double& T : Time)
            {
                Low = Plan(T);
                double Room = Rooms[&T - Time], By = Before;
                const double Was0 = Before;
                Before = T;
                if (Room > A.Want - 1.) continue;
                if (!bFound && Room < Was - 30.)
                {
                    // When does it begin? Half the way, twice: what comes later has more time.
                    double Till = T;
                    for (int32 I = 0; I < 2; ++I)
                    {
                        const double Mid = .5 * (By + Till);
                        Low = Plan(Mid);
                        const double R = Then(Mid);
                        if (R < Was - 30.) { Till = Mid; Room = FMath::Min(Room, R); } else By = Mid;
                    }
                }
                { const double In = bFound && By == Was0 ? .5 * (By + T) : .7 * By + .3 * T; Ask(FMath::Max(Room, FMath::Min(Floor(In), Hard)), In); }
                bFound = true;
            }
            Low = Duck;
        }
        // A van closing in from behind: the boom looks over it until it is near. So look low for it, and try the boom against where it will be.
        if (Close(A, From, Moves, Sweep))
        {
            const FVector Comes = (Moves - A.Drift) * -1.;
            double Before = 0.;
            if (FVector::DotProduct(Comes, Behind(A.Yaw)) > 60.) for (const double T : { .2, .42, .66 })
            {
                const double Room = Free(From + FVector(Comes.X, Comes.Y, 0.) * T, A.Yaw, From.Z, true, 0., nullptr);
                if (Room < A.Want - 1.) Ask(FMath::Max(Room, FMath::Min(Near, Hard)), .5 * (Before + T));
                Before = T;
            }
        }

        if (Brink < 1.e8) { Ask(FMath::Min(Brink, Hard), .06); bStay = true; Least = FMath::Min(Least, Brink); }
        if (Spare < Was - 1. && Spare < A.Want) Ask(FMath::Min(Spare, FMath::Max(Hard, Near)), .6);
        // Something is between already and the lens still stands free. In without a leap, the quicker the longer it lasts.
        if (Hard < Was - 25. && !bPasses) Ask(Hard, FMath::Max(.06, .4 - Blind));
        if (bAsked)
        {
            if (Idle > .05 && Least < Was - 25.) Row = FMath::Min(Row + 1., 3.);
            Reach = Best; Pull = BestV; Idle = 0.; bQuick = false;
        }
        else
        {
            // Out again without haste, and later where one thing comes after the other: a row of posts is one squeeze and not ten.
            Idle = bStay && Least < A.Want - 1. ? 0. : Idle + Dt;
            const double Goal = FMath::Min(FMath::Min(Hard, Least), Spare);
            if (bQuick || Idle > Hold + .3 * FMath::Max(0., Row - 1.) || Reach > Goal)
            {
                Spring(Reach, Pull, Goal, bQuick ? 4.8 : 2.7, Dt);
                // A frame that took long takes the lens no further than any other.
                if (const double Most = FMath::Min(Outward, Quick * FMath::Sqrt(FMath::Max(.1, 1. - FMath::Square(Fell / Stride)))); !bQuick && Reach > Was + Most * Dt) { Reach = Was + Most * Dt; Pull = Most; }
                if (Reach > Goal - 12.) bQuick = false;
            }
            else { Reach += Pull * Dt; Pull *= FMath::Exp(-Dt * 18.); }
        }
        // Never further in one frame than that.
        if (Reach < Was - Side * Dt) { Reach = Was - Side * Dt; Pull = FMath::Max(Pull, -Side); }
        Row *= FMath::Exp(-Dt / 3.5);
        if (Reach > Hard && Hard < Was - 25.)
        {
            // Something has come between, and the lens stands free, and so does its way there. Often it is an edge that is gone again
            // in a moment, or the boom is on its way down. A blink is better than a leap. In a wall it never is: then this is not asked.
            // A post that stays is no wall: the lens comes in past it, a hand's breadth beside its boom, and is back on it in front of the post.
            if (bPasses) Dodge = 0.;
            else if (Dodge == 0. && !(bMoves && Blind <= 0.)) Dodge = Beside(A, From, Was, Hard, Sweep);
            if ((Blind < Grace || (Dodge != 0. && Blind < 2. * Grace)) && Slip(A, From, Was, Sweep)) Blind += Dt;
            else
            {
                if (Hard < Was - 60.) ++Late;
                Reach = Hard; Pull = FMath::Min(0., Pull); Aside = Dodge = 0.;
            }
        }
        else
        {
            Dodge = 0.;
            if (Reach <= Hard) Blind = FMath::Max(0., Blind - .5 * Dt);
            else { if (Hard < Was - 60.) ++Late; Reach = Hard; Pull = FMath::Min(0., Pull); }
            if (Aside != 0.)
            {
                // Back onto the boom, which is free up to here.
                const double Now = Aside;
                Reach = FMath::Clamp(Reach, Was - 24., Was + 20.);
                const double Goal0 = Reach;
                Aside = Now - FMath::Clamp(Now, -20., 20.);
                if (!Clear(A, From, Sweep))
                {
                    // The post is still between the lens and its boom: on past it, or wherever there is room.
                    Reach = Goal0; Aside = Now;
                    if (!Clear(A, From, Sweep) && !Any(A, From, Was, Now, 1., Hard, Sweep)) 
                    {
                        // Its boom is free. As far beside it as there is room.
                        Reach = FMath::Min(Goal0, Hard); Aside = 0.;
                        for (const double Part : { .75, .5, .25 }) if (Aside == 0.) { Aside = Now * Part; if (!Clear(A, From, Sweep)) Aside = 0.; }
                        // The turret has carried it over to the other side. From there it goes back in small steps too, wherever the turret sees it.
                        for (const double Step : { 31., 22., 12. }) if (Aside == 0. && FMath::Abs(Now) > Step)
                        {
                            Aside = Now - (Now > 0. ? Step : -Step);
                            const FVector To = Lens(A, From);
                            Swept += 2;
                            if (Sweep(From, To, false, nullptr) < 1. || Sweep(From, To, true, nullptr) < 1.) Aside = 0.;
                        }
                    }
                }
            }
        }

        Reach = FMath::Clamp(Reach, 0., A.Want);

        // Short means close behind the turret: look over it. Down again only where the straight boom is free as well.
        double Up = A.Rise * (1. - FMath::SmoothStep(.45, .85, Reach / A.Want));
        if (Up < Raise - 1. && Reach > Hard - 40. && Free(From, A.Yaw, FMath::Min(EyeZ, From.Z), false, 0., nullptr) < Reach) Up = Raise;
        if (Up > 1. && Pace > 25. && !(bShort && bAbove))
        {
            const FVector Next = Base + A.Drift * .5;
            ++Swept;
            if (Sweep(Next, FVector(Next.X, Next.Y, EyeZ + Up + 20.), false, nullptr) < 1.) Up = 0.;     // a canopy comes
        }
        if (Loft > 0. || (bShort && bAbove && Duck <= 0.))
        {
            // Would it scrape over the roof on its way in? Then a little higher.
            bool bScrapes = false;
            if (bShort && bAbove && Duck <= 0. && Reach > Verge)
            {
                const double Now = Reach;
                const FVector Here = Lens(A, From);
                Reach = Verge; const FVector To = Lens(A, From) + A.Drift * ((Now - Verge) / Quick); Reach = Now;
                ++Swept;
                bScrapes = Sweep(Here, To, false, nullptr) < 1.;
            }
            Loft = FMath::Clamp(Loft + (bScrapes ? 20. : -8.), 0., 160.);
        }
        const double Up0 = Raise;
        Spring(Raise, RaiseV, Up, 3.6, Dt);
        if ((Duck > 0. || Least < A.Want - 1.) && (Raise > Up0 + 10. || Raise < Up0 - 5.)) Raise = Up0 + (Raise > Up0 ? 10. : -5.);
        return Lens0 = Lens(A, From);
    }

    /** Degrees to look further down, for the lens that is higher than it would be on the straight boom. */
    double Bow() const { return FMath::Clamp(Lifted * .05, 0., 4.5) - FMath::Clamp(Ducked * .029, 0., 9.5); }
    /** How much higher it asks to be on its way back under a roof. Only for the log. */
    double Lofted() const { return Loft; }

private:
    FVector Last = FVector::ZeroVector;
    double Pull = 0., EyeZ = 0., EyeV = 0., Raise = 0., RaiseV = 0., Rate = 0., Yaw0 = 0., Duck = 0., DuckV = 0., Lain = 9., Blind = 0., Beat = .02, Stem = 0., Dodge = 0., Back0 = 0., Gain = 0., Loft = 0., Verge = 0.;
    FVector Lens0 = FVector::ZeroVector;            // where the lens was in the last frame
    double Nigh = 0., NighV = 0., Veiled = 0., Clearly = 0., YawP = 0., YawB = 0.;   // Peek: how much shorter it asks for; seconds in the way, and out of it
    static constexpr int32 Sides = 10;
    static constexpr double Swings[Sides / 2] = { .1, .2, .34, .58, .7 };              // seconds of a swing to either side
    double Aways[Sides] = {};                       // how much of the boom is lost there; two or more are looked at in a frame
    int32 Turn0 = 0;
    double Idle = 9., Row = 0.;                     // seconds since nothing asks any more; how many things came one after the other, fading
    bool bQuick = false, bShort = false, bAbove = false;  // bShort: it is on its way in before the edge of a roof behind

    // A roof that the boom passes over may still hide the hull below it, for as long as the tank stands there. Then a shorter boom is
    // asked for, slowly, on the same line. It begins only where the tank stands, nothing else moves the boom and it does not lie under a roof. The sight and the look
    // back leave it as it is, so it is there again afterwards.
    template <class TSweep> void Peek(FAsk& A, double Dt, TSweep&& Sweep)
    {
        constexpr double Wait = .5, Tail = 280., Deck = 170., Close0 = 330.;    // seconds; of the hull: so far behind the turret, so high; cm
        const double Turned = Dt > 0. ? FMath::Abs(FMath::FindDeltaAngleDegrees(YawP, A.Yaw)) / Dt : 0.;
        YawP = A.Yaw;
        if (FVector::DistSquared(A.Foot, Last) > 420. * 420.) Nigh = NighV = Veiled = Clearly = 0.;
        const FVector Back = Behind(A.Yaw), Top = A.Foot + FVector(0., 0., Eye), End = Top + Back * A.Want + FVector(0., 0., A.Lift), Rump = A.Foot + Back * Tail + FVector(0., 0., Deck);
        double Room = A.Want;
        ++Swept;
        if (Sweep(Top, End, false, nullptr) >= 1.)
        {
            ++Swept;
            const double F = Sweep(Rump, End, false, nullptr);
            if (F >= 0. && F < 1.)
            {
                Room = FMath::Clamp(Tail + F * (A.Want - Tail) - 10., Close0, A.Want);
                // Only where that shows more of it.
                ++Swept;
                if (Sweep(A.Foot + Back * 200. + FVector(0., 0., Deck), Top + (End - Top) * (Room / A.Want), false, nullptr) < 1.) Room = A.Want;
            }
        }
        const bool bBegun = Nigh > 1.;
        // The gun may swing off at any time. A lens that hangs nearer and lower would run into what the whole boom passes over:
        // so it begins only where the whole boom and the nearer lens meet nothing for a good way to both sides.
        if (Room < A.Want - 1. && !bBegun && Veiled + Dt >= Wait)
        {
            const double Short = Room;
            for (const double Side : { -1., 1. }) for (int32 I = 1; I <= 4 && Room < A.Want; ++I)
            {
                const FVector Arm0 = Behind(A.Yaw + Side * (I - 1) * 15.) * A.Want + FVector(0., 0., A.Lift), Arm = Behind(A.Yaw + Side * I * 15.) * A.Want + FVector(0., 0., A.Lift);
                ++Swept;
                if (Sweep(Top, Top + Arm, false, nullptr) < 1.) Room = A.Want;
                for (int32 K = 0; K < 4 && Room < A.Want; ++K)
                {
                    const double Part = (Short + (A.Want - Short) * K / 3.) / A.Want;
                    ++Swept;
                    if (Sweep(Top + Arm0 * Part, Top + Arm * Part, false, nullptr) < 1.) Room = A.Want;
                }
            }
        }
        const bool bShut = Room < A.Want - 1.;
        const bool bCalm = A.Drift.Size2D() < 25. && Reach > A.Want - Nigh - 20. && Duck < 1.;
        Veiled = bShut && Turned < 15. && (bCalm || bBegun) ? Veiled + Dt : bShut && bBegun ? FMath::Min(Veiled, Wait) : 0.;
        Clearly = bShut ? 0. : Clearly + Dt;
        if (!bBegun) YawB = A.Yaw;
        // Out of the part that was looked at: back to the whole boom.
        const bool bAway = FMath::Abs(FMath::FindDeltaAngleDegrees(YawB, A.Yaw)) > 45.;
        if (bAway) Veiled = 0.;
        const double Goal = bAway ? 0. : Veiled >= Wait ? A.Want - Room : Clearly >= 1.2 ? 0. : Nigh, Was = Nigh, Most = FMath::Min(540., .5 * Stride / FMath::Max(Dt, .001));
        Spring(Nigh, NighV, Goal, 4., Dt);
        if (FMath::Abs(Nigh - Was) > Most * Dt) { NighV = Nigh > Was ? Most : -Most; Nigh = Was + NighV * Dt; }
        if (Goal <= 0. && Nigh < .5) Nigh = NighV = 0.;
        const double Want = FMath::Max(Close0, A.Want - Nigh);
        A.Lift *= Want / A.Want;
        A.Want = Want;
    }

    static FVector Behind(double Yaw)
    {
        const double R = FMath::DegreesToRadians(Yaw);
        return FVector(-FMath::Cos(R), -FMath::Sin(R), 0.);
    }

    template <class TSweep> bool Close(const FAsk& A, const FVector& From, FVector& Moves, TSweep&& Sweep)
    {
        const FVector Start(From.X, From.Y, A.Foot.Z + 130.);
        ++Swept;
        const double F = Sweep(Start, Start + Behind(A.Yaw) * (A.Want + 300.), true, &Moves);
        return F >= 0. && F < 1.;
    }

    // From where the lens is to where it would be now: nothing in the way, neither a wall nor a car.
    template <class TSweep> bool Clear(const FAsk& A, const FVector& From, TSweep&& Sweep)
    {
        const FVector To = Lens(A, From);
        ++Swept;
        if (Sweep(Lens0, To, false, nullptr) < 1.) return false;
        ++Swept;
        return Sweep(Lens0, To, true, nullptr) >= 1.;
    }

    static FVector Right(double Yaw)
    {
        const double R = FMath::DegreesToRadians(Yaw);
        return FVector(-FMath::Sin(R), FMath::Cos(R), 0.);
    }

    // How far to the side the lens gets past what stands in its boom, or 0: then it is no post.
    template <class TSweep> double Beside(const FAsk& A, const FVector& From, double Was, double Hard0, TSweep&& Sweep)
    {
        const double Reach0 = Reach, Aside0 = Aside;
        double Found = 0.;
        for (const double Wide : { 46., 64. }) for (const double Side : { Aside0 < 0. ? -1. : 1., Aside0 < 0. ? 1. : -1. }) if (Found == 0.)
        {
            Aside = Side * Wide;
            Reach = Was; const FVector Out = Lens(A, From);
            Reach = FMath::Max(0., FMath::Min(Hard0, Was - 60.)); const FVector In = Lens(A, From);
            Swept += 2;
            if (Sweep(Out, In, false, nullptr) >= 1. && Sweep(Out, In, true, nullptr) >= 1.) Found = Aside;
        }
        Reach = Reach0; Aside = Aside0;
        return Found;
    }

    // Any small step that goes past what comes at the lens: in, to the side, or both.
    template <class TSweep> bool Any(const FAsk& A, const FVector& From, double Was, double Off, double Side, double Most, TSweep&& Sweep)
    {
        constexpr double Ways[][2] = { { 0., 0. }, { 20., 0. }, { 0., 24. }, { 0., -24. }, { 30., 0. }, { 20., 24. }, { 20., -24. }, { 0., 32. }, { 0., -32. }, { 28., 14. }, { 28., -14. }, { -20., 0. }, { -20., 24. }, { -20., -24. } };
        for (const auto& Way : Ways)
        {
            Reach = Was - Way[0]; Aside = Off + Side * Way[1];
            if (Reach >= 0. && Reach <= Most && FMath::Abs(Aside) < 100. && Clear(A, From, Sweep)) return true;
        }
        return false;
    }

    // One small step for the lens that something cuts off from the turret: where it was meant to go, or beside that. False: there is no way.
    template <class TSweep> bool Slip(const FAsk& A, const FVector& From, double Was, TSweep&& Sweep)
    {
        const double Plan = Reach, Off = Aside;
        const auto Try = [&](double R, double S) { Reach = R; Aside = S; return Clear(A, From, Sweep); };
        if (Dodge == 0. && Off == 0.) { if (Try(Plan, 0.)) return true; }
        else
        {
            const double Go = FMath::Clamp(Dodge - Off, -24., 24.), In = FMath::Max(Plan, Was - (FMath::Abs(Go) > 4. ? 18. : Stride));
            if (Try(In, Off + Go) || Try(Was, Off + Go) || Try(In, Off) || Try(Was, Off)) return true;
        }
        if (Any(A, From, Was, Off, Dodge < 0. ? -1. : 1., A.Want, Sweep)) return true;
        Reach = Plan; Aside = Off;
        return false;
    }

    FVector Lens(const FAsk& A, const FVector& From)
    {
        const double Part = Reach / A.Want;
        const double End = EyeZ + A.Lift - Duck, Begin = FMath::Min(From.Z, End);
        Lifted = FMath::Max(0., Begin - EyeZ) * (1. - Part);
        Ducked = Duck * Part;
        const FVector At = FVector(From.X, From.Y, Begin) + (Behind(A.Yaw) * A.Want + FVector(0., 0., End - Begin)) * Part;
        return Aside == 0. ? At : At + Right(A.Yaw) * Aside;
    }

    // Critically damped, exact for any length of frame.
    static void Spring(double& X, double& V, double To, double Rate, double Dt)
    {
        const double D = X - To, K = (V + Rate * D) * Dt, E = FMath::Exp(-Rate * Dt);
        X = To + (D + K) * E;
        V = (V - Rate * K) * E;
        if (FMath::Abs(X - To) < .002 && FMath::Abs(V) < .02) { X = To; V = 0.; }       // at rest is at rest
    }
};
