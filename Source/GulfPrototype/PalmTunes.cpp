#include "PalmTunes.h"

namespace
{
constexpr float Rate = FPalmReel::Rate;

// It falls the same way every time, so a cafe has its own tune and keeps it.
struct FFall
{
    uint32 State;
    explicit FFall(uint32 Seed) : State(Seed * 2654435761u + 1u) {}
    float One() { State ^= State << 13; State ^= State >> 17; State ^= State << 5; return float(State >> 8) * (1.f / 16777216.f); }
    float Noise() { return One() * 2.f - 1.f; }
    int32 Pick(int32 Num) { return FMath::Min(Num - 1, int32(One() * Num)); }
    bool Often(float Share) { return One() < Share; }
};

float Hertz(int32 Key) { return 440.f * FMath::Pow(2.f, (Key - 69) / 12.f); }        // 60 is the middle C
float Share(float Hz) { return 1.f - FMath::Exp(-UE_TWO_PI * Hz / Rate); }

// Of a long piece the bars from the middle on: the drums are silent for a while, or everybody would hear where it begins again.
bool Rests(int32 Bar, int32 Bars, int32 Long = 4) { return Bars > 16 && Bar >= 16 && Bar < 16 + Long; }

struct FChord { int32 Root; int32 Keys[4]; };                                        // the bass note, and four above it, low to high

struct FBand
{
    TArray<float> Mix;
    float Beat = 0.f;                   // samples in a quarter
    FFall Dice;

    FBand(float Tempo, int32 Beats, uint32 Seed) : Beat(Rate * 60.f / Tempo), Dice(Seed) { Mix.SetNumZeroed(FMath::RoundToInt(Beat * Beats)); }

    int32 At(float Beats) const { return FMath::RoundToInt(Beats * Beat); }
    void Put(int32 Where, float Is) { Mix[Where % Mix.Num()] += Is; }

    // A string, plucked: noise goes round in a loop as long as the note and loses its edge there.
    void Pluck(float When, int32 Key, float Loud, float Ring, float Soft = .5f)
    {
        const float Exact = Rate / Hertz(Key) - .5f;
        const int32 Long = int32(Exact);
        if (Long < 4 || Long >= 512) return;
        float Line[512];
        float Was = 0.f, Mean = 0.f;
        for (int32 I = 0; I < Long; ++I) { Was += (Dice.Noise() - Was) * (1.f - .8f * Soft); Line[I] = Was; Mean += Was / Long; }
        for (int32 I = 0; I < Long; ++I) Line[I] -= Mean;
        const float Tune = Exact - Long, Keep = FMath::Pow(.001f, 1.f / (FMath::Max(.05f, Ring) * Hertz(Key)));
        const int32 From = At(When), Num = int32(Rate * Ring * 1.2f);
        float Last = 0.f, Held = 0.f;
        for (int32 I = 0, K = 0; I < Num; ++I)
        {
            const float Now = Line[K], Mild = .5f * (Now + Last);
            Last = Now;
            const float Out = Mild + (Held - Mild) * Tune;                            // a little between two samples, or high notes are out of tune
            Held = Mild;
            Line[K] = Out * Keep;
            K = K + 1 == Long ? 0 : K + 1;
            Put(From + I, Loud * Now * FMath::Min(1.f, (Num - I) / 400.f));
        }
    }

