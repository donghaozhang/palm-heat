#pragma once

#include "PalmWallPlan.h"

#include "Math/RandomStream.h"

// What the years take off one painting on one wall: flakes, the joints between the blocks behind it, and the ridges of a shutter. All of it is cut out of the sheet
// itself, so that the wall that is really there is seen through it, in its own colour, by day and at night. Every place has a stream of its own: the same painting on
// two walls has come off in two ways. Nothing is laid before the wall and nothing reaches past the sheet, so there is nothing that could flicker or stand off.
struct FPalmWallWear
{
    struct FCorner { FVector2f P, Uv; };
    typedef TArray<FCorner, TInlineAllocator<12>> FPart;        // convex, its corners in one turn
    TArray<FPart> Parts;
    float Out = 0.f;
    int32 Holes = 0;

    /** Corners as one sees them: top left, top right, bottom right, bottom left. */
    FPalmWallWear(const FVector3f (&P)[4], const FVector2f (&Uv)[4])
    {
        FPart& Is = Parts.AddDefaulted_GetRef();
        for (int32 K = 0; K < 4; ++K) Is.Add({FVector2f(P[K].X, P[K].Y), Uv[K]});
        Out = P[0].Z;
    }

    /** What lies on the one side of the line from A to B, and what on the other. */
    static void Split(const FPart& From, const FVector2f& A, const FVector2f& B, FPart& Left, FPart& Right)
    {
        Left.Reset();
        Right.Reset();
        const FVector2f Way = B - A;
        const auto Off = [&](const FCorner& C) { return Way.X * (C.P.Y - A.Y) - Way.Y * (C.P.X - A.X); };
        for (int32 I = 0; I < From.Num(); ++I)
        {
            const FCorner& One = From[I];
            const FCorner& Two = From[(I + 1) % From.Num()];
            const float D1 = Off(One), D2 = Off(Two);
            if (D1 >= 0.f) Left.Add(One);
            if (D1 <= 0.f) Right.Add(One);
            if ((D1 > 0.f && D2 < 0.f) || (D1 < 0.f && D2 > 0.f))
            {
                const float T = D1 / (D1 - D2);
                const FCorner Mid{FMath::Lerp(One.P, Two.P, T), FMath::Lerp(One.Uv, Two.Uv, T)};
                Left.Add(Mid);
                Right.Add(Mid);
            }
        }
    }
    static float Area(TConstArrayView<FCorner> Of)
    {
        // From its first corner: a wall is long, and a flake far along it is small beside that.
        float Sum = 0.f;
        for (int32 I = 1; I + 1 < Of.Num(); ++I)
        {
            const FVector2f A = Of[I].P - Of[0].P, B = Of[I + 1].P - Of[0].P;
            Sum += A.X * B.Y - B.X * A.Y;
        }
        return Sum * .5f;
    }
    static FPalmWallBox Round(TConstArrayView<FCorner> Of)
    {
        FPalmWallBox Is{1.e6f, 1.e6f, -1.e6f, -1.e6f};
        for (const FCorner& C : Of) Is = {FMath::Min(Is.R0, C.P.X), FMath::Min(Is.U0, C.P.Y), FMath::Max(Is.R1, C.P.X), FMath::Max(Is.U1, C.P.Y)};
        return Is;
    }

    /** Takes a convex piece out. Its corners go round against the clock. */
    void Cut(TConstArrayView<FVector2f> Hole)
    {
        if (Hole.Num() < 3) return;
        FPalmWallBox Box{1.e6f, 1.e6f, -1.e6f, -1.e6f};
        for (const FVector2f& P : Hole) Box = {FMath::Min(Box.R0, P.X), FMath::Min(Box.U0, P.Y), FMath::Max(Box.R1, P.X), FMath::Max(Box.U1, P.Y)};
        TArray<FPart> New;
        FPart In, Rest, Off;
        bool bAny = false;
        for (int32 I = Parts.Num() - 1; I >= 0; --I)
        {
            if (!Round(Parts[I]).Meets(Box)) continue;
            In = Parts[I];
            const int32 First = New.Num();
            // Where one begins to cut makes a difference: the way that leaves the fewest corners is taken.
            int32 Begin = 0, Least = MAX_int32;
            for (int32 B = 0; B < Hole.Num() && Least > 0; ++B)
            {
                int32 Corners = 0;
                FPart Try = In;
                for (int32 K = 0; K < Hole.Num() && Try.Num() > 2 && Corners < Least; ++K)
                {
                    Split(Try, Hole[(B + K) % Hole.Num()], Hole[(B + K + 1) % Hole.Num()], Rest, Off);
                    if (Off.Num() > 2 && FMath::Abs(Area(Off)) > .12f) Corners += Off.Num() - 2;
                    Try = Rest;
                }
                if (Corners < Least) { Least = Corners; Begin = B; }
            }
            for (int32 K = 0; K < Hole.Num() && In.Num() > 2; ++K)
            {
                Split(In, Hole[(Begin + K) % Hole.Num()], Hole[(Begin + K + 1) % Hole.Num()], Rest, Off);
                // A splinter that no eye can see is not worth two triangles.
                if (Off.Num() > 2 && FMath::Abs(Area(Off)) > .12f) New.Add(Off);
                In = Rest;
            }
            if (In.Num() < 3 || FMath::Abs(Area(In)) < .001f) { New.SetNum(First); continue; }     // only their boxes met
            Parts.RemoveAtSwap(I);
            bAny = true;
        }
        Parts.Append(New);
        Holes += bAny ? 1 : 0;
    }

