#include "PalmTyreWater.h"

FPalmTyreWater::FBit* FPalmTyreWater::Free()
{
    if (Bits.Num() < Most) Bits.SetNum(Most);
    if (Alive + Fresh >= Limit) return nullptr;
    for (int32 Tries = 0; Tries < 24; ++Tries)
    {
        Next = (Next + 1) % Most;
        if (Bits[Next].Life > 0.f) continue;
        Bits[Next] = FBit();
        Bits[Next].Age = 0.f;
        Bits[Next].bNew = true;
        Bits[Next].Seed = Rng.FRand() * .98f;
        Bits[Next].Lamp = Lit * Rng.FRandRange(.5f, 1.f);
        ++Thrown; ++Fresh;
        return &Bits[Next];
    }
    return nullptr;
}

int32 FPalmTyreWater::Count(float Rate, float Dt)
{
    const float Is = FMath::Min(Rate * Dt, 12.f);
    return int32(Is) + (Rng.FRand() < Is - FMath::FloorToFloat(Is) ? 1 : 0);
}

void FPalmTyreWater::Throw(const FTyre& T, float Dt)
{
    const FVector Up = FVector::UpVector, Right = FVector::CrossProduct(Up, T.Ahead).GetSafeNormal();
    const float Speed = float(T.Moves.Size2D());
    Lit = T.Lamp; Limit = Most;
    const float Fast = FMath::Clamp((Speed - 220.f) / 1500.f, 0.f, 1.25f), Pool = FMath::SmoothStep(.62f, .92f, T.Pool), Much = T.Much;
    const auto Any = [this](float From, float To) { return Rng.FRandRange(From, To); };
    const FVector Back = T.At - T.Ahead * (FMath::Sign(FVector::DotProduct(T.Moves, T.Ahead)) * 20.);

    if (Speed > 220.f && T.Wet > .15f)
    {
        // What the tread lifts off a film of rain leaves it behind the wheel and stays behind the car.
        for (int32 I = Count(T.Wet * (7.f + 27.f * Fast) * Much, Dt); I > 0; --I)
            if (FBit* const B = Free())
            {
                B->At = Back + Right * Any(-.5f, .5f) * T.Wide + Up * Any(3.f, 14.f);
                B->V = T.Moves * Any(.22f, .5f) + Up * Speed * Any(.08f, .25f) + Right * Speed * Any(-.07f, .07f);
                B->Size = Any(15.f, 27.f); B->Grows = 1.1f; B->Life = Any(.26f, .46f); B->Thick = Any(.35f, .6f); B->Look = Torn; B->Floor = float(T.At.Z);
            }
        // The front wheels press it out, low and flat, all of it nearly the same way, so that it hangs together as one curtain: scattered, every bit would be a tuft of its own. What went in under the car would show through its doors.
        for (int32 I = T.bFront ? Count(T.Wet * (7.f + 62.f * Fast) * Much, Dt) : 0; I > 0; --I)
            if (FBit* const B = Free())
            {
                const float Way = T.Side, High = Rng.FRand();
                B->At = T.At + Right * Way * (T.Wide * .5f + Any(3.f, 12.f)) + T.Ahead * Any(-16.f, 10.f) + Up * Any(2.f, 5.f);
                B->V = T.Moves * Any(.5f, .6f) + Right * Way * Speed * FMath::Lerp(.46f, .34f, High) + Up * Speed * FMath::Lerp(.05f, .15f, High);
                B->Size = Any(25.f, 44.f); B->Grows = .9f; B->Life = Any(.2f, .34f); B->Thick = Any(.48f, .76f); B->Look = Rng.FRand() < .2f ? Sheet : Torn; B->Floor = float(T.At.Z);
            }
        // And a haze hangs in the air the car leaves behind, as long as the wheels turn. Many thin ones: of a few thick ones each would be a ball.
        for (int32 I = T.bFront ? 0 : Count(T.Wet * (2.f + 20.f * Fast) * FMath::Clamp(FMath::Abs(T.Rolls) / Speed, .1f, 1.3f) * Much, Dt); I > 0; --I)
            if (FBit* const B = Free())
            {
                B->At = Back + Right * Any(-.8f, .8f) * T.Wide + Up * Any(6.f, 20.f);
                B->V = T.Moves * Any(.2f, .44f) + Up * Any(12.f, 34.f + .035f * Speed) + Right * Speed * Any(-.03f, .05f) * T.Side;
                B->Size = Any(44.f, 70.f); B->Grows = 1.8f; B->Life = Any(.6f, 1.05f); B->Thick = Any(.13f, .24f) * FMath::Min(1.f, .3f + Fast); B->Look = Haze; B->Floor = float(T.At.Z);
            }
    }
    // Where a tyre has rolled, what it stirred up lies as foam until the water closes: two pale tracks behind the car. The front ones have their own only while the car goes aside or stands on its brakes.
    if (Speed > 260.f && T.Wet > .3f && Alive < Most * 3 / 5 && (!T.bFront || T.Loose > .35f || FMath::Abs(float(FVector::DotProduct(T.Moves, Right))) > .2f * Speed))
        for (int32 I = Count(Speed / 62.f * Much, Dt); I > 0; --I)
            if (FBit* const B = Free())
            {
                B->At = T.At - T.Moves * (Any(0.f, Dt) + 95.f / Speed) + Right * Any(-.1f, .1f) * T.Wide + Up * 2.;
                B->V = T.Moves;
                B->Size = T.Wide * Any(1.9f, 2.4f); B->Grows = .3f; B->Life = Any(1.2f, 2.6f); B->Thick = Any(.2f, .36f) * T.Wet * (.4f + .6f * FMath::Min(1.f, Fast)); B->Look = Foam; B->Floor = float(T.At.Z);
            }
    if (Pool > 0.f && Speed > 160.f)
    {
        // Through a pool it stands up beside the wheel like a wing: the faster, the higher. The rear wheels run in what the front ones have left.
        const float Share = T.bFront ? 1.f : .45f, Strong = FMath::Clamp(Speed / 1500.f, .2f, 1.25f);
        for (int32 I = Count(Pool * Share * (42.f + 100.f * Fast) * Much, Dt); I > 0; --I)
            if (FBit* const B = Free())
            {
                const float High = Rng.FRand();         // the lowest go out furthest, the highest stand steep
                B->At = T.At + Right * T.Side * (T.Wide * .5f + Any(3.f, 14.f)) + T.Ahead * Any(-18.f, 14.f) + Up * Any(1.f, 8.f);
                B->V = T.Moves * Any(.32f, .62f) + Right * T.Side * Speed * FMath::Lerp(.58f, .3f, High) * Any(.8f, 1.15f) + Up * Speed * FMath::Lerp(.08f, .33f, High) * Any(.8f, 1.12f);
                B->Size = Any(27.f, 50.f) * (.65f + .5f * Strong); B->Grows = 1.25f; B->Life = .15f + FMath::Min(float(B->V.Z), 800.f) * .00042f + Any(0.f, .1f);
                B->Thick = Any(.48f, .82f); B->Look = Rng.FRand() < .4f ? Sheet : Torn; B->Floor = float(T.At.Z); B->bLands = Rng.FRand() < .07f;
            }
        // The moment it runs in, the pool bursts ahead of it.
        for (int32 I = T.bHit ? int32((T.bFront ? 20.f : 9.f) * Strong * FMath::Max(.4f, Much)) : 0; I > 0; --I)
            if (FBit* const B = Free())
            {
                B->At = T.At + T.Ahead * Any(4.f, 26.f) + Right * T.Side * Any(-.2f, 1.f) * T.Wide + Up * Any(2.f, 8.f);
                B->V = T.Moves * Any(.5f, .95f) + Right * T.Side * Speed * Any(.08f, .46f) + Up * Speed * Any(.12f, .37f);
                B->Size = Any(30.f, 62.f) * (.6f + .5f * Strong); B->Grows = 1.5f; B->Life = .16f + FMath::Min(float(B->V.Z), 800.f) * .00042f + Any(0.f, .1f);
                B->Thick = Any(.45f, .8f); B->Look = Rng.FRand() < .55f ? Sheet : Torn; B->Floor = float(T.At.Z); B->bLands = Rng.FRand() < .1f;
            }
    }
    // A tyre that slides over water pushes a low wave along; one that spins throws it up behind.
    const float Slips = float((T.Moves - T.Ahead * T.Rolls).Size2D());
    if (T.Loose > .15f && T.Wet > .15f && Slips > 160.f)
    {
        const bool bSpins = FMath::Abs(T.Rolls) > FVector::DotProduct(T.Moves, T.Ahead) * FMath::Sign(T.Rolls) + 60.f && FMath::Abs(T.Rolls) > 120.f;
        const FVector Way = bSpins ? T.Ahead * -FMath::Sign(T.Rolls) : T.Moves.GetSafeNormal2D(), Across = FVector::CrossProduct(Up, Way);
        const float Hard = FMath::Min(1.f, Slips / 1100.f);
        for (int32 I = Count(T.Loose * T.Wet * (34.f + 76.f * Hard) * Much, Dt); I > 0; --I)
            if (FBit* const B = Free())
            {
                const float Left = Any(-1.f, 1.f);
                B->At = T.At + Way * Any(2.f, 22.f) + Across * Left * T.Wide * .7f + Up * Any(1.f, 6.f);
                B->V = (bSpins ? T.Moves * .5f + Way * Slips * Any(.12f, .4f) + Up * Slips * Any(.1f, .32f) : T.Moves * Any(.75f, 1.35f) + Up * Slips * Any(.05f, .27f)) + Across * Slips * Left * Any(.18f, .5f);         // it runs out ahead and to both sides: kept before the tyre it would heap up into one white lump
                B->Size = Any(22.f, 42.f); B->Grows = 1.1f; B->Life = Any(.24f, .42f); B->Thick = Any(.42f, .72f); B->Look = Rng.FRand() < .16f ? Sheet : Torn; B->Floor = float(T.At.Z);
            }
    }
}

