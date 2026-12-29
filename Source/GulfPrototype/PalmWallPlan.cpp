#include "PalmWallPlan.h"
#include "PalmWallWear.h"

#include "Math/RandomStream.h"
#include "Misc/ScopeExit.h"

namespace
{
/** Which kind of bill has its place where along a street, on either side of it: a row of places one step apart, one kind to each. A kind comes back after eleven to
    twenty-five metres and after no fixed way, seldom across the street from itself, and seldom beside the one it hung beside last time.
    It is drawn once, always alike, so walls that know nothing of each other go by the same row. */
struct FPalmBillRound
{
    static constexpr int32 Sorts = 18, Places = 16384, Soon = 12, Late = 26, Over = 6, Mates = 2, Again = 64;
    static constexpr float Step = 94.4f;
    uint8 Row[2][Places];

    FPalmBillRound()
    {
        const FRandomStream Rng(8117);
        int32 Last[2][Sorts], With[2][Sorts][Sorts];
        for (int32 Side = 0; Side < 2; ++Side)
            for (int32 I = 0; I < Sorts; ++I) { Last[Side][I] = -1 - (I * 7 + Side * 9) % Sorts; for (int32 J = 0; J < Sorts; ++J) With[Side][I][J] = -Again; }
        for (int32 At = 0; At < Places; ++At)
            for (int32 Side = 0; Side < 2; ++Side)
            {
                float Weight[Sorts], All = 0.f;
                for (int32 I = 0; I < Sorts; ++I)
                {
                    const int32 Ago = At - Last[Side][I];
                    // Any way between the two is as likely as any other.
                    float& Is = Weight[I] = Ago < Soon ? 1.e-6f * Ago : Ago >= Late ? 100.f * (Ago - Late + 1) : 1.f / (Late - Ago);
                    if (At - Last[1 - Side][I] < Over) Is *= .01f;
                    for (int32 Back = 1; Back <= Mates && Back <= At; ++Back) if (At - With[Side][Row[Side][At - Back]][I] < Again) Is *= .02f;
                    All += Is;
                }
                float Left = Rng.FRand() * All;
                int32 Now = 0;
                while (Now < Sorts - 1 && (Left -= Weight[Now]) >= 0.f) ++Now;
                for (int32 Back = 1; Back <= Mates && Back <= At; ++Back) { const int32 Mate = Row[Side][At - Back]; With[Side][Mate][Now] = With[Side][Now][Mate] = At; }
                Row[Side][At] = uint8(Now);
                Last[Side][Now] = At;
            }
    }
    /** How far it is along the street from there to the nearest place of each kind, in centimetres. */
    void Far(int32 Side, float Along, float (&Out)[Sorts]) const
    {
        for (float& Each : Out) Each = 1.e6f;
        const float There = Along / Step + Places / 2;        // the row begins anew eight kilometres out, where no street is
        for (int32 Off = -Late, Mid = FMath::RoundToInt32(There); Off <= Late; ++Off)
        {
            float& Is = Out[Row[Side][(Mid + Off) & (Places - 1)]];
            Is = FMath::Min(Is, FMath::Abs(There - Mid - Off) * Step);
        }
    }
};

struct FHand
{
    const FPalmWallStretch& On;
    FPalmWallPlan& Is;
    FRandomStream Rng;
    struct FDeck { TArray<int32> Cards; int32 At = 0; };
    FDeck Decks[int32(EPalmWall::Count)];
    struct FHungBill { FVector2f At; int32 Which; };
    TArray<FHungBill> Bills;                // with bMurals: which one hangs where
    float Pull = 0.f;                       // and how much it counts that a kind hangs at its place in the street
    int32 Twice = 0;                        // those that hang less than eight metres from their like
    int32 Murals = 0, Creatures = 0;        // large ones there are by now
    int32 Taken[2] = {-1, -1};              // with bMurals: the last share of the street that has its long one, and its tall one
    struct FOlder { FPalmWallBox Box; int32 First; FPalmWallWear Left; bool bOver = false; };
    TArray<FOlder> Older;                   // cracks and rain that were there before anybody painted, two triangles each; and what of them has not gone on through the paint

    // ---- laying a piece on the wall

    struct FSheet { FVector2f Mid, Half; float C = 1.f, S = 0.f; FVector2f Uv0, Uv1; };

    static FSheet Sheet(EPalmWall Kind, int32 Index, const FVector2f& Mid, const FVector2f& Half, float Turn = 0.f, bool bFlip = false)
    {
        const FIntRect At = PalmWallArt::At(Kind, Index);
        FSheet Out;
        Out.Mid = Mid; Out.Half = Half; Out.C = FMath::Cos(Turn); Out.S = FMath::Sin(Turn);
        Out.Uv0 = FVector2f(float(At.Min.X) / PalmWallArt::Side, float(At.Min.Y) / PalmWallArt::Tall);
        Out.Uv1 = FVector2f(float(At.Max.X) / PalmWallArt::Side, float(At.Max.Y) / PalmWallArt::Tall);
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
        for (const FPalmWallBox& Gap : On.Gaps) if (Box.Meets(Gap)) return false;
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
            if (On.bMurals && Deck.Cards.Num())
            {
                // Each half is shuffled by itself: none comes back before half of all the others have hung.
                // Of four there are too few for that, and they go round as they are.
                const int32 Many = Deck.Cards.Num(), Half = Many / 2;
                if (Many > 4) for (int32 I = Many - 1; I > 0; --I) Swap(Deck.Cards[I], Deck.Cards[I >= Half ? Half + Rng.RandHelper(I - Half + 1) : Rng.RandHelper(I + 1)]);
                Deck.At = 0;
                return Deck.Cards[Deck.At++];
            }
            const int32 Last = Deck.Cards.Num() ? Deck.Cards.Last() : -1;
            Deck.Cards.Reset();
            for (int32 I = 0; I < PalmWallArt::Num(Kind, On.bMurals); ++I) Deck.Cards.Add(I);
            for (int32 I = Deck.Cards.Num() - 1; I > 0; --I) { const int32 J = Rng.RandHelper(I + 1); const int32 K = Deck.Cards[I]; Deck.Cards[I] = Deck.Cards[J]; Deck.Cards[J] = K; }
            if (Deck.Cards.Num() > 1 && Deck.Cards[0] == Last) { Deck.Cards[0] = Deck.Cards.Last(); Deck.Cards.Last() = Last; }
            Deck.At = 0;
        }
        return Deck.Cards[Deck.At++];
    }

    /** Which bill hangs here. The next wall shuffles its own and knows nothing of this one, so with bMurals each kind has its own distance from both ends, odd ones
        far from where a wall begins and even ones far from where it ends, and the two make four metres: over a joint no two are the same, however short the wall.
        On the wall itself the same one stays four metres away for as long as there are others, and eight where that leaves a choice: then the one that hangs farthest.
        What the walls of a street do share is how far along it they are, and FPalmBillRound says which kind has its place there. */
    int32 NextBill(const FVector2f& At)
    {
        const int32 First = Next(EPalmWall::Bill);
        if (!On.bMurals) return First;
        constexpr float Near = 400.f, Close = 800.f, Seen = 1300.f;     // the last is what one sees at once from eight metres
        const int32 Sorts = FMath::Min(PalmWallArt::Num(EPalmWall::Bill, true), int32(FPalmBillRound::Sorts));
        constexpr float Joint = Near + 30.f, Off[] = {0.f, 0.f, 0.f, 0.f, 0.f, .3f, .45f, .6f, .75f};      // of the four metres, at the end where that kind may hang
        constexpr float Loose = 60.f, Half = 850.f;        // a metre more or less is as good
        static const FPalmBillRound Round;
        float Away[FPalmBillRound::Sorts];
        Round.Far(On.bOther ? 1 : 0, On.bOther ? -On.Along - At.X : On.Along + At.X, Away);     // the other side of the street has a round of its own
        int32 Best = First;
        float Least = 1.e6f;
        for (int32 J = 0; J < Sorts && Least > 0.f; ++J)
        {
            const int32 Which = (First + J) % Sorts;
            const float Its = Joint * Off[Which / 2 % UE_ARRAY_COUNT(Off)], Here = Which & 1 ? On.Long - At.X : At.X;
            // On a wall that goes on round a corner it is the straight way that counts, and there is not always one for that.
            const float There = On.Long - Here, Short = FMath::Max(Its - Here, Joint - Its - There), Corner = FMath::Sqrt(Joint * Joint - Its * Its) - There;
            float Cost = (Short > 0.f ? 100.f + Short * .6f : 0.f) + (Corner > 0.f ? 30.f + Corner : 0.f);
            // Few kinds may hang at the very end of a wall. A little farther in they are left alone, or none is left for it.
            if (Its <= 0.f && Here > 250.f && Here < Close) Cost += FMath::Max(2.f, Pull * .22f);
            Cost += Pull * FMath::Max(0.f, FMath::Min(Away[Which], Half) - Loose) / (Half - Loose);
            for (const FHungBill& Each : Bills)
                if (const float Far = FVector2f::Distance(Each.At, At); Each.Which == Which && Far < Seen)
                    Cost += Far < 175.f ? 2000.f : Far < Near ? 400.f + (Near - Far) * .01f : Far < Close ? 26.f + (Close - Far) * .002f : (Seen - Far) * .0004f;
            if (Cost < Least) { Least = Cost; Best = Which; }
        }
        Twice += Bills.ContainsByPredicate([&](const FHungBill& Each) { return Each.Which == Best && FVector2f::Distance(Each.At, At) < Close; });
        Bills.Add({At, Best});
        return Best;
    }

