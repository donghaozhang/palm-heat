#include "PalmWallPlan.h"

#include "Math/RandomStream.h"

namespace
{
struct FHand
{
    const FPalmWallStretch& On;
    FPalmWallPlan& Is;
    FRandomStream Rng;
    struct FDeck { TArray<int32> Cards; int32 At = 0; };
    FDeck Decks[int32(EPalmWall::Count)];
    int32 Murals = 0, Creatures = 0;        // large ones there are by now

    // ---- laying a piece on the wall

    struct FSheet { FVector2f Mid, Half; float C = 1.f, S = 0.f; FVector2f Uv0, Uv1; };

    static FSheet Sheet(EPalmWall Kind, int32 Index, const FVector2f& Mid, const FVector2f& Half, float Turn = 0.f, bool bFlip = false)
    {
        const FIntRect At = PalmWallArt::At(Kind, Index);
        FSheet Out;
        Out.Mid = Mid; Out.Half = Half; Out.C = FMath::Cos(Turn); Out.S = FMath::Sin(Turn);
        Out.Uv0 = FVector2f(float(At.Min.X), float(At.Min.Y)) / float(PalmWallArt::Side);
        Out.Uv1 = FVector2f(float(At.Max.X), float(At.Max.Y)) / float(PalmWallArt::Side);
        if (bFlip) { const float X = Out.Uv0.X; Out.Uv0.X = Out.Uv1.X; Out.Uv1.X = X; }
        return Out;
    }
    /** X and Y from 0 to 1 across and down the sheet. */
    static FVector3f At(const FSheet& Of, float X, float Y, float Out = 0.f)
    {
        const float R = (X * 2.f - 1.f) * Of.Half.X, U = (1.f - Y * 2.f) * Of.Half.Y;
        return FVector3f(Of.Mid.X + R * Of.C - U * Of.S, Of.Mid.Y + R * Of.S + U * Of.C, Out);
    }
    static FVector2f Uv(const FSheet& Of, float X, float Y) { return FVector2f(FMath::Lerp(Of.Uv0.X, Of.Uv1.X, X), FMath::Lerp(Of.Uv0.Y, Of.Uv1.Y, Y)); }
    static FPalmWallBox Around(const FSheet& Of)
    {
        const float R = FMath::Abs(Of.Half.X * Of.C) + FMath::Abs(Of.Half.Y * Of.S), U = FMath::Abs(Of.Half.X * Of.S) + FMath::Abs(Of.Half.Y * Of.C);
        return {Of.Mid.X - R, Of.Mid.Y - U, Of.Mid.X + R, Of.Mid.Y + U};
    }
    /** Corners as one sees them: top left, top right, bottom right, bottom left. */
    static void Quad(TArray<FPalmWallFace>& To, const FVector3f& A, const FVector3f& B, const FVector3f& C, const FVector3f& D, const FVector2f& Ua, const FVector2f& Ub, const FVector2f& Uc, const FVector2f& Ud)
    {
        To.Add({{A, B, C}, {Ua, Ub, Uc}});
        To.Add({{A, C, D}, {Ua, Uc, Ud}});
    }
    void Lay(const FSheet& Of, float Out = 0.f) { Quad(Is.Flat, At(Of, 0.f, 0.f, Out), At(Of, 1.f, 0.f, Out), At(Of, 1.f, 1.f, Out), At(Of, 0.f, 1.f, Out), Uv(Of, 0.f, 0.f), Uv(Of, 1.f, 0.f), Uv(Of, 1.f, 1.f), Uv(Of, 0.f, 1.f)); }

    bool Free(const FPalmWallBox& Box, float Off = 6.f) const
    {
        if (Box.R0 < 2.f || Box.R1 > On.Long - 2.f || Box.U0 < 0.f || Box.U1 > On.High - 2.f) return false;
        for (const FPalmWallBox& No : On.Not) if (Box.Meets(No, Off)) return false;
        return true;
    }
    int32 Deep(const FPalmWallBox& Box) const
    {
        int32 Many = 0;
        for (const FPalmWallBox& Each : Is.Sheets) Many += Each.Meets(Box, -4.f);
        return Many;
    }

    // ---- paper

