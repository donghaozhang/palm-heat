#include "PalmPrint.h"

namespace
{
constexpr int32 PrintWide = PalmPrint::Wide, PrintHigh = PalmPrint::High;

struct FPrintAt { float X = 0.f, Y = 0.f; };
struct FPrintInk { float R = 0.f, G = 0.f, B = 0.f; };

constexpr FPrintInk PrintInk(uint32 Hex) { return {float((Hex >> 16) & 255), float((Hex >> 8) & 255), float(Hex & 255)}; }
FPrintInk PrintMix(const FPrintInk& A, const FPrintInk& B, float U) { return {A.R + (B.R - A.R) * U, A.G + (B.G - A.G) * U, A.B + (B.B - A.B) * U}; }
FPrintInk PrintGrey(const FPrintInk& A) { return PrintMix({44.f, 42.f, 38.f}, {212.f, 205.f, 188.f}, (.3f * A.R + .59f * A.G + .11f * A.B) / 255.f); }       // black ink on that paper

constexpr FPrintInk NewsPaper = PrintInk(0xD8D1BE), NewsBlack = PrintInk(0x24221F);

float PrintDice(uint32& Seed)
{
    Seed += 0x9e3779b9u;
    uint32 A = Seed;
    A ^= A >> 16; A *= 0x7feb352du; A ^= A >> 15; A *= 0x846ca68bu; A ^= A >> 16;
    return float(A & 0xffff) / 65535.f;
}

// A letter is a few lines between points of a grid eight wide and twelve high, each point two hexadecimal digits; at a space the pen is lifted.
const char* PrintLetter(TCHAR Which)
{
    static const char* const Letters[26] = {"0C408C 2868", "0C005071745606 56787A5C0C", "826020020A2C6C8A", "0C005083895C0C", "80000C8C 0666", "80000C 0666", "826020020A2C6C8A8757", "000C 808C 0686", "404C", "808A6C2C0A",
        "000C 8007 368C", "000C8C", "0C0046808C", "0C008C80", "2060828A6C2C0A0220", "0C006082846606", "2060828A6C2C0A0220 598C", "0C006082846606 468C", "82602002042666888A6C2C0A", "0080 404C", "000A2C6C8A80", "004C80", "002C446C80",
        "008C 800C", "004680 464C", "00800C8C"};
    static const char* const Digits[10] = {"2060828A6C2C0A0220", "22404C", "02206082840C8C", "02206082846636 66888A6C2C0A", "6C600888", "80000565878A6C2C0A", "826020020A2C6C8A87652507", "00804C", "260402206082846626080A2C6C8A8866", "0A2C6C8A8260200205276785"};
    return Which >= 'A' && Which <= 'Z' ? Letters[Which - 'A'] : Which >= '0' && Which <= '9' ? Digits[Which - '0'] : Which == '-' ? "1676" : Which == '.' ? "4B4C" : "";
}
bool IsNarrow(TCHAR Which) { return Which == 'I' || Which == '1' || Which == '.' || Which == ' '; }

// One side of a sheet. What is drawn is mixed with what is there already, in dots.
struct FPrintSide
{
    TArray<FColor>& Dots;
    int32 Top = 0;