    /** Corners on an ellipse always make a convex piece, and one that no two walls share. */
    void Flake(const FRandomStream& Own, const FVector2f& At, float Rx, float Ry, float Turn)
    {
        const int32 Many = Rx < 1.6f ? 4 : Rx < 4.f ? 5 : Own.RandRange(6, 7);
        const float C = FMath::Cos(Turn), S = FMath::Sin(Turn), First = Own.FRandRange(0.f, UE_TWO_PI);
        TArray<FVector2f, TInlineAllocator<8>> Hole;
        for (int32 K = 0; K < Many; ++K)
        {
            const float T = First + (K + Own.FRandRange(-.36f, .36f)) * UE_TWO_PI / Many, X = FMath::Cos(T) * Rx, Y = FMath::Sin(T) * Ry;
            Hole.Add(At + FVector2f(X * C - Y * S, X * S + Y * C));
        }
        Cut(Hole);
    }
    /** Some that run into each other, and crumbs beside them. */
    void Patch(const FRandomStream& Own, const FVector2f& At, float Size)
    {
        const int32 Many = Size > 3.f ? Own.RandRange(4, 5) : Size > 1.6f ? Own.RandRange(2, 3) : 1;
        for (int32 K = 0; K < Many; ++K)
        {
            const float R = Size * (K ? Own.FRandRange(.3f, .75f) : .85f), T = Own.FRandRange(0.f, UE_TWO_PI), Far = K ? Size * Own.FRandRange(.7f, 1.1f) : 0.f;
            Flake(Own, At + FVector2f(FMath::Cos(T) * Far, FMath::Sin(T) * Far * .8f), R, R * Own.FRandRange(.5f, .9f), Own.FRandRange(-.7f, .7f));
        }
        for (int32 K = Own.RandRange(0, Size > 3.f ? 2 : 0); K > 0; --K)
        {
            const float T = Own.FRandRange(0.f, UE_TWO_PI), Far = Size * Own.FRandRange(1.3f, 2.3f) + 1.f, R = Own.FRandRange(.8f, 1.4f);
            Flake(Own, At + FVector2f(FMath::Cos(T) * Far, FMath::Sin(T) * Far), R, R * Own.FRandRange(.6f, 1.f), T);
        }
    }
    /** A line that begins and ends in a point. */
    void Slit(const FRandomStream& Own, const FVector2f& A, const FVector2f& B, float Wide)
    {
        // Four corners and not six: from the one point to the other it is widest a little off its middle. What is shorter than a hand is wide nobody sees from the road.
        const FVector2f Way = B - A;
        const float Long = Way.Size();
        if (Long < 8.f) return;
        const FVector2f Along = Way / Long, Aside = FVector2f(-Along.Y, Along.X) * (FMath::Max(1.f, Wide) * .62f);
        const FVector2f Hole[] = {A, A + Along * (Long * Own.FRandRange(.1f, .3f)) - Aside, B, B - Along * (Long * Own.FRandRange(.1f, .3f)) + Aside};
        Cut(Hole);
    }