void FPalmTyreWater::ThrowDeep(const FTyre& T, float Dt)
{
    const FPalmTyreDepth::FWater& Is = T.Does;
    const FVector Up = FVector::UpVector, Right = FVector::CrossProduct(Up, T.Ahead).GetSafeNormal(), Out = Right * T.Side;
    const float Speed = float(T.Moves.Size2D()), Much = T.Much, Fast = FMath::Clamp((Speed - 220.f) / 1500.f, 0.f, 1.25f);
    Lit = T.Lamp; Limit = T.bHis ? MostDeep : Theirs;
    const auto Any = [this](float From, float To) { return Rng.FRandRange(From, To); };
    const FVector Back = T.At - T.Ahead * 20.;

    // Mist: it leaves the tread low down, keeps to the outside of the wheel and trails along the flank of the tail. The faster, the longer it hangs and the higher it stands. Under the
    // car it stays low: higher up it would show through the doors. At sixty on a wet road it has to be seen from behind the car as well; what a faster tyre lifts is thick enough as it is.
    const float Low = T.bFront ? 0.f : 1.f - FMath::SmoothStep(.5f, 1.3f, Is.Mist);
    for (int32 I = Count(Is.Mist * (T.bFront ? 12.f : 38.f + 40.f * Low) * Much, Dt); I > 0; --I)
        if (FBit* const B = Free())
        {
            const float High = T.bFront ? 0.f : Is.High;
            B->At = Back - T.Ahead * Any(0.f, 26.f) + Out * Any(-.3f, .9f) * T.Wide + Up * Any(5.f, 13.f + 12.f * High);
            B->V = T.Moves * Any(.2f, .46f) + Up * (Any(8.f, 26.f) + Speed * Any(.01f, .055f) * High) + Out * Speed * Any(-.005f, .05f);
            B->Size = Any(26.f, 44.f) * (T.bFront ? .7f : 1.f + .35f * Is.Long) * (1.f + .5f * Low); B->Grows = T.bFront ? 1.2f : 1.7f + .9f * Is.Long;
            B->Life = Any(.55f, .85f) * (.75f + .85f * Is.Long) * (1.f + .2f * Low); B->Thick = Any(.13f, .24f) * (1.f + .35f * Low) * (.42f + .62f * FMath::Min(1.3f, Is.Mist)); B->Look = Haze; B->Floor = float(T.At.Z);
            B->Way = FVector3f(T.Moves.GetSafeNormal2D()); B->Trail = .55f + .75f * Is.Long; B->Stands = High;
        }
    // The coarse drops among it fall back behind the wheel.
    for (int32 I = Count(Is.Mist * (T.bFront ? 8.f : 18.f + 26.f * Low) * Much, Dt); I > 0; --I)
        if (FBit* const B = Free())
        {
            B->At = Back + Right * Any(-.5f, .5f) * T.Wide + Up * Any(3.f, 12.f);
            B->V = T.Moves * Any(.22f, .5f) + Up * Speed * Any(.06f, .2f) + Right * Speed * Any(-.05f, .05f);
            B->Size = Any(12.f, 21.f); B->Grows = 1.1f; B->Life = Any(.24f, .42f); B->Thick = Any(.28f, .5f); B->Look = Torn; B->Floor = float(T.At.Z);
        }
    // Shallow water goes out to the side in a lip that never leaves the road by much.
    for (int32 I = Count(Is.Lip * (T.bFront ? 46.f : 24.f) * Much, Dt); I > 0; --I)
        if (FBit* const B = Free())
        {
            const float High = Rng.FRand();
            B->At = T.At + Out * (T.Wide * .5f + Any(2.f, 9.f)) + T.Ahead * Any(-16.f, 8.f) + Up * Any(1.f, 4.f);
            B->V = T.Moves * Any(.48f, .62f) + Out * Speed * FMath::Lerp(.36f, .24f, High) + Up * (12.f + Speed * FMath::Lerp(.02f, .085f, High));
            B->Size = Any(17.f, 31.f) * (.75f + .35f * Fast); B->Grows = .8f; B->Life = Any(.16f, .28f); B->Thick = Any(.4f, .66f); B->Look = Rng.FRand() < .15f ? Sheet : Torn; B->Floor = float(T.At.Z);
        }
    // Only a pool stands up like a wing: the faster, the higher. The rear wheels run in what the front ones have left.
    const float Strong = FMath::Clamp(Speed / 1500.f, .2f, 1.25f);
    for (int32 I = Count(Is.Wing * (T.bFront ? 1.f : .45f) * (46.f + 96.f * Fast) * Much, Dt); I > 0; --I)
        if (FBit* const B = Free())
        {
            const float High = Rng.FRand();         // the lowest go out furthest, the highest stand steep
            B->At = T.At + Out * (T.Wide * .5f + Any(3.f, 14.f)) + T.Ahead * Any(-18.f, 14.f) + Up * Any(1.f, 8.f);
            B->V = T.Moves * Any(.32f, .62f) + Out * Speed * FMath::Lerp(.58f, .3f, High) * Any(.8f, 1.15f) + Up * Speed * FMath::Lerp(.08f, .33f, High) * Any(.8f, 1.12f);
            B->Size = Any(27.f, 50.f) * (.65f + .5f * Strong); B->Grows = 1.25f; B->Life = .15f + FMath::Min(float(B->V.Z), 800.f) * .00042f + Any(0.f, .1f);
            B->Thick = Any(.48f, .82f); B->Look = Rng.FRand() < .4f ? Sheet : Torn; B->Floor = float(T.At.Z); B->bLands = Rng.FRand() < .07f;
        }
    for (int32 I = T.bHit ? int32(FMath::Min(1.f, Is.Wing) * (T.bFront ? 20.f : 9.f) * Strong * FMath::Max(.4f, Much) + .5f) : 0; I > 0; --I)
        if (FBit* const B = Free())
        {
            B->At = T.At + T.Ahead * Any(4.f, 26.f) + Out * Any(-.2f, 1.f) * T.Wide + Up * Any(2.f, 8.f);
            B->V = T.Moves * Any(.5f, .95f) + Out * Speed * Any(.08f, .46f) + Up * Speed * Any(.12f, .37f);
            B->Size = Any(30.f, 62.f) * (.6f + .5f * Strong); B->Grows = 1.5f; B->Life = .16f + FMath::Min(float(B->V.Z), 800.f) * .00042f + Any(0.f, .1f);
            B->Thick = Any(.45f, .8f); B->Look = Rng.FRand() < .55f ? Sheet : Torn; B->Floor = float(T.At.Z); B->bLands = Rng.FRand() < .1f;
        }
    // One that is locked pushes a low wave along; one that spins throws it up behind.
    if (Is.Slush <= 0.f) return;
    const float Slips = float((T.Moves - T.Ahead * T.Rolls).Size2D());
    const bool bSpins = FMath::Abs(T.Rolls) > FVector::DotProduct(T.Moves, T.Ahead) * FMath::Sign(T.Rolls) + 60.f && FMath::Abs(T.Rolls) > 120.f;
    const FVector Way = bSpins ? T.Ahead * -FMath::Sign(T.Rolls) : T.Moves.GetSafeNormal2D(), Across = FVector::CrossProduct(Up, Way);
    for (int32 I = Count(Is.Slush * 104.f * Much, Dt); I > 0; --I)
        if (FBit* const B = Free())
        {
            const float Left = Any(-1.f, 1.f);
            B->At = T.At + Way * Any(2.f, 22.f) + Across * Left * T.Wide * .7f + Up * Any(1.f, 6.f);
            B->V = (bSpins ? T.Moves * .5f + Way * Slips * Any(.12f, .4f) + Up * Slips * Any(.1f, .32f) : T.Moves * Any(.75f, 1.35f) + Up * Slips * Any(.05f, .27f)) + Across * Slips * Left * Any(.18f, .5f);
            B->Size = Any(22.f, 42.f); B->Grows = 1.1f; B->Life = Any(.24f, .42f); B->Thick = Any(.42f, .72f); B->Look = Rng.FRand() < .16f ? Sheet : Torn; B->Floor = float(T.At.Z);
        }
}