    void Mix(int32 X, int32 Y, const FPrintInk& C, float A) const
    {
        if (A <= 0.f || X < 0 || Y < 0 || X >= PrintWide || Y >= PrintHigh) return;
        FColor& D = Dots[(Top + Y) * PrintWide + X];
        const float U = FMath::Min(1.f, A);
        D.R = uint8(D.R + (C.R - D.R) * U + .5f);
        D.G = uint8(D.G + (C.G - D.G) * U + .5f);
        D.B = uint8(D.B + (C.B - D.B) * U + .5f);
    }
    void Box(float X0, float Y0, float X1, float Y1, const FPrintInk& C, float A = 1.f) const
    {
        for (int32 Y = FMath::FloorToInt32(Y0); Y < FMath::CeilToInt32(Y1); ++Y)
            for (int32 X = FMath::FloorToInt32(X0); X < FMath::CeilToInt32(X1); ++X)
                Mix(X, Y, C, A * (FMath::Min(X + 1.f, X1) - FMath::Max(float(X), X0)) * (FMath::Min(Y + 1.f, Y1) - FMath::Max(float(Y), Y0)));
    }
    void Frame(float X0, float Y0, float X1, float Y1, float Thick, const FPrintInk& C) const
    {
        Box(X0, Y0, X1, Y0 + Thick, C); Box(X0, Y1 - Thick, X1, Y1, C); Box(X0, Y0, X0 + Thick, Y1, C); Box(X1 - Thick, Y0, X1, Y1, C);
    }
    void Line(FPrintAt A, FPrintAt B, float Half, const FPrintInk& C, float Alpha = 1.f) const
    {
        const float DX = B.X - A.X, DY = B.Y - A.Y, Long = FMath::Max(1.e-4f, DX * DX + DY * DY), Out = Half + 1.f;
        for (int32 Y = FMath::FloorToInt32(FMath::Min(A.Y, B.Y) - Out); Y <= FMath::CeilToInt32(FMath::Max(A.Y, B.Y) + Out); ++Y)
            for (int32 X = FMath::FloorToInt32(FMath::Min(A.X, B.X) - Out); X <= FMath::CeilToInt32(FMath::Max(A.X, B.X) + Out); ++X)
            {
                const float PX = X + .5f - A.X, PY = Y + .5f - A.Y, U = FMath::Clamp((PX * DX + PY * DY) / Long, 0.f, 1.f), QX = PX - DX * U, QY = PY - DY * U;
                Mix(X, Y, C, Alpha * FMath::Clamp(Half + .5f - FMath::Sqrt(QX * QX + QY * QY), 0.f, 1.f));
            }
    }
    void Disc(FPrintAt M, float R, const FPrintInk& C, float A = 1.f) const { Line(M, M, R, C, A); }
    void Shape(TConstArrayView<FPrintAt> Points, const FPrintInk& C, float A = 1.f) const
    {
        float X0 = 1.e6f, X1 = -1.e6f, Y0 = 1.e6f, Y1 = -1.e6f;
        for (const FPrintAt& P : Points) { X0 = FMath::Min(X0, P.X); X1 = FMath::Max(X1, P.X); Y0 = FMath::Min(Y0, P.Y); Y1 = FMath::Max(Y1, P.Y); }
        for (int32 Y = FMath::Max(0, FMath::FloorToInt32(Y0)); Y <= FMath::Min(PrintHigh - 1, FMath::CeilToInt32(Y1)); ++Y)
            for (int32 X = FMath::Max(0, FMath::FloorToInt32(X0)); X <= FMath::Min(PrintWide - 1, FMath::CeilToInt32(X1)); ++X)
            {
                int32 In = 0;
                for (int32 S = 0; S < 4; ++S)
                {
                    const float PX = X + .25f + .5f * (S & 1), PY = Y + .25f + .5f * (S >> 1);
                    bool bIn = false;
                    for (int32 I = 0, J = Points.Num() - 1; I < Points.Num(); J = I++)
                        if ((Points[I].Y > PY) != (Points[J].Y > PY) && PX < (Points[J].X - Points[I].X) * (PY - Points[I].Y) / (Points[J].Y - Points[I].Y) + Points[I].X) bIn = !bIn;
                    In += bIn;
                }
                Mix(X, Y, C, A * In * .25f);
            }
    }
    // Between X0 and X1: as wide as the letters are, narrower if there is no room, in the middle; or drawn out to fill it. Down: it runs from top to bottom, X and Y changed about.
    void Word(const TCHAR* Text, float X0, float X1, float Y, float Tall, const FPrintInk& C, float Bold = .085f, bool bFill = false, bool bDown = false) const
    {
        float Units = -2.6f;
        for (const TCHAR* I = Text; *I; ++I) Units += IsNarrow(*I) ? 5.f : 10.6f;
        const float S = Tall / 12.f, Room = (X1 - X0) / FMath::Max(1.f, Units), SX = bFill ? FMath::Clamp(Room, S * .5f, S * 1.5f) : FMath::Min(S, Room);
        float X = X0 + ((X1 - X0) - Units * SX) * .5f;
        for (const TCHAR* I = Text; *I; ++I)
        {
            const float Left = IsNarrow(*I) ? -2.8f : 0.f;
            FPrintAt Last;
            bool bPen = false;
            for (const char* D = PrintLetter(*I); *D; )
            {
                if (*D == ' ') { bPen = false; ++D; continue; }
                const auto Digit = [](char Is) { return float(Is >= 'A' ? Is - 'A' + 10 : Is - '0'); };
                const float A = X + (Digit(D[0]) + Left) * SX, B = Y + Digit(D[1]) * S;
                const FPrintAt P = bDown ? FPrintAt{Y + Tall - (B - Y), A} : FPrintAt{A, B};
                if (bPen) Line(Last, P, Tall * Bold, C);
                Last = P;
                bPen = true;
                D += 2;
            }
            X += (IsNarrow(*I) ? 5.f : 10.6f) * SX;
        }
    }
    // Words too small to read.
    void Text(float X0, float Y0, float X1, float Y1, const FPrintInk& C, uint32 Seed, float Step = 5.f) const
    {
        int32 Left = 2 + int32(PrintDice(Seed) * 6.f);
        bool bFirst = true;
        for (float Y = Y0; Y + Step * .6f <= Y1; Y += Step)
        {
            const bool bLast = --Left <= 0;
            const float End = bLast ? FMath::Lerp(X0, X1, .3f + .55f * PrintDice(Seed)) : X1;
            for (float X = X0 + (bFirst ? Step * 1.4f : 0.f); X < End - 1.f; )
            {
                const float Till = FMath::Min(End, X + Step * (.7f + 2.1f * PrintDice(Seed)));
                for (int32 I = int32(X); I < int32(Till); ++I)
                {
                    const float Dark = .30f + .55f * PrintDice(Seed), Up = PrintDice(Seed) < .22f ? Step * .2f : 0.f;
                    for (int32 K = int32(Y - Up); K < int32(Y + Step * .55f + .5f); ++K) Mix(I, K, C, Dark);
                }
                X = Till + Step * .42f;
            }
            bFirst = bLast;
            if (bLast) Left = 3 + int32(PrintDice(Seed) * 7.f);
        }
    }
};

// A photograph: the sun going down behind palms, a sail on the water, the houses from the sea, a face, a car on the front.
void PrintPhoto(const FPrintSide& S, float X0, float Y0, float X1, float Y1, int32 What, bool bColour, uint32 Seed)
{
    const float W = X1 - X0, H = Y1 - Y0, Sea = Y0 + H * (What == 4 ? .52f : .66f);
    const auto As = [bColour](uint32 Hex) { const FPrintInk C = PrintInk(Hex); return bColour ? C : PrintGrey(C); };
    const FPrintInk Up = As(What == 0 ? 0x5B4B8A : 0x6FA8D6), Low = As(What == 0 ? 0xF7A35C : 0xDCEBF2), Wet = As(What == 0 ? 0x7A4E6E : 0x2F86A6), Dark = As(0x1B1A22);
    for (int32 Y = int32(Y0); Y < int32(Y1); ++Y)
    {
        const float V = (Y - Y0) / FMath::Max(1.f, Sea - Y0);
        const FPrintInk C = Y < Sea ? PrintMix(Up, Low, V * V) : PrintMix(Wet, As(What == 0 ? 0x2A2140 : 0x15506C), (Y - Sea) / FMath::Max(1.f, Y1 - Sea));
        for (int32 X = int32(X0); X < int32(X1); ++X) S.Mix(X, Y, C, 1.f);
        if (Y > Sea) for (int32 K = 0; K < 4; ++K) { const float A = X0 + W * PrintDice(Seed), B = FMath::Min(X1, A + W * .1f * PrintDice(Seed)); S.Box(A, Y, B, Y + .8f, Low, .3f); }
    }
    const auto Palm = [&](float X, float Foot, float Tall, float Leans)
    {
        FPrintAt Last{X, Foot};
        for (int32 I = 1; I <= 6; ++I) { const float U = I / 6.f; const FPrintAt P{X + Leans * U * U, Foot - Tall * U}; S.Line(Last, P, Tall * .022f + .3f, Dark); Last = P; }
        for (int32 F = 0; F < 9; ++F)
        {
            const float A = PI * (1.1f + .98f * F / 8.f - .09f), L = Tall * (.34f + .06f * (F % 2));
            FPrintAt From = Last;
            for (int32 I = 1; I <= 5; ++I)
            {
                const float U = I / 5.f;
                const FPrintAt P{FMath::Clamp(Last.X + FMath::Cos(A) * L * U, X0 + 1.f, X1 - 2.f), FMath::Max(Y0 + 1.f, Last.Y + FMath::Sin(A) * L * U * .8f + L * .62f * U * U)};
                S.Line(From, P, Tall * (.030f - .020f * U), Dark);
                From = P;
            }
        }
    };
    if (What == 0)
    {
        S.Disc({X0 + W * .56f, Sea - H * .09f}, H * .12f, As(0xFFE9B0));
        S.Box(X0 + W * .5f, Sea, X0 + W * .62f, Y1, As(0xFFD9A0), .35f);
        S.Shape(TArray<FPrintAt>{{X0, Y1}, {X0, Y1 - H * .13f}, {X0 + W * .45f, Y1 - H * .08f}, {X1, Y1 - H * .02f}, {X1, Y1}}, Dark);
        Palm(X0 + W * .2f, Y1 - H * .08f, H * .62f, W * .05f);
        Palm(X0 + W * .36f, Y1 - H * .07f, H * .44f, -W * .03f);
        Palm(X0 + W * .86f, Y1 - H * .02f, H * .54f, -W * .06f);
    }
    else if (What == 1)
    {
        const float M = X0 + W * .5f;
        S.Shape(TArray<FPrintAt>{{M + W * .01f, Y0 + H * .1f}, {M + W * .01f, Sea - H * .02f}, {M + W * .27f, Sea - H * .02f}}, As(0xF6F2E8));
        S.Shape(TArray<FPrintAt>{{M - W * .015f, Y0 + H * .16f}, {M - W * .015f, Sea - H * .02f}, {M - W * .19f, Sea - H * .02f}}, As(0xD9583F));
        S.Shape(TArray<FPrintAt>{{M - W * .24f, Sea + H * .01f}, {M + W * .29f, Sea + H * .01f}, {M + W * .2f, Sea + H * .1f}, {M - W * .17f, Sea + H * .1f}}, As(0x2B2F3A));
        for (int32 I = 0; I < 3; ++I) S.Shape(TArray<FPrintAt>{{X0 + W * (.1f + .33f * I), Sea - H * .13f}, {X0 + W * (.1f + .33f * I), Sea}, {X0 + W * (.15f + .33f * I), Sea}}, As(0xEDEDE8));
    }
    else if (What == 2)
    {
        for (float X = X0; X < X1 - 1.f; )
        {
            const float Wide = W * (.05f + .07f * PrintDice(Seed)), Tall = H * (.12f + .42f * PrintDice(Seed)), To = FMath::Min(X1, X + Wide);
            static constexpr uint32 Fronts[] = {0xF0C9B0, 0xCFE3DC, 0xF3E6B8, 0xE9EDF0, 0xE7A9A4};
            S.Box(X, Sea - Tall, To, Sea, As(Fronts[int32(PrintDice(Seed) * 4.99f)]));
            for (float Y = Sea - Tall + 3.f; Y < Sea - 2.f; Y += 4.f) S.Box(X + 1.5f, Y, To - 1.5f, Y + 1.6f, As(0x3D5866), .8f);
            X = To + .6f;
        }
        for (int32 I = 0; I < 5; ++I) Palm(X0 + W * (.12f + .19f * I), Sea + H * .06f, H * .26f, W * .01f);
    }
    else if (What == 3)
    {
        const float M = X0 + W * .5f;
        S.Shape(TArray<FPrintAt>{{M - W * .38f, Y1}, {M - W * .33f, Y1 - H * .2f}, {M - W * .1f, Y1 - H * .3f}, {M + W * .1f, Y1 - H * .3f}, {M + W * .33f, Y1 - H * .2f}, {M + W * .38f, Y1}}, As(0x3F6E8C));
        S.Line({M, Y0 + H * .62f}, {M, Y1 - H * .22f}, W * .085f, As(0xC98F68));
        S.Line({M, Y0 + H * .36f}, {M, Y0 + H * .52f}, W * .17f, As(0xDDA67E));
        S.Line({M - W * .1f, Y0 + H * .24f}, {M + W * .1f, Y0 + H * .24f}, W * .11f, As(0x4A2C1C));
        for (const float Side : {-1.f, 1.f}) S.Line({M + W * .035f * Side, Y0 + H * .43f}, {M + W * .11f * Side, Y0 + H * .43f}, W * .032f, Dark);
        S.Line({M - W * .05f, Y0 + H * .62f}, {M + W * .05f, Y0 + H * .62f}, W * .014f, As(0x8A3B34));
    }
    else
    {
        S.Box(X0, Sea, X1, Y1, As(0x55565C));
        Palm(X0 + W * .14f, Sea + H * .04f, H * .5f, W * .03f);
        Palm(X0 + W * .88f, Sea + H * .04f, H * .44f, -W * .03f);
        const float Y = Y1 - H * .2f;
        S.Shape(TArray<FPrintAt>{{X0 + W * .12f, Y}, {X0 + W * .13f, Y - H * .13f}, {X0 + W * .32f, Y - H * .17f}, {X0 + W * .42f, Y - H * .33f}, {X0 + W * .64f, Y - H * .33f}, {X0 + W * .75f, Y - H * .18f}, {X0 + W * .88f, Y - H * .15f}, {X0 + W * .89f, Y}}, As(0xC8322E));
        S.Shape(TArray<FPrintAt>{{X0 + W * .37f, Y - H * .18f}, {X0 + W * .44f, Y - H * .29f}, {X0 + W * .62f, Y - H * .29f}, {X0 + W * .69f, Y - H * .18f}}, As(0x24323C));
        for (const float At : {.27f, .74f}) { S.Disc({X0 + W * At, Y}, H * .1f, Dark); S.Disc({X0 + W * At, Y}, H * .05f, As(0xC9CCD0)); }
    }
}

// Where it was folded: a dark line beside a light one, the panels between them turned a little to the light and away, and the colour worn off where two folds meet.
void PrintFolds(const FPrintSide& S, TConstArrayView<float> Across, TConstArrayView<float> Down, float Deep)
{
    for (int32 Y = 0; Y < PrintHigh; ++Y)
        for (int32 X = 0; X < PrintWide; ++X)
        {
            float Light = 0.f;
            int32 Panel = 0;
            for (const float At : Across) { const float D = X - At; Panel += D > 0.f; if (FMath::Abs(D) < 9.f) Light += (D < 0.f ? -1.f : 1.f) * (1.f - FMath::Abs(D) / 9.f); }
            for (const float At : Down) { const float D = Y - At; Panel += D > 0.f; if (FMath::Abs(D) < 9.f) Light += (D < 0.f ? 1.f : -1.f) * (1.f - FMath::Abs(D) / 9.f); }
            Light = Light * Deep + (Panel % 2 ? -.35f : .2f) * Deep;
            S.Mix(X, Y, Light > 0.f ? FPrintInk{255.f, 252.f, 244.f} : FPrintInk{40.f, 36.f, 34.f}, FMath::Abs(Light));
        }
    for (const float X : Across) for (const float Y : Down) S.Disc({X, Y}, 2.2f, PrintInk(0xF4F0E6), .75f);
}

void PrintNewsOutside(const FPrintSide& S)
{
    // The first page is on the right for who stands before him.
    S.Word(TEXT("OCEAN COURIER"), 398.f, 754.f, 15.f, 36.f, NewsBlack, .1f, true);
    S.Box(398.f, 59.f, 754.f, 61.f, NewsBlack);
    S.Text(404.f, 65.f, 480.f, 69.f, NewsBlack, 3u); S.Text(540.f, 65.f, 612.f, 69.f, NewsBlack, 4u); S.Text(690.f, 65.f, 748.f, 69.f, NewsBlack, 5u);
    S.Box(398.f, 72.f, 754.f, 73.f, NewsBlack);
    S.Word(TEXT("HEAT WAVE STAYS"), 398.f, 754.f, 82.f, 40.f, NewsBlack, .095f, true);
    PrintPhoto(S, 398.f, 134.f, 632.f, 284.f, 0, false, 11u);
    S.Text(398.f, 289.f, 632.f, 299.f, NewsBlack, 6u);
    S.Text(642.f, 135.f, 754.f, 299.f, NewsBlack, 7u);
    S.Box(398.f, 306.f, 754.f, 307.f, NewsBlack);
    S.Word(TEXT("NIGHT MARKET OPENS"), 398.f, 632.f, 315.f, 17.f, NewsBlack, .085f, true);
    S.Text(398.f, 341.f, 509.f, 514.f, NewsBlack, 8u);
    S.Text(521.f, 341.f, 632.f, 514.f, NewsBlack, 9u);
    PrintPhoto(S, 642.f, 316.f, 754.f, 416.f, 3, false, 12u);
    S.Word(TEXT("SHE SWAM IT"), 642.f, 754.f, 422.f, 13.f, NewsBlack, .085f, true);
    S.Text(642.f, 442.f, 754.f, 514.f, NewsBlack, 10u);
    // The last page.
    S.Box(14.f, 14.f, 370.f, 46.f, NewsBlack);
    S.Word(TEXT("SPORT"), 24.f, 200.f, 20.f, 20.f, NewsPaper, .1f);
    S.Word(TEXT("SAILS UP FOR SUNDAY"), 14.f, 370.f, 55.f, 22.f, NewsBlack, .09f, true);
    PrintPhoto(S, 14.f, 86.f, 200.f, 236.f, 1, false, 13u);
    S.Text(210.f, 87.f, 285.f, 282.f, NewsBlack, 14u);
    S.Text(295.f, 87.f, 370.f, 282.f, NewsBlack, 15u);
    S.Text(14.f, 242.f, 200.f, 282.f, NewsBlack, 16u);
    S.Frame(14.f, 296.f, 370.f, 514.f, 3.f, NewsBlack);
    PrintPhoto(S, 24.f, 306.f, 224.f, 440.f, 4, false, 17u);
    S.Word(TEXT("DRIVE"), 236.f, 360.f, 312.f, 32.f, NewsBlack, .1f, true);
    S.Word(TEXT("IT HOME"), 236.f, 360.f, 356.f, 28.f, NewsBlack, .1f, true);
    S.Text(238.f, 398.f, 358.f, 438.f, NewsBlack, 18u);
    S.Box(24.f, 452.f, 360.f, 504.f, NewsBlack);
    S.Word(TEXT("USED CARS"), 34.f, 350.f, 460.f, 36.f, NewsPaper, .1f, true);
}

void PrintNewsInside(const FPrintSide& S)
{
    S.Box(14.f, 26.f, 370.f, 27.f, NewsBlack); S.Box(398.f, 26.f, 754.f, 27.f, NewsBlack);
    S.Text(14.f, 16.f, 90.f, 21.f, NewsBlack, 21u); S.Text(690.f, 16.f, 754.f, 21.f, NewsBlack, 22u);
    S.Word(TEXT("HOW TO KEEP COOL"), 14.f, 370.f, 36.f, 26.f, NewsBlack, .09f, true);
    S.Text(14.f, 72.f, 126.f, 300.f, NewsBlack, 23u);
    PrintPhoto(S, 136.f, 72.f, 370.f, 214.f, 2, false, 24u);
    S.Text(136.f, 219.f, 370.f, 228.f, NewsBlack, 25u);
    S.Text(136.f, 236.f, 248.f, 300.f, NewsBlack, 26u); S.Text(258.f, 236.f, 370.f, 300.f, NewsBlack, 27u);
    S.Box(14.f, 308.f, 370.f, 309.f, NewsBlack);
    S.Word(TEXT("LETTERS"), 14.f, 126.f, 317.f, 15.f, NewsBlack, .09f);
    S.Text(14.f, 340.f, 126.f, 514.f, NewsBlack, 28u);
    S.Frame(136.f, 318.f, 370.f, 514.f, 2.f, NewsBlack);
    S.Word(TEXT("ICE COLD"), 146.f, 360.f, 330.f, 38.f, NewsBlack, .11f, true);
    S.Shape(TArray<FPrintAt>{{180.f, 420.f}, {226.f, 420.f}, {203.f, 500.f}}, PrintInk(0x8D8778));
    S.Disc({203.f, 408.f}, 25.f, PrintInk(0xA9A393)); S.Disc({194.f, 400.f}, 8.f, NewsPaper, .6f);
    S.Word(TEXT("CREAM"), 244.f, 360.f, 384.f, 26.f, NewsBlack, .1f, true); S.Text(246.f, 424.f, 358.f, 500.f, NewsBlack, 29u, 7.f);
    // The other page: the crossword, the weather, the small advertisements.
    uint32 Seed = 91u;
    S.Word(TEXT("CROSSWORD"), 398.f, 566.f, 36.f, 14.f, NewsBlack, .09f, true);
    S.Box(398.f, 58.f, 566.f, 226.f, PrintInk(0xE4DECE));
    for (int32 Y = 0; Y < 12; ++Y) for (int32 X = 0; X < 12; ++X) if (PrintDice(Seed) < .23f) S.Box(398.f + 14.f * X, 58.f + 14.f * Y, 412.f + 14.f * X, 72.f + 14.f * Y, NewsBlack);
    for (int32 I = 0; I <= 12; ++I) { S.Box(398.f, 57.5f + 14.f * I, 566.f, 58.5f + 14.f * I, NewsBlack); S.Box(397.5f + 14.f * I, 58.f, 398.5f + 14.f * I, 226.f, NewsBlack); }
    S.Text(398.f, 234.f, 478.f, 300.f, NewsBlack, 30u); S.Text(488.f, 234.f, 566.f, 300.f, NewsBlack, 31u);
    S.Word(TEXT("WEATHER"), 578.f, 754.f, 36.f, 14.f, NewsBlack, .09f, true);
    for (int32 I = 0; I < 3; ++I)
    {
        const float X = 610.f + 56.f * I;
        S.Frame(582.f + 57.f * I, 58.f, 636.f + 57.f * I, 142.f, 1.f, NewsBlack);
        for (int32 K = 0; K < 8; ++K) S.Line({X, 88.f}, {X + 19.f * FMath::Cos(PI * K / 4.f), 88.f + 19.f * FMath::Sin(PI * K / 4.f)}, 1.1f, NewsBlack);
        S.Disc({X, 88.f}, 12.f, NewsPaper); S.Disc({X, 88.f}, 10.f, PrintInk(0x8D8778));
        S.Word(I == 0 ? TEXT("34") : I == 1 ? TEXT("35") : TEXT("33"), X - 20.f, X + 20.f, 116.f, 16.f, NewsBlack, .1f);
    }
    S.Text(578.f, 152.f, 754.f, 300.f, NewsBlack, 32u);
    S.Box(398.f, 308.f, 754.f, 309.f, NewsBlack);
    for (int32 I = 0; I < 6; ++I)
    {
        const float X = 398.f + 121.f * (I % 3), Y = 318.f + 101.f * (I / 3);
        static const TCHAR* const Offers[] = {TEXT("DANCE"), TEXT("BOATS"), TEXT("ROOMS"), TEXT("RADIOS"), TEXT("TACOS"), TEXT("PIANOS")};
        const bool bBlack = I == 1 || I == 3;
        if (bBlack) S.Box(X, Y, X + 114.f, Y + 95.f, NewsBlack); else S.Frame(X, Y, X + 114.f, Y + 95.f, 1.5f, NewsBlack);
        S.Word(Offers[I], X + 8.f, X + 106.f, Y + 10.f, 26.f, bBlack ? NewsPaper : NewsBlack, .1f, true);
        S.Text(X + 9.f, Y + 48.f, X + 105.f, Y + 87.f, bBlack ? NewsPaper : NewsBlack, 40u + I, 6.f);
    }
}

void PrintMapFront(const FPrintSide& S)
{
    const auto Coast = [](float Y) { return 604.f + 17.f * FMath::Sin(Y / 88.f + .4f) + 5.f * FMath::Sin(Y / 31.f); };
    const auto Bay = [](float Y) { return 74.f + 24.f * FMath::Sin(Y / 73.f + 1.1f) + 8.f * FMath::Sin(Y / 24.f); };
    const FPrintInk Land = PrintInk(0xEDE3C8), Water = PrintInk(0x9CC9DB), Sand = PrintInk(0xF2D894), Casing = PrintInk(0xA79C84), Road = PrintInk(0xFAF7EE), Main = PrintInk(0xEDAE3E), Red = PrintInk(0xCF2A25), Blue = PrintInk(0x2D6C8C), Ink = PrintInk(0x35322C);
    for (int32 Y = 0; Y < PrintHigh; ++Y)
    {
        const float East = Coast(Y), West = Bay(Y);
        for (int32 X = 0; X < PrintWide; ++X)
        {
            const float D = FMath::Max(X - East, West - X), Ring = FMath::Abs(FMath::Frac(D / 26.f) - .5f) * 26.f;
            S.Mix(X, Y, D > 0.f ? Ring < .8f && D < 110.f ? PrintInk(0xBCDCE8) : Water : X > East - 26.f ? Sand : Land, 1.f);
            if (FMath::Abs(D) < 1.3f) S.Mix(X, Y, Blue, .75f);
        }
    }
    // The blocks with their houses, the parks, and then the streets between them.
    static constexpr float Avenues[] = {150.f, 202.f, 258.f, 316.f, 372.f, 430.f, 486.f, 540.f};
    constexpr float First = 34.f, Step = 46.f;
    uint32 Seed = 5u;
    for (int32 R = 0; R < 10; ++R)
        for (int32 C = 0; C < 7; ++C)
        {
            const float X0 = Avenues[C] + 7.f, X1 = Avenues[C + 1] - 7.f, Y0 = First + Step * R + 6.f, Y1 = Y0 + Step - 12.f;
            const bool bPark = (R == 3 && (C == 2 || C == 3)) || (R == 7 && C == 5) || (R == 0 && C == 0) || (R == 8 && C == 1);
            S.Box(X0, Y0, X1, Y1, PrintInk(bPark ? 0xA6CB88 : 0xDDCFAD));
            if (bPark) { for (int32 K = 0; K < 9; ++K) S.Disc({FMath::Lerp(X0 + 4.f, X1 - 4.f, PrintDice(Seed)), FMath::Lerp(Y0 + 4.f, Y1 - 4.f, PrintDice(Seed))}, 2.6f, PrintInk(0x6FA25A)); continue; }
            for (float X = X0 + 2.f; X < X1 - 8.f; )
            {
                const float Wide = 6.f + 9.f * PrintDice(Seed);
                for (const float Y : {Y0 + 2.f, Y1 - 13.f}) if (PrintDice(Seed) < .84f) S.Box(X, Y, FMath::Min(X1 - 2.f, X + Wide), Y + 11.f, PrintInk(PrintDice(Seed) < .15f ? 0xD98B6B : 0xC4B391));
                X += Wide + 2.f;
            }
        }
    struct FWay { FPrintAt A, B; bool bMain; };
    TArray<FWay> Ways;
    for (int32 R = 0; R <= 10; ++R) Ways.Add({{R == 4 || R == 8 ? 0.f : Bay(First + Step * R) + 12.f, First + Step * R}, {Coast(First + Step * R) - 34.f, First + Step * R}, R == 4 || R == 8});
    for (int32 C = 0; C < 7; ++C) Ways.Add({{Avenues[C], 6.f}, {Avenues[C], 522.f}, C == 3});
    Ways.Add({{150.f, 494.f}, {372.f, 218.f}, true});
    for (int32 I = 0; I < 26; ++I) { const float Y = I * 20.f + 2.f; Ways.Add({{Coast(Y) - 40.f, Y}, {Coast(Y + 20.f) - 40.f, Y + 20.f}, true}); }
    for (const bool bMain : {false, true})
    {
        for (const FWay& Each : Ways) if (Each.bMain == bMain) S.Line(Each.A, Each.B, bMain ? 6.f : 4.f, Casing);
        for (const FWay& Each : Ways) if (Each.bMain == bMain) S.Line(Each.A, Each.B, bMain ? 4.6f : 2.9f, bMain ? Main : Road);
    }
    S.Word(TEXT("OCEAN DRIVE"), 60.f, 210.f, Coast(130.f) - 46.f, 9.f, Ink, .08f, false, true);
    S.Word(TEXT("PALM AVENUE"), 330.f, 480.f, 311.5f, 9.f, Ink, .08f, false, true);
    S.Word(TEXT("BAY"), 12.f, 60.f, 300.f, 17.f, Blue, .08f);
    S.Word(TEXT("OCEAN"), 190.f, 380.f, 664.f, 34.f, PrintInk(0xD3E9F0), .09f, true, true);
    S.Word(TEXT("BEACH"), 240.f, 330.f, Coast(285.f) - 24.f, 11.f, PrintInk(0xA5702A), .085f, false, true);
    // The names in the margin, as on every map.
    S.Box(0.f, 0.f, 768.f, 13.f, PrintInk(0xF3EFE3)); S.Box(0.f, 515.f, 768.f, 528.f, PrintInk(0xF3EFE3)); S.Box(0.f, 0.f, 13.f, 528.f, PrintInk(0xF3EFE3)); S.Box(755.f, 0.f, 768.f, 528.f, PrintInk(0xF3EFE3));
    S.Frame(12.f, 12.f, 756.f, 516.f, 1.2f, Ink);
    for (int32 I = 0; I < 8; ++I) { const TCHAR Name[2] = {TCHAR('A' + I), 0}; S.Word(Name, 12.f + 93.f * I, 105.f + 93.f * I, 3.f, 7.f, Ink, .09f); if (I) S.Box(12.f + 93.f * I, 12.f, 12.6f + 93.f * I, 516.f, Blue, .35f); }
    for (int32 I = 0; I < 6; ++I) { const TCHAR Name[2] = {TCHAR('1' + I), 0}; S.Word(Name, 2.f, 11.f, 50.f + 84.f * I, 7.f, Ink, .09f); if (I) S.Box(12.f, 12.f + 84.f * I, 756.f, 12.6f + 84.f * I, Blue, .35f); }
    // The rose, the title, the scale.
    const FPrintAt Rose{704.f, 74.f};
    for (int32 I = 0; I < 8; ++I)
    {
        const float A = PI * I / 4.f, L = I % 2 ? 19.f : 34.f, X = FMath::Sin(A), Y = -FMath::Cos(A);
        S.Shape(TArray<FPrintAt>{{Rose.X + X * L, Rose.Y + Y * L}, {Rose.X - Y * 5.f, Rose.Y + X * 5.f}, {Rose.X, Rose.Y}}, Ink);
        S.Shape(TArray<FPrintAt>{{Rose.X + X * L, Rose.Y + Y * L}, {Rose.X + Y * 5.f, Rose.Y - X * 5.f}, {Rose.X, Rose.Y}}, PrintInk(0xF7F3E8));
    }
    S.Word(TEXT("N"), 694.f, 714.f, 24.f, 11.f, Ink, .1f);
    S.Box(640.f, 420.f, 750.f, 510.f, PrintInk(0xF7F3E8)); S.Frame(640.f, 420.f, 750.f, 510.f, 2.f, Red);
    S.Word(TEXT("BEACH CITY"), 648.f, 742.f, 430.f, 17.f, Red, .1f, true);
    S.Word(TEXT("STREET MAP"), 652.f, 738.f, 455.f, 10.f, Ink, .085f, true);
    for (int32 I = 0; I < 4; ++I) S.Box(654.f + 20.f * I, 478.f, 674.f + 20.f * I, 483.f, I % 2 ? Ink : Road);
    S.Frame(654.f, 478.f, 734.f, 483.f, .8f, Ink); S.Text(654.f, 489.f, 736.f, 502.f, Ink, 77u);
    // Where he wants to go, in felt pen.
    FPrintAt Last{0.f, 0.f};
    for (int32 I = 0; I <= 40; ++I)
    {
        const float A = -1.f + 2.12f * PI * I / 40.f, R = 1.f + .055f * FMath::Sin(A * 1.7f) + .0022f * I;
        const FPrintAt P{459.f + 46.f * R * FMath::Cos(A), 241.f + 35.f * R * FMath::Sin(A)};
        if (I) S.Line(Last, P, 2.3f, Red, .92f);
        Last = P;
    }
    static constexpr FPrintAt Path[] = {{258.f, 402.f}, {259.f, 356.f}, {300.f, 311.f}, {345.f, 262.f}, {374.f, 236.f}, {412.f, 239.f}};
    for (int32 I = 0; I + 1 < int32(UE_ARRAY_COUNT(Path)); ++I) S.Line(Path[I], Path[I + 1], 1.9f, Red, .9f);
    S.Line({400.f, 230.f}, {413.f, 239.f}, 1.9f, Red, .9f); S.Line({401.f, 249.f}, {413.f, 239.f}, 1.9f, Red, .9f);
    S.Line({249.f, 393.f}, {267.f, 412.f}, 2.2f, Red, .92f); S.Line({267.f, 392.f}, {249.f, 412.f}, 2.2f, Red, .92f);
}

void PrintMapBack(const FPrintSide& S)
{
    const FPrintInk Teal = PrintInk(0x137A7F), Coral = PrintInk(0xE4583F), Ink = PrintInk(0x35322C), Sheet = PrintInk(0xECE6D6), White = PrintInk(0xFBF6EA);
    S.Box(0.f, 0.f, 768.f, 528.f, Sheet);
    // Eight panels, the cover among them.
    PrintPhoto(S, 576.f, 0.f, 768.f, 264.f, 0, true, 51u);
    S.Word(TEXT("BEACH CITY"), 590.f, 754.f, 20.f, 30.f, White, .1f, true);
    S.Word(TEXT("MAP AND GUIDE"), 604.f, 740.f, 60.f, 12.f, White, .09f, true);
    S.Box(384.f, 0.f, 576.f, 264.f, Teal);
    S.Word(TEXT("WELCOME"), 398.f, 562.f, 18.f, 24.f, White, .1f, true);
    PrintPhoto(S, 398.f, 56.f, 562.f, 150.f, 2, true, 52u);
    S.Text(400.f, 162.f, 560.f, 250.f, White, 53u, 6.f);
    S.Word(TEXT("BY BOAT"), 206.f, 370.f, 18.f, 20.f, Coral, .1f);
    PrintPhoto(S, 206.f, 50.f, 370.f, 150.f, 1, true, 54u);
    S.Text(206.f, 160.f, 370.f, 252.f, Ink, 55u);
    S.Word(TEXT("STREETS"), 14.f, 178.f, 18.f, 20.f, Teal, .1f);
    S.Text(14.f, 50.f, 90.f, 252.f, Ink, 56u); S.Text(102.f, 50.f, 178.f, 252.f, Ink, 57u);
    PrintPhoto(S, 14.f, 282.f, 178.f, 390.f, 4, true, 58u);
    S.Word(TEXT("CARS TO RENT"), 14.f, 178.f, 400.f, 17.f, Coral, .1f, true);
    S.Text(14.f, 428.f, 178.f, 512.f, Ink, 59u, 6.f);
    S.Box(192.f, 264.f, 384.f, 528.f, PrintInk(0xF2B441));
    S.Word(TEXT("DINE"), 208.f, 368.f, 284.f, 46.f, PrintInk(0x7A2A1C), .11f, true);
    S.Word(TEXT("AND DANCE"), 208.f, 368.f, 342.f, 24.f, PrintInk(0x7A2A1C), .1f, true);
    S.Disc({288.f, 424.f}, 38.f, White); S.Disc({288.f, 424.f}, 26.f, PrintInk(0xE8DFCB)); S.Disc({288.f, 424.f}, 15.f, Coral);
    S.Line({232.f, 394.f}, {232.f, 456.f}, 2.6f, PrintInk(0x7A2A1C)); S.Line({344.f, 394.f}, {344.f, 456.f}, 2.6f, PrintInk(0x7A2A1C)); S.Text(216.f, 478.f, 360.f, 512.f, PrintInk(0x7A2A1C), 60u, 6.f);
    S.Word(TEXT("ON THE BEACH"), 398.f, 562.f, 282.f, 17.f, Teal, .1f, true);
    S.Text(398.f, 310.f, 474.f, 512.f, Ink, 61u); S.Text(486.f, 310.f, 562.f, 398.f, Ink, 62u);
    PrintPhoto(S, 486.f, 408.f, 562.f, 512.f, 3, true, 63u);
    S.Box(576.f, 264.f, 768.f, 528.f, Coral);
    S.Word(TEXT("HOTELS"), 592.f, 752.f, 284.f, 30.f, White, .1f, true);
    for (int32 I = 0; I < 5; ++I) { S.Disc({600.f, 338.f + 36.f * I}, 6.f, White); S.Text(616.f, 331.f + 36.f * I, 748.f, 348.f + 36.f * I, White, 70u + I, 7.f); }
}
}