    /** Everybody remembers the large ones: they are dealt along the street and not on each wall anew, and the creatures come back looking the other way. */
    int32 Share(float R) const { return FMath::Clamp(FMath::FloorToInt32((On.Along + R) / On.Share) - FMath::CeilToInt32(On.Along / On.Share - .5f), 0, FMath::Max(0, On.Bigs - 1)); }
    static constexpr float HalfOf[2] = {165.f, 75.f};
    /** It goes by the place and not by how many there are: a wall that has fewer than it might would bring the round out of step. */
    bool HasTurn(int32 Tall, float R) const
    {
        if (!On.bMurals) return true;
        const int32 K = Share(R + HalfOf[Tall]);
        return K > Taken[Tall] && (!On.Turns.IsValidIndex(K) || (Tall ? On.Turns[K].Y : On.Turns[K].X) >= 0);
    }
    int32 Large(EPalmWall Kind, float R, bool& bFlip) const
    {
        const int32 Many = PalmWallArt::Num(Kind, On.bMurals), Tall = Kind == EPalmWall::Figure ? 1 : 0, Nth = On.bMurals ? Share(R + HalfOf[Tall]) : 0;
        const int32 K = On.bMurals ? FPalmWallPlan::Deal(On.Place, Nth, Many, On.bOther) : On.Big + (Tall ? Creatures : Murals), Count = (K % Many + Many) % Many;
        const int32 Which = On.bMurals && On.Turns.IsValidIndex(Nth) ? FMath::Clamp(Tall ? On.Turns[Nth].Y : On.Turns[Nth].X, 0, Many - 1) : Count;
        bFlip = (Kind == EPalmWall::Figure || (On.bMurals && PalmWallArt::CanTurn(Kind, Which))) && ((K - Count) / Many & 1);
        return Which;
    }

    enum ERip { Whole, Below, Above, CornerLow, CornerHigh };