void FPalmTyreWater::Fly(float Dt, float Wind)
{
    Alive = Fresh = 0;
    for (FBit& B : Bits)
    {
        if (B.Life <= 0.f) continue;
        B.Age += Dt / B.Life;
        if (B.Age >= 1.f) { B = FBit(); continue; }
        ++Alive;
        if (B.Look == Ring || B.Look == Foam) continue;
        const bool bHaze = B.Look == Haze;
        B.V -= B.V * FMath::Min(1.f, (bHaze ? 3.f : B.Look == Torn ? 2.6f : 1.6f) * Dt);         // water this fine is stopped by the air at once
        B.V.Z -= (bHaze ? 40. : 1500.) * Dt;           // heavier than it is: seen at this size it would seem to hang
        B.V.X += Wind * (bHaze ? 90. : 12.) * Dt;
        // What has only just left the tyre is seen first where it left it: a step along the road before that would bring it out in front of a fast wheel.
        B.At += B.bNew ? FVector(0., 0., B.V.Z * Dt) : B.V * Dt;
        B.bNew = false;
        if (bHaze) { B.At.Z = FMath::Max(B.At.Z, double(B.Floor) + 14.); continue; }
        if (B.At.Z > B.Floor + 2.f || B.V.Z > 0.) continue;
        if (!B.bLands) { B = FBit(); --Alive; continue; }
        const FVector At(B.At.X, B.At.Y, B.Floor + 1.6);
        const float Size = B.Size * .8f, Thick = B.Thick, Floor = B.Floor, Seed = B.Seed;
        B = FBit();
        B.At = At; B.Look = Ring; B.Age = 0.f; B.Life = .2f; B.Size = Size; B.Grows = .7f; B.Thick = Thick * .5f; B.Floor = Floor; B.Seed = Seed;
    }
}