    // A small electric piano, or with Bright up a bell.
    void Keys(float When, int32 Key, float Loud, float Beats, float Bright = 1.f)
    {
        const float F = Hertz(Key) / Rate, Fade = FMath::Exp(-1.f / (Rate * FMath::Lerp(1.4f, .5f, FMath::Clamp((Key - 48) / 40.f, 0.f, 1.f)))), Dull = FMath::Exp(-1.f / (Rate * .25f));
        const int32 From = At(When), Hold = At(Beats), Num = Hold + int32(.12f * Rate);
        float A = 0.f, B = 0.f, T = 0.f, Level = Loud, Edge = 1.6f * Bright, Tine = .35f * Bright;
        for (int32 I = 0; I < Num; ++I)
        {
            A = FMath::Frac(A + F);
            B = FMath::Frac(B + F * 1.001f);
            T = FMath::Frac(T + F * 14.f);
            const float Off = I < Hold ? 1.f : 1.f - float(I - Hold) / (Num - Hold);
            Put(From + I, Level * Off * FMath::Min(1.f, I / 60.f) * FMath::Sin(UE_TWO_PI * A + Edge * FMath::Sin(UE_TWO_PI * B) + (F * 14.f < .4f ? Tine * FMath::Sin(UE_TWO_PI * T) : 0.f)));
            Level *= Fade;
            Edge *= Dull;
            Tine *= Dull * Dull;
        }
    }

    // Saws a little out of tune with each other, behind a filter that opens and closes.
    void Saws(float When, int32 Key, float Loud, float Beats, float Hz, float HzTo, float Swell, int32 Voices = 3)
    {
        float Phase[3] = {.1f, .43f, .77f};
        const float F = Hertz(Key) / Rate;
        const int32 From = At(When), Hold = At(Beats), Rise = FMath::Max(40, int32(Swell * Rate)), Fall = int32(.08f * Rate) + Rise / 3, Num = Hold + Fall;
        float One = 0.f, Two = 0.f, Open = 0.f;
        for (int32 I = 0; I < Num; ++I)
        {
            float Is = 0.f;
            for (int32 V = 0; V < Voices; ++V) { Phase[V] = FMath::Frac(Phase[V] + F * (1.f + .006f * (V - .5f * (Voices - 1)))); Is += 2.f * Phase[V] - 1.f; }
            const float Cut = I % 32 == 0 ? Share(FMath::Lerp(Hz, HzTo, FMath::Min(1.f, float(I) / Hold))) : -1.f;
            if (Cut >= 0.f) Open = Cut;
            One += (Is / Voices - One) * Open;
            Two += (One - Two) * Open;
            Put(From + I, Loud * Two * FMath::Min(1.f, float(I) / Rise) * (I < Hold ? 1.f : 1.f - float(I - Hold) / Fall));
        }
    }

    void Bass(float When, int32 Key, float Loud, float Beats, float Edge = .25f)
    {
        const float F = Hertz(Key) / Rate, Fade = FMath::Exp(-1.f / (Rate * .55f));
        const int32 From = At(When), Hold = At(Beats), Num = Hold + int32(.03f * Rate);
        float P = 0.f, Level = Loud;
        for (int32 I = 0; I < Num; ++I)
        {
            P = FMath::Frac(P + F);
            const float S = FMath::Sin(UE_TWO_PI * P);
            Put(From + I, Level * FMath::Min(1.f, I / 90.f) * (I < Hold ? 1.f : 1.f - float(I - Hold) / (Num - Hold)) * (S + Edge * FMath::Sin(2.f * UE_TWO_PI * P) + .5f * Edge * S * S * S));
            Level *= Fade;
        }
    }

    // A skin or a piece of wood: a note that drops, and is gone.
    void Skin(float When, float Hz, float Drop, float Fade, float Loud)
    {
        const int32 From = At(When), Num = int32(Rate * Fade * 5.f);
        float P = 0.f;
        for (int32 I = 0; I < Num; ++I)
        {
            const float T = I / Rate;
            P = FMath::Frac(P + Hz * (1.f + Drop * FMath::Exp(-T / .018f)) / Rate);
            Put(From + I, Loud * FMath::Min(1.f, I / 12.f) * FMath::Exp(-T / Fade) * FMath::Sin(UE_TWO_PI * P));
        }
    }