    /** The next one from a shuffled deck: the same one does not come back for a long while. */
    int32 Next(EPalmWall Kind)
    {
        FDeck& Deck = Decks[int32(Kind)];
        if (Deck.At >= Deck.Cards.Num())
        {
            const int32 Last = Deck.Cards.Num() ? Deck.Cards.Last() : -1;
            Deck.Cards.Reset();
            for (int32 I = 0; I < PalmWallArt::Num(Kind); ++I) Deck.Cards.Add(I);
            for (int32 I = Deck.Cards.Num() - 1; I > 0; --I) { const int32 J = Rng.RandHelper(I + 1); const int32 K = Deck.Cards[I]; Deck.Cards[I] = Deck.Cards[J]; Deck.Cards[J] = K; }
            if (Deck.Cards.Num() > 1 && Deck.Cards[0] == Last) { Deck.Cards[0] = Deck.Cards.Last(); Deck.Cards.Last() = Last; }
            Deck.At = 0;
        }
        return Deck.Cards[Deck.At++];
    }

    /** Everybody remembers the large ones: they are dealt along the street and not on each wall anew, and the creatures come back looking the other way. */
    int32 Large(EPalmWall Kind, bool& bFlip) const
    {
        const int32 Many = PalmWallArt::Num(Kind), K = On.Big + (Kind == EPalmWall::Piece ? Murals : Creatures);
        const int32 Which = (K % Many + Many) % Many;
        bFlip = Kind == EPalmWall::Figure && ((K - Which) / Many & 1);
        return Which;
    }

    enum ERip { Whole, Below, Above, CornerLow, CornerHigh };