    /** Nobody glues paper behind a pipe or a box: it goes on where the wall is free nearest to that, a little higher over a grille, or not at all. */
    bool Aside(float& R, float& U, const FVector2f& Half) const
    {
        const auto Box = [&Half](float X, float Y) { return FPalmWallBox{X - Half.X, Y - Half.Y, X + Half.X, Y + Half.Y}; };
        const auto Is0 = [&](float X, float Y) { return !On.Front.ContainsByPredicate([Its = Box(X, Y)](const FPalmWallBox& No) { return Its.Meets(No, 1.5f); }); };
        if (Is0(R, U)) return true;
        float Low = U - Half.Y;
        for (const FPalmWallBox& No : On.Front) if (No.U1 < 62.f && No.U1 + 2.f > Low && No.R0 < R + 300.f && No.R1 > R - 300.f) Low = No.U1 + 2.f;
        const float High = Low + Half.Y, Was = R;
        float Best = 300.f, To = U;
        const auto Try = [&](float X, float Y)
        {
            const float Far = FMath::Abs(X - Was) + (Y - U);
            if (Far >= Best || !Is0(X, Y) || !Free(Box(X, Y)) || (Far > Half.X * .6f && Deep(Box(X, Y)) > 0)) return;
            Best = Far;
            R = X;
            To = Y;
        };
        for (const float Y : {U, High})
        {
            if (Y - U > 26.f) break;
            Try(Was, Y);
            for (const FPalmWallBox& No : On.Front) { Try(No.R0 - Half.X - 2.f, Y); Try(No.R1 + Half.X + 2.f, Y); }
        }
        U = To;
        return Best < 300.f;
    }
    /** Old: how long it has hung there, from 0 to 1. False when there is no room. */
    bool Bill(EPalmWall Kind, int32 Index, float R, float U, float Scale, float Turn, float Old, ERip Rip, bool bCurl)
    {
        const FVector2f Size = PalmWallArt::Size(Kind, Index) * Scale;
        if (On.Front.Num() && !Aside(R, U, FVector2f(Size.X * .5f + Size.Y * .5f * FMath::Abs(Turn), Size.Y * .5f + Size.X * .5f * FMath::Abs(Turn)))) { ++Is.Left; return false; }
        const FSheet Of = Sheet(Kind, Index, FVector2f(R, U), Size * .5f, Turn);
        const FPalmWallBox Box = Around(Of);
        if (!Free(Box)) { ++Is.Left; return false; }
        // Old paper can overlap a painted edge, but leave the main subject legible.
        for (const FPalmWallBox& Art : Is.Large)
        {
            const float Margin = (Art.R1 - Art.R0) * .095f;
            if (Box.Meets(Art) && Box.R1 > Art.R0 + Margin && Box.R0 < Art.R1 - Margin) return false;
        }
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
        // A corner that has come off is drawn without a veil, and would stand out from a sheet that has one.
        const bool bPale = Old > .3f && Rng.FRand() < .5f, bSoot = Old > .65f && Rng.FRand() < .5f;
        if (Old > .3f && Curl == 0.f) Fill(Sheet(EPalmWall::Bleach, 0, FVector2f(), FVector2f(1.f, 1.f), 0.f, bPale), false);
        if (Old > .65f && Curl == 0.f) Fill(Sheet(EPalmWall::Grime, 0, FVector2f(), FVector2f(1.f, 1.f), 0.f, bSoot), false);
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

    FPalmWallWear Entire(const FSheet& Of) const { return FPalmWallWear({At(Of, 0.f, 0.f), At(Of, 1.f, 0.f), At(Of, 1.f, 1.f), At(Of, 0.f, 1.f)}, {Uv(Of, 0.f, 0.f), Uv(Of, 1.f, 0.f), Uv(Of, 1.f, 1.f), Uv(Of, 0.f, 1.f)}); }

    /** As Lay, but it has been there for years. From a stream of its own: whatever comes after it hangs where it always has. */
    void LayOld(const FSheet& Of, const FPalmWallBox& Box, EPalmWall Kind, int32 Index)
    {
        const uint32 Place = uint32(FMath::RoundToInt32((On.Along + Of.Mid.X) * .5f)) * 2654435761u ^ uint32(On.Seed) * 73856093u ^ uint32(Index * 8 + int32(Kind)) * 19349663u;
        const FRandomStream Own(int32(Place & 0x7fffffffu));
        const bool bLarge = Kind != EPalmWall::Tag, bFolds = On.Slats.Num() > 1;
        const float Old = Own.FRandRange(.25f, 1.f), W = Box.R1 - Box.R0, H = Box.U1 - Box.U0;
        FPalmWallWear Wear = Entire(Of);
        // On their sheet the letters begin beside a yellow handbill, and from afar its colour would run into them: what is empty there is left out.
        if (Kind == EPalmWall::Piece && Index == 0)
        {
            const float To = Box.R0 + W * .024f;
            const FVector2f Strip[] = {{Box.R0 - 1.f, Box.U0 - 1.f}, {To, Box.U0 - 1.f}, {To, Box.U1 + 1.f}, {Box.R0 - 1.f, Box.U1 + 1.f}};
            Wear.Cut(Strip);
        }
        // The blocks that show on the coat are the ones that show here: a row is twenty centimetres of its picture.
        if (On.Coat != FPalmWallStretch::Bare) Wear.Joints(Own, Box, On.High, 20.f * On.High / (PalmWallArt::Size(EPalmWall::Coat, 0).Y * Shown()), (bLarge ? .3f : .24f) + .2f * Old, Place >> 5);
        if (bFolds) Wear.Ridges(Own, Box, On.Slats, .07f + .1f * Old);
        if (bLarge)
        {
            // Most of it low down, where the wall is damp; and it goes on where it has begun.
            FVector2f Last(Box.R0 + W * Own.FRand(), Box.U0 + H * .2f);
            for (int32 Many = FMath::RoundToInt32(W * H / 10000.f * (1.f + 2.8f * Old) * (bFolds ? .3f : .8f)) + 1; Many > 0; --Many)
            {
                const float Luck = Own.FRand(), Side = Own.FRand();
                const FVector2f Spot = Luck < .38f ? Last + FVector2f(Own.FRandRange(-26.f, 26.f), Own.FRandRange(-13.f, 13.f)) : FVector2f(Box.R0 + W * Own.FRand(), Box.U0 + H * (Luck < .75f ? Side * Side * .5f : Side));
                const float Size = 1.1f + 8.5f * FMath::Pow(Own.FRand(), 3.2f) * (.5f + .5f * Old);
                Wear.Patch(Own, Spot, Size);
                Last = Spot;
            }
        }
        Is.Flakes += Wear.Holes;
        Wear.Give(Is.Flat);
        if (!bLarge) return;
        // The wall has gone on working and it has rained since: most of what was there before goes through the paint, and not one bit farther: there may be a poster beside it.
        for (int32 I = 0; I < Older.Num(); ++I)
        {
            FOlder& Each = Older[I];
            if (Each.Box.Meets(Box, -4.f) && Own.FRand() <= .7f) Each.bOver |= Each.Left.Take(Box, Is.Flat);
        }
    }
    /** What lies over the paint now does not lie under it as well. */
    void Settle()
    {
        TArray<FPalmWallFace> Rest;
        for (int32 I = Older.Num() - 1; I >= 0; --I)
        {
            if (!Older[I].bOver) continue;
            Rest.Reset();
            Older[I].Left.Give(Rest);
            Is.Flat.RemoveAt(Older[I].First, 2);
            Is.Flat.Insert(Rest, Older[I].First);
        }
        Older.Reset();
    }

    bool Paint(EPalmWall Kind, int32 Index, float R, float U, float Scale, float Turn = 0.f, bool bFlip = false)
    {
        const FSheet Of = Sheet(Kind, Index, FVector2f(R, U), PalmWallArt::Size(Kind, Index) * (Scale * .5f), Turn, bFlip);
        const FPalmWallBox Box = Around(Of);
        if (!Free(Box, 4.f)) { ++Is.Left; return false; }
        if (On.bMurals && (Kind == EPalmWall::Piece || Kind == EPalmWall::Figure || Kind == EPalmWall::Tag)) LayOld(Of, Box, Kind, Index); else Lay(Of);
        Is.Paints.Add(Box);
        if (Kind == EPalmWall::Piece || Kind == EPalmWall::Figure) Is.Large.Add(Box);
        ++(Kind == EPalmWall::Tag ? Is.Tags : Kind == EPalmWall::Patch || Kind == EPalmWall::Buff ? Is.Patches : Kind == EPalmWall::Ghost ? Is.Ghosts : Is.Pieces);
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
        const FSheet Of = Sheet(EPalmWall::Drip, Next(EPalmWall::Drip), FVector2f(R, (Box.U0 + Box.U1) * .5f), FVector2f(Half.X, (Box.U1 - Box.U0) * .5f), 0.f, Rng.FRand() < .5f);
        if (On.bMurals && !bOver) Older.Add({Box, Is.Flat.Num(), Entire(Of)});
        Lay(Of, bOver ? On.Over : 0.f);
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
        const FVector2f Size = PalmWallArt::Size(EPalmWall::Foot, 0);
        const float High = FMath::Min(Size.Y * (.7f + .6f * On.Dirt), On.High);
        for (const FVector2f& Run : Runs)
        {
            // Where it ends before the wall does, at a door, it sinks into the ground, and the last one sees of it is its faint upper rim.
            constexpr float Sinks = 80.f;
            const auto Up = [&](float R) { return High * FMath::Clamp(FMath::Min(Run.X > 0.f ? (R - Run.X) / Sinks : 1.f, Run.Y < On.Long ? (Run.Y - R) / Sinks : 1.f), .03f, 1.f); };
            for (float From = Run.X; From < Run.Y - 1.f; From += Size.X)
            {
                const float To = FMath::Min(Run.Y, From + Size.X);
                const FSheet Of = Sheet(EPalmWall::Foot, Next(EPalmWall::Foot), FVector2f((From + To) * .5f, High * .5f), FVector2f((To - From) * .5f, High * .5f));
                for (float R = From, End = To; R < To - .5f; R = End)
                {
                    End = To;
                    for (const float Cut : {Run.X + Sinks, Run.Y - Sinks}) if (Cut > R + .5f && Cut < End) End = Cut;
                    // On its base, too, where it has one.
                    const float Ha = Up(R), Hb = Up(End), Xa = (R - From) / Size.X, Xb = (End - From) / Size.X;
                    const auto Strip = [&](float La, float Lb, float Ua, float Ub, float Out)
                    {
                        if (Ua - La < .1f && Ub - Lb < .1f) return;
                        Quad(Is.Flat, FVector3f(R, Ua, Out), FVector3f(End, Ub, Out), FVector3f(End, Lb, Out), FVector3f(R, La, Out), Uv(Of, Xa, (Ha - Ua) / High), Uv(Of, Xb, (Hb - Ub) / High), Uv(Of, Xb, (Hb - Lb) / High), Uv(Of, Xa, (Ha - La) / High));
                    };
                    const float Ba = FMath::Min(On.Step, Ha), Bb = FMath::Min(On.Step, Hb);
                    Strip(Ba, Bb, Ha, Hb, 0.f);
                    Strip(0.f, 0.f, Ba, Bb, 3.7f);
                }
                ++Is.Feet;
            }
        }
    }

    // ---- the wall itself. These draw from a stream of their own: whatever hangs there hangs where it always has

    /** One coat, from groove to groove: where on its picture it begins, from 0 to 1. */
    struct FPlot { float From, To, At; int32 Which; bool bFlip; };
    static constexpr float Groove = 400.f;      // two of these are one picture

    /** Each neighbour keeps his piece of the wall as he likes, and some never have. */
    TArray<FPlot> Plots() const
    {
        static const uint8 Turn[] = {0, 1, 4, 2, 3, 0, 5, 4, 7, 0, 6, 3};
        constexpr int32 Sorts = UE_ARRAY_COUNT(Turn);
        TArray<FPlot> All;
        const int32 Many = FMath::Max(1, On.Bigs);
        float From = 0.f;
        for (int32 K = 0; K < Many; ++K)
        {
            const float To = K + 1 == Many ? On.Long : FMath::Min(On.Long, FMath::RoundToInt32(On.Long * (K + 1) / Many / Groove) * Groove);
            const int32 No = On.Big + K;
            if (To - From > 1.f) All.Add({From, To, No * 7 % 3 == 0 ? .5f : 0.f, On.Coat == FPalmWallStretch::Plots ? Turn[(No % Sorts + Sorts) % Sorts] : (No & 1) * 4, (No * 5 % 7 & 1) != 0});
            From = To;
        }
        return All;
    }
    /** How much of the picture's height a wall shows: of a low one only the lower part, or its blocks would be flat. Two rows of them are .16 of it. */
    float Shown() const { return 1.f - .16f * FMath::RoundToFloat((1.f - FMath::Min(1.f, On.High / 200.f)) / .16f); }

    void Coats()
    {
        const float Long = PalmWallArt::Size(EPalmWall::Coat, 0).X, Tall = Shown();
        for (const FPlot& Plot : Plots())
        {
            ++Is.Coats;
            const FSheet Of = Sheet(EPalmWall::Coat, Plot.Which, FVector2f(), FVector2f(1.f, 1.f), 0.f, Plot.bFlip);
            for (float R = Plot.From, T = Plot.At; R < Plot.To - .5f; )
            {
                // As far as the picture goes, and round the gaps.
                const float End = FMath::Min(Plot.To, R + (1.f - T) * Long);
                TArray<float> Cuts;
                Cuts.Add(R);
                Cuts.Add(End);
                for (const FPalmWallBox& Gap : On.Gaps) for (const float Cut : {Gap.R0, Gap.R1}) if (Cut > R + .5f && Cut < End - .5f) Cuts.Add(Cut);
                Cuts.Sort();
                for (int32 K = 0; K + 1 < Cuts.Num(); ++K)
                {
                    const float Ra = Cuts[K], Rb = Cuts[K + 1], Mid = (Ra + Rb) * .5f, Ta = T + (Ra - R) / Long, Tb = T + (Rb - R) / Long;
                    if (Rb - Ra < .01f) continue;
                    for (float Low = 0.f; Low < On.High - .5f; )
                    {
                        // From here up to the next gap, or over this one.
                        float Top = On.High;
                        bool bGap = false;
                        for (const FPalmWallBox& Gap : On.Gaps)
                        {
                            if (Mid < Gap.R0 || Mid > Gap.R1 || Gap.U1 <= Low + .01f) continue;
                            if (Gap.U0 <= Low + .01f) { Low = Gap.U1; bGap = true; break; }
                            Top = FMath::Min(Top, Gap.U0);
                        }
                        if (bGap) continue;
                        const float Va = 1.f - Tall * Top / On.High, Vb = 1.f - Tall * Low / On.High;
                        Quad(Is.Flat, FVector3f(Ra, Top, 0.f), FVector3f(Rb, Top, 0.f), FVector3f(Rb, Low, 0.f), FVector3f(Ra, Low, 0.f), Uv(Of, Ta, Va), Uv(Of, Tb, Va), Uv(Of, Tb, Vb), Uv(Of, Ta, Vb));
                        Low = Top;
                    }
                }
                T += (End - R) / Long;
                if (T >= .999f) T = 0.f;
                R = End;
            }
        }
    }
    void Cracks()
    {
        const FRandomStream Own(On.Seed ^ 0x2b7e1516);
        const FVector2f Size = PalmWallArt::Size(EPalmWall::Crack, 0);
        for (float R = Own.FRandRange(60.f, 700.f); R < On.Long - 120.f; R += Own.FRandRange(420.f, 1300.f) / On.Cracks)
        {
            const int32 Which = Own.RandHelper(PalmWallArt::Num(EPalmWall::Crack));
            const bool bFlip = Own.FRand() < .5f, bUp = Which == 2 && Own.FRand() < .55f;
            const float Scale = Own.FRandRange(.7f, 1.1f), At = Own.FRand();
            FSheet Of;
            if (Which == 0)
            {
                // Down the joints of the blocks, which are drawn on the coat: a row is twenty centimetres of its two and a half metres, a block twice as long.
                if (On.Coat == FPalmWallStretch::Bare) continue;
                const float Tall = PalmWallArt::Size(EPalmWall::Coat, 0).Y * Shown(), Fit = On.High / Tall;
                const int32 Line = 1 + FMath::RoundToInt32(At * 5.f);
                const float Left = FMath::RoundToInt32(R / 40.f) * 40.f + (Line & 1 ? 0.f : 20.f) - 6.f, Top = On.High - (Line * 20.f - 6.f) * Fit;
                Of = Sheet(EPalmWall::Crack, 0, FVector2f(Left + Size.X * .5f, Top - Size.Y * .5f * Fit), FVector2f(Size.X * .5f, Size.Y * .5f * Fit));
            }
            else
            {
                const FVector2f Half = Size * (bUp ? FMath::Min(Scale, (On.High - 8.f) / Size.X) : Scale) * .5f;
                const float Up = bUp ? Half.X : Half.Y;
                Of = Sheet(EPalmWall::Crack, Which, FVector2f(R + (bUp ? Half.Y : Half.X), FMath::Lerp(Up + 3.f, FMath::Max(Up + 3.f, On.High - Up - 3.f), At)), Half, bUp ? (bFlip ? -1.5708f : 1.5708f) : 0.f, bFlip);
            }
            if (!Free(Around(Of), 0.f)) continue;
            if (On.bMurals) Older.Add({Around(Of), Is.Flat.Num(), Entire(Of)});
            Lay(Of);
            ++Is.Cracks;
        }
    }

    /** Where it leans back to its ridge the rain leaves what it does not wash off: black up there, and in tongues down towards the edge. */
    void Crown()
    {
        if (On.Crown.Num() < 2) return;
        // It is the dirt of its foot, upside down and not so deep.
        constexpr float Deep = 78.f;
        const FVector2f Size = PalmWallArt::Size(EPalmWall::Foot, 0);
        const FRandomStream Own(On.Seed ^ 0x2f6e2b1);
        TArray<float> Down;
        Down.Init(0.f, On.Crown.Num());
        for (int32 I = On.Crown.Num() - 2; I >= 0; --I) Down[I] = Down[I + 1] + FVector2f::Distance(On.Crown[I], On.Crown[I + 1]);
        for (const FVector3f& Cap : On.Caps)
            for (float From = Cap.X; From < Cap.Y - 1.f; From += Size.X)
            {
                const float To = FMath::Min(Cap.Y, From + Size.X), Share = (To - From) / Size.X;
                const FSheet Of = Sheet(EPalmWall::Foot, Own.RandHelper(PalmWallArt::Num(EPalmWall::Foot)), FVector2f(), FVector2f(1.f, 1.f));
                for (int32 I = 0; I + 1 < On.Crown.Num(); ++I)
                {
                    const FVector2f A = On.Crown[I + 1], B = On.Crown[I];
                    const float Va = FMath::Max(0.f, 1.f - Down[I + 1] / Deep), Vb = FMath::Max(0.f, 1.f - Down[I] / Deep);
                    Quad(Is.Flat, FVector3f(From, Cap.Z + A.X, A.Y), FVector3f(To, Cap.Z + A.X, A.Y), FVector3f(To, Cap.Z + B.X, B.Y), FVector3f(From, Cap.Z + B.X, B.Y), Uv(Of, 0.f, Va), Uv(Of, Share, Va), Uv(Of, Share, Vb), Uv(Of, 0.f, Vb));
                }
                ++Is.Crowns;
            }
    }

    // ---- the pavement before it, from a stream of its own as well

    /** How high the ground is there; false where nobody knows. */
    bool Under(float R, float Out, float& Up) const
    {
        if (const FPalmWallField& Field = On.Field; Field.High.Num())
        {
            const float X = (R - Field.R0) / Field.Stride, Y = (Out - Field.Out0) / Field.Stride;
            const int32 Nth = FMath::FloorToInt32(X), Line = FMath::FloorToInt32(Y);
            if (Nth < 0 || Line < 0 || Nth + 1 >= Field.Across || Line + 1 >= Field.Deep) return false;
            const float* const Here = &Field.High[Line * Field.Across + Nth];
            const float* const Next = Here + Field.Across;
            if (FMath::Min(FMath::Min(Here[0], Here[1]), FMath::Min(Next[0], Next[1])) <= FPalmWallStretch::Nowhere) return false;
            Up = FMath::Lerp(FMath::Lerp(Here[0], Here[1], X - Nth), FMath::Lerp(Next[0], Next[1], X - Nth), Y - Line) + Lift;
            return true;
        }
        constexpr int32 Rows = FPalmWallStretch::Rows;
        const int32 Many = On.Ground.Num(), Steps = Many - 1;
        if (Steps < 1 || R < -.01f || R > On.Long + .01f) return false;
        // Its row: the first one begins at the wall and is as deep as anything lies there, the others are a stride each.
        int32 Row = 0;
        float Off = Out / FPalmWallStretch::Reach;
        if (Off > 1.f)
        {
            Off = (Out - FPalmWallStretch::Reach) / FPalmWallStretch::Stride;
            Row = 1 + FMath::FloorToInt32(Off);
            Off -= Row - 1;
            if (Row > Rows || On.Walk.Num() != Many * Rows) return false;
        }
        const auto High = [&](int32 Line, int32 I) { return Line == 0 ? On.Ground[I].X : Line == 1 ? On.Ground[I].Y : On.Walk[(Line - 2) * Many + I]; };
        // Right on a measured place its neighbours are not asked: one of them may be unknown.
        const float To = FMath::Clamp(R / On.Long, 0.f, 1.f) * Steps;
        const int32 I = FMath::Min(Steps - 1, FMath::FloorToInt32(To)), A = To - I > .999f ? I + 1 : I, B = To - I < .001f ? I : I + 1;
        const float Its[4] = {High(Row, A), High(Row + 1, A), High(Row, B), High(Row + 1, B)};
        for (const float Each : Its) if (Each <= FPalmWallStretch::Nowhere) return false;
        Up = FMath::Lerp(FMath::Lerp(Its[0], Its[1], Off), FMath::Lerp(Its[2], Its[3], Off), To - I) + Lift;
        return true;
    }
    static constexpr float Lift = .8f;          // off the ground, or its own unevenness would swallow it

    /** What the wind has left at the foot of the wall, as long as there is one. */
    void Dust(float From, float To)
    {
        const FVector2f Size = PalmWallArt::Size(EPalmWall::Dust, 0);
        // A clean wall has a clean pavement: there it is narrower.
        const float Step = On.Long / (On.Ground.Num() - 1), Deep = Size.Y * FMath::Lerp(.5f, 1.f, FMath::Clamp(On.Dirt, 0.f, 1.f));
        // Where it ends before the wall does it slides under that, and the last one sees of it is its loose outer rim.
        constexpr float Slides = 70.f;
        const auto Wide = [&](float R) { return Deep * FMath::Min3(1.f, From > 0.f ? (R - From) / Slides : 1.f, To < On.Long ? (To - R) / Slides : 1.f); };
        for (float R = From; R < To - .5f; )
        {
            // The place on the street says which picture lies there, and how far it has come.
            const float Came = (On.Along + R + .05f) / Size.X, Nth = FMath::FloorToFloat(Came);
            float End = FMath::Min3(To, (FMath::FloorToFloat((R + .05f) / Step) + 1.f) * Step, (Nth + 1.f) * Size.X - On.Along);
            for (const float Cut : {From + Slides, To - Slides}) if (Cut > R + .5f && Cut < End) End = Cut;
            End = FMath::Max(End, R + .1f);
            const FSheet Of = Sheet(EPalmWall::Dust, int32((uint32(int32(Nth)) * 2654435761u >> 16) % uint32(PalmWallArt::Num(EPalmWall::Dust))), FVector2f(), FVector2f(1.f, 1.f));
            const float Wa = FMath::Max(0.f, Wide(R)), Wb = FMath::Max(0.f, Wide(End));
            float A, B, C, D;
            if (Under(R, 0.f, A) && Under(End, 0.f, B) && Under(End, Wb, C) && Under(R, Wa, D) && Wa + Wb > 1.f)
            {
                const float Xa = FMath::Clamp((On.Along + R) / Size.X - Nth, 0.f, 1.f), Xb = FMath::Clamp((On.Along + End) / Size.X - Nth, 0.f, 1.f);
                const FVector3f Pa(R, A, 0.f), Pb(End, B, 0.f), Pc(End, C, Wb), Pd(R, D, Wa);
                const FVector2f Ua = Uv(Of, Xa, 1.f - Wa / Deep), Ub = Uv(Of, Xb, 1.f - Wb / Deep), Uc = Uv(Of, Xb, 1.f), Ud = Uv(Of, Xa, 1.f);
                if (Wb < 1.f) Is.Flat.Add({{Pa, Pb, Pd}, {Ua, Ub, Ud}});
                else if (Wa < 1.f) Is.Flat.Add({{Pa, Pb, Pc}, {Ua, Ub, Uc}});
                else Quad(Is.Flat, Pa, Pb, Pc, Pd, Ua, Ub, Uc, Ud);
                ++Is.Dust;
            }
            R = End;
        }
    }
    bool Drop(int32 Which, float R, float Out, float Scale, float Turn, float Longer = 1.f)
    {
        const FVector2f Its = PalmWallArt::Size(EPalmWall::Litter, Which) * Scale * .5f, Half(Its.X * Longer, Its.Y);
        const FSheet Of = Sheet(EPalmWall::Litter, Which, FVector2f(R, -Out), Half, Turn);
        if (Out < FPalmWallStretch::Reach) for (const FVector2f& Door : On.Doors) if (R + Half.X > Door.X && R - Half.X < Door.Y) return false;
        FVector3f P[4];
        for (int32 K = 0; K < 4; ++K)
        {
            // Seen from above the wall is at the top of the sheet.
            const FVector3f There = At(Of, K == 1 || K == 2 ? 1.f : 0.f, K > 1 ? 1.f : 0.f);
            float Up = 0.f;
            if ((-There.Y < .3f && On.Field.High.IsEmpty()) || !Under(There.X, -There.Y, Up)) return false;
            P[K] = FVector3f(There.X, Up, -There.Y);
        }
        // There is one picture of a stain. Every second one shows it the other way round.
        const float Left = Which == 0 && (FMath::FloorToInt32(R) & 1) ? 1.f : 0.f, Right = 1.f - Left;
        Quad(Is.Flat, P[0], P[1], P[2], P[3], Uv(Of, Left, 0.f), Uv(Of, Right, 0.f), Uv(Of, Right, 1.f), Uv(Of, Left, 1.f));
        ++Is.Litter;
        return true;
    }
    void Pave()
    {
        // From door to door, as far as anybody knows the ground.
        TArray<FVector2f> Runs, Ends = On.Doors;
        Runs.Add(FVector2f(0.f, On.Long));
        const int32 Steps = On.Ground.Num() - 1;
        for (int32 I = 0; I < Steps; ++I)
            if (On.Ground[I].X <= FPalmWallStretch::Nowhere || On.Ground[I + 1].X <= FPalmWallStretch::Nowhere)
            {
                const float From = I > 0 ? On.Long * I / Steps : -1.f, To = I + 1 < Steps ? On.Long * (I + 1) / Steps : On.Long + 1.f;
                if (Ends.Num() > On.Doors.Num() && Ends.Last().Y >= From - .1f) Ends.Last().Y = To; else Ends.Add(FVector2f(From, To));
            }
        for (const FVector2f& Door : Ends)
            for (int32 I = Runs.Num() - 1; I >= 0; --I)
            {
                const FVector2f Run = Runs[I];
                if (Door.Y <= Run.X || Door.X >= Run.Y) continue;
                Runs.RemoveAt(I);
                if (Door.X - Run.X > 100.f) Runs.Add(FVector2f(Run.X, Door.X));
                if (Run.Y - Door.Y > 100.f) Runs.Add(FVector2f(Door.Y, Run.Y));
            }
        for (const FVector2f& Run : Runs) Dust(Run.X, Run.Y);

        const FRandomStream Own(On.Seed ^ 0x51ed270b);
        // Under what was sprayed it has dripped.
        for (const FPalmWallBox& Each : Is.Paints)
            if (Each.R1 - Each.R0 > 150.f && Each.U1 - Each.U0 > 95.f && Each.U0 < 70.f)
                for (float R = Each.R0 + 50.f; R < Each.R1 - 40.f; R += Own.FRandRange(120.f, 260.f))
                    if (Own.FRand() < .7f) Drop(4 + Own.RandHelper(2), R, 40.f, 1.f, 0.f);
        // And what people let fall: spilt drinks and gum anywhere, light things where the wind stops.
        static const int32 Sorts[] = {6, 2, 0, 7, 3, 2, 6, 0, 7, 2, 6, 0, 3, 0};
        int32 K = Own.RandHelper(UE_ARRAY_COUNT(Sorts));
        for (float R = Own.FRandRange(80.f, 500.f); R < On.Long - 60.f; R += Own.FRandRange(190.f, 760.f) / FMath::Max(.45f, On.Dirt))
        {
            const int32 Which = Sorts[K++ % UE_ARRAY_COUNT(Sorts)];
            const bool bLight = Which > 2;
            if (Which == 3 && !On.bEdge) continue;      // no palm stands close to a house
            const float Scale = bLight ? Own.FRandRange(.85f, 1.f) : Own.FRandRange(.7f, 1.05f), Turn = bLight ? Own.FRandRange(-.35f, .35f) : Own.FRandRange(-3.1f, 3.1f);
            Drop(Which, R, bLight ? Own.FRandRange(58.f, 86.f) : Own.FRandRange(68.f, 92.f), Scale, Turn);
        }
        // Palms line the street before a garden: their dry leaves come down all year, longer than a man's arm.
        if (On.bEdge)
            for (float R = Own.FRandRange(120.f, 900.f); R < On.Long - 90.f; R += Own.FRandRange(500.f, 1500.f))
                Drop(3, R, Own.FRandRange(71.f, 81.f), Own.FRandRange(1.1f, 1.35f), Own.FRandRange(-.3f, .3f));
        // Farther out they walk: gum trodden flat and what was spilt there stay for years, and the rest until the next wind.
        static const int32 Trodden[] = {2, 0, 2, 0, 6, 2, 0, 2, 0, 3, 2, 0, 2, 0, 2};
        if (On.Walk.Num())
            for (float Out = FPalmWallStretch::Reach + 50.f; Out < FPalmWallStretch::Reach + FPalmWallStretch::Rows * FPalmWallStretch::Stride - 50.f; Out += 105.f)
                for (float R = Own.FRandRange(60.f, 400.f); R < On.Long - 60.f; R += Own.FRandRange(130.f, 520.f) / FMath::Max(.5f, On.Dirt))
                {
                    const int32 Which = Trodden[Own.RandHelper(UE_ARRAY_COUNT(Trodden))];
                    Drop(Which, R, Out + Own.FRandRange(-45.f, 45.f), Which < 2 ? Own.FRandRange(.9f, 1.9f) : Which == 2 ? Own.FRandRange(.9f, 1.5f) : Own.FRandRange(.8f, 1.2f), Own.FRandRange(-3.1f, 3.1f));
                }
    }

    /** No wall is near, and people walk there all day: gum and spilt drinks, a few leaves, and next to the beach what the wind carries over from it. */
    void Strew()
    {
        const FPalmWallField& Field = On.Field;
        const FRandomStream Own(On.Seed ^ 0x3c6ef372);
        // One place in each square or none; the outermost squares are those of the next piece as well.
        struct FThing { int32 Which; float R, Out, Scale, Turn; };
        TArray<FThing> Light;
        static const int32 Sorts[] = {2, 0, 2, 6, 2, 0, 2, 3, 2, 6, 0, 2, 7};
        for (int32 Line = 1; Line + 2 < Field.Deep; ++Line)
            for (int32 Nth = 1; Nth + 2 < Field.Across; ++Nth)
            {
                const float R = Field.R0 + (Nth + Own.FRand()) * Field.Stride, Out = Field.Out0 + (Line + Own.FRand()) * Field.Stride;
                if (Own.FRand() > .6f * On.Dirt) continue;
                // Next to the beach they walk under palms.
                const int32 Which = Own.FRand() < .3f * Field.Sand - .1f ? 3 : Sorts[Own.RandHelper(UE_ARRAY_COUNT(Sorts))];
                // Where the rain has stood for a while the stain is as wide as a car.
                const float Scale = Which > 0 ? Own.FRandRange(.85f, 1.35f) : Own.FRand() < .22f ? Own.FRandRange(2.2f, 3.4f) : Own.FRandRange(.9f, 1.9f);
                const FThing Its{Which, R, Out, Scale, Own.FRandRange(-3.1f, 3.1f)};
                if (Which > 2) Light.Add(Its); else Drop(Its.Which, Its.R, Its.Out, Its.Scale, Its.Turn);
            }
        // Over the stains the sand, in tongues that all lie the same way: in from the sea and a little along the street.
        const float Wind = .22f + .16f * FMath::Sin(On.Along * .0007f);
        for (int32 Many = FMath::RoundToInt32((Field.Across - 3) * (Field.Deep - 3) * .0425f * Field.Sand * (1.f + Field.Sand)); Many > 0; --Many)
        {
            const float R = Field.R0 + Own.FRandRange(1.f, Field.Across - 2.f) * Field.Stride, Out = Field.Out0 + Own.FRandRange(1.f, Field.Deep - 2.f) * Field.Stride;
            // One lies across the end of the next.
            for (int32 K = Own.RandRange(2, 5); K > 0; --K)
            {
                const float Turn = UE_HALF_PI + Wind + Own.FRandRange(-.07f, .07f) + (Own.FRand() < .5f ? UE_PI : 0.f), Along = Own.FRandRange(-190.f, 190.f), Aside = Own.FRandRange(-85.f, 85.f);
                for (float Scale = Own.FRandRange(1.1f, 2.2f); Scale > .7f; Scale *= .75f)
                    if (Drop(1, R + Along * FMath::Cos(Turn) - Aside * FMath::Sin(Turn), Out - Along * FMath::Sin(Turn) - Aside * FMath::Cos(Turn), Scale, Turn, Own.FRandRange(1.5f, 2.4f))) break;
            }
        }
        // And what is light lies on top.
        for (const FThing& Each : Light) Drop(Each.Which, Each.R, Each.Out, Each.Scale, Each.Turn);
    }

    // ---- what stands together; each gives back how much of the wall it took

    float Row() const { return On.High < 215.f ? FMath::Min(95.f, On.High * .5f + 4.f) : 118.f; }
    float Tight() const { return FMath::Min(1.f, (On.High - 22.f) / 150.f); }      // on a low wall the sheets are smaller

    /** The same bills side by side, put up in one night. */
    float Campaign(float R, float Room)
    {
        // From a car one reads the fifth of them.
        // With bMurals every one is another: a row of the same is the first thing that looks stamped.
        const int32 A = NextBill(FVector2f(R + 56.f, Row())), B = On.bMurals || Rng.FRand() < .6f ? A : Next(EPalmWall::Bill);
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
                Bill(EPalmWall::Bill, On.bMurals && I + Line > 0 ? NextBill(FVector2f(X, Y)) : I & 1 ? B : A, X, Y, Scale, Rng.FRandRange(-.018f, .018f), Old * Rng.FRandRange(.6f, 1.1f), Rip, Rng.FRand() < .34f);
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
            Bill(EPalmWall::Bill, NextBill(FVector2f(X, U)), X, U + Rng.FRandRange(-6.f, 6.f), Scale * Rng.FRandRange(.92f, 1.f), Rng.FRandRange(-.045f, .045f), Rng.FRandRange(.55f, 1.f), Luck < .35f ? Below : Luck < .5f ? Above : Luck < .75f ? CornerLow : Whole, false);
        }
        for (float X = R + W * Rng.FRandRange(.85f, 1.15f); X < Ends - W * .45f; X += W * Rng.FRandRange(1.25f, 1.9f))
        {
            const float Luck = Rng.FRand();
            Bill(EPalmWall::Bill, NextBill(FVector2f(X, U)), X, U + Rng.FRandRange(-5.f, 8.f), Scale * Rng.FRandRange(.86f, .97f), Rng.FRandRange(-.07f, .07f), Rng.FRandRange(0.f, .35f), Luck < .28f ? Below : Luck < .5f ? CornerHigh : Luck < .64f ? CornerLow : Whole, Rng.FRand() < .5f);
        }
        if (Rng.FRand() < .7f) Paint(EPalmWall::Tag, Next(EPalmWall::Tag), R + Wide * Rng.FRandRange(.25f, .75f), U + Rng.FRandRange(-30.f, 30.f), Rng.FRandRange(.8f, 1.15f), Rng.FRandRange(-.1f, .16f));
        return Wide;
    }
    /** How large a large one gets that begins here: as large as elsewhere, or as there is room for it where they have a ladder. */
    template <class FMiddle> float Fits(float R, const FVector2f& Size, float Usual, float Spare, const FMiddle& Middle) const
    {
        const float Least = FMath::Min(Usual, (On.High - Spare) / Size.Y);
        for (float Scale = FMath::Min(Usual * On.Vast, (On.High - Spare) / Size.Y); Scale > Least + .05f; Scale -= .1f)
            if (const float U = Middle(Scale), Half = Size.Y * Scale * .5f; Free({R + 2.f, U - Half, R + Size.X * Scale + 10.f, U + Half}, 8.f)) return Scale;
        return Least;
    }
    /** A long name and those who wrote theirs beside it. */
    float Mural(float R)
    {
        bool bFlip = false;
        const int32 Which = Large(EPalmWall::Piece, R, bFlip);
        const FVector2f Size = PalmWallArt::Size(EPalmWall::Piece, Which);
        const auto Middle = [&](float Scale) { return FMath::Min(On.High - Size.Y * Scale * .5f - 8.f, On.High < 215.f ? On.High * .5f + 8.f : FMath::Max(125.f, Size.Y * Scale * .5f + 14.f)); };
        const float Scale = Fits(R, Size, 1.12f, 30.f, Middle) * Rng.FRandRange(.94f, 1.f), Wide = Size.X * Scale;
        if (!Paint(EPalmWall::Piece, Which, R + Wide * .5f + 4.f, Middle(Scale), Scale, 0.f, bFlip)) return 90.f;
        ++Murals;
        Taken[0] = Share(R + HalfOf[0]);
        if (Rng.FRand() < .6f) Paint(EPalmWall::Tag, Next(EPalmWall::Tag), R + Wide + Rng.FRandRange(48.f, 70.f), Rng.FRandRange(60.f, FMath::Min(150.f, On.High - 32.f)), Rng.FRandRange(.6f, .9f), Rng.FRandRange(-.08f, .14f));
        // Leave pasted notices on the trailing margin.
        if (Rng.FRand() < .45f) Bill(EPalmWall::Flyer, Next(EPalmWall::Flyer), R + Wide + Rng.FRandRange(7.f, 20.f), Rng.FRandRange(95.f, FMath::Min(150.f, On.High - 34.f)), 1.f, Rng.FRandRange(-.06f, .06f), .2f, Whole, false);
        return Wide + 45.f;
    }
    float Creature(float R)
    {
        bool bFlip = false;
        const int32 Which = Large(EPalmWall::Figure, R, bFlip);
        const FVector2f Size = PalmWallArt::Size(EPalmWall::Figure, Which);
        const auto Middle = [&Size](float Scale) { return 12.f + Size.Y * Scale * .5f; };
        const float Scale = Fits(R, Size, 1.25f, 20.f, Middle), Wide = Size.X * Scale;
        if (Paint(EPalmWall::Figure, Which, R + Wide * .5f + 4.f, Middle(Scale), Scale, 0.f, bFlip)) { ++Creatures; Taken[1] = Share(R + HalfOf[1]); }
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
            Bill(EPalmWall::Bill, NextBill(FVector2f(X, Y)), X, Y, Scale, Rng.FRandRange(-.04f, .04f), Rng.FRand(), Luck < .2f ? Below : Luck < .32f ? CornerHigh : Luck < .48f ? CornerLow : Whole, Rng.FRand() < .4f);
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
    /** A roller shutter: somebody wrote his name, somebody rolled over it, and then one came who used all of it. No paper, for it goes up in the morning. */
    void Shutter()
    {
        const int32 Creature = On.Big - PalmWallArt::Num(EPalmWall::Piece, On.bMurals);
        const float Top = On.High - 10.f;
        if (Creature < 0) Paint(EPalmWall::Buff, On.Seed % PalmWallArt::Num(EPalmWall::Buff), On.Long * Rng.FRandRange(.3f, .7f), On.High * Rng.FRandRange(.3f, .45f), Rng.FRandRange(.9f, 1.2f), Rng.FRandRange(-.02f, .02f));
        const int32 First = Is.Paints.Num();
        const auto One = [&](EPalmWall Kind, int32 Index, float From, float To, bool bFlip)
        {
            // As large as fits between the two, and not quite in the middle.
            const FVector2f Size = PalmWallArt::Size(Kind, Index);
            for (float Scale = FMath::Min((Top - 6.f) / Size.Y, (To - From) / Size.X); Scale > .7f; Scale *= .9f)
            {
                const float Aside = (To - From - Size.X * Scale) * .5f, Over = Top - 6.f - Size.Y * Scale;
                if (Paint(Kind, Index, (From + To) * .5f + Aside * Rng.FRandRange(-.5f, .5f), 6.f + Size.Y * Scale * .5f + Over * Rng.FRandRange(.3f, .7f), Scale, 0.f, bFlip)) return;
            }
        };
        const bool bTwo = On.Long > 450.f, bFlip = (On.Seed & 1) != 0;
        if (Creature < 0) One(EPalmWall::Piece, On.Big, 9.f, On.Long - 9.f, On.bMurals && bFlip && PalmWallArt::CanTurn(EPalmWall::Piece, On.Big));
        else One(EPalmWall::Figure, Creature, 9.f, bTwo ? On.Long * .5f - 5.f : On.Long - 9.f, bFlip);
        if (Creature >= 0 && bTwo) One(EPalmWall::Figure, On.Bigs, On.Long * .5f + 5.f, On.Long - 9.f, !bFlip);
        // The others leave that alone and write their names round it.
        const int32 Last = Is.Paints.Num();
        for (int32 Many = FMath::RoundToInt32(On.Long / 140.f); Many > 0; --Many)
        {
            const int32 Which = Next(EPalmWall::Tag);
            for (int32 Again = 0; Again < (On.bMurals ? 40 : 14); ++Again)
            {
                const float Scale = Rng.FRandRange(.55f, 1.15f), Turn = Rng.FRandRange(-.12f, .16f);
                const FVector2f Half = PalmWallArt::Size(EPalmWall::Tag, Which) * (Scale * .5f), At(Rng.FRandRange(Half.X + 12.f, On.Long - Half.X - 12.f), Rng.FRandRange(Half.Y + 14.f, Top - Half.Y - 6.f));
                // A name that slants is taller than one that does not, and with bMurals none may touch the picture.
                const FVector2f Wide = On.bMurals ? FVector2f(Half.X * FMath::Cos(Turn) + Half.Y * FMath::Abs(FMath::Sin(Turn)), Half.Y * FMath::Cos(Turn) + Half.X * FMath::Abs(FMath::Sin(Turn))) : Half;
                const FPalmWallBox Its{At.X - Wide.X, At.Y - Wide.Y, At.X + Wide.X, At.Y + Wide.Y};
                bool bOver = false;
                for (int32 I = First; I < Last; ++I) bOver |= Is.Paints[I].Meets(Its, On.bMurals ? 1.f : -5.f);
                if (bOver) continue;
                Paint(EPalmWall::Tag, Which, At.X, At.Y, Scale, Turn);
                break;
            }
        }
        for (float R = Rng.FRandRange(30.f, 120.f); R < On.Long - 20.f; R += Rng.FRandRange(90.f, 260.f)) Drip(R, On.High - .5f, Rng.FRandRange(34.f, 80.f), Rng.FRandRange(.3f, .9f) * On.High);
        Foot();
    }
    /** And all of it lies in its folds: cut along each of them, and as far out as the metal is there. */
    void Fold()
    {
        const TArray<FPalmWallFace> Even = MoveTemp(Is.Flat);
        Is.Flat.Reset();
        struct FCorner { FVector3f P; FVector2f Uv; };
        for (const FPalmWallFace& Face : Even)
        {
            const float Low = FMath::Min3(Face.P[0].Y, Face.P[1].Y, Face.P[2].Y), High = FMath::Max3(Face.P[0].Y, Face.P[1].Y, Face.P[2].Y);
            for (int32 K = 0; K + 1 < On.Slats.Num(); ++K)
            {
                const FVector2f A = On.Slats[K], B = On.Slats[K + 1];
                // The first goes on down and the last goes on up.
                const float From = K ? A.X : -1.e6f, To = K + 2 < On.Slats.Num() ? B.X : 1.e6f;
                if (High <= From || Low >= To || B.X - A.X < .01f) continue;
                TArray<FCorner, TInlineAllocator<8>> Part, Rest;
                for (int32 I = 0; I < 3; ++I) Part.Add({Face.P[I], Face.Uv[I]});
                for (const float Side : {1.f, -1.f})
                {
                    const float Line = Side > 0.f ? From : To;
                    Rest = MoveTemp(Part);
                    Part.Reset();
                    for (int32 I = 0; I < Rest.Num(); ++I)
                    {
                        const FCorner& One = Rest[I];
                        const FCorner& Two = Rest[(I + 1) % Rest.Num()];
                        const float D1 = (One.P.Y - Line) * Side, D2 = (Two.P.Y - Line) * Side;
                        if (D1 >= 0.f) Part.Add(One);
                        if ((D1 > 0.f && D2 < 0.f) || (D1 < 0.f && D2 > 0.f)) { const float T = D1 / (D1 - D2); Part.Add({FMath::Lerp(One.P, Two.P, T), FMath::Lerp(One.Uv, Two.Uv, T)}); }
                    }
                }
                for (FCorner& Each : Part) Each.P.Z += FMath::Lerp(A.Y, B.Y, FMath::Clamp((Each.P.Y - A.X) / (B.X - A.X), 0.f, 1.f));
                // A splinter of a worn painting may be thinner than a float can tell, and then it has no face.
                const auto IsNone = [&](int32 I) { const FVector3f U = Part[I].P - Part[0].P, W = Part[I + 1].P - Part[0].P; return On.bMurals && U.X * W.Y - U.Y * W.X > -.001f; };
                for (int32 I = 1; I + 1 < Part.Num(); ++I) if (!IsNone(I)) Is.Flat.Add({{Part[0].P, Part[I].P, Part[I + 1].P}, {Part[0].Uv, Part[I].Uv, Part[I + 1].Uv}});
            }
        }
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

FPalmWallPlan Once(const FPalmWallStretch& On, float Pull, int32& Twice)
{
    FPalmWallPlan Is;
    FHand H{On, Is, FRandomStream(On.Seed)};
    H.Pull = Pull;
    ON_SCOPE_EXIT { Twice = H.Twice; };
    FRandomStream& Rng = H.Rng;
    if (On.Field.High.Num())
    {
        H.Strew();
        return Is;
    }
    if (On.Long < 60.f || On.High < 60.f) return Is;
    if (On.Slats.Num() > 1)
    {
        if (On.Paint > 0.f) H.Shutter();
        H.Settle();
        H.Fold();
        return Is;
    }

    // The oldest first: the coats of paint, one beside the other, and how the wall has worked under them.
    if (On.Coat != FPalmWallStretch::Bare) H.Coats();
    if (On.Cracks > 0.f) H.Cracks();
    if (On.Caps.Num()) H.Crown();
    // Mended plaster and what somebody painted over.
    if (On.Dirt > 0.f)
        for (float R = Rng.FRandRange(60.f, 700.f); R < On.Long - 80.f; R += Rng.FRandRange(330.f, 1100.f) / FMath::Max(.3f, On.Dirt))
        {
            const float Luck = Rng.FRand();
            const int32 Which = Luck < .3f ? 0 : Luck < .52f ? 1 : Luck < .68f ? 2 : 3;
            const float Scale = Which == 2 ? Rng.FRandRange(.42f, .72f) : Rng.FRandRange(.6f, 1.15f), Tall = PalmWallArt::Size(EPalmWall::Patch, Which).Y * Scale;
            const float Up = Rng.FRandRange(Tall * .5f + 2.f, FMath::Max(Tall * .5f + 3.f, FMath::Min(On.High, 260.f) - Tall * .5f - 4.f)), Lean = Rng.FRandRange(-.03f, .03f);
            // Whoever rolls over a name follows the name and not the level.
            if (Which == 3) H.Paint(EPalmWall::Buff, FMath::RoundToInt32(R) % PalmWallArt::Num(EPalmWall::Buff), R, Up, Scale * (On.bEdge ? .95f : .7f), Lean * .5f);
            else H.Paint(EPalmWall::Patch, Which, R, Up, Scale, Lean);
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
        Odds[Long] = Room > 360.f && H.Murals < On.Bigs && H.HasTurn(0, R) ? On.Paint * 1.14f : 0.f;
        Odds[Tall] = Room > 150.f && H.Creatures < On.Bigs && H.HasTurn(1, R) ? On.Paint * .81f : 0.f;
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
    H.Settle();
    if (On.bFoot && On.Dirt > 0.f) H.Foot();
    if (On.Ground.Num() > 1) H.Pave();
    return Is;
}
}

FPalmWallPlan FPalmWallPlan::Of(const FPalmWallStretch& On)
{
    int32 Twice = 0;
    FPalmWallPlan Is = Once(On, 18.f, Twice);
    // Now and then the places in the street leave no kind for the last few of a wall. Then it is done again and minds them less; everything else on it comes out the same.
    for (const float Pull : {8.f, 4.f, 2.f, 1.f})
    {
        if (!Twice) break;
        int32 Now = 0;
        FPalmWallPlan Other = Once(On, Pull, Now);
        if (Now < Twice) { Is = MoveTemp(Other); Twice = Now; }
    }
    return Is;
}

FIntPoint FPalmWallTurns::Deal(TArray<FWall>& Walls)
{
    struct FHung { FVector2f A, B, Out; int32 Kind, Which; };
    TArray<FHung> Hung;
    // By squares, so that nobody has to look through the whole town. Two squares in one heap only cost a look.
    constexpr float Square = 9000.f;
    constexpr int32 Heaps = 1024;
    TArray<TArray<int32>> Heap;
    Heap.SetNum(Heaps);
    const auto HeapOf = [](int32 X, int32 Y) { return int32((uint32(X) * 73856093u ^ uint32(Y) * 19349663u) % uint32(Heaps)); };
    const auto Off = [](const FVector2f& P, const FVector2f& A, const FVector2f& B)
    {
        const FVector2f Way = B - A, To = P - A;
        const float T = FMath::Clamp((To.X * Way.X + To.Y * Way.Y) / FMath::Max(1.f, Way.X * Way.X + Way.Y * Way.Y), 0.f, 1.f);
        return FVector2f::Distance(P, A + Way * T);
    };
    const auto Far = [&](const FHung& M, const FHung& N)
    {
        // Back to back nobody sees both.
        const FVector2f Mid = (N.A + N.B) * .5f - (M.A + M.B) * .5f;
        if (M.Out.X * N.Out.X + M.Out.Y * N.Out.Y < -.99f && Mid.X * M.Out.X + Mid.Y * M.Out.Y <= 0.f) return 1.e6f;
        const auto Turn = [](const FVector2f& A, const FVector2f& B, const FVector2f& C) { return (B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X); };
        if (Turn(M.A, M.B, N.A) * Turn(M.A, M.B, N.B) < 0.f && Turn(N.A, N.B, M.A) * Turn(N.A, N.B, M.B) < 0.f) return 0.f;
        return FMath::Min(FMath::Min(Off(M.A, N.A, N.B), Off(M.B, N.A, N.B)), FMath::Min(Off(N.A, M.A, M.B), Off(N.B, M.A, M.B)));
    };
    const auto Hang = [&](const FHung& Is)
    {
        const FVector2f Mid = (Is.A + Is.B) * .5f;
        Heap[HeapOf(FMath::FloorToInt32(Mid.X / Square), FMath::FloorToInt32(Mid.Y / Square))].Add(Hung.Add(Is));
    };
    const auto Part = [](const FWall& Wall, int32 K)
    {
        // As Share has it: the first and the last one also have what is left over at the ends.
        const int32 First = FMath::CeilToInt32(Wall.Along / FPalmWallStretch::Share - .5f) + K;
        const float R0 = K == 0 ? 0.f : FMath::Clamp(First * FPalmWallStretch::Share - Wall.Along, 0.f, Wall.Long), R1 = K == Wall.Many - 1 ? Wall.Long : FMath::Clamp((First + 1) * FPalmWallStretch::Share - Wall.Along, 0.f, Wall.Long);
        const FVector2f Right(Wall.Out.Y, -Wall.Out.X);
        return FHung{Wall.At + Right * R0, Wall.At + Right * R1, Wall.Out, 0, 0};
    };
    TArray<int32> Order;
    for (int32 I = 0; I < Walls.Num(); ++I)
    {
        const FWall& Wall = Walls[I];
        if (Wall.Turns.Num() == 0) { if (Wall.Many > 0) Order.Add(I); continue; }
        for (int32 K = 0; K < Wall.Turns.Num(); ++K)
            for (int32 Kind = 0; Kind < 2; ++Kind)
                if (FHung Is = Part(Wall, FMath::Min(K, Wall.Many - 1)); (Is.Which = Kind ? Wall.Turns[K].Y : Wall.Turns[K].X) >= 0) { Is.Kind = Kind; Hang(Is); }
    }
    Order.Sort([&Walls](int32 A, int32 B)
    {
        const FWall& M = Walls[A];
        const FWall& N = Walls[B];
        return M.Rank != N.Rank ? M.Rank < N.Rank : M.At.X != N.At.X ? M.At.X < N.At.X : M.At.Y != N.At.Y ? M.At.Y < N.At.Y : M.Out.X != N.Out.X ? M.Out.X < N.Out.X : M.Out.Y != N.Out.Y ? M.Out.Y < N.Out.Y : A < B;
    });
    FIntPoint Many(0, 0);
    TArray<float> Near;
    for (const int32 I : Order)
    {
        FWall& Wall = Walls[I];
        for (int32 K = 0; K < Wall.Many; ++K)
        {
            FHung Is = Part(Wall, K);
            FIntPoint Turn(-1, -1);
            const FVector2f Mid = (Is.A + Is.B) * .5f;
            const int32 X = FMath::FloorToInt32(Mid.X / Square), Y = FMath::FloorToInt32(Mid.Y / Square);
            for (int32 Kind = 0; Kind < 2; ++Kind)
            {
                const int32 Sorts = PalmWallArt::Num(Kind ? EPalmWall::Figure : EPalmWall::Piece, true), Count = FPalmWallPlan::Deal(Wall.Place, K, Sorts, Wall.bOther) % Sorts;
                Near.Init(1.e6f, Sorts);
                for (int32 Dx = -1; Dx < 2; ++Dx)
                    for (int32 Dy = -1; Dy < 2; ++Dy)
                        for (const int32 J : Heap[HeapOf(X + Dx, Y + Dy)])
                            if (const FHung& Each = Hung[J]; Each.Kind == Kind) Near[Each.Which] = FMath::Min(Near[Each.Which], Far(Is, Each));
                // The one whose turn it is by the count, if it can; both sides of a street come out even that way. Or the one whose like is farthest away.
                int32 Best = Count;
                if (Near[Best] < Apart) for (int32 J = 1; J < Sorts; ++J) if (const int32 Next = (Count + J) % Sorts; Near[Next] > Near[Best]) Best = Next;
                ++Many.X;
                if (Near[Best] < Apart) { ++Many.Y; continue; }
                (Kind ? Turn.Y : Turn.X) = Best;
                Is.Kind = Kind;
                Is.Which = Best;
                Hang(Is);
            }
            Wall.Turns.Add(Turn);
        }
    }
    return Many;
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
            if (All == &Sheets) for (const FPalmWallBox& No : On.Front) if (Each.Meets(No, -3.f)) { ++Bad.Y; break; }
            Bad.Z += Each.R0 < 0.f || Each.R1 > On.Long || Each.U0 < -1.f || Each.U1 > On.High;
        }
    return Bad;
}