    /** Little paint gets into the joints of the blocks, and there it lets go first. Across: a joint from left to right every so many cm down from Top, a block twice twenty wide. */
    void Joints(const FRandomStream& Own, const FPalmWallBox& Box, float Top, float Row, float Much, uint32 Seed)
    {
        const auto Is = [&](float R, float U) { return FPalmBrush::Noise(R * .017f, U * .024f, Seed) * .7f + FPalmBrush::Noise(R * .071f, U * .083f, Seed + 3u) * .3f < Much; };
        const int32 K0 = FMath::CeilToInt32((Top - Box.U1) / Row), K1 = FMath::FloorToInt32((Top - Box.U0) / Row);
        for (int32 K = K0; K <= K1; ++K)
        {
            const float U = Top - K * Row;
            if (U < Box.U1 - 1.f && U > Box.U0 + 1.f)
                for (float R = Box.R0 + Own.FRandRange(-20.f, 6.f); R < Box.R1; )
                {
                    const float Long = Own.FRandRange(14.f, 48.f), Mid = R + Long * .5f;
                    if (Is(Mid, U)) Slit(Own, FVector2f(FMath::Max(R, Box.R0 - 2.f), U + Own.FRandRange(-.2f, .2f)), FVector2f(FMath::Min(R + Long, Box.R1 + 2.f), U + Own.FRandRange(-.2f, .2f)), Own.FRandRange(1.f, 1.7f));
                    R += Long + Own.FRandRange(1.f, 13.f);
                }
        }
        // And the short ones, in the row under each of those.
        for (int32 K = K0 - 1; K <= K1; ++K)
        {
            const float High = Top - K * Row, First = (K & 1) ? 20.f : 0.f;
            for (float R = FMath::CeilToFloat((Box.R0 - First) / 40.f) * 40.f + First; R < Box.R1; R += 40.f)
            {
                if (R < Box.R0 + 1.f || !Is(R, High - Row * .5f)) continue;
                const float A = FMath::Min(High - Own.FRandRange(0.f, 5.f), Box.U1), B = FMath::Max(High - Row + Own.FRandRange(0.f, 5.f), Box.U0);
                if (A - B > 8.f) Slit(Own, FVector2f(R + Own.FRandRange(-.2f, .2f), B), FVector2f(R + Own.FRandRange(-.2f, .2f), A), Own.FRandRange(1.f, 1.5f));
            }
        }
    }
    /** Where the slats of a shutter stand out farthest they rub in their box twice a day. */
    void Ridges(const FRandomStream& Own, const FPalmWallBox& Box, TConstArrayView<FVector2f> Slats, float Much)
    {
        for (int32 K = 1; K + 1 < Slats.Num(); ++K)
        {
            const FVector2f& Is = Slats[K];
            if (Is.Y < Slats[K - 1].Y || Is.Y <= Slats[K + 1].Y || Is.X < Box.U0 + 1.f || Is.X > Box.U1 - 1.f) continue;
            for (float R = Box.R0 + Own.FRandRange(0.f, 60.f); R < Box.R1; )
            {
                const float Long = Own.FRandRange(12.f, 52.f);
                if (Own.FRand() < Much) Slit(Own, FVector2f(R, Is.X), FVector2f(FMath::Min(R + Long, Box.R1 + 2.f), Is.X), Own.FRandRange(1.f, 1.4f));
                R += Long + Own.FRandRange(20.f, 110.f);
            }
        }
    }

    /** What of it lies in the box goes there, and the rest stays. */
    bool Take(const FPalmWallBox& Box, TArray<FPalmWallFace>& To)
    {
        const FVector2f Round4[] = {{Box.R0, Box.U0}, {Box.R1, Box.U0}, {Box.R1, Box.U1}, {Box.R0, Box.U1}};
        FPalmWallWear In = *this;
        FPart Rest, Off;
        for (FPart& Each : In.Parts) for (int32 K = 0; K < 4 && Each.Num() > 2; ++K) { Split(Each, Round4[K], Round4[(K + 1) % 4], Rest, Off); Each = Rest; }
        const int32 First = To.Num();
        In.Give(To);
        Cut(Round4);
        return To.Num() > First;
    }

    void Give(TArray<FPalmWallFace>& To) const
    {
        const auto At = [this](const FCorner& C) { return FVector3f(C.P.X, C.P.Y, Out); };
        // As they were laid they go round with the clock; what a cut has left thinner than a float can tell is nothing.
        for (const FPart& Is : Parts)
            for (int32 I = 1; I + 1 < Is.Num(); ++I)
            {
                const FCorner Three[] = {Is[0], Is[I], Is[I + 1]};
                if (Area(Three) < -.002f) To.Add({{At(Three[0]), At(Three[1]), At(Three[2])}, {Three[0].Uv, Three[1].Uv, Three[2].Uv}});
            }
    }
};