    /** Old: how long it has hung there, from 0 to 1. False when there is no room. */
    bool Bill(EPalmWall Kind, int32 Index, float R, float U, float Scale, float Turn, float Old, ERip Rip, bool bCurl)
    {
        const FVector2f Size = PalmWallArt::Size(Kind, Index) * Scale;
        const FSheet Of = Sheet(Kind, Index, FVector2f(R, U), Size * .5f, Turn);
        const FPalmWallBox Box = Around(Of);
        if (!Free(Box)) { ++Is.Left; return false; }
        if (Deep(Box) > 1) return false;

        // Between these two lines, from the left to the right, the paper is still there.
        constexpr int32 Many = 13;
        float X[Many], Top[Many], Low[Many];
        const float From = Rng.FRandRange(.34f, .66f), To = FMath::Clamp(From + Rng.FRandRange(-.24f, .24f), .22f, .78f), Wild = Rng.FRandRange(.03f, .075f);
        const bool bLeft = Rng.FRand() < .5f;
        const float Reach = Rng.FRandRange(.35f, .8f), Bite = Rng.FRandRange(.25f, .6f);
        for (int32 K = 0; K < Many; ++K)
        {
            X[K] = FMath::Clamp((K + (K > 0 && K < Many - 1 ? Rng.FRandRange(-.32f, .32f) : 0.f)) / (Many - 1), 0.f, 1.f);
            Top[K] = 0.f; Low[K] = 1.f;
            const float Jag = Rng.FRandRange(-1.f, 1.f) * Wild, Side = bLeft ? X[K] : 1.f - X[K];
            if (Rip == Below) Low[K] = FMath::Lerp(From, To, X[K]) + Jag;
            else if (Rip == Above) Top[K] = FMath::Lerp(From, To, X[K]) + Jag;
            else if (Rip == CornerLow && Side < Reach) Low[K] = FMath::Min(1.f, 1.f - Bite * (1.f - Side / Reach) + Jag);
            else if (Rip == CornerHigh && Side < Reach) Top[K] = FMath::Max(0.f, Bite * (1.f - Side / Reach) + Jag);
        }
        // A corner that has come off: it is cut from the sheet along a straight line and bent away from the wall.
        const float Curl = bCurl && Rip != Below && Rip != CornerLow ? Rng.FRandRange(.1f, .2f) : 0.f;
        const bool bCurlLeft = Rng.FRand() < .5f;

        // What its edge throws on the wall.
        if (Rip != Below && Rip != CornerLow && Curl == 0.f)
        {
            const FSheet Dark = Sheet(EPalmWall::Shade, 0, FVector2f(), FVector2f(1.f, 1.f));
            const float Deep = 1.8f / Size.Y;
            Quad(Is.Flat, At(Of, .01f, .996f), At(Of, .99f, .996f), At(Of, .99f, .996f + Deep), At(Of, .01f, .996f + Deep), Uv(Dark, 0.f, 0.f), Uv(Dark, 1.f, 0.f), Uv(Dark, 1.f, 1.f), Uv(Dark, 0.f, 1.f));
        }
        const auto Fill = [&](const FSheet& Skin, bool bWhole)
        {
            for (int32 K = 0; K + 1 < Many; ++K)
            {
                float L0 = Low[K], L1 = Low[K + 1];
                if (Curl > 0.f)
                {
                    const float Cy = Curl * Size.X / Size.Y;
                    const auto Cut = [&](float At0) { const float Side = bCurlLeft ? At0 : 1.f - At0; return Side < Curl ? 1.f - Cy * (1.f - Side / Curl) : 1.f; };
                    L0 = FMath::Min(L0, Cut(X[K])); L1 = FMath::Min(L1, Cut(X[K + 1]));
                }
                if (L0 - Top[K] < .004f && L1 - Top[K + 1] < .004f) continue;
                const auto Of2 = [&](float Px, float Py) { return bWhole ? Uv(Skin, Px, Py) : Uv(Skin, .04f + .92f * Px, .06f + .88f * Py); };
                Quad(Is.Flat, At(Of, X[K], Top[K]), At(Of, X[K + 1], Top[K + 1]), At(Of, X[K + 1], L1), At(Of, X[K], L0), Of2(X[K], Top[K]), Of2(X[K + 1], Top[K + 1]), Of2(X[K + 1], L1), Of2(X[K], L0));
            }
        };
        if (Rip == Whole && Curl == 0.f) Lay(Of); else Fill(Of, true);
        if (Old > .3f) Fill(Sheet(EPalmWall::Bleach, 0, FVector2f(), FVector2f(1.f, 1.f), 0.f, Rng.FRand() < .5f), false);
        if (Old > .65f) Fill(Sheet(EPalmWall::Grime, 0, FVector2f(), FVector2f(1.f, 1.f), 0.f, Rng.FRand() < .5f), false);
        if (Rip != Whole)
        {
            ++Is.Rips;
            const FSheet Rag = Sheet(EPalmWall::Rag, Next(EPalmWall::Rag), FVector2f(), FVector2f(1.f, 1.f));
            const bool bUnder = Rip == Below || Rip == CornerLow;
            float Along = Rng.FRand() * .4f;
            for (int32 K = 0; K + 1 < Many; ++K)
            {
                const float Y0 = bUnder ? Low[K] : Top[K], Y1 = bUnder ? Low[K + 1] : Top[K + 1];
                if (bUnder ? Y0 >= .999f && Y1 >= .999f : Y0 <= .001f && Y1 <= .001f) continue;
                const float Half = 3.4f / Size.Y * (bUnder ? 1.f : -1.f), Step = FMath::Sqrt(FMath::Square((X[K + 1] - X[K]) * Size.X) + FMath::Square((Y1 - Y0) * Size.Y)) / 160.f;
                const float A0 = FMath::Min(Along, 1.f), A1 = FMath::Min(Along + Step, 1.f);
                Along += Step;
                Quad(Is.Flat, At(Of, X[K], Y0 - Half), At(Of, X[K + 1], Y1 - Half), At(Of, X[K + 1], Y1 + Half), At(Of, X[K], Y0 + Half), Uv(Rag, A0, 0.f), Uv(Rag, A1, 0.f), Uv(Rag, A1, 1.f), Uv(Rag, A0, 1.f));
            }
        }
        if (Curl > 0.f) Bend(Of, Size, Curl, bCurlLeft);
        Is.Sheets.Add(Box);
        ++(Kind == EPalmWall::Flyer ? Is.Flyers : Is.Bills);
        return true;
    }
    /** The corner as a strip of paper that rolls up from the line where it still holds. */
    void Bend(const FSheet& Of, const FVector2f& Size, float Curl, bool bLeft)
    {
        ++Is.Corners;
        const FSheet Back = Sheet(EPalmWall::Blank, 0, FVector2f(), FVector2f(1.f, 1.f));
        const float Leg = Curl * Size.X, Deep = Leg * .7071f, Roll = Deep / Rng.FRandRange(1.f, 1.9f);
        constexpr int32 Steps = 6;
        // From the middle of the line towards the corner, in cm; the line is as long as twice that at its foot and nothing at the corner.
        const auto Point = [&](float K, float Side, float Off, FVector2f& Skin)
        {
            const float D = Deep * K, Half = Deep - D;
            const float X = Leg * .5f - D * .7071f + Side * Half * .7071f, Y = Leg * .5f - D * .7071f - Side * Half * .7071f;       // from the corner, along both of its edges
            const float T = D / Roll, In = Roll * FMath::Sin(T), Out = Roll * (1.f - FMath::Cos(T));
            const float Xb = X + (D - In) * .7071f, Yb = Y + (D - In) * .7071f;
            const auto Across = [&](float A) { return bLeft ? A / Size.X : 1.f - A / Size.X; };
            Skin = Uv(Of, Across(X), 1.f - Y / Size.Y);
            return At(Of, Across(Xb), 1.f - Yb / Size.Y, .45f + Out + Off);
        };
        for (int32 K = 0; K < Steps; ++K)
        {
            FVector2f Ua, Ub, Uc, Ud;
            const float S0 = bLeft ? -1.f : 1.f, K0 = float(K) / Steps, K1 = float(K + 1) / Steps;
            const FVector3f A = Point(K0, S0, 0.f, Ua), B = Point(K0, -S0, 0.f, Ub), C = Point(K1, -S0, 0.f, Uc), D = Point(K1, S0, 0.f, Ud);
            Quad(Is.Loose, A, B, C, D, Ua, Ub, Uc, Ud);
            FVector2f No;
            const FVector3f E = Point(K0, S0, -.12f, No), F = Point(K0, -S0, -.12f, No), G = Point(K1, -S0, -.12f, No), H = Point(K1, S0, -.12f, No);
            Quad(Is.Backs, F, E, H, G, Uv(Back, .1f, K0), Uv(Back, .9f, K0), Uv(Back, .9f, K1), Uv(Back, .1f, K1));
        }
    }