namespace PalmTyreWaterPaint
{
float Hash(int32 X, int32 Y, uint32 Seed)
{
    uint32 H = uint32(X) * 374761393u + uint32(Y) * 668265263u + Seed * 2246822519u;
    H = (H ^ (H >> 13)) * 1274126177u;
    return float((H ^ (H >> 16)) & 0xffffff) / 16777215.f;
}

/** Soft hills, 0 to 1. */
float Hills(float X, float Y, uint32 Seed)
{
    float Sum = 0.f, Share = .5f;
    for (int32 I = 0; I < 4; ++I, X *= 2.03f, Y *= 2.03f, Share *= .5f)
    {
        const int32 Xi = FMath::FloorToInt32(X), Yi = FMath::FloorToInt32(Y);
        float Fx = X - Xi, Fy = Y - Yi;
        Fx = Fx * Fx * (3.f - 2.f * Fx); Fy = Fy * Fy * (3.f - 2.f * Fy);
        Sum += Share * FMath::Lerp(FMath::Lerp(Hash(Xi, Yi, Seed + I), Hash(Xi + 1, Yi, Seed + I), Fx), FMath::Lerp(Hash(Xi, Yi + 1, Seed + I), Hash(Xi + 1, Yi + 1, Seed + I), Fx), Fy);
    }
    return Sum / .9375f;
}
}

