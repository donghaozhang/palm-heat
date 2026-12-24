#include "PalmTone.h"
#include "AudioDevice.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "PalmTunes.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundGenerator.h"

namespace
{
// Everything below runs where the sound is mixed: no objects of the engine, no memory asked for, nothing written to the log.
struct FDice
{
    uint32 State = 0x9E3779B9u;
    float One() { State ^= State << 13; State ^= State >> 17; State ^= State << 5; return float(State >> 8) * (1.f / 16777216.f); }     // 0 to 1
    float Noise() { return One() * 2.f - 1.f; }
    float From(float Least, float Most) { return Least + (Most - Least) * One(); }
};

// Lets through what is below the note.
struct FLow
{
    float Is = 0.f;
    float Step(float In, float Share) { return Is += (In - Is) * Share; }
    static float Share(float Hz, float Rate) { return 1.f - FMath::Exp(-UE_TWO_PI * Hz / Rate); }
};

struct FRing
{
    float High = 0.f, Higher = .3f, Beat = 0.f;
    float Next(float Rate)
    {
        High = FMath::Frac(High + 3150.f / Rate);
        Higher = FMath::Frac(Higher + 4720.f / Rate);
        Beat = FMath::Frac(Beat + .7f / Rate);
        return (.7f + .2f * FMath::Sin(UE_TWO_PI * Beat)) * FMath::Sin(UE_TWO_PI * High) + .3f * FMath::Sin(UE_TWO_PI * Higher);
    }
};

struct FCricket
{
    float Note = 4300.f, Phase = 0.f, Gain = 1.f;
    int32 Pulses = 0;
    float Left = 0.f;                       // seconds of the pulse, of the gap after it, or until the next chirp
    bool bSings = false;
    static constexpr float Pulse = .016f, Gap = .013f;
    float Next(float Rate, FDice& Dice)
    {
        Left -= 1.f / Rate;
        if (Left <= 0.f)
        {
            if (bSings) { bSings = false; --Pulses; Left = Pulses > 0 ? Gap : Dice.From(.35f, .9f); if (Pulses <= 0) Gain = Dice.From(.5f, 1.f); }
            else { if (Pulses <= 0) Pulses = 3 + int32(Dice.One() * 1.99f); bSings = true; Left = Pulse; }
        }
        if (!bSings) return 0.f;
        Phase = FMath::Frac(Phase + Note / Rate);
        const float Bow = FMath::Sin(UE_PI * FMath::Clamp(Left / Pulse, 0.f, 1.f));
        return Gain * Bow * Bow * FMath::Sin(UE_TWO_PI * Phase);
    }
};

struct FRain
{
    struct FDrop { float Loud = 0.f, Fade = 0.f, Phase = 0.f, Note = 0.f, Rise = 0.f, Left = .5f; };
    FDrop Drops[36];
    int32 At = 0;
    FLow Floor[2], Roof[2], Deep[2], Tin;
    float Gust = 1.f, GustTo = 1.f;
    void Fill(float* Out, int32 Frames, int32 Channels, float Rate, float Hard, float Shade, FDice& Dice)
    {
        // Under a roof the hiss is far away and dull, and the drops that strike it are near, many and low.
        const float Cut = FLow::Share(FMath::Lerp(950.f, 400.f, Shade), Rate), Top = FLow::Share(FMath::Lerp(8500.f, 3200.f, Shade), Rate), Low = FLow::Share(260.f, Rate), Dull = FLow::Share(2200.f, Rate);
        const float Hiss = FMath::Lerp(.25f, .22f, Shade), Bass = FMath::Lerp(.35f, .4f, Shade), Splash = FMath::Lerp(.16f, .26f, Shade);
        const float Often = (60.f + 260.f * Hard) * FMath::Lerp(1.f, 2.6f, Shade) / Rate;
        if (Dice.One() < float(Frames) / (1.6f * Rate)) GustTo = Dice.From(.8f, 1.15f);
        const float GustStep = (GustTo - Gust) * FMath::Min(1.f, float(Frames) / (.9f * Rate)) / Frames;
        for (int32 I = 0; I < Frames; ++I)
        {
            Gust += GustStep;
            if (Dice.One() < Often)
            {
                FDrop& New = Drops[At = (At + 1) % UE_ARRAY_COUNT(Drops)];
                const float Size = Dice.One();
                New.Loud = Splash * (.15f + .85f * Size * Size * Size);
                New.Phase = 0.f;
                New.Note = FMath::Lerp(Dice.From(1500.f, 5200.f), Dice.From(320.f, 1500.f), Shade) / Rate;
                New.Rise = FMath::Lerp(1.f + 18.f / Rate, 1.f - 6.f / Rate, Shade);
                New.Fade = FMath::Exp(-1.f / (Rate * FMath::Lerp(Dice.From(.003f, .009f), Dice.From(.004f, .012f), Shade)));
                New.Left = Dice.From(.1f, .9f);
            }
            float Struck[2] = {0.f, 0.f};
            const float Rough = 2.4f * Tin.Step(Dice.Noise(), Dull);
            for (FDrop& D : Drops)
            {
                if (D.Loud < .0005f) continue;
                D.Phase = FMath::Frac(D.Phase + D.Note);
                D.Note *= D.Rise;
                const float Is = D.Loud * FMath::Lerp(FMath::Sin(UE_TWO_PI * D.Phase), Rough, .8f * Shade);     // on water a drop has a note, on tin hardly any
                D.Loud *= D.Fade;
                Struck[0] += Is * D.Left;
                Struck[1] += Is * (1.f - D.Left);
            }
            for (int32 C = 0; C < Channels; ++C)
            {
                const int32 Ear = C & 1;
                const float White = Dice.Noise(), Bright = White - Floor[Ear].Step(White, Cut);
                Out[I * Channels + C] = Gust * (Hiss * Roof[Ear].Step(Bright, Top) + Bass * Deep[Ear].Step(White, Low)) + Struck[Ear];
            }
        }
    }
};

// A piece of music through a small loudspeaker, from where the clock of the game says that it is by now.
struct FPlayer
{
    double At = 0.;
    float One = 0.f, Two = 0.f, Low = 0.f;
    float Next(const FPalmReel& Reel, float Step, float Cut, float Floor)
    {
        const int32 Num = Reel.Pcm.Num(), I = FMath::Min(int32(At), Num - 1), J = I + 1 < Num ? I + 1 : 0;
        const float Is = FMath::Lerp(float(Reel.Pcm[I]), float(Reel.Pcm[J]), float(At - I)) / 32768.f;
        At += Step;
        if (At >= Num) At -= Num;
        One += (Is - One) * Cut;
        Two += (One - Two) * Cut;
        Low += (Two - Low) * Floor;
        return Two - Low;
    }
};

struct FThunder
{
    float T = 100.f, Swell = 0.f, SwellTo = 0.f, Left = 0.f, Far = 0.f;
    FLow Deep[2], Body[2], Crack;
    void Strike(float InFar) { T = 0.f; Left = 0.f; Swell = 1.f; Far = InFar; }
    float Next(float Rate, FDice& Dice)
    {
        if (T > 14.f) return 0.f;
        T += 1.f / Rate;
        if ((Left -= 1.f / Rate) <= 0.f) { Left = Dice.From(.12f, .7f); SwellTo = Dice.From(.25f, 1.f); }
        Swell += (SwellTo - Swell) * 5.f / Rate;
        const float White = Dice.Noise();
        const float Low = Deep[1].Step(Deep[0].Step(White, FLow::Share(90.f, Rate)), FLow::Share(140.f, Rate));
        const float Middle = Body[1].Step(Body[0].Step(White, FLow::Share(FMath::Lerp(700.f, 260.f, Far), Rate)), FLow::Share(900.f, Rate));
        const float Rolls = FMath::Min(1.f, T / FMath::Lerp(.03f, .9f, Far)) * FMath::Exp(-T / FMath::Lerp(2.4f, 3.4f, Far)) * Swell;
        const float Tears = (1.f - Far) * FMath::Exp(-T / .16f) * (.4f + .6f * Dice.One());
        const float Is = Rolls * (9.f * Low + 1.6f * Middle) + Tears * (White - .6f * Crack.Step(White, FLow::Share(1200.f, Rate)));
        return Is / FMath::Sqrt(1.f + Is * Is) * FMath::Min(1.f, (14.f - T) * 2.f);
    }
};

struct FBoom
{
    float T = 100.f, Phase = 0.f, Far = 0.f;
    FLow Deep[2], Body;
    void Strike(float InFar) { T = 0.f; Phase = 0.f; Far = InFar; }
    float Next(float Rate, FDice& Dice)
    {
        if (T > 4.5f) return 0.f;
        T += 1.f / Rate;
        // A push that falls from a low note to one that is hardly a note, and the rubble of it rolling away.
        Phase = FMath::Frac(Phase + (36.f + 60.f * FMath::Exp(-T / .06f)) / Rate);
        const float Push = FMath::Sin(UE_TWO_PI * Phase) * FMath::Min(1.f, T / .004f) * FMath::Exp(-T / .26f);
        const float White = Dice.Noise();
        const float Low = Deep[1].Step(Deep[0].Step(White, FLow::Share(110.f, Rate)), FLow::Share(160.f, Rate));
        const float Middle = Body.Step(White, FLow::Share(FMath::Lerp(420.f, 150.f, Far), Rate));
        const float Rolls = FMath::Min(1.f, T / .02f) * FMath::Exp(-T / FMath::Lerp(.6f, 1.2f, Far));
        const float Is = 1.2f * (1.f - .5f * Far) * Push + Rolls * (5.f * Low + .8f * Middle);
        return Is / FMath::Sqrt(1.f + Is * Is) * FMath::Min(1.f, (4.5f - T) * 2.f);
    }
};

struct FAlarm
{
    float T = 0.f, One = 0.f, Two = 0.f, Gate = 0.f;
    FLow Horn;
    float Next(float Rate, float Shade)
    {
        // Another make of car has another horn: lower, and in more of a hurry.
        const float Note = 1.f - .21f * Shade;
        T = FMath::Frac(T + 1.f / (FMath::Lerp(.84f, .61f, Shade) * Rate));
        One = FMath::Frac(One + 415.f * Note / Rate);
        Two = FMath::Frac(Two + 523.f * Note / Rate);
        Gate += ((T < .5f ? 1.f : 0.f) - Gate) * FMath::Min(1.f, 250.f / Rate);
        return 1.6f * Gate * Horn.Step(One + Two - 1.f, FLow::Share(2600.f, Rate));
    }
};

class FPalmToneVoice final : public ISoundGenerator
{
public:
    FPalmToneVoice(EPalmTone InKind, TSharedPtr<FPalmToneDials, ESPMode::ThreadSafe> InDials, float InRate, int32 InChannels)
        : Kind(InKind), Dials(MoveTemp(InDials)), Rate(FMath::Max(8000.f, InRate)), Channels(FMath::Max(1, InChannels))
    {
        constexpr float Notes[] = {4100.f, 4620.f, 5180.f};
        for (int32 I = 0; I < 3; ++I) { Bugs[I].Note = Notes[I]; Bugs[I].Left = .15f + .3f * I; }
        if (Kind == EPalmTone::Music && Dials->Reel && Dials->Reel->Pcm.Num() > 1) Reel = Dials->Reel.Get();
        if (Reel) Player.At = FMath::Clamp(double(Dials->From.load(std::memory_order_relaxed)) * FPalmReel::Rate, 0., double(Reel->Pcm.Num() - 1));
        // Asked for just before the voice began: that one is meant, too.
        Struck = Dials->Strikes.load(std::memory_order_relaxed) - 1;
    }
    virtual int32 GetNumChannels() const override { return Channels; }
    virtual int32 OnGenerateAudio(float* Out, int32 NumSamples) override
    {
        const int32 Frames = NumSamples / Channels;
        const float To = Dials->Level.load(std::memory_order_relaxed), ShadeTo = Dials->Shade.load(std::memory_order_relaxed);
        if (Frames < 1 || (Level <= 0.f && To <= 0.f)) { FMemory::Memzero(Out, NumSamples * sizeof(float)); return NumSamples; }
        // The step within one block would be heard as a click: at most a twentieth of a second for the way.
        const float Way = FMath::Min(1.f, float(Frames) / (.05f * Rate)), Step = (To - Level) * Way / Frames;
        Shade += (ShadeTo - Shade) * FMath::Min(1.f, float(Frames) / (.25f * Rate));
        const float Cut = FLow::Share(9000.f * FMath::Pow(300.f / 9000.f, FMath::Clamp(Shade, 0.f, 1.f)), Rate), Floor = FLow::Share(FMath::Lerp(140.f, 30.f, FMath::Clamp(Shade, 0.f, 1.f)), Rate);
        if (const int32 Asked = Dials->Strikes.load(std::memory_order_relaxed); (Kind == EPalmTone::Thunder || Kind == EPalmTone::Boom) && Asked != Struck)
        {
            Struck = Asked;
            if (Kind == EPalmTone::Boom) Boom.Strike(FMath::Clamp(ShadeTo, 0.f, 1.f)); else Thunder.Strike(FMath::Clamp(ShadeTo, 0.f, 1.f));
        }
        if (Kind == EPalmTone::Rain) Rain.Fill(Out, Frames, Channels, Rate, FMath::Clamp(To * 2.f, 0.f, 1.f), FMath::Clamp(Shade, 0.f, 1.f), Dice);
        else for (int32 I = 0; I < Frames; ++I)
        {
            float Is = 0.f;
            if (Kind == EPalmTone::Ring) Is = Ring.Next(Rate);
            else if (Kind == EPalmTone::Music) { if (Reel) Is = Player.Next(*Reel, FPalmReel::Rate / Rate, Cut, Floor); }
            else if (Kind == EPalmTone::Thunder) Is = Thunder.Next(Rate, Dice);
            else if (Kind == EPalmTone::Alarm) Is = Alarm.Next(Rate, FMath::Clamp(ShadeTo, 0.f, 1.f));
            else if (Kind == EPalmTone::Boom) Is = Boom.Next(Rate, Dice);
            else for (FCricket& Bug : Bugs) Is += .3f * Bug.Next(Rate, Dice);
            for (int32 C = 0; C < Channels; ++C) Out[I * Channels + C] = Is;
        }
        for (int32 I = 0; I < Frames; ++I)
        {
            Level += Step;
            for (int32 C = 0; C < Channels; ++C) Out[I * Channels + C] = FMath::Clamp(Out[I * Channels + C] * Level, -1.f, 1.f);
        }
        if (To <= 0.f && Level < .0002f) Level = 0.f;
        return NumSamples;
    }

private:
    const EPalmTone Kind;
    const TSharedPtr<FPalmToneDials, ESPMode::ThreadSafe> Dials;
    const float Rate;
    const int32 Channels;
    const FPalmReel* Reel = nullptr;            // Dials holds it
    float Level = 0.f, Shade = 0.f;
    int32 Struck = 0;
    FDice Dice;
    FPlayer Player;
    FThunder Thunder;
    FBoom Boom;
    FAlarm Alarm;
    FRing Ring;
    FCricket Bugs[3];
    FRain Rain;
};
}