    // ---- paint, plaster, rain

    bool Paint(EPalmWall Kind, int32 Index, float R, float U, float Scale, float Turn = 0.f, bool bFlip = false)
    {
        const FSheet Of = Sheet(Kind, Index, FVector2f(R, U), PalmWallArt::Size(Kind, Index) * (Scale * .5f), Turn, bFlip);
        const FPalmWallBox Box = Around(Of);
        if (!Free(Box, 4.f)) { ++Is.Left; return false; }
        Lay(Of);
        Is.Paints.Add(Box);
        ++(Kind == EPalmWall::Tag ? Is.Tags : Kind == EPalmWall::Patch ? Is.Patches : Kind == EPalmWall::Ghost ? Is.Ghosts : Is.Pieces);
        return true;
    }
    void Drip(float R, float U, float Wide, float Long)
    {
        const FVector2f Half(Wide * .5f, FMath::Min(Long, U - 4.f) * .5f);
        if (Half.Y < 10.f) return;
        FPalmWallBox Box{R - Half.X, U - Half.Y * 2.f, R + Half.X, U};
        if (Box.R0 < 1.f || Box.R1 > On.Long - 1.f) return;
        // Down to the next thing under it, not over that.
        for (const FPalmWallBox& No : On.Not) if (No.R0 < Box.R1 && No.R1 > Box.R0 && No.U0 < U - 1.f) Box.U0 = FMath::Max(Box.U0, No.U1 + 1.f);
        const bool bOver = On.Floor > 0.f && U > On.Floor;
        if (bOver) Box.U0 = FMath::Max(Box.U0, On.Floor);
        if (Box.U1 - Box.U0 < 24.f) return;
        Lay(Sheet(EPalmWall::Drip, Next(EPalmWall::Drip), FVector2f(R, (Box.U0 + Box.U1) * .5f), FVector2f(Half.X, (Box.U1 - Box.U0) * .5f), 0.f, Rng.FRand() < .5f), bOver ? On.Over : 0.f);
        ++Is.Drips;
    }
    void Foot()
    {
        // Along the ground, but not over a door or a shop.
        TArray<FVector2f> Runs;
        Runs.Add(FVector2f(0.f, On.Long));
        for (const FPalmWallBox& No : On.Not)
        {
            if (No.U0 > 40.f) continue;
            for (int32 I = Runs.Num() - 1; I >= 0; --I)
            {
                const FVector2f Run = Runs[I];
                if (No.R1 <= Run.X || No.R0 >= Run.Y) continue;
                Runs.RemoveAt(I);
                if (No.R0 - Run.X > 8.f) Runs.Add(FVector2f(Run.X, No.R0));
                if (Run.Y - No.R1 > 8.f) Runs.Add(FVector2f(No.R1, Run.Y));
            }
        }
        for (const FVector2f& Run : Runs)
        {
            const float Tall = PalmWallArt::Size(EPalmWall::Foot, 0).Y;
            for (float R = Run.X; R < Run.Y - 1.f; )
            {
                const float Wide = PalmWallArt::Size(EPalmWall::Foot, 0).X, End = FMath::Min(Run.Y, R + Wide), Share = (End - R) / Wide, High = FMath::Min(Tall * (.7f + .6f * On.Dirt), On.High);
                const FSheet Of = Sheet(EPalmWall::Foot, Next(EPalmWall::Foot), FVector2f((R + End) * .5f, High * .5f), FVector2f((End - R) * .5f, High * .5f));
                const auto Strip = [&](float Y0, float Y1, float Out) { Quad(Is.Flat, At(Of, 0.f, Y0, Out), At(Of, 1.f, Y0, Out), At(Of, 1.f, Y1, Out), At(Of, 0.f, Y1, Out), Uv(Of, 0.f, Y0), Uv(Of, Share, Y0), Uv(Of, Share, Y1), Uv(Of, 0.f, Y1)); };
                // On its base, too, where it has one.
                const float Break = 1.f - FMath::Min(On.Step / High, 1.f);
                if (Break > 0.f) Strip(0.f, Break, 0.f);
                if (Break < 1.f) Strip(Break, 1.f, 3.7f);
                ++Is.Feet;
                R = End;
            }
        }
    }