void PalmPrint::Draw(TArray<TArray<FColor>>& Mips)
{
    Mips.Reset();
    TArray<FColor> Dots;
    Dots.Init(FColor(216, 209, 190, 255), Wide * High * Sides);
    PrintNewsOutside({Dots, High * NewsOutside});
    PrintNewsInside({Dots, High * NewsInside});
    PrintMapFront({Dots, High * MapFront});
    PrintMapBack({Dots, High * MapBack});
    const float Half[] = {High * .5f}, Quarters[] = {Wide * .25f, Wide * .5f, Wide * .75f}, Spine[] = {Wide * .5f};
    for (const int32 Side : {NewsOutside, NewsInside}) PrintFolds({Dots, High * Side}, Spine, Half, .13f);
    for (const int32 Side : {MapFront, MapBack}) PrintFolds({Dots, High * Side}, Quarters, Half, .2f);
    uint32 Seed = 1u;
    for (FColor& D : Dots)         // the grain of the paper
    {
        const float Grain = .975f + .05f * PrintDice(Seed);
        D = FColor(uint8(FMath::Min(255.f, D.R * Grain)), uint8(FMath::Min(255.f, D.G * Grain)), uint8(FMath::Min(255.f, D.B * Grain)), 255);
    }
    FIntPoint Now(Wide, High * Sides);
    Mips.Add(MoveTemp(Dots));
    while (Now.X > 1 || Now.Y > 1)
    {
        const FIntPoint Next(FMath::Max(1, Now.X / 2), FMath::Max(1, Now.Y / 2));
        TArray<FColor> Small;
        Small.SetNumUninitialized(Next.X * Next.Y);
        const TArray<FColor>& Big = Mips.Last();
        for (int32 Y = 0; Y < Next.Y; ++Y)
            for (int32 X = 0; X < Next.X; ++X)
            {
                int32 R = 2, G = 2, B = 2;
                for (int32 K = 0; K < 4; ++K)
                {
                    const FColor& C = Big[FMath::Min(Y * 2 + (K >> 1), Now.Y - 1) * Now.X + FMath::Min(X * 2 + (K & 1), Now.X - 1)];
                    R += C.R; G += C.G; B += C.B;
                }
                Small[Y * Next.X + X] = FColor(uint8(R / 4), uint8(G / 4), uint8(B / 4), 255);
            }
        Mips.Add(MoveTemp(Small));
        Now = Next;
    }
}
