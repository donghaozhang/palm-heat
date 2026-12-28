#pragma once

#include "CoreMinimal.h"

/**
 * What one tyre does to the water it runs through, in numbers: how much of it flies and how fine, and how soon the road closes behind it. Nothing is drawn here and
 * nothing is asked of the world, so the same lines can be run from a table on a desk.
 *   a film           fine mist behind a tread that rolls, from about forty km/h on; below twenty-five there is nothing to speak of
 *   shallow water    a low lip beside the tyre, and behind it a flat dull track between two thin ridges, until the water has closed over it
 *   a pool           wings
 * A locked tyre lifts no mist, it pushes the water along. One in the air does nothing, and neither does one that stands, backs up or is turned on the spot.
 *   palm.TyreWater.Depth 0    all of it as before
 */
struct FPalmTyreDepth
{
    enum EDeep : uint8 { Dry, Film, Shallow, Pool };

    /** One tyre, for one frame. */
    struct FFoot
    {
        bool bDown = false;             // it touches the road
        float Load = 1.f;               // what it carries; 1: as much as while the car stands
        float Along = 0.f, Aside = 0.f; // cm/s, how fast it goes over the road: forwards, and across its own way
        float Tread = 0.f;              // cm/s, how fast its tread goes round; 0: locked
        float Loose = 0.f;              // 0 it grips, 1 it is locked or it spins
        float Wet = 0.f;                // the road: 0 dry, 1 black with rain
        float Cover = 0.f;              // the water that stands on it: 0 none, about a half a film, 1 a pool
    };

    struct FWater
    {
        float Mist = 0.f;               // 1: a whole film, ninety km/h, the weight of a car at rest; at most about 2
        float Long = 0.f, High = 0.f;   // 0 to 1, how far the mist trails and how high it stands
        float Lip = 0.f, Wing = 0.f;    // beside the tyre: what shallow water does, what a pool does
        float Slush = 0.f;              // what a tyre that slides pushes along, and one that spins throws behind
        float Track = 0.f, Ridge = 0.f; // 0 to 1, how much of its shine the road loses behind the tyre, and how much water stands up beside that
    };

    static float Stands(float Cover) { return FMath::SmoothStep(.56f, .86f, Cover); }
    static float Pools(float Cover) { return FMath::SmoothStep(.84f, .97f, Cover); }
    static float ByPace(float Kmh) { return FMath::SmoothStep(22.f, 90.f, Kmh); }

    /** The outer wheels of a bend carry more and press more water out. On the way into the air it goes to nothing before the tyre is off the road. */
    static float Carries(float Load) { return FMath::SmoothStep(0.f, .2f, Load) * (.3f + .7f * FMath::Clamp(Load, 0.f, 1.7f)); }

    /** For the log, and one step has to be left clearly before it is another: a wheel along the edge of a pool would write a line at every frame. */
    static EDeep Step(float Cover, float Wet, EDeep Was)
    {
        if (Wet < .04f) return Dry;
        if (Cover > (Was == Pool ? .86f : .90f)) return Pool;
        if (Cover > (Was >= Shallow ? .64f : .68f)) return Shallow;
        return Film;
    }

    /** Seconds until the water has closed over a track: four on a film after the rain, one and a half in a pool while it pours. */
    static float Closes(float Cover, float Rain)
    {
        const float Deep = .5f * (Stands(Cover) + Pools(Cover));
        return FMath::Clamp(FMath::Lerp(4.f, 1.9f, Deep) * FMath::Lerp(1.f, .78f, FMath::Clamp(Rain, 0.f, 1.f)), 1.5f, 4.f);
    }

    static FWater Of(const FFoot& Foot)
    {
        FWater Is;
        if (!Foot.bDown) return Is;
        const float Damp = FMath::SmoothStep(0.f, .08f, Foot.Wet), Weight = Carries(Foot.Load), Touch = FMath::SmoothStep(0.f, .2f, Foot.Load), Full = Damp * Stands(Foot.Cover), Deep = Damp * Pools(Foot.Cover);
        const float There = FMath::Max(Foot.Wet, Full) * (.7f + .3f * FMath::SmoothStep(.05f, .45f, Foot.Cover));       // on the crown of the road the film is thinner
        const float Pace = FMath::Sqrt(FMath::Square(Foot.Along) + FMath::Square(Foot.Aside)), Kmh = Pace * .036f, Ahead = FMath::SmoothStep(0.f, 160.f, Foot.Along);
        // The tread lifts what it rolls over. It cannot lift more than the road brings, so one that spins has not much more of it, and one that is locked has none.
        const float Lifts = FMath::Clamp(Foot.Tread, 0.f, FMath::Max(Foot.Along, 0.f) + 700.f) * .036f;
        Is.Mist = Weight * Ahead * ByPace(Lifts) * There * (1.f + .5f * Full);
        Is.Long = FMath::SmoothStep(28.f, 130.f, Lifts);
        Is.High = FMath::SmoothStep(38.f, 150.f, Lifts);
        Is.Lip = Weight * Ahead * Full * FMath::SmoothStep(8.f, 48.f, Kmh);
        Is.Wing = Weight * Ahead * Deep * FMath::SmoothStep(7.f, 54.f, Kmh);
        // Backing up is slow. Whoever goes backwards fast has come round in a slide, and there the water flies again.
        const float Slips = FMath::Sqrt(FMath::Square(Foot.Along - Foot.Tread) + FMath::Square(Foot.Aside)), Backs = FMath::SmoothStep(0.f, 200.f, -Foot.Along) * (1.f - FMath::SmoothStep(620.f, 1000.f, Pace));
        Is.Slush = Weight * There * FMath::SmoothStep(.1f, .6f, Foot.Loose) * FMath::SmoothStep(160.f, 420.f, Slips) * (.3f + .7f * FMath::Min(1.f, Slips / 1100.f)) * (1.f - Backs);
        const float Rolls = Touch * FMath::SmoothStep(40.f, 130.f, Pace);
        Is.Track = Rolls * FMath::Max(.82f * FMath::SmoothStep(.4f, .75f, Foot.Wet), Full);
        Is.Ridge = Touch * Full * FMath::SmoothStep(5.f, 26.f, Kmh);
        return Is;
    }
};