    // ---- what stands together; each gives back how much of the wall it took

    float Row() const { return On.High < 215.f ? FMath::Min(95.f, On.High * .5f + 4.f) : 118.f; }
    float Tight() const { return FMath::Min(1.f, (On.High - 22.f) / 150.f); }      // on a low wall the sheets are smaller

    /** The same bills side by side, put up in one night. */
    float Campaign(float R, float Room)
    {
        // From a car one reads the fifth of them.
        const int32 A = Next(EPalmWall::Bill), B = Rng.FRand() < .6f ? A : Next(EPalmWall::Bill);
        const float Scale = Tight() * Rng.FRandRange(.94f, 1.03f), Wide = PalmWallArt::Size(EPalmWall::Bill, A).X * Scale, U = Row() + Rng.FRandRange(-3.f, 5.f);
        const int32 Many = FMath::Min(Rng.RandRange(4, 8), FMath::FloorToInt32((Room - 14.f) / (Wide + 2.5f)));
        const bool bHigh = On.High > 330.f && Rng.FRand() < .6f;
        const float Old = Rng.FRand();
        for (int32 Line = 0; Line < (bHigh ? 2 : 1); ++Line)
            for (int32 I = 0; I < Many; ++I)
            {
                const float X = R + Wide * .5f + 6.f + I * (Wide + Rng.FRandRange(.5f, 2.5f)), Y = U + Line * PalmWallArt::Size(EPalmWall::Bill, A).Y * Scale * 1.015f + Rng.FRandRange(-1.6f, 1.6f);
                const float Luck = Rng.FRand();
                if (Luck < .12f) { Paint(EPalmWall::Ghost, Next(EPalmWall::Ghost), X, Y, Scale, Rng.FRandRange(-.02f, .02f)); continue; }
                const ERip Rip = Luck < .22f ? Below : Luck < .3f ? CornerHigh : Luck < .42f ? CornerLow : Whole;
                if (Rip != Whole) Paint(EPalmWall::Ghost, Next(EPalmWall::Ghost), X, Y, Scale, Rng.FRandRange(-.02f, .02f));
                Bill(EPalmWall::Bill, I & 1 ? B : A, X, Y, Scale, Rng.FRandRange(-.018f, .018f), Old * Rng.FRandRange(.6f, 1.1f), Rip, Rng.FRand() < .34f);
            }
        return Many * (Wide + 1.5f) + 12.f;
    }
    /** Years of bills, one over the other: what is left of the oldest, then the old ones, then this week's, half of them ripped. */
    float Heap(float R)
    {
        const float Wide = Rng.FRandRange(260.f, 430.f), Scale = Tight(), W = PalmWallArt::Size(EPalmWall::Bill, 0).X * Scale, U = Row();
        const float Ends = R + Wide;
        for (float X = R + W * .5f; X < Ends - W * .4f; X += W * Rng.FRandRange(.8f, 1.05f)) Paint(EPalmWall::Ghost, Next(EPalmWall::Ghost), X, U + Rng.FRandRange(-9.f, 9.f), Scale * Rng.FRandRange(.95f, 1.06f), Rng.FRandRange(-.05f, .05f));
        for (float X = R + W * Rng.FRandRange(.55f, .7f); X < Ends - W * .5f; X += W * Rng.FRandRange(1.01f, 1.12f))
        {
            const float Luck = Rng.FRand();
            Bill(EPalmWall::Bill, Next(EPalmWall::Bill), X, U + Rng.FRandRange(-6.f, 6.f), Scale * Rng.FRandRange(.92f, 1.f), Rng.FRandRange(-.045f, .045f), Rng.FRandRange(.55f, 1.f), Luck < .35f ? Below : Luck < .5f ? Above : Luck < .75f ? CornerLow : Whole, false);
        }
        for (float X = R + W * Rng.FRandRange(.85f, 1.15f); X < Ends - W * .45f; X += W * Rng.FRandRange(1.25f, 1.9f))
        {
            const float Luck = Rng.FRand();
            Bill(EPalmWall::Bill, Next(EPalmWall::Bill), X, U + Rng.FRandRange(-5.f, 8.f), Scale * Rng.FRandRange(.86f, .97f), Rng.FRandRange(-.07f, .07f), Rng.FRandRange(0.f, .35f), Luck < .28f ? Below : Luck < .5f ? CornerHigh : Luck < .64f ? CornerLow : Whole, Rng.FRand() < .5f);
        }
        if (Rng.FRand() < .7f) Paint(EPalmWall::Tag, Next(EPalmWall::Tag), R + Wide * Rng.FRandRange(.25f, .75f), U + Rng.FRandRange(-30.f, 30.f), Rng.FRandRange(.8f, 1.15f), Rng.FRandRange(-.1f, .16f));
        return Wide;
    }
    /** A long name and those who wrote theirs beside it. */
    float Mural(float R)
    {
        bool bFlip = false;
        const int32 Which = Large(EPalmWall::Piece, bFlip);
        const float Scale = FMath::Min(1.12f, (On.High - 30.f) / PalmWallArt::Size(EPalmWall::Piece, Which).Y) * Rng.FRandRange(.94f, 1.f), Wide = PalmWallArt::Size(EPalmWall::Piece, Which).X * Scale;
        const float U = FMath::Min(On.High - PalmWallArt::Size(EPalmWall::Piece, Which).Y * Scale * .5f - 8.f, On.High < 215.f ? On.High * .5f + 8.f : 125.f);
        if (!Paint(EPalmWall::Piece, Which, R + Wide * .5f + 4.f, U, Scale, 0.f)) return 90.f;
        ++Murals;
        if (Rng.FRand() < .6f) Paint(EPalmWall::Tag, Next(EPalmWall::Tag), R + Wide + Rng.FRandRange(48.f, 70.f), Rng.FRandRange(60.f, FMath::Min(150.f, On.High - 32.f)), Rng.FRandRange(.6f, .9f), Rng.FRandRange(-.08f, .14f));
        // Somebody does not care for it.
        if (Rng.FRand() < .45f) Bill(EPalmWall::Flyer, Next(EPalmWall::Flyer), R + Wide * Rng.FRandRange(.1f, .9f), Rng.FRandRange(95.f, FMath::Min(150.f, On.High - 34.f)), 1.f, Rng.FRandRange(-.06f, .06f), .2f, Whole, false);
        return Wide + 45.f;
    }
    float Creature(float R)
    {
        bool bFlip = false;
        const int32 Which = Large(EPalmWall::Figure, bFlip);
        const float Scale = FMath::Min(1.25f, (On.High - 20.f) / PalmWallArt::Size(EPalmWall::Figure, Which).Y), Wide = PalmWallArt::Size(EPalmWall::Figure, Which).X * Scale;
        if (Paint(EPalmWall::Figure, Which, R + Wide * .5f + 4.f, 12.f + PalmWallArt::Size(EPalmWall::Figure, Which).Y * Scale * .5f, Scale, 0.f, bFlip)) ++Creatures;
        const bool bSigned = Rng.FRand() < .5f;
        if (bSigned) Paint(EPalmWall::Tag, Next(EPalmWall::Tag), R + Wide + Rng.FRandRange(50.f, 75.f), Rng.FRandRange(45.f, FMath::Min(150.f, On.High - 30.f)), Rng.FRandRange(.6f, 1.f), Rng.FRandRange(-.1f, .15f));
        return Wide + (bSigned ? 125.f : 30.f);
    }
    /** One bill or two, where a window leaves no room for more. */
    float Few(float R, float Room)
    {
        const float Scale = Tight() * Rng.FRandRange(.9f, 1.02f), Wide = PalmWallArt::Size(EPalmWall::Bill, 0).X * Scale + 3.f, U = Row() + Rng.FRandRange(-6.f, 9.f);
        const int32 Many = FMath::Min(Rng.RandRange(1, 3), FMath::FloorToInt32((Room - 16.f) / Wide));
        const float From = R + 8.f + (Room - 16.f - Many * Wide) * Rng.FRand();
        for (int32 I = 0; I < Many; ++I)
        {
            const float X = From + (I + .5f) * Wide, Y = U + Rng.FRandRange(-3.f, 3.f), Luck = Rng.FRand();
            if (Rng.FRand() < .7f) Paint(EPalmWall::Ghost, Next(EPalmWall::Ghost), X, Y, Scale, Rng.FRandRange(-.04f, .04f));
            Bill(EPalmWall::Bill, Next(EPalmWall::Bill), X, Y, Scale, Rng.FRandRange(-.04f, .04f), Rng.FRand(), Luck < .2f ? Below : Luck < .32f ? CornerHigh : Luck < .48f ? CornerLow : Whole, Rng.FRand() < .4f);
        }
        return Room;
    }
    /** Those who only write their name. */
    float Names(float R)
    {
        float X = R + 50.f;
        for (int32 K = Rng.RandRange(1, 3); K > 0; --K)
        {
            Paint(EPalmWall::Tag, Next(EPalmWall::Tag), X, Rng.FRandRange(62.f, FMath::Min(165.f, On.High - 34.f)), Rng.FRandRange(.7f, 1.25f), Rng.FRandRange(-.1f, .15f));
            X += Rng.FRandRange(70.f, 130.f);
        }
        return X - R;
    }
    /** A few sheets at the height of the eyes. */
    float Notes(float R)
    {
        float X = R + 24.f;
        for (int32 K = Rng.RandRange(1, 4); K > 0; --K)
        {
            const float U = FMath::Min(138.f, On.High - 42.f) + Rng.FRandRange(-14.f, 8.f), Turn = Rng.FRandRange(-.05f, .05f);
            const int32 Which = Next(EPalmWall::Flyer);
            if (Bill(EPalmWall::Flyer, Which, X, U, 1.f, Turn, Rng.FRand() * .6f, Rng.FRand() < .15f ? CornerLow : Whole, Rng.FRand() < .3f))
                for (const float Side : {-1.f, 1.f}) Lay(Sheet(EPalmWall::Tape, 0, FVector2f(X + Side * 15.f, U + 25.f + Side * 15.f * Turn), FVector2f(4.6f, 1.5f), Turn + Side * -.7f));
            X += Rng.FRandRange(42.f, 70.f);
        }
        if (Rng.FRand() < .5f) Paint(EPalmWall::Tag, Next(EPalmWall::Tag), X + 40.f, Rng.FRandRange(50.f, 90.f), Rng.FRandRange(.55f, .9f), Rng.FRandRange(-.1f, .1f));
        return X - R + 60.f;
    }
};
}