    // A shaker, a cymbal, the wires of a snare: noise between two notes. Gate: it stops there, as a room that is shut.
    void Hiss(float When, float Low, float High, float Rise, float Fade, float Loud, float Gate = 0.f)
    {
        const int32 From = At(When), Num = int32(Rate * (Gate > 0.f ? Gate : Rise + Fade * 5.f));
        const float L = Share(Low), H = Share(High);
        float A = 0.f, B = 0.f;
        for (int32 I = 0; I < Num; ++I)
        {
            const float T = I / Rate, N = Dice.Noise();
            A += (N - A) * L;
            B += (N - A - B) * H;
            Put(From + I, Loud * B * (T < Rise ? T / Rise : FMath::Exp(-(T - Rise) / Fade)) * FMath::Min(1.f, (Num - I) / 60.f));
        }
    }

    // All that has been played so far comes back a few times. The piece is a ring, so the end is heard in the beginning.
    void Echo(float Beats, float Back, float Hz)
    {
        const int32 Num = Mix.Num(), Late = At(Beats);
        TArray<float> Dry = Mix, Wet = Mix;
        const float S = Share(Hz);
        float Again = Back;
        for (int32 Time = 1; Time <= 3; ++Time, Again *= Back)
        {
            float Is = 0.f;
            for (int32 I = Num - 200; I < Num; ++I) Is += (Wet[I] - Is) * S;
            for (int32 I = 0; I < Num; ++I) { Is += (Wet[I] - Is) * S; Wet[I] = Is; }
            for (int32 I = 0; I < Num; ++I) Mix[(I + Time * Late) % Num] += Again * Wet[I];
        }
    }

    void Finish(FPalmReel& Out, float Loud)
    {
        double Sum = 0.;
        for (const float Is : Mix) Sum += double(Is) * Is;
        const float Gain = Loud / FMath::Max(1.e-6f, float(FMath::Sqrt(Sum / FMath::Max(1, Mix.Num()))));
        Out.Pcm.SetNumUninitialized(Mix.Num());
        for (int32 I = 0; I < Mix.Num(); ++I)
        {
            const float Is = Gain * Mix[I];
            Out.Pcm[I] = int16(32000.f * Is / FMath::Sqrt(1.f + Is * Is));                // the peaks bend, they do not break
        }
    }

