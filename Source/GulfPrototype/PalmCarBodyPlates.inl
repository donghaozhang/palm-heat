// Number plates, all of them drawn here: of a state that is on no map, with a sun of its own and numbers that nobody has. Only sums, like PalmCarBodyShapes.inl, which has to come first.

namespace PalmCarShapes
{
struct FNumber { const TCHAR* Text; int32 Look; };      // Look 0: of the state, 1: the ones before those, 2: of the city
const FNumber Numbers[] = {
    { TEXT("HEAT 86"), 0 },                                 // his
    { TEXT("CITY 417"), 2 }, { TEXT("CITY 452"), 2 },       // the police
    { TEXT("CAB 207"), 1 }, { TEXT("CAB 318"), 1 },
    { TEXT("WAV 07"), 0 }, { TEXT("HAWK 23"), 1 }, { TEXT("STAR 88"), 0 },       // club cars
    { TEXT("KTR 47B"), 0 }, { TEXT("BZN 82J"), 1 }, { TEXT("LMV 15K"), 0 }, { TEXT("DWP 63R"), 0 }, { TEXT("HJX 29C"), 1 }, { TEXT("RQN 74T"), 0 }, { TEXT("VKB 58M"), 0 },
};
constexpr int32 NumberCount = UE_ARRAY_COUNT(Numbers), FirstClub = 5, NumbersOfOthers = FirstClub + 3, PlateWide = 512, PlateHigh = 256;

/** A letter as strokes on a grid of four by six from its upper left corner: two digits are a point, a space lifts the pen. */
inline const char* Strokes(TCHAR Letter)
{
    static const char* const Letters[] = { "0602204246 0444", "0333444536060030414233", "4130100105163645", "00304145360600", "40000646 0333", "400006 0333", "41301001051636454323", "0006 4046 0343",
        "2026", "4045361605", "0006 400346", "000646", "0600234046", "06004640", "100105163645413010", "06003041423303", "100105163645413010 2446", "06003041423303 2346", "413010010213334445361605",
        "0040 2026", "000516364540", "002640", "0016233640", "0046 4006", "002340 2326", "00400646" };
    static const char* const Digits[] = { "100105163645413010", "112026", "01103041420646", "0110304142334445361605 1333", "36300444", "400003334445361605", "4130100105163645443303", "004016",
        "13020110304142331304051636454433", "4313020110304145361605" };
    return Letter >= TEXT('A') && Letter <= TEXT('Z') ? Letters[Letter - TEXT('A')] : Letter >= TEXT('0') && Letter <= TEXT('9') ? Digits[Letter - TEXT('0')] : "";
}

/** How much of each dot the pen covers. Wide and High: one letter. */
inline void Write(TArray<float>& Ink, const TCHAR* Text, float Middle, float Top, float Wide, float High, float Thick)
{
    const auto Step = [Wide](TCHAR C) { return (C == TEXT(' ') ? .7f : C == TEXT('I') ? .95f : 1.55f) * Wide; };
    float X = 0.f;
    for (const TCHAR* C = Text; *C; ++C) X += Step(*C);
    X = Middle - .5f * (X - .55f * Wide);
    for (const TCHAR* C = Text; *C; X += Step(*C), ++C)
    {
        bool bDown = false;
        FVector2f Was(0.f, 0.f);
        for (const char* At = Strokes(*C); *At; )
        {
            if (*At == ' ') { bDown = false; ++At; continue; }
            const FVector2f To(X + ((At[0] - '0') * .25f - (*C == TEXT('I') ? .3f : 0.f)) * Wide, Top + (At[1] - '0') * High / 6.f);
            At += 2;
            if (bDown)
            {
                const FVector2f Way = To - Was;
                const float Reach = .5f * Thick + 1.f, Long = FMath::Max(Way.X * Way.X + Way.Y * Way.Y, 1.e-3f);
                const int32 X0 = FMath::Max(0, FMath::FloorToInt32(FMath::Min(Was.X, To.X) - Reach)), X1 = FMath::Min(PlateWide - 1, FMath::CeilToInt32(FMath::Max(Was.X, To.X) + Reach));
                const int32 Y0 = FMath::Max(0, FMath::FloorToInt32(FMath::Min(Was.Y, To.Y) - Reach)), Y1 = FMath::Min(PlateHigh - 1, FMath::CeilToInt32(FMath::Max(Was.Y, To.Y) + Reach));
                for (int32 J = Y0; J <= Y1; ++J)
                    for (int32 I = X0; I <= X1; ++I)
                    {
                        const float PX = I - Was.X, PY = J - Was.Y, A = FMath::Clamp((PX * Way.X + PY * Way.Y) / Long, 0.f, 1.f), DX = PX - A * Way.X, DY = PY - A * Way.Y;
                        float& Dot = Ink[J * PlateWide + I];
                        Dot = FMath::Max(Dot, FMath::Clamp(.5f * Thick + .5f - FMath::Sqrt(DX * DX + DY * DY), 0.f, 1.f));
                    }
            }
            Was = To;
            bDown = true;
        }
    }
}

/** Stamped metal: the number stands out of it and has the light on its upper left. In the corners, outside of the plate, it is as dark as its holder. */
inline void DrawPlate(const FNumber& Number, FLevels& Levels)
{
    constexpr int32 Dots = PlateWide * PlateHigh;
    const auto Clear = [] { TArray<float> Empty; Empty.Init(0.f, Dots); return Empty; };
    TArray<float> Big = Clear(), Small = Clear(), Year = Clear();
    int32 Letters = 0, Gaps = 0;
    for (const TCHAR* C = Number.Text; *C; ++C) ++(*C == TEXT(' ') ? Gaps : Letters);
    const float Wide = FMath::Min(48.f, 428.f / (1.55f * Letters + .7f * Gaps - .55f));
    Write(Big, Number.Text, 256.f, 82.f, Wide, 104.f, 14.f);
    Write(Small, TEXT("CORALINA"), 256.f, 24.f, 19.f, 27.f, 5.4f);
    Write(Small, Number.Look == 2 ? TEXT("CITY VEHICLE") : TEXT("SUNSET COAST"), 256.f, 216.f, 11.f, 17.f, 3.4f);
    if (Number.Look != 2) Write(Year, TEXT("86"), 460.f, 211.f, 12.f, 20.f, 4.f);

    const bool bSun = Number.Look == 0;
    const FLinearColor Dark(.012f, .012f, .013f, 1.f), Ground = bSun ? FLinearColor(.78f, .75f, .66f, 1.f) : Number.Look == 1 ? FLinearColor(.76f, .60f, .24f, 1.f) : FLinearColor(.76f, .77f, .78f, 1.f);
    const FLinearColor Pen = bSun ? FLinearColor(.010f, .050f, .075f, 1.f) : Number.Look == 1 ? FLinearColor(.012f, .055f, .022f, 1.f) : FLinearColor(.012f, .022f, .125f, 1.f);
    const FLinearColor Title = bSun ? FLinearColor(.50f, .045f, .035f, 1.f) : Pen, Glow(.86f, .36f, .10f, 1.f), Seal(.62f, .07f, .018f, 1.f), Paper(.80f, .78f, .72f, 1.f), Steel(.34f, .34f, .35f, 1.f);
    const auto Rim = [](float X, float Y, float In, float Round)        // how far outside of a frame with round corners
    {
        const float A = FMath::Abs(X - 255.5f) - (256.f - In - Round), B = FMath::Abs(Y - 127.5f) - (128.f - In - Round), P = FMath::Max(A, 0.f), Q = FMath::Max(B, 0.f);
        return FMath::Sqrt(P * P + Q * Q) + FMath::Min(FMath::Max(A, B), 0.f) - Round;
    };
    const auto Edge = [&Rim](int32 X, int32 Y) { return FMath::Clamp(2.6f - FMath::Abs(Rim(float(X), float(Y), 10.f, 14.f)), 0.f, 1.f); };
    const auto Tall = [&](int32 X, int32 Y)
    {
        const int32 I = FMath::Clamp(X, 0, PlateWide - 1), J = FMath::Clamp(Y, 0, PlateHigh - 1), At = J * PlateWide + I;
        return FMath::Max3(Big[At], .5f * Small[At], .7f * Edge(I, J));
    };
    TArray<FColor>& Out = Levels.AddDefaulted_GetRef();
    Out.SetNumUninitialized(Dots);
    for (int32 Y = 0; Y < PlateHigh; ++Y)
        for (int32 X = 0; X < PlateWide; ++X)
        {
            const int32 At = Y * PlateWide + X;
            FLinearColor Colour = Ground;
            if (bSun)       // it goes down behind the number, and the lower part of it lies in stripes on the water
            {
                Colour = FMath::Lerp(Colour, Glow, .5f * FMath::SmoothStep(120.f, 256.f, float(Y)));
                const float DX = X - 255.5f, DY = Y - 140.f, Disc = FMath::Clamp(68.5f - FMath::Sqrt(DX * DX + DY * DY), 0.f, 1.f);
                if (DY < 6.f || FMath::Frac(DY / 15.f) > .42f) Colour = FMath::Lerp(Colour, Glow, .62f * Disc);
            }
            Colour = FMath::Lerp(Colour, Pen, .85f * Edge(X, Y));
            Colour = FMath::Lerp(Colour, Title, Small[At]);
            Colour = FMath::Lerp(Colour, Pen, Big[At]);
            if (Number.Look != 2 && X >= 435 && X < 485 && Y >= 203 && Y < 239) Colour = FMath::Lerp(Seal, Paper, Year[At]);
            const float Light = Tall(X + 2, Y + 2) - Tall(X - 2, Y - 2);
            Colour = Light > 0.f ? FMath::Lerp(Colour, FLinearColor(1.f, 1.f, 1.f, 1.f), .5f * Light) : Colour * (1.f + .6f * Light);
            for (const float Side : { 96.f, 416.f })
                for (const float High : { 25.f, 231.f })
                {
                    const float DX = X - Side, DY = Y - High, Far = FMath::Sqrt(DX * DX + DY * DY);
                    if (Far > 12.f) continue;
                    Colour = FMath::Lerp(Colour, Dark, .7f * FMath::Clamp(11.5f - Far, 0.f, 1.f));
                    if (Far < 9.f) Colour = FMath::Abs(DX + .5f * DY) < 1.4f ? Dark : Steel * (1.f - .045f * (DX + DY));
                }
            Colour = FMath::Lerp(Colour, Dark, FMath::Clamp(Rim(float(X), float(Y), 0.f, 18.f) + .5f, 0.f, 1.f));
            Colour.A = 1.f;
            Out[At] = Colour.ToFColor(true);
        }
    Halve(Levels, PlateWide, PlateHigh);
}

/** Where the blank one of the model is, with its frame: how far ahead its lower and its upper edge, how high they are, and half its width. */
struct FHold { double FootX, TopX, Foot, Top, Half; };
const FHold Holds[][2] = {
    { { -216.95, -216.95, 73.2, 87.3, 28.7 }, { 227.88, 227.86, 44.95, 59.05, 28.7 } },      // Sedan, behind and ahead
    { { -234.95, -234.4, 39.65, 52.7, 26.6 }, { 229.45, 229.45, 36.05, 49.1, 26.6 } },
    { { -192.6, -191.95, 36.85, 50.95, 28.7 }, { 200.4, 200.4, 27.55, 41.6, 28.7 } },
    { { -269.2, -268.9, 89.42, 103.62, 29. }, { 279.85, 279.85, 48.2, 62.4, 29. } },
    { { -249., -248.75, 89.25, 103.45, 29. }, { 258.05, 258.05, 48.2, 62.4, 29. } },
};

/** A dark holder over all of the blank one, and on it a plate as they are made there, twice as wide as high. Where its picture goes is told in what other parts have for rough and metal. */
inline void FillPlate(int32 Car, bool bAhead, FPart& Part)
{
    const FHold& Hold = Holds[Car][bAhead];
    const double Way = bAhead ? 1. : -1., High = Hold.Top - Hold.Foot, Tall = High * .5 - .1, Plate = Tall * 2.;
    constexpr int32 Round = 17;
    const auto Ring = [&](TArray<FVector>& Into, double Wide, double Half, double Corner, double Out)
    {
        for (int32 I = 0; I < Round; ++I)
        {
            const int32 K = I % 16, Q = K / 4;
            const double Turn = UE_DOUBLE_PI * .5 * (Q + (K % 4) / 3.), Over = (Q == 0 || Q == 3 ? 1. : -1.) * (Wide - Corner) + Corner * FMath::Cos(Turn), Up = (Q < 2 ? 1. : -1.) * (Half - Corner) + Corner * FMath::Sin(Turn);
            Into.Add(FVector(FMath::Lerp(Hold.FootX, Hold.TopX, Up / High + .5) + Way * Out, -Way * Over, (Hold.Foot + Hold.Top) * .5 + Up));
        }
    };
    const auto Raise = [&](double Wide, double Half, double Corner, double From, double To, double Bevel)
    {
        TArray<FVector> Side, Face;
        Ring(Side, Wide, Half, Corner, From);
        Ring(Side, Wide, Half, Corner, To - Bevel);
        Ring(Side, Wide - Bevel, Half - Bevel, Corner, To);
        Part.Sheet(Side, Round, 1., { FLinearColor(0.f, 0.f, 0.f, 1.f), .002f, .004f });
        Ring(Face, Wide - Bevel, Half - Bevel, Corner, To);
        Face.SetNum(Round - 1);
        Part.Lid(Face, FVector(Way, 0., 0.), { FLinearColor(0.f, 0.f, 0.f, 1.f), .002f, .004f });
    };
    Raise(Hold.Half + .15, High * .5 + .15, .6, -1., .14, .12);
    const int32 First = Part.Corners.Num();
    Raise(Plate, Tall, .95, .12, .42, .1);
    for (int32 I = First; I < Part.Corners.Num(); ++I)
    {
        FPart::FCorner& Each = Part.Corners[I];
        Each.Rough = float(.5 - Way * Each.P.Y / (2. * Plate));
        Each.Metal = float(.5 - (Each.P.Z - (Hold.Foot + Hold.Top) * .5) / (2. * Tall));
    }
}
}