UPalmTone::UPalmTone(const FObjectInitializer& Initializer) : Super(Initializer)
{
    Dials = MakeShared<FPalmToneDials, ESPMode::ThreadSafe>();
    bAlwaysPlay = false;            // it takes no voice away from a shot
}

UPalmTone* UPalmTone::Make(USceneComponent* On, EPalmTone Kind, USoundAttenuation* Fall, USoundClass* Class)
{
    AActor* const Owner = On ? On->GetOwner() : nullptr;
    if (!Owner || !Owner->GetWorld() || !Owner->GetWorld()->GetAudioDeviceRaw()) return nullptr;
    UPalmTone* const Tone = NewObject<UPalmTone>(Owner, NAME_None, RF_Transient);
    Tone->Kind = Kind;
    Tone->AttenuationSettings = Fall;
    Tone->bAllowSpatialization = Fall != nullptr;
    Tone->SoundClass = Class;
    Tone->SetupAttachment(On);
    Tone->RegisterComponent();
    return Tone;
}

bool UPalmTone::Init(int32& SampleRate)
{
    NumChannels = Kind == EPalmTone::Rain ? 2 : 1;
    return true;
}

ISoundGeneratorPtr UPalmTone::CreateSoundGenerator(const FSoundGeneratorInitParams& Params)
{
    return MakeShared<FPalmToneVoice, ESPMode::ThreadSafe>(Kind, Dials, Params.SampleRate, NumChannels);
}

