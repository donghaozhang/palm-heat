#pragma once

#include "PalmDriveRig.h"

/** palm.ChaseCam.Corner: when it comes. The four looks ahead know that there is a wall, and not when: from one of them to the next it is up to three tenths of a second,
 *  and the boom took the later of the two for true. The corner of a gate then came with most of the way still to go, all of it in one frame.
 *  Once a look has found something this feels for its edge, half the gap each time, a time or two a frame, and stays on it until it is there.
 *  No engine in here either: Tools/ChaseCam/gatetest.cpp drives a car out of a gate with it. */
struct FPalmBoomCorner
{
    float Comes = -1.f, Free = 0.f;     // in so many seconds it is in the way, -1: nothing is known to come; until then there is room
    static constexpr float Past = .06f;
    float Edge = 0.f, Behind = 0.f;     // metres shorter at its edge, and Past that: a boom that comes round meets the edge farther out
    int32 Sure = 0, Beat = 0;           // so often it has been found where it was expected
    float Seen = 0.f;                   // for the log: seconds before, when it was first found

    bool Known() const { return Comes >= 0.f; }
    float Needs() const { return FMath::Max(Edge, Behind); }
    void Forget() { *this = FPalmBoomCorner(); }

    /** Degrees the boom comes round in T seconds. Turning: how fast the car does; Rate: how fast the boom does now, and Own of that by the player's hand, which goes on longer than a boom that swings. */
    static float Round(float T, float Turning, float Rate, float Own)
    {
        return FMath::Clamp(Turning * T + (Rate - Own - Turning) * .45f * (1.f - FMath::Exp(-T / .45f)) + Own * (1.f - FMath::Exp(-T)), -60.f, 60.f);
    }

    /** Near[I]: how much shorter in Soon[I] seconds. X: how much shorter it is already. Feel(T): the same as Near for any time. Count: how often it may ask. */
    template <class FFeel>
    void Look(const float* Near, const float* Soon, int32 Num, float X, float Dt, int32 Count, FFeel&& Feel)
    {
        const float Much = X + .15f;    // less than that is no leap
        const bool bWas = Known();
        if (Known())
        {
            Comes -= Dt; Free = FMath::Max(0.f, Free - Dt);
            if (Comes <= .5f * Dt) Forget();            // it is there: the straight line has the word now
        }
        for (int32 I = 0; I < Num; ++I)
        {
            if (Near[I] <= Much) continue;
            if (!Known() || Soon[I] < Comes)
            {
                Comes = Soon[I]; Edge = Near[I]; Behind = 0.f; Sure = 0;
                Free = I > 0 && Near[I - 1] <= Much ? FMath::Max(0.f, Soon[I - 1] - 2.f * Dt) : 0.f;
                if (!bWas) Seen = Comes;
            }
            break;
        }
        if (!Known() && Count > 0)
        {
            // The pillar of a gate goes by between two looks, and is seen when it is nearly there: so now and then in the gaps as well.
            const float At = ++Beat & 1 ? .4f : .65f, Is = Feel(At);
            if (Is <= Much) return;
            Seen = Comes = At; Edge = Is; Behind = 0.f; Sure = 0; Free = At - .15f;
            --Count;
        }
        for (; Count > 0 && Known(); --Count)
        {
            if (Comes - Free > .045f)           // between the two: half of it
            {
                const float At = .5f * (Comes + Free), Is = Feel(At);
                if (Is > Much) { Comes = At; Edge = Is; } else Free = At;
            }
            else if (++Beat & 1)                // how deep it is behind the edge
            {
                Behind = Feel(Comes + Past);
            }
            else if (Edge > Much)               // still there? And does it not come sooner?
            {
                const float Is = Feel(Comes);
                if (Is > Much) { Edge = Is; ++Sure; Free = FMath::Max(0.f, Comes - .09f); }
                else if (Comes + .06f < Soon[Num - 1]) { Free = Comes; Comes += .06f; Sure = 0; }       // later, then
                else Forget();
            }
        }
    }
};