    // A melody of notes of the chord, made of one idea of two bars: said, said again over other chords, and answered. Only so it is remembered.
    template <typename FPlay>
    void Sing(TConstArrayView<FChord> Chords, float BarsEach, int32 FirstBar, int32 Bars, float Busy, FPlay&& Play)
    {
        struct FNote { float When; int32 Step; float Long; };
        FNote Idea[2][12];
        int32 Num[2] = {0, 0};
        for (int32 Which = 0; Which < 2; ++Which)
        {
            int32 Step = 2 + Dice.Pick(3);
            for (float When = Which ? .5f : 0.f; When < 7.f && Num[Which] < 12;)
            {
                const float Long = Dice.Often(.45f) ? .5f : Dice.Often(.6f) ? 1.f : 1.5f;
                if (Dice.Often(Busy)) Idea[Which][Num[Which]++] = {When, Step, Long};
                Step = FMath::Clamp(Step + Dice.Pick(3) - 1, 0, 6);
                When += Long;
            }
        }
        for (int32 Bar = 0; Bar < Bars; Bar += 2)
        {
            const int32 Which = Bar % 8 == 6 ? 1 : 0;
            for (int32 I = 0; I < Num[Which]; ++I)
            {
                const FNote& Note = Idea[Which][I];
                const float When = 4.f * (FirstBar + Bar) + Note.When;
                const FChord& Its = Chords[int32(When / (4.f * BarsEach) + .001f) % Chords.Num()];
                Play(When, Its.Keys[Note.Step % 4] + 12 * (1 + Note.Step / 4), Note.Long);
            }
        }
    }
};

// A guitar, a bass, a shaker and a rim, then a vibraphone over them.
void Cafe(FPalmReel& Out, int32 Bars)
{
    constexpr FChord Chords[] = {{38, {53, 57, 60, 64}}, {43, {53, 57, 59, 64}}, {36, {52, 55, 59, 62}}, {45, {55, 59, 61, 65}},
        {38, {53, 57, 60, 64}}, {43, {53, 57, 59, 64}}, {36, {52, 55, 59, 62}}, {36, {52, 57, 59, 62}}};
    FBand B(104.f, 4 * Bars, 11);
    constexpr float Hits[] = {0.f, 1.5f, 3.f, 4.5f, 6.f, 7.f};                             // two bars
    for (int32 Bar = 0; Bar < Bars; Bar += 2)
        for (const float Hit : Hits)
        {
            const FChord& C = Chords[(Bar + int32(Hit / 4.f)) % 8];
            for (int32 I = 0; I < 4; ++I) B.Pluck(4.f * Bar + Hit + .012f * I, C.Keys[I], .85f, 1.6f, .7f);
        }
    B.Sing(Chords, 1.f, 8, 8, .8f, [&B](float When, int32 Key, float Long) { B.Keys(When, Key, .15f, Long + .6f, .5f); });
    if (Bars > 16) B.Sing(Chords, 1.f, 24, 8, .8f, [&B](float When, int32 Key, float Long) { B.Keys(When, Key, .15f, Long + .6f, .5f); });
    B.Echo(.75f, .28f, 2500.f);
    for (int32 Bar = 0; Bar < Bars; ++Bar)
    {
        const FChord& C = Chords[Bar % 8];
        B.Bass(4.f * Bar, C.Root, .30f, 1.4f);
        B.Bass(4.f * Bar + 1.5f, C.Root + 7, .20f, .45f);
        B.Bass(4.f * Bar + 2.f, C.Root + 7, .28f, 1.4f);
        B.Bass(4.f * Bar + 3.5f, C.Root, .20f, .45f);
        if (Rests(Bar, Bars)) continue;
        for (int32 I = 0; I < 16; ++I) B.Hiss(4.f * Bar + .25f * I, 5000.f, 9500.f, .02f, .018f, I % 4 == 2 ? .30f : .15f);
        for (const float Hit : {0.f, 1.5f, 3.f}) if (Bar % 2 == 0) B.Skin(4.f * Bar + Hit, 1650.f, 0.f, .012f, .16f);
        for (const float Hit : {1.f, 2.5f}) if (Bar % 2) B.Skin(4.f * Bar + Hit, 1650.f, 0.f, .012f, .16f);
    }
    B.Finish(Out, .24f);
}

// Two drums, the two sticks, a bass that comes before the beat, and a piano that never stands still.
void Latin(FPalmReel& Out, int32 Bars)
{
    constexpr FChord Chords[] = {{36, {55, 60, 63, 67}}, {41, {57, 60, 65, 69}}, {43, {59, 62, 65, 67}}, {36, {55, 60, 63, 67}}};
    FBand B(98.f, 4 * Bars, 23);
    for (int32 Bar = 0; Bar < Bars; ++Bar)
    {
        const FChord& C = Chords[Bar % 4];
        const FChord& Next = Chords[(Bar + 1) % 4];
        const float T = 4.f * Bar;
        // Eight to the bar twice over: octaves against the beat, the middle notes between.
        constexpr int32 Steps[] = {0, 2, 1, 3, -1, 2, 1, 3, -1, 2, 0, 3, 1, 2, 1, 3};
        for (int32 I = 0; I < 16; ++I)
        {
            if (Steps[I] < 0 || (I % 4 == 0 && I)) continue;
            const float Loud = I % 4 == 3 ? .17f : .11f;
            B.Keys(T + .25f * I, C.Keys[Steps[I]] + 12, Loud, .3f, 1.3f);
            if (I % 4 == 3) B.Keys(T + .25f * I, C.Keys[Steps[I]], Loud, .3f, 1.3f);
        }
        B.Bass(T + .75f, C.Root + 7, .40f, .7f, .4f);
        B.Bass(T + 1.5f, C.Root + 12, .36f, .45f, .4f);
        B.Bass(T + 3.f, Next.Root, .42f, 1.2f, .4f);
        for (int32 I = 0; I < 8; ++I)
        {
            const bool bOpen = I == 3 || I == 7 || I == 6;
            B.Skin(T + .5f * I, bOpen ? (I == 6 ? 196.f : 245.f) : 330.f, .5f, bOpen ? .11f : .025f, bOpen ? .30f : .12f);
        }
        if (Rests(Bar, Bars)) continue;
        for (const float Hit : {0.f, .75f, 1.5f}) if (Bar % 2) B.Skin(T + 2.f * Hit, 2450.f, 0.f, .022f, .15f);
        for (const float Hit : {.5f, 1.f}) if (Bar % 2 == 0) B.Skin(T + 2.f * Hit, 2450.f, 0.f, .022f, .15f);
        for (int32 I = 0; I < 8; ++I) B.Hiss(T + .5f * I, 4200.f, 9000.f, I % 2 ? .01f : .05f, .03f, I % 2 ? .16f : .24f);
    }
    B.Sing(Chords, 1.f, 8, 8, .7f, [&B](float When, int32 Key, float Long) { B.Saws(When, Key, .16f, .8f * Long, 2600.f, 1500.f, .02f, 2); });
    if (Bars > 16) B.Sing(Chords, 1.f, 24, 8, .7f, [&B](float When, int32 Key, float Long) { B.Saws(When, Key, .16f, .8f * Long, 2600.f, 1500.f, .02f, 2); });
    B.Finish(Out, .24f);
}

// Machines: a wide chord, a bass in eighths, a snare in a room that is shut, small notes running up and down.
void Neon(FPalmReel& Out, int32 Bars)
{
    constexpr FChord Chords[] = {{41, {53, 56, 60, 63}}, {37, {53, 56, 61, 63}}, {44, {51, 56, 60, 63}}, {39, {51, 55, 58, 65}}};
    FBand B(108.f, 4 * Bars, 37);
    for (int32 Bar = 0; Bar < Bars; ++Bar)
        for (int32 I = 0; I < 16; ++I)
        {
            constexpr int32 Run[] = {0, 1, 2, 3, 2, 1, 2, 3};
            const int32 Step = Run[(I + Bar) % 8];
            B.Saws(4.f * Bar + .25f * I, Chords[(Bar / 2) % 4].Keys[Step] + 12, .085f, .16f, 1500.f + 900.f * FMath::Sin(UE_TWO_PI * (Bar * 16 + I) / 128.f), 600.f, .002f, 1);
        }
    B.Sing(Chords, 2.f, 8, 8, .7f, [&B](float When, int32 Key, float Long) { B.Saws(When, Key, .17f, .9f * Long, 2400.f, 1300.f, .015f, 2); });
    if (Bars > 16) B.Sing(Chords, 2.f, 24, 8, .7f, [&B](float When, int32 Key, float Long) { B.Saws(When, Key, .17f, .9f * Long, 2400.f, 1300.f, .015f, 2); });
    B.Echo(.75f, .42f, 3000.f);
    for (int32 Bar = 0; Bar < Bars; ++Bar)
    {
        const FChord& C = Chords[(Bar / 2) % 4];
        const float T = 4.f * Bar;
        if (Bar % 2 == 0) for (const int32 Key : C.Keys) B.Saws(T, Key, .13f, 7.8f, 700.f, 1600.f, .35f);
        for (int32 I = 0; I < 8; ++I) B.Saws(T + .5f * I, C.Root + (I % 4 == 3 ? 12 : 0), .42f, .4f, 900.f, 260.f, .003f, 2);
        if (Rests(Bar, Bars, 6)) continue;
        B.Skin(T, 52.f, 2.2f, .11f, .62f);
        B.Skin(T + 2.f, 52.f, 2.2f, .11f, .62f);
        if (Bar % 4 == 3) B.Skin(T + 3.5f, 52.f, 2.2f, .11f, .5f);
        for (const float Hit : {1.f, 3.f}) { B.Skin(T + Hit, 185.f, .7f, .05f, .30f); B.Hiss(T + Hit, 700.f, 6000.f, .001f, .30f, .42f, .19f); }
        for (int32 I = 0; I < 8; ++I) B.Hiss(T + .5f * I, 6500.f, 10000.f, .001f, .022f, I % 2 ? .24f : .14f);
    }
    B.Finish(Out, .25f);
}

// An electric piano by itself, late, in a room with a carpet.
void Lobby(FPalmReel& Out, int32 Bars)
{
    constexpr FChord Chords[] = {{39, {55, 58, 62, 65}}, {36, {55, 58, 62, 63}}, {44, {55, 60, 63, 67}}, {46, {56, 60, 63, 65}}};
    FBand B(74.f, 4 * Bars, 5);
    for (int32 Bar = 0; Bar < Bars; ++Bar)
    {
        const FChord& C = Chords[Bar % 4];
        const float T = 4.f * Bar;
        for (int32 I = 0; I < 4; ++I) B.Keys(T + .03f * I, C.Keys[I], .15f, 2.3f, .7f);
        for (int32 I = 1; I < 4; ++I) B.Keys(T + 2.5f + .02f * I, C.Keys[I], .10f, 1.3f, .6f);
    }
    B.Sing(Chords, 1.f, 0, 8, .6f, [&B](float When, int32 Key, float Long) { B.Keys(When, Key, .13f, Long + .5f, .9f); });
    if (Bars > 8) B.Sing(Chords, 1.f, 8, 8, .6f, [&B](float When, int32 Key, float Long) { B.Keys(When, Key, .13f, Long + .5f, .9f); });
    B.Echo(1.f, .30f, 1800.f);
    for (int32 Bar = 0; Bar < Bars; ++Bar)
    {
        const FChord& C = Chords[Bar % 4];
        const float T = 4.f * Bar;
        B.Bass(T, C.Root, .40f, 2.2f, .12f);
        B.Bass(T + 2.5f, C.Root + 7, .28f, 1.2f, .12f);
        for (const float Hit : {1.f, 3.f}) B.Hiss(T + Hit, 2500.f, 7000.f, .012f, .07f, .13f);       // brushes
        for (int32 I = 0; I < 8; ++I) B.Hiss(T + .5f * I + (I % 2 ? .08f : 0.f), 5500.f, 9500.f, .008f, .03f, .07f);
    }
    B.Finish(Out, .22f);
}

// Four to the bar.
void Club(FPalmReel& Out, int32 Bars)
{
    constexpr FChord Chords[] = {{33, {57, 60, 64, 67}}, {33, {57, 60, 64, 67}}, {41, {57, 60, 65, 67}}, {38, {57, 60, 62, 65}}};
    FBand B(122.f, 4 * Bars, 71);
    for (int32 Bar = 0; Bar < Bars; ++Bar)
    {
        const FChord& C = Chords[(Bar / 2) % 4];
        for (const float Hit : {.5f, 1.75f, 2.5f, 3.75f})
            for (const int32 Key : C.Keys) B.Saws(4.f * Bar + Hit, Key, .24f, .2f, 1300.f + 160.f * (Bar % 8), 500.f, .002f, 2);
    }
    B.Echo(.75f, .45f, 2600.f);
    for (int32 Bar = 0; Bar < Bars; ++Bar)
    {
        const FChord& C = Chords[(Bar / 2) % 4];
        const float T = 4.f * Bar;
        constexpr int32 Line[] = {-1, 0, 0, 12, -1, 0, 7, 0};
        for (int32 I = 0; I < 8; ++I) if (Line[I] >= 0) B.Bass(T + .5f * I, C.Root + Line[I], .46f, .36f, .5f);
        for (int32 I = 0; I < 4; ++I)
        {
            if (!Rests(Bar, Bars, 7)) B.Skin(T + I, 50.f, 2.6f, .12f, .85f);
            B.Hiss(T + I + .5f, 6000.f, 10500.f, .001f, .05f, .30f);
            if (I % 2) { B.Hiss(T + I, 1100.f, 5000.f, .001f, .06f, .36f); B.Hiss(T + I + .03f, 1100.f, 5000.f, .001f, .05f, .24f); }     // hands
        }
        for (int32 I = 0; I < 16; ++I) B.Hiss(T + .25f * I, 7500.f, 10500.f, .001f, .015f, I % 4 == 3 ? .14f : .07f);
    }
    B.Finish(Out, .26f);
}

// One man, six strings: a bass note with the thumb, the others with the fingers, and now and then a line on the high ones.
void Guitar(FPalmReel& Out, int32 Bars)
{
    constexpr FChord Chords[] = {{45, {57, 60, 64, 69}}, {43, {55, 59, 62, 67}}, {41, {57, 60, 65, 69}}, {40, {56, 59, 64, 68}},
        {45, {57, 60, 64, 69}}, {50, {57, 62, 65, 69}}, {40, {56, 59, 62, 68}}, {45, {57, 60, 64, 69}}};
    FBand B(88.f, 4 * Bars, 101);
    for (int32 Bar = 0; Bar < Bars; ++Bar)
    {
        const FChord& C = Chords[Bar % 8];
        const float T = 4.f * Bar;
        const auto Late = [&B] { return .02f * B.Dice.One(); };
        B.Pluck(T + Late(), C.Root, .60f, 3.5f, .6f);
        B.Pluck(T + 2.f + Late(), C.Root + (Bar % 2 ? 7 : 0), .50f, 3.f, .6f);
        constexpr int32 Fingers[] = {-1, 1, 2, 3, 2, 1, 3, 2};
        const bool bStrum = Bar % 8 == 7 || Bar % 8 == 3;
        for (int32 I = 1; I < 8; ++I)
        {
            if (bStrum && I >= 4) continue;
            B.Pluck(T + .5f * I + Late(), C.Keys[FMath::Max(0, Fingers[I])], .34f + .10f * B.Dice.One(), 2.6f, .35f);
        }
        if (bStrum)
            for (const float Hit : {2.f, 2.75f, 3.f, 3.5f})
                for (int32 I = 0; I < 4; ++I) B.Pluck(T + Hit + .014f * I, C.Keys[Hit == 2.75f ? 3 - I : I], .32f, 1.4f, .3f);
    }
    B.Sing(Chords, 1.f, 8, 8, .75f, [&B](float When, int32 Key, float Long) { B.Pluck(When, FMath::Min(Key, 88), .55f, 1.6f + Long, .2f); });
    if (Bars > 16) B.Sing(Chords, 1.f, 24, 8, .75f, [&B](float When, int32 Key, float Long) { B.Pluck(When, FMath::Min(Key, 88), .55f, 1.6f + Long, .2f); });
    B.Finish(Out, .22f);
}
}

const TCHAR* PalmTunes::Name(EPalmTune Tune)
{
    static const TCHAR* const Names[] = {TEXT("cafe"), TEXT("latin"), TEXT("neon"), TEXT("lobby"), TEXT("club"), TEXT("guitar")};
    static_assert(UE_ARRAY_COUNT(Names) == int32(EPalmTune::Num));
    return Names[FMath::Clamp(int32(Tune), 0, int32(EPalmTune::Num) - 1)];
}

void PalmTunes::Write(EPalmTune Tune, FPalmReel& Out, bool bLong)
{
    const int32 Bars = (Tune == EPalmTune::Lobby ? 8 : 16) * (bLong ? 2 : 1);
    switch (Tune)
    {
    case EPalmTune::Latin: Latin(Out, Bars); break;
    case EPalmTune::Neon: Neon(Out, Bars); break;
    case EPalmTune::Lobby: Lobby(Out, Bars); break;
    case EPalmTune::Club: Club(Out, Bars); break;
    case EPalmTune::Guitar: Guitar(Out, Bars); break;
    default: Cafe(Out, Bars); break;
    }
}