// Eight steps of a sheet of water that tears: first a skin with holes, then threads, then drops that fly apart. The second row begins torn. Then a crown seen from above, and a haze.
void FPalmTyreWater::Paint(int32 Cell, int32 Rows, TArray<FColor>& Out)
{
    using namespace PalmTyreWaterPaint;
    const int32 Size = Cell * 8;
    Out.Init(FColor(104, 104, 104, 0), Size * Cell * Rows);
    TArray<float> Thick, Shine;
    for (int32 Row = 0; Row < 4; ++Row)
        for (int32 Column = 0; Column < 8; ++Column)
        {
            const float T = Column / 7.f;
            FRandomStream Dice(911 + Row * 71);         // the same drops in all eight steps, each a little further
            Thick.Init(0.f, Cell * Cell); Shine.Init(0.f, Cell * Cell);
            const auto Dot = [&](float X, float Y, float R, float Much)
            {
                // One smaller than a dot of the picture covers less of it. They are longer than wide, along the way they fly.
                const float Px = X * Cell, Py = Y * Cell, Pr = FMath::Max(.7f, R * Cell), Long = Row < 2 ? 1.6f : 1.f, Less = FMath::Square(FMath::Min(1.f, R * Cell / .7f));
                for (int32 J = FMath::Max(1, int32(Py - 2.f * Pr)); J <= FMath::Min(Cell - 2, int32(Py + 2.f * Pr) + 1); ++J)
                    for (int32 I = FMath::Max(1, int32(Px - 2.f * Pr * Long)); I <= FMath::Min(Cell - 2, int32(Px + 2.f * Pr * Long) + 1); ++I)
                    {
                        const float D = FMath::Sqrt(FMath::Square((I + .5f - Px) / Long) + FMath::Square(J + .5f - Py)) / Pr;
                        const float Is = Much * Less * (1.f - FMath::SmoothStep(.55f, 1.5f, D));
                        float& To = Thick[J * Cell + I];
                        To = 1.f - (1.f - To) * (1.f - Is);
                        const float Glint = FMath::Sqrt(FMath::Square(I + .5f - Px + .35f * Pr) + FMath::Square(J + .5f - Py + .35f * Pr)) / Pr;
                        Shine[J * Cell + I] = FMath::Max(Shine[J * Cell + I], Much * (1.f - FMath::SmoothStep(.1f, .8f, Glint)));
                    }
            };
            if (Row < 2)
            {
                const float Tears = Row == 0 ? T : .45f + .55f * T;
                for (int32 J = 1; J < Cell - 1; ++J)
                    for (int32 I = 1; I < Cell - 1; ++I)
                    {
                        const float X = (I + .5f) / Cell - .5f, Y = (J + .5f) / Cell - .5f, R = FMath::Sqrt(X * X + Y * Y) * 2.f;
                        const float Open = 1.f + .35f * Tears, H = Hills(X / Open * 5.2f + 40.f * Row, Y / Open * 7.6f, 7u + Row);          // drawn out along X, the way it flies
                        const float Threads = 1.f - FMath::Abs(2.f * H - 1.f);         // ridges: the threads between the holes
                        const float Skin = FMath::Lerp(H + .25f, FMath::Pow(Threads, 3.f), FMath::SmoothStep(.1f, .55f, Tears));
                        const float Edge = 1.f - FMath::SmoothStep(.45f + .25f * Tears, .82f + .1f * Tears, R + .5f * (Hills(X * 5.f, Y * 5.f, 91u + Row) - .5f));
                        Thick[J * Cell + I] = (Row == 0 ? .62f : .5f) * (1.f - .6f * T * T) * Edge * FMath::SmoothStep(.42f + .3f * Tears, .78f + .2f * Tears, Skin);
                        Shine[J * Cell + I] = .5f * FMath::SmoothStep(.6f, .95f, H);
                    }
                // The drops hang in fingers, as water leaves in threads: spread evenly they would make a round cloud, and one sees that at once. Those that trail behind are longer.
                constexpr int32 Fingers = 15;
                float Points[Fingers], Long[Fingers];
                for (int32 I = 0; I < Fingers; ++I)
                {
                    Points[I] = UE_TWO_PI * (I + .95f * Dice.FRand()) / Fingers;
                    Long[I] = Dice.FRandRange(.09f, .30f) * (1.f - .32f * FMath::Cos(Points[I]));
                }
                for (int32 I = 0; I < 300; ++I)
                {
                    const int32 Of = FMath::Min(int32(Dice.FRand() * Fingers), Fingers - 1);
                    const float Out1 = FMath::Pow(Dice.FRand(), .7f), Turn = Points[Of] + (Dice.FRand() - .5f) * .5f * (1.25f - Out1), From = .015f + Long[Of] * Out1, Goes = Dice.FRandRange(.02f, .15f) * (.35f + .65f * Out1), Big = Dice.FRand();
                    const float Way = FMath::Min(.47f, From + Goes * Tears), R = FMath::Lerp(.0016f, .0064f, Big * Big * Big * Big) * (1.f - .3f * Tears);
                    Dot(.5f + FMath::Cos(Turn) * Way, .5f + FMath::Sin(Turn) * Way, R, FMath::SmoothStep(-.1f, .4f, Tears - .3f * Dice.FRand()));
                }
            }
            else if (Row == 2)
            {
                const float Wide = .14f + .28f * FMath::Sqrt(T);
                for (int32 J = 1; J < Cell - 1; ++J)
                    for (int32 I = 1; I < Cell - 1; ++I)
                    {
                        const float X = (I + .5f) / Cell - .5f, Y = (J + .5f) / Cell - .5f, R = FMath::Sqrt(X * X + Y * Y);
                        const float Off = FMath::Abs(R - Wide - .03f * (Hills(X * 9.f, Y * 9.f, 33u) - .5f)) / .032f;
                        Thick[J * Cell + I] = .75f * (1.f - T) * (1.f - FMath::SmoothStep(.2f, 1.f, Off));
                    }
                for (int32 I = 0; I < 34; ++I)
                {
                    const float Turn = UE_TWO_PI * Dice.FRand(), Goes = Dice.FRandRange(.1f, .44f);
                    Dot(.5f + FMath::Cos(Turn) * Goes * (.3f + .7f * T), .5f + FMath::Sin(Turn) * Goes * (.3f + .7f * T), Dice.FRandRange(.006f, .016f), 1.f - .8f * T);
                }
            }
            else
                for (int32 J = 1; J < Cell - 1; ++J)
                    for (int32 I = 1; I < Cell - 1; ++I)
                    {
                        const float X = (I + .5f) / Cell - .5f, Y = (J + .5f) / Cell - .5f, R = FMath::Sqrt(X * X + Y * Y) * 2.f;
                        const float H = Hills(X * 4.f + .5f * T, Y * 4.f - .4f * T, 57u), Edge = 1.f - FMath::SmoothStep(.25f, .95f, R + .45f * (H - .5f));
                        Thick[J * Cell + I] = .8f * Edge * FMath::Lerp(.55f, 1.f, H);
                        Shine[J * Cell + I] = .15f * H;
                    }
            for (int32 J = 0; J < Cell; ++J)
                for (int32 I = 0; I < Cell; ++I)
                {
                    const uint8 G = uint8(FMath::Clamp(104.f + 62.f * Shine[J * Cell + I], 0.f, 255.f));
                    Out[(Row * Cell + J) * Size + Column * Cell + I] = FColor(G, G, G, uint8(255.f * FMath::Clamp(Thick[J * Cell + I], 0.f, 1.f)));
                }
        }
}