/** palm.ChaseCam.Linger: a player who throws the view round brings the boom against a wall faster than any boom should get shorter: two metres in four frames, and the pillar of a gate all at once.
 *  The view waits for the boom then. It turns as far as the boom can follow in this frame and makes up for the rest at once afterwards; nothing of what his hand did is lost.
 *  In the open, and when only the car turns, it does nothing. Tools/ChaseCam/gatetest.cpp throws the view round beside walls and pillars with it. */
struct FPalmBoomLinger
{
    float Behind = 0.f;                 // degrees the view is off what he asks for, against the way his hand went
    bool bOn = false;                   // the view can wait, so the boom need not leap
    static constexpr float Pace = 9.9f; // metres a second: a third of a metre in a thirtieth of a second
    static constexpr float Most = 60.f, Catch = 11.f;

    void Forget() { *this = FPalmBoomLinger(); }
    /** Degrees of it that will be made up for in T seconds. */
    float Soon(float T) const { return -Behind * (1.f - FMath::Exp(-Catch * T)); }

    /** Turn: degrees his hand has turned the view in this frame. X: how much shorter the boom is by now. Near[I]: how much shorter in Soon[I] seconds. Needs(Off): how much shorter it has to be with the view so many degrees off what he asks for. */
    template <class FNeeds>
    void Move(float Turn, float X, float Dt, const FPalmBoomCorner& Corner, const float* Near, const float* Soon, int32 Num, FNeeds&& Needs)
    {
        const float Rate = FMath::Abs(Turn) / FMath::Max(Dt, .004f);
        bOn = Rate > 40.f || FMath::Abs(Behind) > .3f;
        if (!bOn) { Behind = 0.f; return; }
        // From not turning at all to all that his hand did and some of what is still to be made up for.
        const float Hold = FMath::Clamp(Behind - Turn, -Most, Most), Quick = FMath::Max(1.35f * Rate, 220.f) * Dt;
        const float Go = Hold + FMath::Clamp(Behind * FMath::Exp(-Catch * Dt) - Hold, -Quick, Quick);
        const auto Off = [&](float Share) { return Hold + (Go - Hold) * Share; };
        // Something is known to come: no faster than that the boom is short enough by then.
        // And slower than that, for the car goes on as well and brings the corner nearer while the view waits.
        float Share = 1.f;
        const auto By = [&](float To, float In) { if (To > X + .1f) Share = FMath::Min(Share, Pace * In / (To - X)); };
        if (Corner.Known()) By(Corner.Needs(), Corner.Comes);
        for (int32 I = 0; I < Num; ++I) By(Near[I], Soon[I]);
        Share = FMath::Max(.03f, Share * FMath::Sqrt(Share));
        const float Can = X + Pace * Dt, Asks = Needs(Off(Share));
        if (Asks > Can)
        {
            const float Least = Needs(Off(0.f));
            if (Least > Can) { if (Asks > Least + .1f) Share = 0.f; }       // the car itself brings it: that is not waited for
            else
            {
                float Yes = 0.f;
                for (int32 I = 0; I < 4; ++I) { const float Half = .5f * (Yes + Share); if (Needs(Off(Half)) > Can) Share = Half; else Yes = Half; }
                Share = Yes;
            }
        }
        Behind = Off(Share);
    }
};

/** palm.ChaseCam.Ease: how the boom behind a car gets shorter for what will stand in its way, and long again.
 *  No engine in here: Tools/ChaseCam/boomtest.cpp runs this very code on what the logs have recorded.
 *
 *  What is seen eight tenths of a second ahead is neither certain nor in a hurry. The lens sets out for it gently, and makes up its mind as it comes closer:
 *  before, it leapt four metres in a quarter of a second for a thing the car often did not even pass. */
struct FPalmBoomEase
{
    float X = 0.f, V = 0.f;             // metres shorter than it would like to be; metres a second
    float Clear = 0.f, Row = 0.f;       // seconds since nothing asks for it any more; how many things have stood in its way one after the other, fading
    bool bIn = false;

    void Set(float To) { *this = FPalmBoomEase(); X = FMath::Max(0.f, To); }