FPalmWallPlan FPalmWallPlan::Of(const FPalmWallStretch& On)
{
    FPalmWallPlan Is;
    if (On.Long < 60.f || On.High < 60.f) return Is;
    FHand H{On, Is, FRandomStream(On.Seed)};
    FRandomStream& Rng = H.Rng;

    // The oldest first: mended plaster and what somebody painted over.
    if (On.Dirt > 0.f)
        for (float R = Rng.FRandRange(60.f, 700.f); R < On.Long - 80.f; R += Rng.FRandRange(330.f, 1100.f) / FMath::Max(.3f, On.Dirt))
        {
            const float Luck = Rng.FRand();
            const int32 Which = Luck < .3f ? 0 : Luck < .52f ? 1 : Luck < .68f ? 2 : 3;
            const float Scale = Which == 2 ? Rng.FRandRange(.42f, .72f) : Rng.FRandRange(.6f, 1.15f), Tall = PalmWallArt::Size(EPalmWall::Patch, Which).Y * Scale;
            H.Paint(EPalmWall::Patch, Which, R, Rng.FRandRange(Tall * .5f + 2.f, FMath::Max(Tall * .5f + 3.f, FMath::Min(On.High, 260.f) - Tall * .5f - 4.f)), Scale, Rng.FRandRange(-.03f, .03f));
        }
    // Rain, from the edge of the wall and from every other sill.
    if (On.Dirt > 0.f && On.bEdge)
        for (float R = Rng.FRandRange(20.f, 160.f); R < On.Long; R += Rng.FRandRange(60.f, 340.f) / FMath::Max(.3f, On.Dirt)) H.Drip(R, On.High - .5f, Rng.FRandRange(34.f, 92.f), Rng.FRandRange(.35f, 1.f) * FMath::Min(On.High, 260.f));
    if (On.Dirt > 0.f)
        for (const FPalmWallBox& Sill : On.Sills)
            if (Rng.FRand() < .35f + .45f * On.Dirt)
            {
                const float Wide = Sill.R1 - Sill.R0, Long = Rng.FRandRange(70.f, 190.f);
                // Mostly from its two ends, where the water runs off.
                if (Wide < 110.f) H.Drip((Sill.R0 + Sill.R1) * .5f, Sill.U0, Wide * 1.12f, Long);
                else for (const float Side : {-1.f, 1.f}) if (Rng.FRand() < .8f) H.Drip((Sill.R0 + Sill.R1) * .5f + Side * (Wide * .5f - 18.f), Sill.U0, Rng.FRandRange(44.f, 74.f), Long * Rng.FRandRange(.6f, 1.2f));
            }

    // Then people, in heaps, with bare wall between.
    float R = Rng.FRandRange(10.f, 160.f);
    int32 Last = -1;
    enum { Rows, Heaps, Few, Notes, Long, Tall, Names, Sorts };
    while (R < On.Long - 70.f && (On.Bills > 0.f || On.Paint > 0.f))
    {
        // Past what is in the way.
        bool bBlocked = false;
        for (const FPalmWallBox& No : On.Not) if (No.U0 < 160.f && No.U1 > 40.f && R > No.R0 - 60.f && R < No.R1 + 7.f) { R = No.R1 + 8.f; bBlocked = true; }
        if (bBlocked) continue;
        float Room = On.Long - R;
        for (const FPalmWallBox& No : On.Not) if (No.U0 < 160.f && No.U1 > 40.f && No.R0 > R) Room = FMath::Min(Room, No.R0 - R);
        if (Room < 110.f) { R += FMath::Max(40.f, Room); continue; }
        float Odds[Sorts];
        Odds[Rows] = Room > 330.f ? On.Bills * .62f : 0.f;
        Odds[Heaps] = Room > 330.f ? On.Bills * .6f : 0.f;
        Odds[Few] = Room > 124.f && Room <= 330.f ? On.Bills * 1.1f : 0.f;
        Odds[Notes] = On.Bills * (Room > 330.f ? .4f : .7f);
        Odds[Long] = Room > 360.f && H.Murals < On.Bigs ? On.Paint * .85f : 0.f;
        Odds[Tall] = Room > 150.f && H.Creatures < On.Bigs ? On.Paint * .55f : 0.f;
        Odds[Names] = On.Paint * (Room > 330.f ? .3f : .8f);
        // Never the same twice running, if there is anything else.
        float All = 0.f;
        for (int32 I = 0; I < Sorts; ++I) if (I != Last) All += Odds[I];
        if (All > 0.f && Last >= 0) Odds[Last] = 0.f; else if (Last >= 0) All = Odds[Last];
        float Luck = Rng.FRand() * All;
        int32 What = 0;
        while (What + 1 < Sorts && (Odds[What] <= 0.f || Luck >= Odds[What])) Luck -= Odds[What++];
        const float Took = What == Rows ? H.Campaign(R, Room) : What == Heaps ? H.Heap(R) : What == Few ? H.Few(R, Room) : What == Notes ? H.Notes(R) : What == Long ? H.Mural(R) : What == Tall ? H.Creature(R) : H.Names(R);
        Last = What;
        // A pause, now and then a long one.
        const float Calm = 1.f / FMath::Clamp(FMath::Max(On.Bills, On.Paint), .15f, 1.5f);
        R += Took + Rng.FRandRange(6.f, 60.f) * Calm + (Rng.FRand() < .12f ? Rng.FRandRange(140.f, 340.f) * Calm : 0.f);
    }
    // The street's own mud comes last: it lies on everything.
    if (On.bFoot && On.Dirt > 0.f) H.Foot();
    return Is;
}

FIntVector FPalmWallPlan::Faults(const FPalmWallStretch& On) const
{
    FIntVector Bad(0, 0, 0);
    for (int32 I = 0; I < Sheets.Num(); ++I)
    {
        int32 Under = 0;
        for (int32 J = 0; J < I; ++J) Under += Sheets[J].Meets(Sheets[I], -4.f);
        Bad.X += Under > 1;
    }
    for (const TArray<FPalmWallBox>* const All : {&Sheets, &Paints})
        for (const FPalmWallBox& Each : *All)
        {
            for (const FPalmWallBox& No : On.Not) if (Each.Meets(No)) { ++Bad.Y; break; }
            Bad.Z += Each.R0 < 0.f || Each.R1 > On.Long || Each.U0 < -1.f || Each.U1 > On.High;
        }
    return Bad;
}
