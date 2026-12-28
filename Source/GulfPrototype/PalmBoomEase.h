#pragma once

#include "PalmDriveRig.h"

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
    void Move(float Sight, const float* Needs, const float* Soon, int32 Num, float Most, float Dt)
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
        for (int32 I = 0; I < Num; ++I) Ask(Soon[I] < .2f ? Needs[I] : FMath::Min(Needs[I] * Sure(Soon[I]), Most), Haste(Soon[I]));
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