    /** How much of it is believed: all of it at .15 s, half of it at .8 s. */
    static float Sure(float Soon) { return FMath::Clamp(1.12f - .7f * Soon, .3f, 1.f); }
    /** 1/s, of a spring that has nearly got there by then. */
    static float Haste(float Soon) { return FMath::Clamp(5.f / (Soon + .1f), 5.f, 18.f); }

    /** Sight: how much shorter it has to be for the car to be seen now. Needs[I]: in Soon[I] seconds. Most: a guess alone brings the lens no nearer than that, behind the tail and not into it. */
    void Move(float Sight, const float* Needs, const float* Soon, int32 Num, float Most, float Dt, const FPalmBoomCorner* Corner = nullptr)
    {
        if (Dt <= 0.f) return;
        PalmDriveRig::FSpring Best;
        bool bAsked = false;
        float Goal = 0.f;
        const auto Ask = [&](float To, float Rate)
        {
            Goal = FMath::Max(Goal, To);
            if (To <= .02f || To < X - .02f) return;
            PalmDriveRig::FSpring One;
            One.X = X; One.V = V;
            One.To(To, Rate, Dt);
            if (!bAsked || One.X > Best.X) Best = One;
            bAsked = true;
        };
        Ask(Sight, 14.f);
        if (Corner && Corner->Known())
        {
            // It is known when: what is left of the way, by the time that is left. No frame takes more than its share, and none is left with all of it.
            // Found again and again where it was expected it is no guess any more, and may bring the lens as near as it has to.
            float Pace = 0.f, Last = 0.f;
            const auto By = [&](float To, float In, float Trust)
            {
                Last = FMath::Max(Last, To);
                if (To > X) Pace = FMath::Max(Pace, (To - X) / FMath::Max(In + .5f * Dt, Dt) * Trust);
            };
            const float Trust = FMath::Clamp(1.83f - 1.67f * Corner->Comes + .12f * Corner->Sure, .5f, 1.f);
            By(Corner->Edge, Corner->Comes, Trust);
            By(Corner->Behind, Corner->Comes + FPalmBoomCorner::Past, Trust);
            for (int32 I = 0; I < Num; ++I) if (Soon[I] > Corner->Comes && Needs[I] > Corner->Needs() + .05f) By(Needs[I], Soon[I], FMath::Clamp(1.83f - 1.67f * Soon[I], .5f, 1.f));
            Goal = FMath::Max(Goal, Last);
            PalmDriveRig::FSpring One;
            One.V = V + (Pace - V) * (1.f - FMath::Exp(-Dt / (Pace > V ? .04f : .025f)));
            One.X = X + One.V * Dt;
            if (One.X > Last + .08f) { One.X = FMath::Max(X, Last + .08f); One.V = FMath::Min(One.V, 1.f); }
            if (Last > X - .3f && (!bAsked || One.X > Best.X)) { Best = One; bAsked = true; }
        }
        else for (int32 I = 0; I < Num; ++I) Ask(Soon[I] < .2f ? Needs[I] : FMath::Min(Needs[I] * Sure(Soon[I]), Most), Haste(Soon[I]));
        Row *= FMath::Exp(-Dt / 3.5f);
        if (bAsked)
        {
            if (!bIn && Goal > X + .25f) { bIn = true; Row += 1.f; }
            X = Best.X; V = Best.V; Clear = 0.f;
            return;
        }
        // Out again without haste, and later where one thing comes after the other: a row of posts is one squeeze, and not ten.
        Clear += Dt;
        PalmDriveRig::FSpring One;
        One.X = X; One.V = V;
        if (Clear > .25f + .4f * FMath::Min(FMath::Max(0.f, Row - 1.f), 2.f))
        {
            bIn = false;
            One.To(Goal, 2.8f, Dt);
            if (One.X < X - 3.4f * Dt) { One.X = X - 3.4f * Dt; One.V = -3.4f; }
        }
        else One.Coast(18.f, Dt);
        X = FMath::Max(0.f, One.X); V = One.V;
    }
};