void UPalmTone::Set(float Level, float Shade)
{
    const UWorld* const World = GetWorld();
    if (!World || !Dials) return;
    const double Now = World->GetTimeSeconds();
    Dials->Level.store(FMath::Max(0.f, Level), std::memory_order_relaxed);
    Dials->Shade.store(Shade, std::memory_order_relaxed);
    if (Level > .0005f)
    {
        HeardAt = Now;
        // The engine may have taken the voice for something louder; ask again, but not in every frame.
        if (!IsPlaying() && (Now - TriedAt > 1.5 || Now < TriedAt))
        {
            TriedAt = Now;
            Stop();
            if (Dials->Reel) Dials->From.store(float(FMath::Fmod(Now, double(FMath::Max(.1f, Dials->Reel->Seconds())))), std::memory_order_relaxed);
            Start();
        }
    }
    else if (IsActive() && Now - HeardAt > 1.) { Stop(); TriedAt = -10.; }
}

bool UPalmTone::Load(const TSharedPtr<const FPalmReel, ESPMode::ThreadSafe>& Reel)
{
    if (Dials && Dials->Reel == Reel) return true;
    if (IsPlaying() || IsActive()) return false;
    // The voice before may still hold the old ones for a moment: this one gets its own.
    Dials = MakeShared<FPalmToneDials, ESPMode::ThreadSafe>();
    Dials->Reel = Reel;
    TriedAt = -10.;
    return true;
}

void UPalmTone::Strike()
{
    if (Dials) Dials->Strikes.fetch_add(1, std::memory_order_relaxed);
}
