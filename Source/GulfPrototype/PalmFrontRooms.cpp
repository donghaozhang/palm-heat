#include "PalmFrontRooms.h"

namespace PalmFrontRooms
{
namespace
{
using FAt = FVector3f;      // X to the right as one looks in from the street, Y into the room, Z up; or a colour, as light adds up

constexpr float RoomSide = Wide * .5f;
const FAt RoomEye(0.f, -210.f, 142.f);      // from where all of it is seen

enum class EForm : uint8 { Box, Tube, Ball };
enum class EMake : uint8 { Plain, Wood, Planks, Cloth, Tile, Checks, Stone, Picture, Glow, Mirror };
enum class ESees : uint8 { Walls, Near, Light, All };

FAt Ink(uint32 Hex)
{
    const auto Part = [](uint32 Is) { const float S = float(Is & 255u) / 255.f; return S < .04f ? S / 12.92f : FMath::Pow((S + .055f) / 1.055f, 2.4f); };
    return FAt(Part(Hex >> 16), Part(Hex >> 8), Part(Hex));
}

struct FPaint
{
    EMake Make = EMake::Plain;
    FAt A = FAt(.5f), B = FAt(.5f);
    float Size = 20.f;      // of a tile, a board, a fold
    float Gloss = 0.f;      // how much of a mirror it is, seen straight on
    float Glow = 0.f;
    bool bMetal = false;
};

FPaint Flat(uint32 A, float Gloss = 0.f) { FPaint P; P.A = Ink(A); P.Gloss = Gloss; return P; }
FPaint Made(EMake Make, uint32 A, uint32 B, float Size, float Gloss = 0.f) { FPaint P; P.Make = Make; P.A = Ink(A); P.B = Ink(B); P.Size = Size; P.Gloss = Gloss; return P; }
FPaint Wood(uint32 A, uint32 B, float Gloss = .04f) { return Made(EMake::Wood, A, B, 1.f, Gloss); }
FPaint Cloth(uint32 A, float Fold = 0.f) { return Made(EMake::Cloth, A, A, Fold); }
FPaint Metal(uint32 A, float Gloss = .55f) { FPaint P = Flat(A, Gloss); P.bMetal = true; return P; }
FPaint Glow(uint32 A, float Much) { FPaint P = Flat(A); P.Make = EMake::Glow; P.Glow = Much; return P; }
FPaint Art(uint32 A, uint32 B, int32 Which) { return Made(EMake::Picture, A, B, float(Which)); }

struct FThing
{
    FAt Mid, Half, X, Y, Z;         // its own axes
    FPaint Is;
    EForm Form = EForm::Box;
    float Edge = .8f, Top = 1.f;    // over how much its edges are round, and the upper radius of a tube as part of the lower one
    uint32 Seed = 0;
    bool bNear = false, bClear = false;     // on the card; light goes through
    bool bFront = false;                    // round the window: seen from inside only
    bool bPlumb = false;                    // a box along the walls: how far it reaches then
    FAt Reach = FAt(0.f);
};

struct FShine { FAt Mid, Across, Down, Colour, Faces; float Tight = 1.f; };     // Faces: nothing, if it shines all round

struct FLuck
{
    uint32 Now;
    explicit FLuck(uint32 Seed) : Now(Seed * 747796405u + 2891336453u) {}
    float Next() { Now = Now * 1664525u + 1013904223u; uint32 N = Now; N ^= N >> 15; N *= 2246822519u; N ^= N >> 13; return float(N >> 8) * (1.f / 16777216.f); }
    float In(float A, float B) { return A + (B - A) * Next(); }
    template <int32 N> uint32 Of(const uint32 (&Each)[N]) { return Each[FMath::Min(N - 1, int32(Next() * N))]; }
};

// ---------------------------------------------------------------- what stands in a room

struct FStage
{
    TArray<FThing> Things;
    TArray<FShine> Shines;
    FAt Street = Ink(0x4A4C78) * .12f;
    float Open = 1.25f;                 // how long the picture is exposed
    bool bNear = false;
    FAt At = FAt(0.f);                  // where the piece stands that is being built, and how it is turned
    float Co = 1.f, Si = 0.f;

    void Stand(float X, float Y, float Z = 0.f, float Turn = 0.f) { At = FAt(X, Y, Z); Co = FMath::Cos(Turn * UE_PI / 180.f); Si = FMath::Sin(Turn * UE_PI / 180.f); }
    /** Against a wall, 0 the far one, 1 the left, 2 the right: one looks at it then, X to the right, and what is nearer than the wall has less than 0 of Y. */
    void On(int32 Wall, float Along, float Z = 0.f) { if (Wall == 0) Stand(Along, Deep, Z); else if (Wall == 1) Stand(-RoomSide, Along, Z, 90.f); else Stand(RoomSide, Along, Z, -90.f); }
    FAt Way(const FAt& V) const { return FAt(V.X * Co - V.Y * Si, V.X * Si + V.Y * Co, V.Z); }
    FAt To(const FAt& P) const { return At + Way(P); }

    FThing& Put(EForm Form, const FAt& Mid, const FAt& Half, const FPaint& Is, float Edge)
    {
        FThing& T = Things.AddDefaulted_GetRef();
        T.Form = Form;
        T.Mid = To(Mid);
        T.Half = Half;
        T.X = Way(FAt(1.f, 0.f, 0.f));
        T.Y = Way(FAt(0.f, 1.f, 0.f));
        T.Z = FAt(0.f, 0.f, 1.f);
        T.Is = Is;
        T.Edge = Edge;
        T.Seed = uint32(Things.Num()) * 2654435761u;
        T.bNear = bNear;
        T.bClear = Is.Make == EMake::Glow;
        return T;
    }
    FThing& Box(float X0, float Y0, float Z0, float X1, float Y1, float Z1, const FPaint& Is, float Edge = .8f)
    {
        return Put(EForm::Box, FAt(X0 + X1, Y0 + Y1, Z0 + Z1) * .5f, FAt(X1 - X0, Y1 - Y0, Z1 - Z0) * .5f, Is, Edge);
    }
    FThing& Ball(const FAt& Mid, const FAt& Half, const FPaint& Is) { return Put(EForm::Ball, Mid, Half, Is, 0.f); }
    /** From one place to another; Top: the radius there, as part of the first. */
    FThing& Rod(const FAt& A, const FAt& B, float R, const FPaint& Is, float Top = 1.f)
    {
        const FAt Long = B - A;
        FThing& T = Put(EForm::Tube, (A + B) * .5f, FAt(R, R, Long.Size() * .5f), Is, .5f);
        T.Top = Top;
        T.Z = Way(Long).GetSafeNormal();
        T.X = (FMath::Abs(T.Z.Z) > .9f ? FAt(1.f, 0.f, 0.f) : FAt(0.f, 0.f, 1.f)) ^ T.Z;
        T.X = T.X.GetSafeNormal();
        T.Y = T.Z ^ T.X;
        return T;
    }
    /** A board that lies any way: along its length and with that side up. */
    FThing& Slab(const FAt& A, const FAt& B, const FAt& Up, float Wide2, float Thick, const FPaint& Is, float Edge = .4f)
    {
        const FAt Long = B - A;
        FThing& T = Put(EForm::Box, (A + B) * .5f, FAt(Long.Size() * .5f, Wide2 * .5f, Thick * .5f), Is, Edge);
        T.X = Way(Long).GetSafeNormal();
        T.Y = (Way(Up) ^ T.X).GetSafeNormal();
        T.Z = T.X ^ T.Y;
        return T;
    }
    void Shine(const FAt& Mid, const FAt& Across, const FAt& Down, const FAt& Colour, const FAt& Faces = FAt(0.f), float Tight = 1.f)
    {
        FShine& L = Shines.AddDefaulted_GetRef();
        L.Mid = To(Mid);
        L.Across = Way(Across);
        L.Down = Way(Down);
        L.Colour = Colour;
        L.Faces = Way(Faces).GetSafeNormal();
        L.Tight = Tight;
    }
    void Bulb(const FAt& Mid, float R, const FAt& Colour) { Shine(Mid, FAt(R, 0.f, 0.f), FAt(0.f, R * .7f, R * .7f), Colour); }
};

const FPaint Chrome = Metal(0xD4D8DC, .7f), Brass = Metal(0xD0A050, .55f), Iron = Metal(0x3A3C40, .25f), White = Flat(0xEDE8DC, .03f), Black = Flat(0x17171A, .05f);
constexpr uint32 Warm = 0xFFC88C, Lamp = 0xFFD9A8, Cold = 0xE6F2FF;

void Shell(FStage& S, const FPaint& Walls, const FPaint& Floor, const FPaint& Ceiling, const FPaint& Trim, float Dado = 0.f, const FPaint& Low = FPaint())
{
    constexpr float T = 20.f, W = RoomSide;
    S.Stand(0.f, 0.f);
    S.Box(-W - T, 0.f, -T, W + T, Deep + T, 0.f, Floor, 0.f);
    S.Box(-W - T, 0.f, High, W + T, Deep + T, High + T, Ceiling, 0.f);
    S.Box(-W - T, 0.f, 0.f, -W, Deep, High, Walls, 0.f);
    S.Box(W, 0.f, 0.f, W + T, Deep, High, Walls, 0.f);
    S.Box(-W, Deep, 0.f, W, Deep + T, High, Walls, 0.f);
    for (int32 Wall = 0; Wall < 3; ++Wall)
    {
        const float Half = Wall ? Deep * .5f : W;
        S.On(Wall, Wall ? Deep * .5f : 0.f);
        if (Dado > 0.f) { S.Box(-Half, -1.2f, 0.f, Half, 0.f, Dado, Low, .3f); S.Box(-Half, -3.4f, Dado, Half, 0.f, Dado + 5.f, Trim, 1.2f); }
        S.Box(-Half, -2.6f, 0.f, Half, 0.f, 13.f, Trim, 1.f);
        S.Box(-Half, -7.f, High - 5.f, Half, 0.f, High, Trim, 2.f);
        S.Box(-Half, -3.5f, High - 12.f, Half, 0.f, High - 5.f, Trim, 2.f);
    }
}

// Lamps. How strong: 4 lights a room of this size well.
void Globe(FStage& S, float X, float Y, float Z, float R, float Much, uint32 Hex = Lamp)
{
    const bool bWas = S.bNear;
    S.bNear |= Y < 240.f;
    S.Stand(X, Y);
    S.Rod(FAt(0.f, 0.f, Z + R), FAt(0.f, 0.f, High), .8f, Brass);
    S.Rod(FAt(0.f, 0.f, High - 4.f), FAt(0.f, 0.f, High), 7.f, Brass, .8f);
    S.Rod(FAt(0.f, 0.f, Z + R - 2.f), FAt(0.f, 0.f, Z + R + 4.f), 4.f, Brass, .6f);
    S.Ball(FAt(0.f, 0.f, Z), FAt(R), Glow(Hex, 1.5f));
    S.Bulb(FAt(0.f, 0.f, Z), R, Ink(Hex) * Much);
    S.bNear = bWas;
}

void Pendant(FStage& S, float X, float Y, float Z, float R, float Much, const FPaint& Shade, uint32 Hex = Lamp)
{
    const bool bWas = S.bNear;
    S.bNear |= Y < 240.f;
    S.Stand(X, Y);
    S.Rod(FAt(0.f, 0.f, Z + R * .8f), FAt(0.f, 0.f, High), .6f, Black);
    S.Rod(FAt(0.f, 0.f, Z), FAt(0.f, 0.f, Z + R * .8f), R, Shade, .28f).bClear = true;
    S.Ball(FAt(0.f, 0.f, Z + .5f), FAt(R * .62f, R * .62f, R * .22f), Glow(Hex, 2.2f));
    S.Shine(FAt(0.f, 0.f, Z - R * .3f), FAt(R * .5f, 0.f, 0.f), FAt(0.f, R * .5f, 0.f), Ink(Hex) * Much, FAt(0.f, 0.f, -1.f), .7f);
    S.Bulb(FAt(0.f, 0.f, Z - R * .3f), R * .3f, Ink(Hex) * (Much * .16f));
    S.bNear = bWas;
}

void Tray(FStage& S, float X, float Y, float W, float D, float Much, uint32 Hex = Cold)
{
    S.Stand(X, Y);
    S.Box(-W * .5f - 3.f, -D * .5f - 3.f, High - 7.f, W * .5f + 3.f, D * .5f + 3.f, High, White, 1.f);
    S.Box(-W * .5f, -D * .5f, High - 8.f, W * .5f, D * .5f, High - 6.8f, Glow(Hex, 1.6f), .2f);
    S.Shine(FAt(0.f, 0.f, High - 9.f), FAt(W * .5f, 0.f, 0.f), FAt(0.f, D * .5f, 0.f), Ink(Hex) * Much, FAt(0.f, 0.f, -1.f), .8f);
}

/** On whatever stands there: foot, neck and a shade that glows. */
void Reading(FStage& S, const FAt& Foot, float Tall2, float R, float Much, const FPaint& Body, uint32 Shade = 0xFFDCA8)
{
    S.Rod(Foot, Foot + FAt(0.f, 0.f, 2.f), R * .55f, Body, .8f);
    S.Ball(Foot + FAt(0.f, 0.f, Tall2 * .24f), FAt(R * .34f, R * .34f, Tall2 * .22f), Body);
    S.Rod(Foot + FAt(0.f, 0.f, Tall2 * .4f), Foot + FAt(0.f, 0.f, Tall2 * .66f), .9f, Brass);
    S.Rod(Foot + FAt(0.f, 0.f, Tall2 * .6f), Foot + FAt(0.f, 0.f, Tall2), R, Glow(Shade, .95f), .66f);
    S.Bulb(Foot + FAt(0.f, 0.f, Tall2 * .8f), R * .7f, Ink(Lamp) * Much);
}

void Standing(FStage& S, float X, float Y, float Much, const FPaint& Body = Brass)
{
    S.Stand(X, Y);
    S.Rod(FAt(0.f), FAt(0.f, 0.f, 3.f), 15.f, Body, .85f);
    S.Rod(FAt(0.f, 0.f, 3.f), FAt(0.f, 0.f, 150.f), 1.3f, Body);
    S.Rod(FAt(0.f, 0.f, 138.f), FAt(0.f, 0.f, 168.f), 23.f, Glow(0xFFDCA8, .95f), .62f);
    S.Bulb(FAt(0.f, 0.f, 152.f), 14.f, Ink(Lamp) * Much);
}

/** From the ceiling at something, as over a picture. */
void Spot(FStage& S, const FAt& From, const FAt& At, float Much, uint32 Hex = Lamp, float Tight = 9.f)
{
    S.Stand(0.f, 0.f);
    const FAt Way = (At - From).GetSafeNormal();
    S.Rod(FAt(From.X, From.Y, High), From, .8f, Black);
    S.Rod(From - Way * 6.f, From + Way * 8.f, 4.5f, Black, 1.15f).bClear = true;
    S.Ball(From + Way * 8.f, FAt(3.6f), Glow(Hex, 2.5f));
    S.Shine(From + Way * 9.f, FAt(3.f, 0.f, 0.f), FAt(0.f, 3.f, 0.f), Ink(Hex) * Much, Way, Tight);
}

// Furniture. Its front is where Y is less.
void Sofa(FStage& S, float W, const FPaint& Is, const FPaint& Legs, uint32 Pillow = 0)
{
    const float H = W * .5f;
    for (const float X : {-H + 6.f, H - 6.f}) for (const float Y : {-34.f, 34.f}) S.Rod(FAt(X, Y, 0.f), FAt(X, Y, 14.f), 2.2f, Legs);
    S.Box(-H, -40.f, 13.f, H, 42.f, 32.f, Is, 3.f);
    S.Box(-H, 20.f, 20.f, H, 42.f, 80.f, Is, 6.f);
    for (const float X : {-H, H - 17.f}) S.Box(X, -42.f, 14.f, X + 17.f, 38.f, 58.f, Is, 6.f);
    const int32 Seats = FMath::Max(1, FMath::RoundToInt32((W - 34.f) / 62.f));
    const float Each = (W - 34.f) / Seats;
    for (int32 I = 0; I < Seats; ++I)
    {
        S.Box(-H + 17.4f + I * Each, -41.f, 31.f, -H + 16.6f + (I + 1) * Each, 22.f, 45.f, Is, 4.5f);
        S.Box(-H + 17.8f + I * Each, 8.f, 44.f, -H + 16.2f + (I + 1) * Each, 26.f, 76.f, Is, 6.f);
    }
    if (Pillow) for (const float X : {-H + 32.f, H - 34.f}) { S.Ball(FAt(X, 2.f, 57.f), FAt(15.f, 7.f, 14.f), Cloth(Pillow)); if (W < 100.f) break; }
}

void Chair(FStage& S, const FPaint& Seat, const FPaint& Legs, float Back = 82.f)
{
    for (const float X : {-18.f, 18.f}) { S.Rod(FAt(X * 1.08f, -19.f, 0.f), FAt(X, -16.f, 44.f), 1.6f, Legs); S.Rod(FAt(X * 1.08f, 21.f, 0.f), FAt(X, 17.f, 44.f), 1.6f, Legs); S.Rod(FAt(X, 17.f, 44.f), FAt(X * .95f, 22.f, Back), 1.5f, Legs); }
    S.Box(-20.f, -20.f, 43.f, 20.f, 19.f, 48.f, Seat, 2.f);
    S.Box(-18.f, 18.5f, Back - 26.f, 18.f, 22.5f, Back, Seat, 2.f);
}

void Stool(FStage& S, const FPaint& Seat, float H = 74.f)
{
    S.Rod(FAt(0.f), FAt(0.f, 0.f, 2.5f), 17.f, Chrome, .8f);
    S.Rod(FAt(0.f), FAt(0.f, 0.f, H - 6.f), 2.2f, Chrome);
    S.Rod(FAt(0.f, 0.f, 24.f), FAt(0.f, 0.f, 26.f), 13.f, Chrome);
    S.Rod(FAt(0.f, 0.f, H - 7.f), FAt(0.f, 0.f, H - 4.f), 17.f, Chrome);
    S.Rod(FAt(0.f, 0.f, H - 4.f), FAt(0.f, 0.f, H + 2.f), 17.5f, Seat, .94f);
}

void Round(FStage& S, float R, float H, const FPaint& Top, const FPaint& Leg)
{
    S.Rod(FAt(0.f), FAt(0.f, 0.f, 3.f), R * .55f, Leg, .7f);
    S.Rod(FAt(0.f), FAt(0.f, 0.f, H - 3.f), 3.2f, Leg);
    S.Rod(FAt(0.f, 0.f, H - 3.f), FAt(0.f, 0.f, H), R, Top);
}

void Table(FStage& S, float W, float D, float H, const FPaint& Is)
{
    for (const float X : {-W * .5f + 5.f, W * .5f - 5.f}) for (const float Y : {-D * .5f + 5.f, D * .5f - 5.f}) S.Rod(FAt(X, Y, H - 3.f), FAt(X, Y, 0.f), 2.8f, Is, .6f);
    S.Box(-W * .5f + 4.f, -D * .5f + 4.f, H - 10.f, W * .5f - 4.f, D * .5f - 4.f, H - 3.f, Is, .5f);
    S.Box(-W * .5f, -D * .5f, H - 3.5f, W * .5f, D * .5f, H, Is, 1.f);
}

/** A counter with panels in front, from X0 to X1. */
void Counter(FStage& S, float X0, float X1, float D, float H, const FPaint& Is, const FPaint& Top, const FPaint& Strip, float Panel = 45.f)
{
    S.Box(X0, 0.f, 0.f, X1, D, H, Is, .8f);
    S.Box(X0 - 1.f, -1.5f, 0.f, X1 + 1.f, 0.f, 9.f, Strip, .5f);
    const int32 N = FMath::Max(1, FMath::RoundToInt32((X1 - X0) / Panel));
    for (int32 I = 0; I < N; ++I)
    {
        const float A = X0 + (X1 - X0) * I / N, B = X0 + (X1 - X0) * (I + 1) / N;
        S.Box(A + 4.f, -1.6f, 16.f, B - 4.f, 0.f, H - 9.f, Is, .8f);
        S.Box(A + 9.f, -2.4f, 21.f, B - 9.f, -1.f, H - 14.f, Is, 1.f);
    }
    S.Box(X0 - 4.f, -7.f, H, X1 + 4.f, D + 3.f, H + 4.5f, Top, 1.6f);
}

/** A cupboard of doors with knobs, as wide as it is told. */
void Doors(FStage& S, float X0, float X1, float Y0, float Y1, float Z0, float Z1, int32 N, const FPaint& Is, const FPaint& Knob, bool bKnobLow)
{
    S.Box(X0, Y0, Z0, X1, Y1, Z1, Is, .4f);
    for (int32 I = 0; I < N; ++I)
    {
        const float A = X0 + (X1 - X0) * I / N + .7f, B = X0 + (X1 - X0) * (I + 1) / N - .7f;
        // A frame round a panel that lies deeper.
        S.Box(A, Y0 - 1.8f, Z0 + 1.f, B, Y0, Z0 + 7.f, Is, .5f);
        S.Box(A, Y0 - 1.8f, Z1 - 7.f, B, Y0, Z1 - 1.f, Is, .5f);
        S.Box(A, Y0 - 1.8f, Z0 + 1.f, A + 6.f, Y0, Z1 - 1.f, Is, .5f);
        S.Box(B - 6.f, Y0 - 1.8f, Z0 + 1.f, B, Y0, Z1 - 1.f, Is, .5f);
        S.Ball(FAt(I & 1 ? A + 3.f : B - 3.f, Y0 - 3.4f, bKnobLow ? Z0 + 12.f : Z1 - 12.f), FAt(1.7f), Knob);
    }
}

void Door(FStage& S, const FPaint& Leaf, const FPaint& Frame)
{
    for (const float X : {-49.f, 42.f}) S.Box(X, -4.f, 0.f, X + 7.f, 0.f, 212.f, Frame, 1.f);
    S.Box(-52.f, -5.f, 205.f, 52.f, 0.f, 215.f, Frame, 1.f);
    S.Box(-42.f, -1.2f, 0.f, 42.f, 0.f, 205.f, Leaf, .3f);
    for (const float X : {-34.f, 4.f}) { S.Box(X, -2.6f, 16.f, X + 30.f, -1.f, 92.f, Leaf, 1.4f); S.Box(X, -2.6f, 104.f, X + 30.f, -1.f, 192.f, Leaf, 1.4f); }
    S.Ball(FAt(36.f, -5.5f, 98.f), FAt(3.f), Brass);
}

/** A picture in a frame on the wall one has chosen. */
void Hang(FStage& S, float Mid, float Z, float W, float H, const FPaint& What, const FPaint& Frame, float Border = 3.f)
{
    S.Box(Mid - W * .5f, -2.f, Z - H * .5f, Mid + W * .5f, 0.f, Z + H * .5f, What, 0.f);
    for (const float X : {Mid - W * .5f - Border, Mid + W * .5f}) S.Box(X, -3.6f, Z - H * .5f - Border, X + Border, 0.f, Z + H * .5f + Border, Frame, .8f);
    for (const float Up : {Z - H * .5f - Border, Z + H * .5f}) S.Box(Mid - W * .5f, -3.6f, Up, Mid + W * .5f, 0.f, Up + Border, Frame, .8f);
}

enum class EGoods : uint8 { Books, Bottles, Tins, Cartons, Folded, Shoes };

/** Things side by side on a board, from X0 to X1, their backs at Y, no higher than Room. */
void Goods(FStage& S, EGoods Kind, float X0, float X1, float Y, float Z, float Room, FLuck& Luck)
{
    static const uint32 Spines[] = {0x7A2E24, 0x1F4E54, 0xC79A3E, 0x2C3550, 0xD8CBAE, 0x5B6B3E, 0xA4583A, 0x4A2E46, 0x8E8672, 0x1C2A26, 0xB5402F}, Glasses[] = {0x3E5A2A, 0x5A2E14, 0x7A4A1C, 0xB8C6C0, 0x24485A, 0x6E1E22, 0xC98A34},
        Papers[] = {0xC8402E, 0xE2B23C, 0x2F6FA0, 0xE8DFC8, 0x3E7A56, 0xD98A5A, 0x2E3A48, 0xBFB49C}, Stuffs[] = {0xE8A6A0, 0x4E8E8C, 0xF0E4CC, 0xD8A24A, 0x7E9CC0, 0xC0503E, 0x8A6E9A};
    for (float X = X0; X < X1 - 3.f;)
    {
        switch (Kind)
        {
        case EGoods::Books:
        {
            const float W = Luck.In(2.f, 5.2f), H = FMath::Min(Room - 2.f, Luck.In(17.f, 28.f)), D = Luck.In(13.f, 18.f);
            if (Luck.Next() < .06f) { X += Luck.In(4.f, 12.f); continue; }
            if (X + W > X1) return;
            S.Box(X, Y - D, Z, X + W, Y, Z + H, Flat(Luck.Of(Spines), .02f), .7f);
            X += W + .15f;
            break;
        }
        case EGoods::Bottles:
        {
            const float R = Luck.In(3.2f, 4.4f), H = FMath::Min(Room - 10.f, Luck.In(15.f, 21.f));
            if (X + 2.f * R > X1) return;
            const FPaint Glass = Flat(Luck.Of(Glasses), .12f);
            S.Rod(FAt(X + R, Y - R - 2.f, Z), FAt(X + R, Y - R - 2.f, Z + H), R, Glass);
            S.Rod(FAt(X + R, Y - R - 2.f, Z + H), FAt(X + R, Y - R - 2.f, Z + H + 4.f), R, Glass, .36f);
            S.Rod(FAt(X + R, Y - R - 2.f, Z + H + 4.f), FAt(X + R, Y - R - 2.f, Z + H + 9.f), R * .36f, Luck.Next() < .5f ? Brass : Glass);
            S.Rod(FAt(X + R, Y - R - 2.f, Z + H * .25f), FAt(X + R, Y - R - 2.f, Z + H * .7f), R * 1.03f, Flat(Luck.Next() < .6f ? 0xE8DCC0 : Luck.Of(Papers)));
            X += R * 2.f + Luck.In(.8f, 3.f);
            break;
        }
        case EGoods::Tins:
        {
            const float R = Luck.In(4.6f, 7.5f), H = FMath::Min(Room - 3.f, Luck.In(11.f, 18.f));
            if (X + 2.f * R > X1) return;
            S.Rod(FAt(X + R, Y - R - 1.f, Z), FAt(X + R, Y - R - 1.f, Z + H), R, Metal(0xB8BCC0, .3f));
            S.Rod(FAt(X + R, Y - R - 1.f, Z + 1.f), FAt(X + R, Y - R - 1.f, Z + H - 1.f), R * 1.03f, Flat(Luck.Of(Papers), .04f));
            X += R * 2.f + Luck.In(.4f, 2.f);
            break;
        }
        case EGoods::Cartons:
        {
            const float W = Luck.In(9.f, 24.f), H = FMath::Min(Room - 2.f, Luck.In(9.f, 25.f)), D = Luck.In(14.f, 24.f);
            if (X + W > X1) return;
            const uint32 Hex = Luck.Of(Papers);
            S.Box(X, Y - D, Z, X + W, Y, Z + H, Flat(Hex, .02f), .5f);
            S.Box(X + W * .14f, Y - D - .3f, Z + H * .3f, X + W * .86f, Y - D + .1f, Z + H * .72f, Flat(Luck.Next() < .6f ? 0xEFE6D0 : Luck.Of(Papers)), 0.f);
            X += W + Luck.In(.4f, 3.f);
            break;
        }
        case EGoods::Folded:
        {
            const float W = Luck.In(24.f, 30.f);
            if (X + W > X1) return;
            const int32 N = 3 + int32(Luck.Next() * 4.f);
            float Up = Z;
            for (int32 I = 0; I < N && Up < Z + Room - 6.f; ++I) { const float T = Luck.In(3.4f, 5.f), Off = Luck.In(-.8f, .8f); S.Box(X + Off, Y - 26.f, Up, X + W + Off, Y - 2.f, Up + T, Cloth(Luck.Of(Stuffs)), 1.7f); Up += T; }
            X += W + 5.f;
            break;
        }
        default:
        {
            if (X + 20.f > X1) return;
            const FPaint Is = Flat(Luck.Of(Papers), .1f);
            for (const float Off : {0.f, 9.5f})
            {
                S.Ball(FAt(X + 4.f + Off, Y - 17.f, Z + 3.f), FAt(4.f, 11.f, 3.f), Is);
                S.Ball(FAt(X + 4.f + Off, Y - 9.f, Z + 5.f), FAt(3.6f, 5.f, 5.f), Is);
                S.Box(X + 1.f + Off, Y - 8.f, Z, X + 7.f + Off, Y - 4.f, Z + 4.f, Black, .6f);
            }
            X += 27.f;
            break;
        }
        }
    }
}

/** Boards one above the other between two sides, and things on them. */
void Shelves(FStage& S, float X0, float X1, float D, float H, int32 N, const FPaint& Is, EGoods Kind, FLuck& Luck, float Foot = 8.f, bool bBack = true)
{
    if (bBack) S.Box(X0, -1.5f, Foot, X1, 0.f, H, Is, .2f);
    for (const float X : {X0 - 1.5f, X1 - 1.5f}) S.Box(X, -D, Foot > 50.f ? Foot - 2.5f : 0.f, X + 3.f, 0.f, H, Is, .5f);
    const float Each = (H - Foot) / N;
    for (int32 I = 0; I <= N; ++I)
    {
        S.Box(X0, -D, Foot + I * Each - 2.5f, X1, 0.f, Foot + I * Each, Is, .5f);
        if (I < N) Goods(S, Kind, X0 + 2.f, X1 - 3.f, -2.f, Foot + I * Each, Each - 3.f, Luck);
    }
}

void Plant(FStage& S, float Tall2, const FPaint& Pot, FLuck& Luck, bool bPalm = true)
{
    const float R = Tall2 * .13f;
    S.Rod(FAt(0.f, 0.f, 0.f), FAt(0.f, 0.f, R * 1.9f), R * .72f, Pot, 1.38f);
    S.Rod(FAt(0.f, 0.f, R * 1.88f), FAt(0.f, 0.f, R * 1.95f), R * .92f, Flat(0x2A1C12));
    const FPaint Leaf = Flat(0x3F7A3C, .05f), Dark = Flat(0x285430, .05f);
    if (bPalm)
    {
        const int32 N = 11;
        for (int32 I = 0; I < N; ++I)
        {
            const float A = (I + Luck.In(-.3f, .3f)) * 2.f * UE_PI / N, Lean = Luck.In(.25f, .85f), Long = Tall2 * Luck.In(.62f, .86f);
            const FAt Out(FMath::Cos(A), FMath::Sin(A), 0.f), Side2(-Out.Y, Out.X, 0.f);
            FAt P(0.f, 0.f, R * 1.9f);
            float Up = 1.35f - Lean * .5f;
            for (int32 K = 0; K < 8; ++K)
            {
                const FAt Q = P + (Out * FMath::Cos(Up) + FAt(0.f, 0.f, FMath::Sin(Up))) * (Long / 8.f);
                S.Rod(P, Q, .7f, Leaf);
                // Fingers on both sides of the stalk.
                if (K > 1) for (const float Hand : {-1.f, 1.f}) for (const float On2 : {.25f, .75f})
                {
                    const FAt From = P + (Q - P) * On2, Tip = From + (Side2 * Hand * .85f + Out * .45f + FAt(0.f, 0.f, -.28f)) * (Tall2 * .15f * (1.25f - FMath::Abs(K - 4.f) * .16f));
                    S.Slab(From, Tip, FAt(0.f, 0.f, 1.f), 2.6f, .3f, (K + I) & 1 ? Leaf : Dark, .1f);
                }
                P = Q;
                Up -= .16f + Lean * .16f;
            }
        }
        return;
    }
    for (int32 I = 0; I < 46; ++I)
    {
        const float A = Luck.In(0.f, 2.f * UE_PI), B = Luck.In(-.2f, 1.f), Off = Tall2 * Luck.In(.16f, .30f);
        const FAt From(FMath::Cos(A) * Off, FMath::Sin(A) * Off, R * 1.9f + Tall2 * .34f + B * Tall2 * .30f), Tip = From + FAt(FMath::Cos(A), FMath::Sin(A), Luck.In(-.4f, .8f)) * (Tall2 * .15f);
        S.Slab(From, Tip, FAt(0.f, 0.f, 1.f), Tall2 * .08f, .4f, I & 1 ? Leaf : Dark, .1f);
    }
    for (int32 I = 0; I < 6; ++I) { const float A = I * 1.05f; S.Rod(FAt(0.f, 0.f, R * 1.9f), FAt(FMath::Cos(A) * Tall2 * .16f, FMath::Sin(A) * Tall2 * .16f, R * 1.9f + Tall2 * .4f), .6f, Dark); }
}

void Flowers(FStage& S, const FAt& Foot, float H, const FPaint& Vase, uint32 Bloom, FLuck& Luck)
{
    S.Rod(Foot, Foot + FAt(0.f, 0.f, H * .42f), H * .1f, Vase, 1.3f);
    for (int32 I = 0; I < 13; ++I)
    {
        const FAt Tip = Foot + FAt(Luck.In(-.3f, .3f), Luck.In(-.3f, .3f), Luck.In(.66f, 1.f)) * H;
        S.Rod(Foot + FAt(0.f, 0.f, H * .4f), Tip, .4f, Flat(0x3F7A3C));
        S.Ball(Tip, FAt(H * .075f, H * .075f, H * .06f), Flat(I % 4 == 0 ? 0xF4E8D4 : Bloom));
    }
}

/** Clothes on a rail, from X0 to X1 before the wall. */
void Clothes(FStage& S, float X0, float X1, float Z, TConstArrayView<uint32> Colours, FLuck& Luck)
{
    S.Rod(FAt(X0 - 4.f, -28.f, Z), FAt(X1 + 4.f, -28.f, Z), 1.4f, Brass);
    for (const float X : {X0 - 2.f, X1 + 2.f}) S.Rod(FAt(X, -28.f, Z), FAt(X, 0.f, Z), 1.2f, Brass);
    int32 I = 0;
    for (float X = X0 + 1.f; X < X1 - 3.f; ++I)
    {
        const float W = Luck.In(3.6f, 6.f), Long = Luck.In(62.f, 108.f), Half = Luck.In(17.f, 21.f);
        const FPaint Is = Cloth(Colours[int32(Luck.Next() * .999f * Colours.Num())], Luck.In(5.f, 9.f));
        S.Rod(FAt(X + W * .5f, -28.f, Z - 7.f), FAt(X + W * .5f, -28.f, Z + 2.f), .35f, Chrome);
        // Shoulders that slope, and what hangs from them.
        S.Slab(FAt(X + W * .5f, -28.f, Z - 8.f), FAt(X + W * .5f, -28.f - Half, Z - 14.f), FAt(0.f, 0.f, 1.f), W, 6.f, Is, 2.f);
        S.Slab(FAt(X + W * .5f, -28.f, Z - 8.f), FAt(X + W * .5f, -28.f + Half, Z - 14.f), FAt(0.f, 0.f, 1.f), W, 6.f, Is, 2.f);
        S.Box(X, -28.f - Half, Z - 12.f - Long, X + W, -28.f + Half, Z - 11.f, Is, 2.2f);
        X += W + Luck.In(.3f, 2.6f);
    }
}

void Dummy(FStage& S, uint32 Dress, uint32 Skirt)
{
    const FPaint Body = Flat(0xE6D8C4, .05f), Up = Cloth(Dress), Low = Cloth(Skirt, 9.f);
    S.Rod(FAt(0.f), FAt(0.f, 0.f, 3.f), 16.f, Chrome, .8f);
    S.Rod(FAt(0.f), FAt(0.f, 0.f, 90.f), 1.5f, Chrome);
    S.Rod(FAt(0.f, 0.f, 100.f), FAt(0.f, 0.f, 48.f), 14.f, Low, 1.9f);
    S.Ball(FAt(0.f, 0.f, 104.f), FAt(15.f, 11.f, 12.f), Up);
    S.Ball(FAt(0.f, 0.f, 122.f), FAt(13.f, 9.5f, 20.f), Up);
    S.Ball(FAt(0.f, 0.f, 138.f), FAt(19.f, 9.f, 9.f), Up);
    for (const float X : {-7.f, 7.f}) S.Ball(FAt(X, -7.f, 130.f), FAt(6.f, 5.f, 6.5f), Up);
    S.Rod(FAt(0.f, 0.f, 144.f), FAt(0.f, 0.f, 154.f), 5.f, Body, .8f);
    S.Ball(FAt(0.f, 0.f, 155.f), FAt(4.f, 4.f, 1.5f), Brass);
}

void Clock(FStage& S, float X, float Z, float R, float Hour)
{
    S.Rod(FAt(X, -3.f, Z), FAt(X, 0.f, Z), R, Brass);
    S.Rod(FAt(X, -3.4f, Z), FAt(X, -2.f, Z), R * .88f, White);
    const float M = FMath::Frac(Hour) * 2.f * UE_PI, H = Hour / 12.f * 2.f * UE_PI;
    S.Slab(FAt(X, -4.f, Z), FAt(X + FMath::Sin(M) * R * .75f, -4.f, Z + FMath::Cos(M) * R * .75f), FAt(0.f, -1.f, 0.f), R * .08f, .3f, Black);
    S.Slab(FAt(X, -4.f, Z), FAt(X + FMath::Sin(H) * R * .5f, -4.f, Z + FMath::Cos(H) * R * .5f), FAt(0.f, -1.f, 0.f), R * .11f, .3f, Black);
}

void Case(FStage& S, const FAt& Low, float W, float D, float H, uint32 Hex)
{
    const FPaint Is = Flat(Hex, .06f);
    S.Box(Low.X - W * .5f, Low.Y - D * .5f, Low.Z, Low.X + W * .5f, Low.Y + D * .5f, Low.Z + H, Is, 2.f);
    for (const float X : {-W * .3f, W * .3f}) S.Box(Low.X + X - 2.f, Low.Y - D * .5f - .5f, Low.Z, Low.X + X + 2.f, Low.Y + D * .5f + .5f, Low.Z + H + .4f, Flat(0x4A2C18, .06f), .4f);
    S.Box(Low.X - 7.f, Low.Y - D * .5f - 2.4f, Low.Z + H * .62f, Low.X + 7.f, Low.Y - D * .5f, Low.Z + H * .7f, Flat(0x2E1A0E), .8f);
}


// ---------------------------------------------------------------- the rooms

void Hall(FStage& S, FLuck& Luck)
{
    const FPaint Oak = Wood(0x8A5630, 0x5C341C, .06f), Teal = Flat(0x3C7C7A, .04f), Runner = Cloth(0x9A3428);
    Shell(S, Flat(0xE6D6B4), Made(EMake::Checks, 0xE2D8C2, 0x7A3E30, 34.f, .10f), Flat(0xEDE4D0), Oak, 104.f, Teal);
    // Stairs that go up to the right, a runner on them and a rail before them.
    S.Stand(0.f, 0.f);
    for (int32 I = 0; I < 9; ++I)
    {
        const float X = 6.f + I * 26.f, Z = (I + 1) * 17.5f;
        S.Box(X, 326.f, 0.f, X + 26.f, Deep, Z - 2.5f, Flat(0xE9DEC6), .2f);
        S.Box(X - 2.5f, 323.f, Z - 2.5f, X + 26.f, Deep, Z, Oak, .8f);
        S.Box(X - 3.f, 344.f, Z - .6f, X + 26.f, 402.f, Z + .7f, Runner, .6f);
        S.Box(X - 1.f, 344.f, Z - 17.f, X + .4f, 402.f, Z, Runner, .3f);
        for (const float Off : {6.f, 19.f}) S.Rod(FAt(X + Off, 330.f, Z), FAt(X + Off, 330.f, Z + 76.f + (Off - 13.f) * .67f), 1.3f, Flat(0xF2E8D2, .05f));
    }
    S.Slab(FAt(-2.f, 330.f, 88.f), FAt(244.f, 330.f, 254.f), FAt(0.f, 0.f, 1.f), 6.f, 5.f, Oak, 1.8f);
    S.Box(-7.f, 325.f, 0.f, 3.f, 335.f, 96.f, Oak, 1.5f);
    S.Ball(FAt(-2.f, 330.f, 102.f), FAt(7.f), Oak);
    S.On(0, -150.f);
    Door(S, Oak, Oak);
    Clock(S, 0.f, 240.f, 15.f, 7.35f);
    // Letter boxes.
    S.On(1, 285.f);
    S.Box(-74.f, -7.f, 104.f, 74.f, 0.f, 186.f, Metal(0x9A7434, .3f), 1.f);
    for (int32 I = 0; I < 28; ++I)
    {
        const float X = -71.f + (I % 7) * 20.4f, Z = 107.f + (I / 7) * 19.4f;
        S.Box(X, -8.6f, Z, X + 19.4f, -6.f, Z + 18.4f, Metal(I % 5 == 2 ? 0xB08840 : 0xC49A50, .35f), .9f);
        S.Box(X + 4.f, -9.2f, Z + 11.5f, X + 15.f, -8.f, Z + 14.5f, White, .2f);
        S.Ball(FAt(X + 9.7f, -8.8f, Z + 5.f), FAt(1.4f), Iron);
    }
    S.On(1, 120.f);
    Hang(S, 0.f, 172.f, 66.f, 84.f, Art(0xF2B48C, 0x2E6E8A, 0), Brass);
    S.On(2, 170.f);
    Hang(S, 0.f, 176.f, 88.f, 96.f, Made(EMake::Mirror, 0xE8ECEC, 0, 1.f), Brass, 5.f);
    S.Box(-52.f, -30.f, 84.f, 52.f, 0.f, 88.f, Oak, 1.2f);
    for (const float X : {-44.f, 44.f}) S.Rod(FAt(X, -24.f, 0.f), FAt(X, -24.f, 84.f), 2.2f, Oak);
    Reading(S, FAt(-34.f, -15.f, 88.f), 44.f, 12.f, 1.1f, Teal);
    Flowers(S, FAt(22.f, -14.f, 88.f), 46.f, White, 0xE4706A, Luck);
    Globe(S, 0.f, 175.f, 226.f, 17.f, 4.6f);
    S.bNear = true;
    S.Stand(-138.f, 124.f);
    Plant(S, 128.f, Flat(0xC8653E, .03f), Luck);
}

void Desk(FStage& S, FLuck& Luck)
{
    const FPaint Oak = Wood(0x7E4626, 0x4C2814, .07f), Mint = Flat(0xA6CDB9);
    Shell(S, Mint, Made(EMake::Checks, 0xE8E2D4, 0x23272A, 44.f, .14f), Flat(0xEFE8D8), Oak, 96.f, Wood(0x8C5430, 0x5A3018, .05f));
    S.Stand(0.f, 312.f);
    Counter(S, -128.f, 148.f, 52.f, 106.f, Oak, Made(EMake::Stone, 0x23302C, 0x4C6058, 30.f, .2f), Brass);
    // Behind it the keys, each in a hole of its own.
    S.On(0, 10.f);
    S.Box(-92.f, -2.f, 118.f, 92.f, 0.f, 206.f, Wood(0x5A3018, 0x3C1E0E), .5f);
    for (int32 I = 0; I <= 9; ++I) S.Box(-92.f + I * 20.f, -15.f, 118.f, -90.f + I * 20.f, 0.f, 206.f, Oak, .3f);
    for (int32 I = 0; I <= 4; ++I) S.Box(-92.f, -15.f, 117.f + I * 22.f, 92.f, 0.f, 119.f + I * 22.f, Oak, .3f);
    for (int32 I = 0; I < 36; ++I)
    {
        if (Luck.Next() < .3f) continue;
        const float X = -81.f + (I % 9) * 20.f, Z = 121.f + (I / 9) * 22.f;
        S.Rod(FAt(X, -13.f, Z + 14.f), FAt(X, -13.f, Z + 7.f), .7f, Brass);
        S.Box(X - 2.4f, -14.f, Z, X + 2.4f, -12.8f, Z + 7.f, Flat(I % 3 ? 0xB43A2A : 0x1F6A70, .08f), .6f);
        if (Luck.Next() < .35f) S.Box(X + 3.f, -14.f, Z, X + 5.f, -1.f, Z + 11.f, White, .1f);
    }
    const float Hours[] = {7.3f, 1.3f, 10.3f};
    for (int32 I = 0; I < 3; ++I) Clock(S, -58.f + I * 58.f, 236.f, 15.f, Hours[I]);
    S.Stand(0.f, 312.f, 110.5f);
    Reading(S, FAt(-98.f, 24.f, 0.f), 46.f, 15.f, 1.3f, Brass, 0x9FE0A8);
    Reading(S, FAt(118.f, 24.f, 0.f), 46.f, 15.f, 1.3f, Brass, 0x9FE0A8);
    S.Rod(FAt(20.f, 12.f, 0.f), FAt(20.f, 12.f, 1.5f), 6.f, Black);
    S.Ball(FAt(20.f, 12.f, 1.5f), FAt(5.f, 5.f, 4.6f), Brass);
    S.Slab(FAt(-30.f, 6.f, 2.f), FAt(-30.f, 34.f, 5.f), FAt(0.f, 0.f, 1.f), 46.f, 2.5f, White, .6f);
    S.Box(54.f, 14.f, 0.f, 78.f, 34.f, 9.f, Black, 2.f);
    S.Rod(FAt(50.f, 24.f, 12.f), FAt(82.f, 24.f, 12.f), 2.6f, Black);
    // Two lifts.
    S.On(2, 215.f);
    for (const float X : {-62.f, 62.f})
    {
        S.Box(X - 52.f, -5.f, 0.f, X + 52.f, 0.f, 226.f, Made(EMake::Stone, 0xD8CDB4, 0xB9A98A, 24.f, .08f), 1.f);
        for (const float Leaf : {-40.f, .4f}) S.Box(X + Leaf, -6.f, 0.f, X + Leaf + 39.6f, -4.f, 206.f, Metal(0xC8A468, .4f), .5f);
        S.Box(X - 18.f, -6.f, 210.f, X + 18.f, -4.f, 220.f, Glow(0xFFB65A, X < 0.f ? 1.1f : .35f), .5f);
    }
    S.On(1, 215.f);
    S.Stand(-RoomSide + 46.f, 215.f, 0.f, 90.f);
    Sofa(S, 176.f, Cloth(0xC8583E), Brass, 0xEFD9A8);
    S.On(1, 215.f);
    Hang(S, 0.f, 176.f, 128.f, 78.f, Art(0xF4C08A, 0x1F6A78, 0), Brass);
    Globe(S, -105.f, 170.f, 236.f, 15.f, 3.2f);
    Globe(S, 105.f, 170.f, 236.f, 15.f, 3.2f);
    S.bNear = true;
    // A trolley with cases.
    S.Stand(132.f, 128.f, 0.f, 14.f);
    for (const float X : {-44.f, 44.f}) for (const float Y : {-22.f, 22.f}) { S.Rod(FAt(X, Y - 1.5f, 7.f), FAt(X, Y + 1.5f, 7.f), 7.f, Black); S.Rod(FAt(X, Y, 14.f), FAt(X * .96f, Y, 150.f), 1.8f, Brass); S.Rod(FAt(X * .96f, Y, 150.f), FAt(X * .5f, Y * .5f, 172.f), 1.8f, Brass); }
    S.Rod(FAt(-22.f, 0.f, 172.f), FAt(22.f, 0.f, 172.f), 1.8f, Brass);
    S.Box(-50.f, -28.f, 14.f, 50.f, 28.f, 19.f, Brass, 1.5f);
    S.Box(-47.f, -25.f, 19.f, 47.f, 25.f, 20.5f, Cloth(0x8A2A24), .5f);
    Case(S, FAt(-6.f, 0.f, 20.5f), 74.f, 34.f, 26.f, 0x8A5A34);
    Case(S, FAt(-12.f, 1.f, 47.f), 58.f, 30.f, 22.f, 0x2F6E70);
    Case(S, FAt(4.f, 0.f, 69.5f), 42.f, 26.f, 17.f, 0xC2A070);
    S.Stand(-136.f, 128.f);
    Plant(S, 136.f, Brass, Luck);
}

void Parlour(FStage& S, FLuck& Luck)
{
    const FPaint Oak = Wood(0x8E5A34, 0x5E3620, .05f), Teal = Cloth(0x2E6E70);
    Shell(S, Flat(0xDDB184), Made(EMake::Planks, 0x9A683E, 0x5E3A20, 13.f, .07f), Flat(0xEDE2CC), Flat(0xF0E6D2, .03f));
    S.Stand(0.f, 0.f);
    S.Box(-165.f, 130.f, 0.f, 150.f, 345.f, 1.2f, Cloth(0x8E3A2E), .5f);
    S.Box(-150.f, 145.f, 1.f, 135.f, 330.f, 1.5f, Cloth(0xD9BE92), .2f);
    S.Box(-138.f, 157.f, 1.3f, 123.f, 318.f, 1.8f, Cloth(0x9E4636), .2f);
    S.Stand(-14.f, 370.f);
    Sofa(S, 206.f, Teal, Oak, 0xE0A23C);
    S.On(0, -14.f);
    Hang(S, 0.f, 172.f, 124.f, 78.f, Art(0xF6A878, 0x2A4E7E, 0), Oak, 5.f);
    Standing(S, -152.f, 366.f, 2.3f);
    S.On(0, 166.f);
    S.Box(-42.f, -40.f, 8.f, 42.f, 0.f, 66.f, Oak, 1.f);
    Doors(S, -42.f, 42.f, -40.f, -39.f, 10.f, 64.f, 2, Oak, Brass, false);
    Reading(S, FAt(16.f, -20.f, 66.f), 50.f, 15.f, 1.3f, Flat(0xC8583E, .1f));
    Goods(S, EGoods::Books, -36.f, -4.f, -12.f, 66.f, 34.f, Luck);
    S.On(1, 240.f);
    Shelves(S, -70.f, 70.f, 27.f, 214.f, 6, Oak, EGoods::Books, Luck);
    // A set that nobody watches.
    S.On(2, 255.f);
    S.Box(-62.f, -46.f, 14.f, 62.f, -2.f, 50.f, Oak, 1.f);
    for (const float X : {-54.f, 54.f}) S.Rod(FAt(X, -24.f, 0.f), FAt(X, -24.f, 14.f), 2.f, Oak);
    S.Box(-36.f, -42.f, 50.f, 36.f, -4.f, 104.f, Wood(0x6A4024, 0x42240F, .06f), 2.f);
    S.Box(-31.f, -43.f, 55.f, 18.f, -41.5f, 99.f, Flat(0x1E2624, .25f), 5.f);
    for (int32 I = 0; I < 2; ++I) S.Rod(FAt(27.f, -44.5f, 90.f - I * 12.f), FAt(27.f, -41.f, 90.f - I * 12.f), 3.4f, Chrome);
    S.On(2, 130.f);
    Hang(S, 0.f, 170.f, 52.f, 66.f, Art(0xE8C070, 0x7A2E3A, 1), Brass);
    Globe(S, 0.f, 200.f, 246.f, 14.f, 1.7f);
    S.bNear = true;
    S.Stand(-22.f, 142.f);
    Table(S, 112.f, 56.f, 40.f, Oak);
    S.Box(-40.f, -14.f, 40.f, -14.f, 6.f, 42.f, Flat(0xC8583E, .05f), .4f);
    S.Box(-37.f, -12.f, 42.f, -12.f, 7.f, 43.4f, Flat(0xE8DFC8, .05f), .4f);
    Flowers(S, FAt(24.f, 4.f, 40.f), 38.f, Flat(0x2E7A7A, .12f), 0xE8705A, Luck);
    S.Stand(162.f, 150.f, 0.f, -58.f);
    Sofa(S, 84.f, Cloth(0xC98A3A), Oak, 0xF0E2C4);
}

void Telly(FStage& S, FLuck& Luck)
{
    const FPaint Oak = Wood(0x6A4428, 0x42281A, .05f);
    Shell(S, Flat(0x6E7690), Made(EMake::Planks, 0x6E4C32, 0x3E2818, 13.f, .08f), Flat(0x9A9AA6), Flat(0x9094A6, .03f));
    S.Open = 1.45f;
    S.On(1, 292.f);
    S.Box(-64.f, -52.f, 12.f, 64.f, -4.f, 50.f, Oak, 1.f);
    S.Box(-40.f, -48.f, 50.f, 40.f, -6.f, 112.f, Wood(0x54341E, 0x301A0C, .06f), 2.f);
    S.Box(-34.f, -49.4f, 57.f, 22.f, -47.f, 105.f, Glow(0xA8CCFF, 1.35f), 5.f);
    S.Shine(FAt(-6.f, -52.f, 81.f), FAt(26.f, 0.f, 0.f), FAt(0.f, 0.f, 22.f), Ink(0x8FB6FF) * 6.2f, FAt(0.f, -1.f, 0.f), .8f);
    S.Rod(FAt(0.f, -24.f, 112.f), FAt(-26.f, -20.f, 150.f), .5f, Chrome);
    S.Rod(FAt(0.f, -24.f, 112.f), FAt(24.f, -20.f, 146.f), .5f, Chrome);
    S.Stand(150.f, 286.f, 0.f, -78.f);
    Sofa(S, 186.f, Cloth(0xB07A6A), Oak, 0xE8D8B4);
    S.On(0, -70.f);
    Shelves(S, -62.f, 62.f, 26.f, 206.f, 5, Oak, EGoods::Books, Luck);
    S.On(0, 78.f);
    Hang(S, 0.f, 172.f, 84.f, 64.f, Art(0xF0B088, 0x35507A, 2), Oak, 4.f);
    S.On(0, 184.f);
    Door(S, Flat(0xB8B4AC), Flat(0xC8C2B4));
    // Somebody left a light on, far away.
    S.Box(40.f, -1.6f, 0.f, 42.6f, -1.f, 204.f, Glow(0xFFC88A, 1.1f), 0.f);
    S.Shine(FAt(38.f, -12.f, 100.f), FAt(3.f, 0.f, 0.f), FAt(0.f, 0.f, 80.f), Ink(Warm) * .55f);
    S.On(2, 120.f);
    Hang(S, 0.f, 168.f, 58.f, 74.f, Art(0xE0B060, 0x40304E, 1), Brass);
    S.bNear = true;
    S.Stand(26.f, 150.f);
    Table(S, 96.f, 54.f, 38.f, Oak);
    S.Rod(FAt(-18.f, 0.f, 38.f), FAt(-18.f, 0.f, 50.f), 3.4f, Flat(0xC8D4D8, .2f));
    S.Box(6.f, -14.f, 38.f, 32.f, 6.f, 39.6f, Flat(0xC8583E), .3f);
    S.Stand(-146.f, 112.f);
    Plant(S, 120.f, Flat(0x8A6E5A, .03f), Luck);
}

void Kitchen(FStage& S, FLuck& Luck)
{
    const FPaint Mint = Flat(0x86BFAE, .06f), Top = Made(EMake::Stone, 0xE9E0CC, 0xC4B498, 16.f, .12f), Enamel = Flat(0xF2EDE0, .14f);
    Shell(S, Flat(0xE8D49A), Made(EMake::Checks, 0xEAE2CC, 0x5E9A8C, 30.f, .10f), Flat(0xF0EAD8), Flat(0xF2EBDA, .04f));
    S.On(0, -52.f);
    S.Box(-188.f, -.8f, 92.f, 186.f, 0.f, 152.f, Made(EMake::Tile, 0xF0ECE0, 0xB9AF9A, 13.f, .16f), .1f);
    Doors(S, -188.f, -4.f, -58.f, 0.f, 10.f, 86.f, 4, Mint, Chrome, false);
    Doors(S, 58.f, 186.f, -58.f, 0.f, 10.f, 86.f, 3, Mint, Chrome, false);
    S.Box(-188.f, -52.f, 0.f, 186.f, 0.f, 10.f, Black, .2f);
    S.Box(-190.f, -62.f, 86.f, -4.f, 0.f, 91.f, Top, 1.2f);
    S.Box(58.f, -62.f, 86.f, 188.f, 0.f, 91.f, Top, 1.2f);
    Doors(S, -188.f, -4.f, -34.f, 0.f, 156.f, 236.f, 4, Mint, Chrome, true);
    Doors(S, 58.f, 186.f, -34.f, 0.f, 156.f, 236.f, 3, Mint, Chrome, true);
    // The stove between them, and a hood over it with a lamp.
    S.Box(-3.f, -62.f, 3.f, 57.f, 0.f, 91.f, Enamel, 2.f);
    S.Box(4.f, -63.4f, 22.f, 50.f, -61.f, 62.f, Flat(0x1C1E20, .3f), 2.f);
    S.Rod(FAt(6.f, -66.f, 67.f), FAt(48.f, -66.f, 67.f), 1.2f, Chrome);
    for (int32 I = 0; I < 5; ++I) S.Rod(FAt(8.f + I * 9.6f, -65.f, 79.f), FAt(8.f + I * 9.6f, -61.f, 79.f), 2.5f, Chrome);
    for (int32 I = 0; I < 4; ++I) S.Rod(FAt(13.f + (I & 1) * 28.f, -46.f + (I / 2) * 28.f, 91.f), FAt(13.f + (I & 1) * 28.f, -46.f + (I / 2) * 28.f, 92.5f), 9.5f, Iron);
    S.Rod(FAt(14.f, -18.f, 93.f), FAt(14.f, -18.f, 107.f), 10.f, Metal(0xC8583E, .1f));
    S.Rod(FAt(14.f, -18.f, 107.f), FAt(14.f, -18.f, 109.f), 10.4f, Metal(0xC8583E, .1f), .7f);
    S.Rod(FAt(41.f, -46.f, 93.f), FAt(41.f, -46.f, 100.f), 11.f, Iron, 1.1f);
    S.Slab(FAt(27.f, 0.f, 176.f), FAt(27.f, -48.f, 160.f), FAt(0.f, 0.f, 1.f), 60.f, 8.f, Enamel, 1.f);
    S.Box(10.f, -22.f, 176.f, 44.f, 0.f, 288.f, Enamel, 1.f);
    S.Shine(FAt(27.f, -30.f, 155.f), FAt(16.f, 0.f, 0.f), FAt(0.f, 8.f, 0.f), Ink(Lamp) * .8f, FAt(0.f, 0.f, -1.f));
    // Under the cupboards.
    for (const float X : {-96.f, 122.f}) { S.Box(X - 44.f, -30.f, 153.f, X + 44.f, -26.f, 156.f, Glow(Lamp, 1.5f), .4f); S.Shine(FAt(X, -28.f, 151.f), FAt(42.f, 0.f, 0.f), FAt(0.f, 3.f, 0.f), Ink(Lamp) * .75f, FAt(0.f, -.1f, -1.f)); }
    S.Box(-138.f, -50.f, 90.f, -84.f, -14.f, 91.8f, Metal(0x8C9296, .3f), 3.f);
    S.Rod(FAt(-111.f, -10.f, 91.f), FAt(-111.f, -10.f, 116.f), 1.3f, Chrome);
    S.Rod(FAt(-111.f, -10.f, 116.f), FAt(-111.f, -30.f, 113.f), 1.3f, Chrome);
    S.Box(-178.f, -34.f, 91.f, -148.f, -12.f, 111.f, Chrome, 5.f);
    S.Rod(FAt(-52.f, -20.f, 91.f), FAt(-52.f, -20.f, 122.f), 6.5f, Flat(0xE0A23C, .12f), .8f);
    for (int32 I = 0; I < 3; ++I) S.Rod(FAt(-34.f + I * 13.f, -14.f, 91.f), FAt(-34.f + I * 13.f, -14.f, 113.f - I * 4.f), 5.5f, Flat(0xC8583E, .1f));
    for (int32 I = 0; I < 9; ++I) S.Ball(FAt(108.f + (I % 3) * 8.f + (I / 6) * 3.f, -34.f + (I / 3 % 2) * 8.f, 98.f + (I / 6) * 6.f), FAt(4.4f), Flat(I % 3 ? 0xE8902A : 0xD8C03A, .05f));
    S.Rod(FAt(116.f, -30.f, 91.f), FAt(116.f, -30.f, 97.f), 8.f, White, 2.f);
    Goods(S, EGoods::Tins, 140.f, 182.f, -4.f, 91.f, 30.f, Luck);
    Clock(S, -210.f + 26.f + 52.f, 262.f, 14.f, 7.35f);
    // The cold box, all round corners.
    S.On(0, 192.f);
    S.Box(-38.f, -72.f, 4.f, 40.f, -4.f, 178.f, Enamel, 7.f);
    S.Box(-37.f, -76.f, 8.f, 39.f, -71.f, 116.f, Enamel, 5.f);
    S.Box(-37.f, -76.f, 118.f, 39.f, -71.f, 175.f, Enamel, 5.f);
    for (const float Z : {84.f, 124.f}) S.Box(-33.f, -81.f, Z, -30.f, -76.f, Z + 26.f, Chrome, 1.2f);
    S.On(1, 220.f);
    Hang(S, 0.f, 172.f, 60.f, 76.f, Art(0xF0C878, 0xC8583E, 3), White);
    S.On(2, 180.f);
    Shelves(S, -60.f, 60.f, 22.f, 196.f, 4, White, EGoods::Tins, Luck, 110.f, false);
    Pendant(S, -30.f, 150.f, 196.f, 26.f, 3.8f, Flat(0xE0A23C, .1f));
    Tray(S, 0.f, 300.f, 60.f, 60.f, 2.2f, Lamp);
    S.bNear = true;
    S.Stand(-40.f, 138.f);
    Round(S, 54.f, 75.f, Flat(0xF0EADA, .1f), Chrome);
    S.Rod(FAt(0.f, 0.f, 74.f), FAt(0.f, 0.f, 75.6f), 30.f, Cloth(0xC8583E));
    Flowers(S, FAt(4.f, 0.f, 75.f), 36.f, Flat(0x2E7A7A, .12f), 0xF0C040, Luck);
    for (const float X : {-30.f, 34.f}) { S.Rod(FAt(X, -16.f, 75.f), FAt(X, -16.f, 76.4f), 11.f, White, 1.1f); S.Rod(FAt(X + 14.f, 4.f, 75.f), FAt(X + 14.f, 4.f, 83.f), 3.4f, Flat(0x2E7A7A, .1f)); }
    S.Stand(-118.f, 146.f, 0.f, 82.f);
    Chair(S, Flat(0xC8583E, .08f), Chrome);
    S.Stand(40.f, 146.f, 0.f, -82.f);
    Chair(S, Flat(0xC8583E, .08f), Chrome);
}

void Empty(FStage& S, FLuck& Luck)
{
    const FPaint Oak = Wood(0x7A5232, 0x4C301C, .05f);
    Shell(S, Flat(0xA89C86), Made(EMake::Planks, 0x86603E, 0x4E3420, 14.f, .10f), Flat(0xB4AC9C), Flat(0xC4BAA6, .03f));
    S.Open = 1.5f;
    // A door stands open and there is a light in the passage.
    S.On(0, 112.f);
    S.Box(-40.f, -1.f, 0.f, 40.f, 0.f, 204.f, Glow(0xF2B878, .62f), 0.f);
    S.Box(-40.f, -1.4f, 0.f, 40.f, -.6f, 92.f, Glow(0xC07A42, .42f), 0.f);
    S.Box(-40.f, -1.8f, 90.f, 40.f, -.8f, 95.f, Glow(0x6A3E22, .5f), 0.f);
    S.Box(-40.f, -1.7f, 0.f, 40.f, -.7f, 26.f, Glow(0x7A4A2A, .34f), 0.f);
    S.Box(-34.f, -2.f, 26.f, 2.f, -1.f, 182.f, Glow(0x8A5632, .40f), 0.f);
    S.Box(-31.f, -2.4f, 28.f, -1.f, -1.2f, 179.f, Glow(0xA86C40, .46f), 0.f);
    S.Ball(FAt(22.f, -3.f, 156.f), FAt(7.f, 2.f, 10.f), Glow(0xFFF0D0, 2.2f));
    for (const float X : {-48.f, 40.f}) S.Box(X, -5.f, 0.f, X + 8.f, 0.f, 212.f, White, 1.f);
    S.Box(-50.f, -6.f, 204.f, 50.f, 0.f, 214.f, White, 1.f);
    S.Shine(FAt(0.f, -4.f, 108.f), FAt(38.f, 0.f, 0.f), FAt(0.f, 0.f, 94.f), Ink(Warm) * 7.5f, FAt(-.12f, -1.f, -.12f), 1.4f);
    S.Stand(154.f, 412.f, 0.f, -62.f);
    S.Box(0.f, -4.f, 1.f, 80.f, 0.f, 203.f, White, .6f);
    S.Ball(FAt(74.f, -6.f, 98.f), FAt(3.f), Brass);
    // A bed that is made, and a coat on a chair.
    S.On(1, 262.f);
    for (int32 I = 0; I < 7; ++I) S.Rod(FAt(-46.f + I * 15.3f, -4.f, 20.f), FAt(-46.f + I * 15.3f, -4.f, 100.f - FMath::Abs(I - 3.f) * 5.f), 1.3f, Iron);
    S.Rod(FAt(-50.f, -4.f, 0.f), FAt(-50.f, -4.f, 104.f), 2.2f, Iron);
    S.Rod(FAt(50.f, -4.f, 0.f), FAt(50.f, -4.f, 104.f), 2.2f, Iron);
    S.Box(-48.f, -196.f, 24.f, 48.f, -8.f, 48.f, Cloth(0xE4DCC8), 5.f);
    S.Box(-50.f, -198.f, 30.f, 50.f, -62.f, 51.f, Cloth(0x8E4A3C, 14.f), 5.f);
    S.Box(-36.f, -46.f, 47.f, 36.f, -12.f, 60.f, Cloth(0xF0E8D6), 6.f);
    S.On(0, -16.f);
    S.Box(-44.f, -46.f, 0.f, 44.f, -2.f, 92.f, Oak, 1.2f);
    for (int32 I = 0; I < 4; ++I) { S.Box(-41.f, -47.6f, 5.f + I * 21.5f, 41.f, -45.f, 25.f + I * 21.5f, Oak, .8f); for (const float X : {-22.f, 22.f}) S.Ball(FAt(X, -48.6f, 15.f + I * 21.5f), FAt(1.8f), Brass); }
    S.Rod(FAt(-22.f, -24.f, 92.f), FAt(-22.f, -24.f, 128.f), 7.f, Flat(0x9AA6A0, .1f), .6f);
    Hang(S, 0.f, 168.f, 66.f, 52.f, Art(0xD8B088, 0x4A5A6E, 2), Oak);
    S.On(2, 210.f);
    for (int32 I = 0; I < 5; ++I) { const float Z = I < 3 ? 0.f : 38.f; S.Box(-70.f + (I % 3) * 48.f, -44.f, Z, -26.f + (I % 3) * 48.f, -4.f, Z + 38.f - (I == 4 ? 8.f : 0.f), Flat(0xB08A5C), .6f); S.Box(-50.f + (I % 3) * 48.f, -44.4f, Z, -44.f + (I % 3) * 48.f, -3.8f, Z + 38.2f - (I == 4 ? 8.f : 0.f), Flat(0xD8C49A, .03f), .1f); }
    S.bNear = true;
    S.Stand(-60.f, 146.f, 0.f, 24.f);
    Chair(S, Oak, Oak, 88.f);
    S.Box(-20.f, 15.f, 46.f, 20.f, 26.f, 92.f, Cloth(0x3E4A5A, 9.f), 4.f);
}

void Bar(FStage& S, FLuck& Luck)
{
    const FPaint Oak = Wood(0x7A3E22, 0x46200E, .08f), Hide = Flat(0xA62E28, .07f);
    Shell(S, Flat(0xB0603C), Made(EMake::Checks, 0xE0D4B8, 0x2A2422, 32.f, .12f), Flat(0x6A3E2E), Oak, 88.f, Oak);
    // Bottles before a mirror, with light behind the boards.
    S.On(0, 6.f);
    S.Box(-168.f, -5.f, 108.f, 168.f, 0.f, 250.f, Oak, 1.f);
    S.Box(-160.f, -5.6f, 114.f, 160.f, -4.f, 236.f, Made(EMake::Mirror, 0xC8B8A0, 0, 1.f), 0.f);
    for (int32 I = 0; I < 3; ++I)
    {
        const float Z = 116.f + I * 41.f;
        S.Box(-160.f, -24.f, Z - 2.6f, 160.f, -3.f, Z, Oak, .5f);
        S.Box(-158.f, -7.f, Z, 158.f, -5.f, Z + 1.6f, Glow(0xFFB050, 1.6f), .2f);
        S.Shine(FAt(0.f, -9.f, Z + 3.f), FAt(150.f, 0.f, 0.f), FAt(0.f, 0.f, 1.f), Ink(0xFFB868) * 1.f);
        Goods(S, EGoods::Bottles, -156.f, 156.f, -8.f, Z, 38.f, Luck);
    }
    for (const float X : {-168.f, 160.f}) S.Box(X, -26.f, 88.f, X + 8.f, 0.f, 254.f, Oak, 1.2f);
    S.Box(-174.f, -28.f, 250.f, 174.f, 0.f, 262.f, Oak, 2.f);
    S.Stand(10.f, 296.f);
    Counter(S, -176.f, 176.f, 46.f, 106.f, Oak, Made(EMake::Stone, 0x2E1C16, 0x5A3426, 22.f, .22f), Brass, 58.f);
    S.Rod(FAt(-176.f, -14.f, 22.f), FAt(176.f, -14.f, 22.f), 2.2f, Brass);
    S.Stand(10.f, 296.f, 110.5f);
    S.Box(88.f, 10.f, 4.f, 138.f, 38.f, 36.f, Chrome, 4.f);
    S.Box(86.f, 6.f, 0.f, 140.f, 40.f, 5.f, Black, 1.f);
    S.Box(92.f, 8.6f, 25.f, 134.f, 11.f, 33.f, Flat(0xC8402E, .1f), 1.f);
    for (const float X : {98.f, 126.f}) { S.Rod(FAt(X, 6.f, 22.f), FAt(X, 2.f, 14.f), 2.4f, Black); S.Rod(FAt(X, 4.f, 0.f), FAt(X, 4.f, 7.f), 3.6f, White, 1.2f); }
    for (int32 I = 0; I < 6; ++I) S.Rod(FAt(-150.f + I * 9.f, 22.f, 0.f), FAt(-150.f + I * 9.f, 22.f, 12.f), 3.2f, Flat(0xC8D8D8, .2f), 1.15f);
    for (int32 I = 0; I < 5; ++I) { S.Stand(-130.f + I * 66.f, 262.f); Stool(S, Hide); }
    // A bench along the left wall, tables before it, and a machine that plays.
    S.On(1, 178.f);
    S.Box(-96.f, -52.f, 0.f, 96.f, 0.f, 40.f, Oak, 1.f);
    S.Box(-96.f, -54.f, 40.f, 96.f, 0.f, 50.f, Hide, 4.f);
    for (int32 I = 0; I < 5; ++I) S.Box(-95.f + I * 38.2f, -14.f, 48.f, -58.f + I * 38.2f, 0.f, 104.f, Hide, 5.f);
    for (int32 I = 0; I < 3; ++I) Hang(S, -66.f + I * 66.f, 172.f, 40.f, 54.f, Art(I & 1 ? 0xE8C070 : 0xF0A070, I & 1 ? 0x2E6E70 : 0x7A2E3A, I + 1), Brass, 2.f);
    S.On(2, 226.f);
    S.Box(-44.f, -50.f, 0.f, 44.f, 0.f, 112.f, Oak, 4.f);
    S.Rod(FAt(0.f, -50.f, 110.f), FAt(0.f, 0.f, 110.f), 44.f, Oak);
    S.Rod(FAt(0.f, -52.f, 110.f), FAt(0.f, -49.f, 110.f), 40.f, Glow(0xFF8A3A, 1.1f));
    S.Rod(FAt(0.f, -53.f, 110.f), FAt(0.f, -51.f, 110.f), 33.f, Glow(0x46C8C8, .8f));
    S.Rod(FAt(0.f, -54.f, 110.f), FAt(0.f, -52.f, 110.f), 27.f, Flat(0x2A1A16, .2f));
    for (const float X : {-38.f, 32.f}) S.Box(X, -52.f, 8.f, X + 6.f, -49.f, 108.f, Glow(0xFF5A7A, 1.2f), 2.f);
    for (int32 I = 0; I < 6; ++I) S.Box(-28.f, -51.6f, 12.f + I * 9.f, 28.f, -49.f, 17.f + I * 9.f, Brass, 1.f);
    S.Shine(FAt(0.f, -58.f, 90.f), FAt(30.f, 0.f, 0.f), FAt(0.f, 0.f, 30.f), Ink(0xFF8A5A) * .9f, FAt(0.f, -1.f, 0.f), .8f);
    for (int32 I = 0; I < 3; ++I) Pendant(S, -110.f + I * 120.f, 288.f, 200.f, 19.f, 2.1f, Flat(0x1F6A6E, .12f));
    Globe(S, -120.f, 130.f, 236.f, 12.f, 1.5f, Warm);
    S.bNear = true;
    S.Stand(-122.f, 140.f);
    Round(S, 38.f, 74.f, Oak, Iron);
    S.Rod(FAt(0.f, 0.f, 74.f), FAt(0.f, 0.f, 82.f), 4.f, Glow(0xFFA040, 1.3f), 1.2f);
    S.Bulb(FAt(0.f, 0.f, 88.f), 3.f, Ink(Warm) * .35f);
    S.Stand(138.f, 136.f);
    Round(S, 38.f, 74.f, Oak, Iron);
    S.Rod(FAt(0.f, 0.f, 74.f), FAt(0.f, 0.f, 82.f), 4.f, Glow(0xFFA040, 1.3f), 1.2f);
    S.Bulb(FAt(0.f, 0.f, 88.f), 3.f, Ink(Warm) * .35f);
    S.Stand(84.f, 146.f, 0.f, 78.f);
    Chair(S, Hide, Iron);
    S.Stand(192.f, 146.f, 0.f, -78.f);
    Chair(S, Hide, Iron);
}

void Dresses(FStage& S, FLuck& Luck)
{
    const FPaint Oak = Wood(0xB98A5A, 0x8E6238, .05f);
    Shell(S, Flat(0xE6BDB2), Made(EMake::Planks, 0xC29A6E, 0x8A6440, 12.f, .10f), Flat(0xF2EAE0), White);
    static const uint32 Left[] = {0x2E7A7C, 0x8EC4B6, 0xF0E4CC, 0xE8A24A, 0xC8503E, 0x3A4A6E}, Right[] = {0xE58CA0, 0xF2D8C8, 0xB8485E, 0xF0E8D8, 0x9A78A8, 0xE8B468};
    for (int32 Wall = 1; Wall < 3; ++Wall)
    {
        S.On(Wall, 250.f);
        for (const float X : {-140.f, 4.f}) Clothes(S, X + 6.f, X + 130.f, 186.f, Wall == 1 ? TConstArrayView<uint32>(Left) : TConstArrayView<uint32>(Right), Luck);
        S.Box(-142.f, -36.f, 206.f, 142.f, 0.f, 209.f, Oak, .8f);
        Goods(S, EGoods::Folded, -136.f, 20.f, -4.f, 209.f, 34.f, Luck);
        Goods(S, EGoods::Cartons, 26.f, 138.f, -4.f, 209.f, 32.f, Luck);
    }
    S.On(0, 0.f);
    Hang(S, 0.f, 128.f, 84.f, 196.f, Made(EMake::Mirror, 0xE4E8E8, 0, 1.f), Brass, 6.f);
    for (const float X : {-196.f, 72.f})
    {
        Shelves(S, X, X + 124.f, 32.f, 220.f, 5, Oak, EGoods::Folded, Luck);
    }
    S.Stand(0.f, 262.f);
    S.Box(-62.f, -24.f, 0.f, 62.f, 24.f, 34.f, Oak, 1.f);
    S.Box(-64.f, -26.f, 34.f, 64.f, 26.f, 42.f, Cloth(0xB8485E), 4.f);
    for (int32 I = 0; I < 4; ++I) Spot(S, FAt(-150.f + I * 100.f, 190.f, 262.f), FAt(I < 2 ? -205.f : 205.f, 250.f + (I & 1) * 60.f, 130.f), 6.f, Lamp, 3.f);
    Spot(S, FAt(-60.f, 80.f, 262.f), FAt(-112.f, 134.f, 110.f), 3.2f, Lamp, 5.f);
    Spot(S, FAt(60.f, 80.f, 262.f), FAt(112.f, 134.f, 110.f), 3.2f, Lamp, 5.f);
    Globe(S, 0.f, 230.f, 240.f, 13.f, 2.6f);
    S.bNear = true;
    S.Stand(-122.f, 134.f, 0.f, 12.f);
    Dummy(S, 0x2E7A7C, 0xF0E4CC);
    S.Stand(-58.f, 150.f, 0.f, -8.f);
    Dummy(S, 0xE8A24A, 0xC8503E);
    S.Stand(124.f, 134.f, 0.f, -14.f);
    Dummy(S, 0xE58CA0, 0xE58CA0);
}

void Office(FStage& S, FLuck& Luck)
{
    const FPaint Oak = Wood(0x9A6A40, 0x6A4224, .05f), Steel = Flat(0x7C9088, .08f);
    Shell(S, Flat(0xDCD4BE), Made(EMake::Cloth, 0x5A7478, 0x5A7478, 0.f), Flat(0xECE8DC), Oak, 92.f, Flat(0x47747A, .03f));
    S.On(0, 26.f);
    Hang(S, 0.f, 178.f, 150.f, 92.f, Art(0x7FB2C0, 0xE8D8AC, 4), Oak, 4.f);
    S.On(0, -132.f);
    for (int32 I = 0; I < 2; ++I)
    {
        const float X = -52.f + I * 50.f;
        S.Box(X, -58.f, 0.f, X + 48.f, 0.f, 134.f, Steel, .8f);
        for (int32 K = 0; K < 4; ++K) { S.Box(X + 1.5f, -60.f, 3.f + K * 32.7f, X + 46.5f, -57.f, 34.f + K * 32.7f, Steel, 1.f); S.Box(X + 16.f, -62.f, 16.f + K * 32.7f, X + 32.f, -59.f, 18.f + K * 32.7f, Chrome, .6f); S.Box(X + 17.f, -60.6f, 23.f + K * 32.7f, X + 31.f, -59.6f, 28.f + K * 32.7f, White, .1f); }
    }
    Goods(S, EGoods::Books, -50.f, 30.f, -12.f, 134.f, 32.f, Luck);
    S.On(0, 166.f);
    for (int32 I = 0; I < 2; ++I) Hang(S, 0.f, 154.f + I * 56.f, 46.f, 36.f, Art(0xF0E8D4, I ? 0xC8583E : 0x2E6E70, 3), Oak, 2.5f);
    // The desk, and all that is on it.
    S.Stand(44.f, 296.f);
    S.Box(-84.f, -36.f, 71.f, 84.f, 36.f, 75.f, Oak, 1.f);
    S.Box(-80.f, -34.f, 4.f, -40.f, 32.f, 71.f, Oak, .6f);
    S.Box(40.f, -34.f, 4.f, 80.f, 32.f, 71.f, Oak, .6f);
    S.Box(-40.f, -33.f, 20.f, 40.f, -31.f, 71.f, Oak, .4f);
    S.Stand(44.f, 296.f, 75.f);
    Reading(S, FAt(-62.f, 8.f, 0.f), 46.f, 15.f, 1.1f, Brass, 0x9FE0A8);
    S.Box(14.f, -12.f, 0.f, 56.f, 24.f, 8.f, Flat(0xD8D0BC, .06f), 2.f);
    S.Box(16.f, -8.f, 8.f, 54.f, 24.f, 42.f, Flat(0xD8D0BC, .06f), 3.f);
    S.Box(-24.f, -18.f, 0.f, -2.f, 0.f, 7.f, Flat(0xB43A2A, .12f), 2.f);
    S.Rod(FAt(-28.f, -9.f, 10.f), FAt(2.f, -9.f, 10.f), 2.6f, Flat(0xB43A2A, .12f));
    for (int32 I = 0; I < 5; ++I) S.Box(-38.f + I * .8f, 8.f, I * 1.6f, -10.f + I * .5f, 28.f, I * 1.6f + 1.3f, I % 2 ? White : Flat(0xE8D49A), .1f);
    S.Stand(44.f, 352.f);
    S.Rod(FAt(0.f, 0.f, 6.f), FAt(0.f, 0.f, 44.f), 2.6f, Chrome);
    for (int32 I = 0; I < 5; ++I) S.Rod(FAt(0.f, 0.f, 9.f), FAt(FMath::Cos(I * 1.257f) * 28.f, FMath::Sin(I * 1.257f) * 28.f, 5.f), 2.f, Chrome);
    S.Box(-25.f, -24.f, 44.f, 25.f, 24.f, 54.f, Flat(0x3A2A22, .06f), 4.f);
    S.Box(-24.f, 18.f, 58.f, 24.f, 26.f, 118.f, Flat(0x3A2A22, .06f), 5.f);
    S.On(1, 220.f);
    for (int32 I = 0; I < 3; ++I)
    {
        S.On(1, 150.f + I * 58.f);
        S.Stand(S.At.X + 34.f, S.At.Y, 0.f, 90.f);
        Chair(S, Flat(0xD86A44, .08f), Chrome);
        S.On(1, 150.f + I * 58.f);
        Hang(S, 0.f, 176.f, 44.f, 62.f, Art(I == 1 ? 0xF4C08A : 0xF08A6A, I == 1 ? 0x1F6A78 : 0x2A3E6E, I == 1 ? 0 : 2), White, 2.f);
    }
    S.On(2, 235.f);
    Shelves(S, -84.f, 84.f, 28.f, 208.f, 5, Oak, EGoods::Books, Luck);
    for (const float X : {-110.f, 110.f}) Tray(S, X, 150.f, 118.f, 34.f, 2.6f);
    Tray(S, 0.f, 310.f, 118.f, 34.f, 2.4f);
    S.bNear = true;
    S.Stand(142.f, 126.f);
    Plant(S, 130.f, Flat(0xEDE4D0, .05f), Luck);
    S.Stand(-60.f, 148.f);
    Round(S, 34.f, 44.f, Oak, Chrome);
    for (int32 I = 0; I < 4; ++I) S.Box(-20.f + I * 3.f, -14.f + I * 2.f, 44.f + I * .8f, 4.f + I * 3.f, 14.f + I * 2.f, 44.7f + I * .8f, Flat(I == 3 ? 0xE0705A : I == 1 ? 0x2E7A7A : 0xE8DFC8, .06f), .1f);
}

void Floor(FStage& S, FLuck& Luck)
{
    Shell(S, Flat(0x8E76B4), Made(EMake::Planks, 0xC08A52, 0x7E5430, 11.f, .2f), Flat(0x3A2E56), Flat(0xE8D8EC, .04f));
    S.On(0, 0.f);
    for (int32 I = 0; I < 4; ++I) S.Box(-218.f + I * 109.5f, -1.4f, 26.f, -110.f + I * 109.5f, 0.f, 232.f, Made(EMake::Mirror, 0xE4E6EC, 0, 1.f), 0.f);
    S.Box(-222.f, -2.4f, 232.f, 222.f, 0.f, 238.f, Brass, .6f);
    S.Box(-222.f, -2.4f, 20.f, 222.f, 0.f, 26.f, Brass, .6f);
    for (int32 Wall = 0; Wall < 3; ++Wall)
    {
        const float Half = Wall ? 170.f : 224.f;
        S.On(Wall, Wall ? 220.f : 0.f);
        S.Rod(FAt(-Half, -16.f, 100.f), FAt(Half, -16.f, 100.f), 2.3f, Brass);
        for (int32 I = 0; I < 5; ++I) S.Rod(FAt(-Half + 8.f + I * (Half - 8.f) * .5f, -16.f, 98.f), FAt(-Half + 8.f + I * (Half - 8.f) * .5f, 0.f, 94.f), 1.2f, Brass);
    }
    for (const float Along : {150.f, 300.f}) { S.On(1, Along); Hang(S, 0.f, 186.f, 74.f, 92.f, Art(Along < 200.f ? 0xFF7AA8 : 0x46D0E0, Along < 200.f ? 0x2A1E58 : 0x4A2468, Along < 200.f ? 1 : 3), White, 3.f); }
    // The ball of little mirrors, and lamps of three colours.
    S.Stand(0.f, 236.f);
    S.Rod(FAt(0.f, 0.f, 258.f), FAt(0.f, 0.f, High), .8f, Chrome);
    S.Ball(FAt(0.f, 0.f, 238.f), FAt(21.f), Made(EMake::Tile, 0xD8E0F0, 0x50586E, 5.f, .8f));
    const uint32 Hues[] = {0xFF5F9A, 0x46C8E8, 0xFFB24A};
    for (int32 I = 0; I < 3; ++I) Spot(S, FAt(-150.f + I * 150.f, 60.f, 264.f), FAt(-110.f + I * 110.f, 330.f, 20.f), 11.f, Hues[I], 5.f);
    Tray(S, 0.f, 160.f, 200.f, 18.f, 2.2f, 0xFFD9C0);
    S.On(2, 330.f);
    for (const float Z : {0.f, 72.f}) { S.Box(-34.f, -46.f, Z, 34.f, -2.f, Z + 70.f, Black, 2.f); S.Rod(FAt(0.f, -48.f, Z + 27.f), FAt(0.f, -45.f, Z + 27.f), 21.f, Flat(0x34343A, .1f)); S.Rod(FAt(0.f, -48.f, Z + 57.f), FAt(0.f, -45.f, Z + 57.f), 7.f, Chrome); }
    S.bNear = true;
    S.Stand(158.f, 134.f);
    Stool(S, Flat(0xC8485E, .08f), 66.f);
    S.Box(-32.f, -9.f, 68.f, 32.f, 9.f, 100.f, Flat(0xC4C8CC, .2f), 2.f);
    for (const float X : {-20.f, 20.f}) S.Rod(FAt(X, -10.6f, 82.f), FAt(X, -8.f, 82.f), 10.f, Black);
    S.Box(-8.f, -10.f, 74.f, 8.f, -8.f, 84.f, Flat(0x2A2A30, .2f), .5f);
    S.Rod(FAt(-26.f, 0.f, 108.f), FAt(26.f, 0.f, 108.f), 1.4f, Black);
    S.Stand(-158.f, 130.f, 0.f, 20.f);
    Chair(S, Flat(0xE8D8EC, .06f), Brass);
}

void Gallery(FStage& S, FLuck& Luck)
{
    Shell(S, Flat(0xEAE4D6), Made(EMake::Stone, 0x86827C, 0x76726C, 90.f, .16f), Flat(0xF0ECE2), Flat(0xF2EEE4, .03f));
    S.On(0, 0.f);
    const FPaint Oak = Wood(0xA87C4E, 0x7A5430, .05f);
    Hang(S, -112.f, 154.f, 150.f, 124.f, Art(0xF09A66, 0x1F4E7A, 0), Black, 2.4f);
    Hang(S, 66.f, 156.f, 96.f, 128.f, Art(0xE2B84A, 0xB83E34, 1), Black, 2.4f);
    Hang(S, 186.f, 156.f, 74.f, 96.f, Art(0x4AA6A0, 0xF0DCC0, 2), Black, 2.4f);
    for (const float X : {-20.f, 134.f}) S.Box(X - 6.f, -.6f, 120.f, X + 6.f, 0.f, 128.f, White, 0.f);
    S.On(1, 240.f);
    Hang(S, -62.f, 156.f, 96.f, 116.f, Art(0xF4C8B0, 0x7A2E4E, 1), Black, 2.4f);
    Hang(S, 78.f, 156.f, 104.f, 84.f, Art(0xE8D8A8, 0x2E6E5A, 2), Black, 2.4f);
    S.On(2, 240.f);
    Hang(S, -70.f, 156.f, 104.f, 104.f, Art(0x46B0C8, 0xF0B24A, 3), Black, 2.4f);
    Hang(S, 70.f, 156.f, 92.f, 120.f, Art(0xF08A7A, 0x2A2E5A, 0), Black, 2.4f);
    S.Stand(0.f, 0.f);
    for (const float X : {-70.f, 70.f}) S.Box(X - 2.f, 60.f, 288.f, X + 2.f, 400.f, 292.f, Black, .4f);
    const FAt Aims[] = {FAt(-112.f, Deep, 158.f), FAt(66.f, Deep, 160.f), FAt(186.f, Deep, 158.f), FAt(-RoomSide, 178.f, 156.f), FAt(-RoomSide, 318.f, 156.f), FAt(RoomSide, 310.f, 156.f), FAt(RoomSide, 170.f, 156.f)};
    for (int32 I = 0; I < 7; ++I) Spot(S, FAt(I < 3 ? Aims[I].X * .62f : Aims[I].X * .3f, I < 3 ? 262.f : Aims[I].Y - 10.f, 276.f), Aims[I], 6.4f, 0xFFE4C4, 4.f);
    Globe(S, 0.f, 120.f, 262.f, 9.f, 1.5f, 0xFFEAD0);
    S.Stand(0.f, 268.f);
    S.Box(-70.f, -21.f, 38.f, 70.f, 21.f, 46.f, Flat(0x2A2422, .1f), 3.f);
    for (const float X : {-58.f, 58.f}) S.Box(X - 2.f, -18.f, 0.f, X + 2.f, 18.f, 38.f, Chrome, .4f);
    S.bNear = true;
    S.Stand(126.f, 138.f, 0.f, 20.f);
    S.Box(-22.f, -22.f, 0.f, 22.f, 22.f, 92.f, White, .6f);
    const FPaint Bronze = Metal(0x9A6E3A, .35f);
    for (int32 I = 0; I < 15; ++I)
    {
        const float A = I * .42f, R = 20.f - I * .4f;
        S.Rod(FAt(FMath::Cos(A) * R, FMath::Sin(A * .5f) * 8.f, 112.f + FMath::Sin(A) * R), FAt(FMath::Cos(A + .42f) * (R - .4f), FMath::Sin(A * .5f + .21f) * 8.f, 112.f + FMath::Sin(A + .42f) * (R - .4f)), 5.4f - I * .2f, Bronze);
        S.Ball(FAt(FMath::Cos(A) * R, FMath::Sin(A * .5f) * 8.f, 112.f + FMath::Sin(A) * R), FAt(5.4f - I * .2f), Bronze);
    }
    S.Stand(-150.f, 128.f);
    Plant(S, 168.f, Flat(0x2A2A2C, .06f), Luck, false);
}

void Ironware(FStage& S, FLuck& Luck)
{
    const FPaint Rack = Flat(0x7A8488, .08f), Oak = Wood(0x9A6E44, 0x6A4628, .04f);
    Shell(S, Flat(0xCBB98E), Made(EMake::Stone, 0x949086, 0x868278, 110.f, .06f), Flat(0xDCD6C4), Oak);
    S.On(1, 236.f);
    Shelves(S, -150.f, -2.f, 34.f, 212.f, 6, Rack, EGoods::Tins, Luck);
    Shelves(S, 2.f, 150.f, 34.f, 212.f, 6, Rack, EGoods::Cartons, Luck);
    S.On(2, 236.f);
    Shelves(S, -150.f, -2.f, 34.f, 212.f, 6, Rack, EGoods::Cartons, Luck);
    Shelves(S, 2.f, 150.f, 34.f, 212.f, 6, Rack, EGoods::Tins, Luck);
    S.On(0, -160.f);
    Shelves(S, -74.f, 74.f, 34.f, 212.f, 5, Rack, EGoods::Cartons, Luck);
    // Tools on a board with holes.
    S.On(0, 76.f);
    S.Box(-150.f, -2.f, 112.f, 150.f, 0.f, 244.f, Made(EMake::Tile, 0xB08C5A, 0x7A5C36, 8.f), .3f);
    for (int32 I = 0; I < 15; ++I)
    {
        const float X = -138.f + I * 19.7f, Z = 178.f + (I % 3) * 14.f;
        const FPaint Grip = Flat(I % 4 == 0 ? 0xC8402E : I % 4 == 1 ? 0xE2B23C : I % 4 == 2 ? 0x2F6FA0 : 0x5A3620, .05f);
        S.Rod(FAt(X, -5.f, Z), FAt(X, -5.f, Z - 34.f), 1.6f, Grip, 1.2f);
        if (I % 3 == 0) { S.Box(X - 8.f, -7.f, Z, X + 6.f, -3.f, Z + 5.f, Iron, 1.f); }
        else if (I % 3 == 1) { S.Slab(FAt(X, -5.f, Z - 34.f), FAt(X + 2.f, -5.f, Z - 62.f), FAt(0.f, -1.f, 0.f), 11.f, .5f, Chrome, .1f); }
        else { S.Rod(FAt(X, -5.f, Z), FAt(X, -5.f, Z + 14.f), 1.f, Chrome); S.Ball(FAt(X, -5.f, Z + 15.f), FAt(4.f, 1.4f, 4.f), Chrome); }
    }
    S.Stand(76.f, 322.f);
    Counter(S, -130.f, 130.f, 44.f, 96.f, Oak, Wood(0x7A5230, 0x54361E, .08f), Iron, 52.f);
    S.Stand(76.f, 322.f, 100.5f);
    S.Box(24.f, 6.f, 0.f, 70.f, 40.f, 20.f, Flat(0x5A6A6E, .1f), 3.f);
    S.Slab(FAt(47.f, 8.f, 20.f), FAt(47.f, 34.f, 38.f), FAt(0.f, 0.f, 1.f), 44.f, 9.f, Flat(0xD8D0BC, .08f), 2.f);
    Goods(S, EGoods::Cartons, -120.f, -20.f, 36.f, 0.f, 26.f, Luck);
    for (int32 I = 0; I < 3; ++I) Tray(S, -130.f + I * 130.f, 210.f, 24.f, 190.f, 2.3f);
    S.bNear = true;
    S.Stand(-118.f, 136.f);
    S.Box(-58.f, -24.f, 0.f, 58.f, 26.f, 26.f, Oak, 1.f);
    const uint32 Labels[] = {0xC8402E, 0xE2B23C, 0x2F6FA0, 0x3E7A56, 0xE58CA0, 0xF0E8D4};
    for (int32 Row = 0; Row < 3; ++Row) for (int32 I = 0; I < 4 - Row; ++I)
    {
        const float X = -42.f + I * 28.f + Row * 14.f, Z = 26.f + Row * 22.f;
        S.Rod(FAt(X, 0.f, Z), FAt(X, 0.f, Z + 21.f), 12.6f, Chrome);
        S.Rod(FAt(X, 0.f, Z + 3.f), FAt(X, 0.f, Z + 18.f), 12.8f, Flat(Labels[(Row * 2 + I) % 6], .06f));
    }
    // A ladder.
    S.Stand(150.f, 142.f, 0.f, -20.f);
    for (const float X : {-22.f, 22.f}) { S.Slab(FAt(X, -26.f, 0.f), FAt(X * .72f, 0.f, 172.f), FAt(0.f, -1.f, 0.f), 3.f, 7.f, Oak, .4f); S.Slab(FAt(X, 30.f, 0.f), FAt(X * .72f, 3.f, 172.f), FAt(0.f, 1.f, 0.f), 3.f, 5.f, Oak, .4f); }
    for (int32 I = 1; I < 7; ++I) S.Box(-21.f + I * .9f, -28.f + I * 3.7f, I * 24.f, 21.f - I * .9f, -14.f + I * 3.7f, I * 24.f + 2.4f, Oak, .4f);
}

void Laundry(FStage& S, FLuck& Luck)
{
    const FPaint Enamel = Flat(0xEEF0EC, .14f);
    Shell(S, Flat(0xD4E4E2), Made(EMake::Checks, 0xE8EAE4, 0x6FA6B0, 30.f, .12f), Flat(0xEEF0EC), Flat(0x3F8C94, .05f), 116.f, Made(EMake::Tile, 0xF0F2EC, 0xA8BCBC, 11.f, .16f));
    // Two rows of machines, each with an eye.
    S.On(0, 0.f);
    for (int32 I = 0; I < 12; ++I)
    {
        const float X = -226.f + (I % 6) * 75.5f, Z = 8.f + (I / 6) * 96.f;
        S.Box(X, -66.f, Z, X + 73.5f, 0.f, Z + 94.f, Enamel, 2.f);
        S.Box(X + 3.f, -67.6f, Z + 74.f, X + 70.5f, -65.f, Z + 91.f, Flat(I / 6 ? 0x3F8C94 : 0xD86A44, .1f), .8f);
        for (int32 K = 0; K < 3; ++K) S.Rod(FAt(X + 44.f + K * 9.f, -69.f, Z + 82.5f), FAt(X + 44.f + K * 9.f, -67.f, Z + 82.5f), 2.6f, Chrome);
        S.Box(X + 8.f, -68.4f, Z + 78.f, X + 32.f, -67.f, Z + 87.f, Glow(I % 5 == 1 ? 0x8CF0A0 : 0x2A3A3A, I % 5 == 1 ? .9f : .4f), .3f);
        S.Rod(FAt(X + 36.7f, -71.f, Z + 38.f), FAt(X + 36.7f, -66.f, Z + 38.f), 27.f, Chrome, 1.06f);
        S.Rod(FAt(X + 36.7f, -71.6f, Z + 38.f), FAt(X + 36.7f, -70.f, Z + 38.f), 22.f, Flat(I % 5 == 1 ? 0x7A8E9A : 0x20282C, .35f));
        if (I % 5 == 1) for (int32 K = 0; K < 5; ++K) S.Ball(FAt(X + 36.7f + Luck.In(-10.f, 10.f), -71.f, Z + 30.f + Luck.In(-7.f, 8.f)), FAt(8.f, 1.4f, 7.f), Flat(K & 1 ? 0xE58CA0 : 0xF0E4CC, .2f));
        S.Box(X + 62.f, -74.f, Z + 34.f, X + 66.f, -69.f, Z + 44.f, Chrome, 1.f);
    }
    S.Box(-232.f, -70.f, 200.f, 232.f, 0.f, 206.f, Flat(0x3F8C94, .06f), 1.f);
    Goods(S, EGoods::Cartons, -220.f, 60.f, -20.f, 206.f, 30.f, Luck);
    S.On(1, 210.f);
    S.Box(-104.f, -66.f, 86.f, 104.f, 0.f, 91.f, Flat(0xF0E8D4, .1f), 1.4f);
    for (const float X : {-96.f, 0.f, 96.f}) S.Rod(FAt(X, -58.f, 0.f), FAt(X, -58.f, 86.f), 2.4f, Chrome);
    Goods(S, EGoods::Folded, -96.f, 60.f, -18.f, 91.f, 40.f, Luck);
    Hang(S, 0.f, 186.f, 128.f, 64.f, Art(0xF0E8D4, 0x3F8C94, 3), Wood(0x9A6E44, 0x6A4628), 3.f);
    S.On(2, 160.f);
    S.Box(-42.f, -40.f, 0.f, 42.f, 0.f, 172.f, Flat(0xD86A44, .1f), 2.f);
    S.Box(-34.f, -41.4f, 74.f, 34.f, -39.f, 160.f, Flat(0xE8E4D4, .08f), 1.f);
    for (int32 I = 0; I < 9; ++I) { const float X = -31.f + (I % 3) * 21.f, Z = 78.f + (I / 3) * 27.f; S.Box(X, -42.4f, Z, X + 19.f, -41.f, Z + 24.f, Flat(I % 4 == 0 ? 0x2F6FA0 : I % 4 == 1 ? 0xE2B23C : I % 4 == 2 ? 0xC8402E : 0x3E7A56, .06f), .6f); }
    S.Box(-20.f, -44.f, 20.f, 20.f, -39.f, 36.f, Black, 2.f);
    for (int32 I = 0; I < 3; ++I) Tray(S, -140.f + I * 140.f, 190.f, 40.f, 150.f, 2.5f, 0xEAFAF4);
    S.bNear = true;
    for (int32 I = 0; I < 2; ++I) { S.Stand(92.f + I * 56.f, 142.f, 0.f, 180.f); Chair(S, Flat(0xE8902A, .1f), Chrome); }
    // A basket on wheels.
    S.Stand(-118.f, 132.f, 0.f, 10.f);
    for (const float X : {-34.f, 34.f}) for (const float Y : {-20.f, 20.f}) { S.Rod(FAt(X, Y - 1.5f, 5.f), FAt(X, Y + 1.5f, 5.f), 5.f, Black); S.Rod(FAt(X, Y, 8.f), FAt(X * 1.1f, Y * 1.1f, 74.f), 1.2f, Chrome); }
    for (int32 K = 0; K < 6; ++K) { const float Z = 34.f + K * 8.f, G = 1.f + K * .02f; for (const float Y : {-22.f, 22.f}) S.Rod(FAt(-36.f * G, Y * G, Z), FAt(36.f * G, Y * G, Z), .8f, Chrome); for (const float X : {-36.f, 36.f}) S.Rod(FAt(X * G, -22.f * G, Z), FAt(X * G, 22.f * G, Z), .8f, Chrome); }
    for (int32 K = 0; K < 12; ++K) S.Rod(FAt(-34.f + K * 6.2f, -22.f, 34.f), FAt(-37.f + K * 6.7f, -24.f, 74.f), .6f, Chrome);
    const uint32 Wash[] = {0xF0E8DC, 0x7FB0C8, 0xE58CA0, 0xF0E4CC, 0xE8B45A};
    for (int32 K = 0; K < 11; ++K) S.Ball(FAt(Luck.In(-24.f, 24.f), Luck.In(-12.f, 12.f), Luck.In(46.f, 76.f)), FAt(Luck.In(10.f, 16.f), Luck.In(8.f, 13.f), Luck.In(5.f, 9.f)), Cloth(Wash[K % 5], 5.f));
}

void Library(FStage& S, FLuck& Luck)
{
    const FPaint Oak = Wood(0x74441F, 0x44240F, .07f);
    Shell(S, Flat(0x7E5A3C), Made(EMake::Planks, 0x7A5230, 0x46290F, 13.f, .10f), Flat(0xD8C8A8), Oak);
    S.Stand(0.f, 0.f);
    S.Box(-130.f, 120.f, 0.f, 130.f, 340.f, 1.2f, Cloth(0x7A2A28), .5f);
    S.Box(-114.f, 136.f, 1.f, 114.f, 324.f, 1.5f, Cloth(0x2E4E4A), .2f);
    S.On(0, 0.f);
    for (int32 I = 0; I < 3; ++I) Shelves(S, -228.f + I * 153.f, -79.f + I * 153.f, 30.f, 252.f, 8, Oak, EGoods::Books, Luck);
    for (int32 Wall = 1; Wall < 3; ++Wall) { S.On(Wall, 262.f); for (int32 I = 0; I < 2; ++I) Shelves(S, -150.f + I * 150.f, -4.f + I * 150.f, 28.f, 236.f, 7, Oak, EGoods::Books, Luck); }
    // Steps to the upper ones.
    S.On(0, -84.f);
    for (const float X : {-20.f, 20.f}) S.Slab(FAt(X, -88.f, 0.f), FAt(X, -34.f, 238.f), FAt(0.f, -1.f, 0.f), 3.4f, 7.f, Oak, .5f);
    for (int32 I = 1; I < 9; ++I) S.Rod(FAt(-20.f, -88.f + I * 6.f, I * 26.4f), FAt(20.f, -88.f + I * 6.f, I * 26.4f), 1.8f, Oak);
    S.Stand(150.f, 306.f, 0.f, -28.f);
    Sofa(S, 86.f, Flat(0x8A3A28, .06f), Oak, 0xD8A24A);
    Standing(S, 202.f, 344.f, 1.8f);
    for (const float X : {-86.f, 86.f}) Pendant(S, X, 200.f, 206.f, 24.f, 3.1f, Flat(0x2E6A4E, .14f));
    S.Stand(0.f, 262.f);
    Table(S, 128.f, 62.f, 76.f, Oak);
    S.Stand(0.f, 262.f, 76.f);
    Reading(S, FAt(-40.f, 8.f, 0.f), 44.f, 14.f, 1.f, Brass, 0x9FE0A8);
    for (int32 I = 0; I < 9; ++I) { const float X = 6.f + (I % 3) * 20.f, Z = (I / 3) * 4.f; S.Box(X - 8.f, -12.f + (I / 3), Z, X + 9.f, 12.f - (I / 3), Z + 3.8f, Flat(I % 4 == 0 ? 0x7A2E24 : I % 4 == 1 ? 0x1F4E54 : I % 4 == 2 ? 0xC79A3E : 0xD8CBAE, .03f), .5f); }
    S.bNear = true;
    S.Stand(-104.f, 142.f, 0.f, 6.f);
    Table(S, 132.f, 62.f, 74.f, Oak);
    S.Stand(-104.f, 142.f, 74.f, 6.f);
    const uint32 Covers[] = {0xB5402F, 0x1F6A70, 0xE2B23C, 0x2C3550, 0xE8DFC8, 0x5B6B3E, 0xD98A5A};
    for (int32 I = 0; I < 24; ++I) { const float X = -50.f + (I % 6) * 20.f, Z = (I / 12) * 4.4f, Y = (I / 6 % 2) * 26.f - 14.f; S.Box(X - 8.f, Y - 11.f, Z, X + 8.f + (I % 3), Y + 11.f, Z + 4.2f, Flat(Covers[(I * 5 + I / 6) % 7], .05f), .5f); }
    S.Slab(FAt(-28.f, 2.f, 9.f), FAt(-28.f, 8.f, 32.f), FAt(0.f, -1.f, 0.f), 17.f, 3.4f, Flat(0xB5402F, .06f), .5f);
    S.Slab(FAt(20.f, 2.f, 9.f), FAt(20.f, 8.f, 33.f), FAt(0.f, -1.f, 0.f), 18.f, 3.4f, Flat(0x1F6A70, .06f), .5f);
}

void Hairdresser(FStage& S, FLuck& Luck)
{
    const FPaint Teal = Flat(0x2F8488, .1f), Rose = Flat(0xEDB6BE);
    Shell(S, Rose, Made(EMake::Checks, 0xF0EAE2, 0x2A282C, 32.f, .14f), Flat(0xF4EEE8), White, 84.f, Made(EMake::Tile, 0xF2E4E2, 0xC8A8AC, 12.f, .14f));
    S.On(0, 0.f);
    S.Box(-214.f, -44.f, 74.f, 214.f, 0.f, 80.f, Made(EMake::Stone, 0xF2EDE4, 0xD4C6BC, 26.f, .14f), 1.6f);
    for (int32 I = 0; I < 3; ++I)
    {
        const float X = -142.f + I * 142.f;
        Hang(S, X, 150.f, 84.f, 112.f, Made(EMake::Mirror, 0xE8ECEC, 0, 1.f), Brass, 4.f);
        for (int32 K = 0; K < 7; ++K) for (const float Hand : {-1.f, 1.f}) S.Ball(FAt(X + Hand * 52.f, -4.f, 100.f + K * 17.f), FAt(3.7f), Glow(0xFFE2BC, 1.9f));
        S.Shine(FAt(X, -12.f, 150.f), FAt(50.f, 0.f, 0.f), FAt(0.f, 0.f, 50.f), Ink(0xFFE0BC) * 1.5f, FAt(0.f, -1.f, 0.f), .7f);
        Goods(S, EGoods::Bottles, X - 34.f, X - 4.f, -12.f, 80.f, 26.f, Luck);
        S.Rod(FAt(X + 26.f, -20.f, 80.f), FAt(X + 26.f, -20.f, 92.f), 5.f, Teal);
        S.Box(X - 40.f, -40.f, 20.f, X + 40.f, -4.f, 74.f, White, .8f);
        for (int32 K = 0; K < 2; ++K) S.Box(X - 38.f, -41.6f, 23.f + K * 25.f, X + 38.f, -39.f, 46.f + K * 25.f, Rose, .8f);
        // The chair before it.
        S.Stand(X, 306.f, 0.f, 180.f);
        S.Rod(FAt(0.f), FAt(0.f, 0.f, 4.f), 27.f, Chrome, .85f);
        S.Rod(FAt(0.f), FAt(0.f, 0.f, 42.f), 6.f, Chrome);
        S.Box(-27.f, -25.f, 42.f, 27.f, 24.f, 55.f, Teal, 5.f);
        S.Box(-25.f, 17.f, 56.f, 25.f, 29.f, 104.f, Teal, 6.f);
        S.Box(-12.f, 19.f, 106.f, 12.f, 28.f, 122.f, Teal, 4.f);
        for (const float Arm : {-31.f, 24.f}) { S.Box(Arm, -22.f, 66.f, Arm + 7.f, 20.f, 71.f, Teal, 2.f); S.Rod(FAt(Arm + 3.5f, 0.f, 50.f), FAt(Arm + 3.5f, 0.f, 67.f), 1.6f, Chrome); }
        S.On(0, 0.f);
    }
    // Dryers under which one sits.
    for (int32 I = 0; I < 2; ++I)
    {
        S.On(1, 170.f + I * 94.f);
        S.Stand(-RoomSide + 44.f, S.At.Y, 0.f, 90.f);
        Sofa(S, 74.f, Flat(0xD8788C, .08f), Chrome);
        S.Rod(FAt(0.f, 40.f, 0.f), FAt(0.f, 40.f, 156.f), 2.4f, Chrome);
        S.Rod(FAt(0.f, 40.f, 154.f), FAt(0.f, 10.f, 160.f), 2.4f, Chrome);
        S.Ball(FAt(0.f, 4.f, 138.f), FAt(20.f, 21.f, 19.f), Metal(0xE0D8D4, .4f));
    }
    S.On(2, 220.f);
    for (int32 I = 0; I < 3; ++I) Hang(S, -84.f + I * 84.f, 174.f, 62.f, 84.f, Art(I == 1 ? 0xF4C8B0 : 0x46B0B8, I == 1 ? 0x7A2E4E : 0xF0A0B0, 1 + I % 2), Brass, 2.f);
    Globe(S, -90.f, 190.f, 240.f, 13.f, 2.f, 0xFFE6CC);
    Globe(S, 90.f, 190.f, 240.f, 13.f, 2.f, 0xFFE6CC);
    S.bNear = true;
    S.Stand(146.f, 128.f);
    Plant(S, 124.f, White, Luck);
    S.Stand(-150.f, 140.f);
    Round(S, 32.f, 48.f, White, Chrome);
    Flowers(S, FAt(0.f, 4.f, 48.f), 46.f, Teal, 0xE4607A, Luck);
}

void Lamps(FStage& S, FLuck& Luck)
{
    const FPaint Oak = Wood(0x6E4426, 0x3E2210, .08f);
    Shell(S, Flat(0x8A5440), Made(EMake::Planks, 0x7A5230, 0x46290F, 14.f, .14f), Flat(0x4A3028), Oak, 70.f, Oak);
    S.Open = 1.05f;
    const uint32 Hues[] = {0xFFC070, 0xFFDCA8, 0xFF9A4A, 0xFFE8C8, 0xF0A890}, Shades[] = {0xC8583E, 0x2E7A7A, 0xE0A23C, 0xF0E4CC, 0x7A3A58};
    int32 N = 0;
    for (int32 I = 0; I < 14; ++I)
    {
        const float X = -196.f + (I % 7) * 65.f + Luck.In(-17.f, 17.f), Y = I < 7 ? Luck.In(290.f, 360.f) : Luck.In(110.f, 200.f), Z = Luck.In(180.f, 248.f);
        S.bNear = I >= 7;
        S.Stand(X, Y);
        S.Rod(FAt(0.f, 0.f, Z), FAt(0.f, 0.f, High), .5f, Brass);
        const uint32 Hue = Hues[I * 2 % 5];
        if (I % 3 == 0) S.Ball(FAt(0.f, 0.f, Z - 8.f), FAt(11.f + I % 4), Glow(Hue, 1.3f));
        else if (I % 3 == 1) { S.Rod(FAt(0.f, 0.f, Z - 14.f), FAt(0.f, 0.f, Z + 4.f), 17.f, Flat(Shades[I % 5], .1f), .35f).bClear = true; S.Ball(FAt(0.f, 0.f, Z - 14.f), FAt(10.f, 10.f, 4.f), Glow(Hue, 2.2f)); }
        else { S.Rod(FAt(0.f, 0.f, Z - 26.f), FAt(0.f, 0.f, Z), 8.f, Glow(Hue, 1.05f), .9f); S.Rod(FAt(0.f, 0.f, Z), FAt(0.f, 0.f, Z + 4.f), 8.4f, Brass, .3f); }
        if (I % 3 != 1) S.Bulb(FAt(0.f, 0.f, Z - 12.f), 9.f, Ink(Hue) * 1.5f);
    }
    S.bNear = false;
    S.On(0, 0.f);
    for (int32 Row = 0; Row < 2; ++Row)
    {
        S.Box(-214.f, -34.f, 73.f + Row * 74.f, 214.f, 0.f, 77.f + Row * 74.f, Oak, 1.f);
        for (int32 I = 0; I < 7; ++I, ++N) Reading(S, FAt(-186.f + I * 62.f, -17.f, 77.f + Row * 74.f), 40.f + (N * 7 % 14), 12.f + N % 5, N % 3 ? 0.f : .8f, Flat(Shades[N * 3 % 5], .12f), Hues[N * 2 % 5]);
    }
    for (int32 Wall = 1; Wall < 3; ++Wall)
    {
        S.On(Wall, 260.f);
        S.Box(-120.f, -30.f, 86.f, 120.f, 0.f, 90.f, Oak, 1.f);
        for (int32 I = 0; I < 4; ++I, ++N) Reading(S, FAt(-88.f + I * 60.f, -15.f, 90.f), 42.f + (N * 5 % 12), 13.f, I == 1 ? .8f : 0.f, Flat(Shades[N % 5], .12f), Hues[N % 5]);
    }
    S.bNear = true;
    Standing(S, -128.f, 132.f, 1.3f);
    S.Stand(126.f, 138.f);
    Round(S, 36.f, 62.f, Oak, Brass);
    Reading(S, FAt(-10.f, 4.f, 62.f), 58.f, 19.f, 1.1f, Flat(0x2E7A7A, .16f));
    S.Ball(FAt(18.f, -8.f, 69.f), FAt(7.f), Brass);
}

using FFurnish = void (*)(FStage&, FLuck&);
const FFurnish Furnish[Rooms] = {Hall, Desk, Parlour, Telly, Kitchen, Empty, Bar, Dresses, Office, Floor, Gallery, Ironware, Laundry, Library, Hairdresser, Lamps};
// How bright the picture of each comes out, the middle of what one sees.
const float Keys[Rooms] = {.30f, .28f, .26f, .085f, .34f, .085f, .20f, .33f, .32f, .24f, .36f, .32f, .38f, .20f, .36f, .17f};

FStage Stage(int32 Kind)
{
    FStage S;
    FLuck Luck(uint32(Kind) * 977u + 5u);
    Furnish[Kind](S, Luck);
    S.Open = Keys[Kind];
    // The wall with the window, which a lamp shines on and a mirror shows.
    {
        const FPaint Wall = S.Things[2].Is;
        const int32 First = S.Things.Num();
        S.bNear = false;
        S.Stand(0.f, 0.f);
        S.Box(-RoomSide, -20.f, 0.f, RoomSide, 0.f, 30.f, Wall, 0.f);
        S.Box(-RoomSide, -20.f, 285.f, RoomSide, 0.f, High, Wall, 0.f);
        S.Box(-RoomSide, -20.f, 30.f, -184.f, 0.f, 285.f, Wall, 0.f);
        S.Box(184.f, -20.f, 30.f, RoomSide, 0.f, 285.f, Wall, 0.f);
        for (int32 I = First; I < S.Things.Num(); ++I) S.Things[I].bFront = true;
    }
    for (FThing& T : S.Things)
    {
        const auto Straight = [](const FAt& V) { return FMath::Max3(FMath::Abs(V.X), FMath::Abs(V.Y), FMath::Abs(V.Z)) > .99999f; };
        T.bPlumb = T.Form == EForm::Box && Straight(T.X) && Straight(T.Y) && Straight(T.Z);
        const auto Part = [&T](float X, float Y, float Z) { return FMath::Abs(X) * T.Half.X + FMath::Abs(Y) * T.Half.Y + FMath::Abs(Z) * T.Half.Z; };
        T.Reach = FAt(Part(T.X.X, T.Y.X, T.Z.X), Part(T.X.Y, T.Y.Y, T.Z.Y), Part(T.X.Z, T.Y.Z, T.Z.Z));
    }
    return S;
}

// ---------------------------------------------------------------- rays

struct FSeen { float Far = 1.e9f; int32 Who = INDEX_NONE; FAt P = FAt(0.f), N = FAt(0.f); };

float Over(float V) { return FMath::Abs(V) < 1.e-7f ? (V < 0.f ? -1.e7f : 1.e7f) : 1.f / V; }

/** Where a ray meets it from outside, if that is nearer than Far, and which way its skin faces there. */
bool Meets(const FThing& T, const FAt& From, const FAt& Way, const FAt& Inverse, float& Far, FAt* N)
{
    constexpr float Least = .02f;
    const FAt R = From - T.Mid;
    const FAt O = T.bPlumb ? R : FAt(R | T.X, R | T.Y, R | T.Z), D = T.bPlumb ? Way : FAt(Way | T.X, Way | T.Y, Way | T.Z);
    if (T.Form == EForm::Box)
    {
        const FAt I = T.bPlumb ? Inverse : FAt(Over(D.X), Over(D.Y), Over(D.Z)), Half = T.bPlumb ? T.Reach : T.Half;
        const float Ax = (-Half.X - O.X) * I.X, Bx = (Half.X - O.X) * I.X, Ay = (-Half.Y - O.Y) * I.Y, By = (Half.Y - O.Y) * I.Y, Az = (-Half.Z - O.Z) * I.Z, Bz = (Half.Z - O.Z) * I.Z;
        const float Nx = FMath::Min(Ax, Bx), Ny = FMath::Min(Ay, By), Nz = FMath::Min(Az, Bz), In = FMath::Max3(Nx, Ny, Nz), Out = FMath::Min(FMath::Max(Ax, Bx), FMath::Min(FMath::Max(Ay, By), FMath::Max(Az, Bz)));
        if (In > Out || In < Least || In >= Far) return false;
        Far = In;
        if (!N) return true;
        const FAt Q = O + D * In;
        const int32 Face = In == Nx ? 0 : In == Ny ? 1 : 2;
        const auto Bent = [&T](float At, float Far2) { const float E = FMath::Min(T.Edge, Far2), Off = FMath::Abs(At) - Far2 + E; return Off > 0.f && E > .05f ? (At < 0.f ? -.95f : .95f) * FMath::Square(Off / E) : 0.f; };
        const FAt M(Face == 0 ? (D.X < 0.f ? 1.f : -1.f) : Bent(Q.X, Half.X), Face == 1 ? (D.Y < 0.f ? 1.f : -1.f) : Bent(Q.Y, Half.Y), Face == 2 ? (D.Z < 0.f ? 1.f : -1.f) : Bent(Q.Z, Half.Z));
        *N = (T.bPlumb ? M : T.X * M.X + T.Y * M.Y + T.Z * M.Z).GetSafeNormal();
        return true;
    }
    if (T.Form == EForm::Ball)
    {
        const FAt I(1.f / T.Half.X, 1.f / T.Half.Y, 1.f / T.Half.Z), Q = O * I, W = D * I;
        const float A = W | W, B = Q | W, C = (Q | Q) - 1.f, Root = B * B - A * C;
        if (Root < 0.f || C < 0.f) return false;
        const float In = (-B - FMath::Sqrt(Root)) / A;
        if (In < Least || In >= Far) return false;
        Far = In;
        if (N) { const FAt M = (Q + W * In) * I; *N = (T.X * M.X + T.Y * M.Y + T.Z * M.Z).GetSafeNormal(); }
        return true;
    }
    const float Low = T.Half.X, High2 = T.Half.X * T.Top, H = T.Half.Z, K = (High2 - Low) / (2.f * H), E = (Low + High2) * .5f + K * O.Z;
    const float A = D.X * D.X + D.Y * D.Y - K * K * D.Z * D.Z, B = O.X * D.X + O.Y * D.Y - K * D.Z * E, C = O.X * O.X + O.Y * O.Y - E * E, Root = B * B - A * C;
    bool bMet = false;
    if (Root >= 0.f && FMath::Abs(A) > 1.e-9f)
    {
        const float Sq = FMath::Sqrt(Root);
        for (const float In : {(-B - Sq) / A, (-B + Sq) / A})
        {
            const float Up = O.Z + D.Z * In;
            if (In < Least || In >= Far || FMath::Abs(Up) > H) continue;
            const FAt M(O.X + D.X * In, O.Y + D.Y * In, -K * (E + K * D.Z * In));
            if ((M | D) >= 0.f) continue;
            Far = In;
            bMet = true;
            if (N) *N = (T.X * M.X + T.Y * M.Y + T.Z * M.Z).GetSafeNormal();
        }
    }
    if (FMath::Abs(D.Z) > 1.e-6f)
    {
        const float End = D.Z < 0.f ? H : -H, In = (End - O.Z) / D.Z, Px = O.X + D.X * In, Py = O.Y + D.Y * In;
        if (In >= Least && In < Far && Px * Px + Py * Py <= FMath::Square(D.Z < 0.f ? High2 : Low)) { Far = In; bMet = true; if (N) *N = T.Z * (D.Z < 0.f ? 1.f : -1.f); }
    }
    return bMet;
}

// All that stands in a room, sorted into boxes within boxes.
class FTree
{
public:
    explicit FTree(const TArray<FThing>& InThings) : Things(InThings)
    {
        TArray<FAt> Lows, Highs;
        for (int32 I = 0; I < Things.Num(); ++I)
        {
            const FThing& T = Things[I];
            const auto Reach = [&T](float X, float Y, float Z)
            {
                if (T.Form == EForm::Box) return FMath::Abs(X) * T.Half.X + FMath::Abs(Y) * T.Half.Y + FMath::Abs(Z) * T.Half.Z;
                if (T.Form == EForm::Ball) return FMath::Sqrt(FMath::Square(X * T.Half.X) + FMath::Square(Y * T.Half.Y) + FMath::Square(Z * T.Half.Z));
                return FMath::Abs(Z) * T.Half.Z + FMath::Sqrt(FMath::Max(0.f, 1.f - Z * Z)) * T.Half.X * FMath::Max(1.f, T.Top);
            };
            const FAt Half(Reach(T.X.X, T.Y.X, T.Z.X) + .01f, Reach(T.X.Y, T.Y.Y, T.Z.Y) + .01f, Reach(T.X.Z, T.Y.Z, T.Z.Z) + .01f);
            Lows.Add(T.Mid - Half);
            Highs.Add(T.Mid + Half);
            Order.Add(I);
        }
        Split(Lows, Highs, 0, Order.Num());
    }

    template <ESees Sees> bool Cast(const FAt& From, const FAt& Way, float Reach, FSeen* Out) const
    {
        const FAt I(Over(Way.X), Over(Way.Y), Over(Way.Z));
        int32 Stack[48], Top = 0;
        Stack[Top++] = 0;
        float Far = Reach;
        int32 Who = INDEX_NONE;
        while (Top)
        {
            const FNode& Node = Nodes[Stack[--Top]];
            const float Ax = (Node.Low.X - From.X) * I.X, Bx = (Node.High.X - From.X) * I.X, Ay = (Node.Low.Y - From.Y) * I.Y, By = (Node.High.Y - From.Y) * I.Y, Az = (Node.Low.Z - From.Z) * I.Z, Bz = (Node.High.Z - From.Z) * I.Z;
            const float In = FMath::Max3(FMath::Min(Ax, Bx), FMath::Min(Ay, By), FMath::Min(Az, Bz)), End = FMath::Min(FMath::Max(Ax, Bx), FMath::Min(FMath::Max(Ay, By), FMath::Max(Az, Bz)));
            if (In > End || End < 0.f || In > Far) continue;
            if (Node.Count == 0)
            {
                const bool bBack = (Node.Axis == 0 ? Way.X : Node.Axis == 1 ? Way.Y : Way.Z) < 0.f;
                Stack[Top++] = bBack ? Node.First : Node.Other;
                Stack[Top++] = bBack ? Node.Other : Node.First;
                continue;
            }
            for (int32 K = 0; K < Node.Count; ++K)
            {
                const int32 W = Order[Node.First + K];
                const FThing& T = Things[W];
                if (Sees == ESees::Walls ? T.bNear || T.bFront : Sees == ESees::Near ? !T.bNear : Sees == ESees::Light && T.bClear) continue;
                if (!Meets(T, From, Way, I, Far, Out ? &Out->N : nullptr)) continue;
                if (!Out) return true;
                Who = W;
            }
        }
        if (Who == INDEX_NONE) return false;
        Out->Far = Far;
        Out->Who = Who;
        Out->P = From + Way * Far;
        return true;
    }

private:
    struct FNode { FAt Low, High; int32 First = 0, Other = 0, Count = 0, Axis = 0; };

    int32 Split(const TArray<FAt>& Lows, const TArray<FAt>& Highs, int32 First, int32 Count)
    {
        const int32 Me = Nodes.Num();
        Nodes.AddDefaulted_GetRef();
        FAt Low(1.e9f), High(-1.e9f), MidLow(1.e9f), MidHigh(-1.e9f);
        const auto Least = [](const FAt& A, const FAt& B) { return FAt(FMath::Min(A.X, B.X), FMath::Min(A.Y, B.Y), FMath::Min(A.Z, B.Z)); };
        const auto Most = [](const FAt& A, const FAt& B) { return FAt(FMath::Max(A.X, B.X), FMath::Max(A.Y, B.Y), FMath::Max(A.Z, B.Z)); };
        for (int32 K = First; K < First + Count; ++K)
        {
            const FAt Mid = (Lows[Order[K]] + Highs[Order[K]]) * .5f;
            Low = Least(Low, Lows[Order[K]]);
            High = Most(High, Highs[Order[K]]);
            MidLow = Least(MidLow, Mid);
            MidHigh = Most(MidHigh, Mid);
        }
        FNode Is;
        Is.Low = Low;
        Is.High = High;
        Is.First = First;
        Is.Count = Count;
        if (Count > 2)
        {
            // Where a cut leaves the least skin for rays to meet: walls and carpets on one side, what is small on the other.
            const auto Skin2 = [](const FAt& A, const FAt& B) { const FAt L = B - A; return L.X * L.Y + L.Y * L.Z + L.Z * L.X; };
            TArray<int32> Mine, Kept;
            TArray<float> After;
            float Least2 = Skin2(Low, High) * Count;
            int32 Cut = 0;
            for (int32 Axis = 0; Axis < 3; ++Axis)
            {
                const auto At = [&Lows, &Highs, Axis](int32 I) { const FAt Twice = Lows[I] + Highs[I]; return Axis == 0 ? Twice.X : Axis == 1 ? Twice.Y : Twice.Z; };
                Mine.Reset();
                for (int32 K = 0; K < Count; ++K) Mine.Add(Order[First + K]);
                Mine.Sort([&At](int32 A, int32 B) { return At(A) < At(B) || (At(A) == At(B) && A < B); });
                After.SetNum(Count + 1);
                FAt A(1.e9f), B(-1.e9f);
                for (int32 K = Count - 1; K > 0; --K) { A = Least(A, Lows[Mine[K]]); B = Most(B, Highs[Mine[K]]); After[K] = Skin2(A, B) * (Count - K); }
                A = FAt(1.e9f);
                B = FAt(-1.e9f);
                for (int32 K = 1; K < Count; ++K)
                {
                    A = Least(A, Lows[Mine[K - 1]]);
                    B = Most(B, Highs[Mine[K - 1]]);
                    const float Costs = Skin2(A, B) * K + After[K];
                    if (Costs < Least2) { Least2 = Costs; Cut = K; Is.Axis = Axis; Kept = Mine; }
                }
            }
            if (Cut)
            {
                for (int32 K = 0; K < Count; ++K) Order[First + K] = Kept[K];
                Is.Count = 0;
                Is.First = Split(Lows, Highs, First, Cut);
                Is.Other = Split(Lows, Highs, First + Cut, Count - Cut);
            }
        }
        Nodes[Me] = Is;
        return Me;
    }

    const TArray<FThing>& Things;
    TArray<FNode> Nodes;
    TArray<int32> Order;
};

// ---------------------------------------------------------------- what it is like to look at

float Chance(int32 X, int32 Y, uint32 Seed)
{
    uint32 H = uint32(X) * 374761393u + uint32(Y) * 668265263u + Seed * 2246822519u;
    H = (H ^ (H >> 13)) * 1274126177u;
    return float((H ^ (H >> 16)) >> 8) * (1.f / 16777216.f);
}

FAt Mix(const FAt& A, const FAt& B, float K) { return A + (B - A) * FMath::Clamp(K, 0.f, 1.f); }

/** Made up here: a beach in the evening, shapes, hills, arches, and a chart of islands that are nowhere. */
FAt Drawn(const FPaint& Is, float U, float V, float Wide2, uint32 Seed)
{
    const FAt Cream = Ink(0xF2E8D2), Dark = Ink(0x1E1A24);
    const float X = (U - .5f) * Wide2;
    switch (int32(Is.Size + .5f))
    {
    case 0:
    {
        const float Shore = .64f, Sx = X - .16f * Wide2, Sun = FMath::Sqrt(Sx * Sx + FMath::Square(V - .47f));
        FAt C = V < Shore ? Mix(Is.B, Is.A, FMath::Pow(V / Shore, 1.5f)) : Mix(Is.B * .75f, Is.B * .3f, (V - Shore) * 2.6f);
        if (V < Shore && Sun < .15f) C = Mix(Ink(0xFFF0C0), Ink(0xFFB058), Sun / .15f);
        if (V >= Shore && FMath::Abs(Sx) < .05f + (V - Shore) * .35f && Chance(int32(V * 46.f), 3, Seed) > .45f) C = Mix(C, Ink(0xFFC070), .8f);
        const float Trunk = -.30f * Wide2 + .05f * FMath::Sin(V * 3.4f), Lx = X - (-.30f * Wide2 + .05f * FMath::Sin(.9f)), Ly = V - .26f, L = FMath::Sqrt(Lx * Lx + Ly * Ly), A = FMath::Atan2(Ly - .5f * L * L * 4.f, Lx);
        if ((V > .26f && FMath::Abs(X - Trunk) < .011f + .008f * V) || L < .24f * FMath::Pow(FMath::Abs(FMath::Cos(A * 3.5f)), .7f) || V > .93f - .05f * FMath::Sin(U * 7.f)) C = Dark;
        return C;
    }
    case 1:
    {
        FAt C = Is.A;
        if (FMath::Square(X + .1f) + FMath::Square(V - .40f) < .085f) C = Is.B;
        if (V > .62f && FMath::Square(X - .12f) + FMath::Square(V - .62f) < .07f) C = Cream;
        const float Bars = (X - .16f) / .055f;
        if (V < .56f && Bars > 0.f && Bars < 5.f && (int32(Bars) & 1) == 0) C = Dark;
        if (FMath::Abs(V - .62f) < .008f) C = Dark;
        return C;
    }
    case 2:
    {
        FAt C = Mix(Cream, Is.A, V * 1.4f);
        if (FMath::Square(X - .18f) + FMath::Square(V - .30f) < .011f) C = Ink(0xF08A50);
        for (int32 K = 0; K < 4; ++K)
        {
            const float Ridge = .42f + K * .14f + .055f * FMath::Sin(U * (4.f + K * 1.7f) + K * 2.1f + Seed % 7) + .02f * FMath::Sin(U * 17.f + K);
            if (V > Ridge) C = Mix(Is.A, Is.B, (K + 1) * .25f);
        }
        return C;
    }
    case 3:
    {
        const float R = FMath::Sqrt(X * X + FMath::Square(V - .92f));
        const FAt Band[] = {Is.B, Cream, Is.A, Dark, Is.A * .55f + Is.B * .45f};
        const int32 K = int32(R / .13f);
        return V < .92f && K > 0 && K < 6 ? Band[K - 1] : Cream * .92f;
    }
    default:
    {
        const float Land = FPalmBrush::Clouds(U * 5.2f + 3.1f, V * 3.6f + 1.7f, 11u);
        FAt C = Land > .56f ? Is.B * (.86f + .2f * Land) : Mix(Is.A, Is.A * .72f, (.56f - Land) * 3.f);
        if (FMath::Abs(Land - .56f) < .010f) C = Dark;
        if (FMath::Frac(U * 9.f) < .022f || FMath::Frac(V * 6.f) < .026f) C = Mix(C, Dark, .25f);
        const float Trip = .30f + .28f * FMath::Sin(U * 4.4f);
        if (U > .16f && U < .84f && FMath::Abs(V - Trip) < .008f && FMath::Frac(U * 26.f) < .62f) C = Ink(0xC02A20);
        return C;
    }
    }
}

/** Its colour there. What is woven bends the way it faces. */
FAt Skin(const FThing& T, const FAt& P, FAt& N)
{
    const FPaint& Is = T.Is;
    if (Is.Make == EMake::Glow) return Is.A;
    const FAt R = P - T.Mid, Q(R | T.X, R | T.Y, R | T.Z);
    float U, V, Lu, Lv;
    if (T.Form == EForm::Box)
    {
        const float Mx = FMath::Abs(N | T.X), My = FMath::Abs(N | T.Y), Mz = FMath::Abs(N | T.Z);
        if (Mz >= Mx && Mz >= My) { U = Q.X; V = Q.Y; Lu = T.Half.X; Lv = T.Half.Y; }
        else if (My >= Mx) { U = Q.X; V = Q.Z; Lu = T.Half.X; Lv = T.Half.Z; }
        else { U = Q.Y; V = Q.Z; Lu = T.Half.Y; Lv = T.Half.Z; }
    }
    else { U = FMath::Atan2(Q.Y, Q.X) * T.Half.X; V = Q.Z; Lu = 1.f; Lv = 2.f; }
    const uint32 Seed = T.Seed >> 20;
    switch (Is.Make)
    {
    case EMake::Wood:
    {
        const float Along = Lu >= Lv ? U : V, Off = Lu >= Lv ? V : U;
        const float G = .5f * FPalmBrush::Noise(Off * .55f + 40.f, Along * .028f + 40.f, Seed) + .32f * FPalmBrush::Noise(Off * 1.9f + 90.f, Along * .06f + 40.f, Seed + 1u) + .18f * FPalmBrush::Noise(Off * .1f + 7.f, Along * .012f + 9.f, Seed + 2u);
        return Mix(Is.B, Is.A, G * 1.7f - .32f);
    }
    case EMake::Planks:
    {
        const int32 Row = FMath::FloorToInt32(U / Is.Size);
        const float Slid = (V + 900.f) / 150.f + Chance(Row, 1, 3u), Fx = (U / Is.Size - Row) * Is.Size, Fy = FMath::Frac(Slid) * 150.f;
        const float G = .6f * FPalmBrush::Noise(U * .7f + 400.f, V * .03f + 400.f + Row * 7.f, 5u) + .4f * FPalmBrush::Noise(U * 2.2f + 900.f, V * .07f + 400.f + Row * 3.f, 6u);
        const FAt C = Mix(Is.B, Is.A, G * 1.3f - .1f) * (.78f + .4f * Chance(Row, int32(Slid), 9u));
        return Fx < .4f || Fx > Is.Size - .3f || Fy < .6f ? C * .4f : C;
    }
    case EMake::Cloth:
    {
        float Shade = .90f + .16f * FPalmBrush::Noise(U * 1.3f + 300.f, V * 1.3f + 300.f, Seed);
        if (Is.Size > .5f)
        {
            const FAt Side2 = (FAt(0.f, 0.f, 1.f) ^ N).GetSafeNormal();
            const float A = U * 2.f * UE_PI / Is.Size + FMath::Sin(V * .05f + Seed) * .8f;
            N = (N + Side2 * (.55f * FMath::Cos(A))).GetSafeNormal();
            Shade *= .86f + .16f * FMath::Sin(A);
        }
        return Is.A * Shade;
    }
    case EMake::Tile:
    case EMake::Checks:
    {
        const float X = U / Is.Size + 200.f, Y = V / Is.Size + 200.f, Fx = FMath::Frac(X), Fy = FMath::Frac(Y);
        const int32 Cx = int32(X), Cy = int32(Y);
        const FAt C = (Is.Make == EMake::Checks && ((Cx + Cy) & 1) ? Is.B : Is.A) * (.92f + .12f * Chance(Cx, Cy, 4u));
        // The gap is thinner than a point of the picture: it colours that by as much as it covers of it.
        const float Off = FMath::Min(FMath::Min(Fx, 1.f - Fx), FMath::Min(Fy, 1.f - Fy)) * Is.Size, Gap = FMath::Clamp(1.15f - Off, 0.f, 1.f);
        return Is.Make == EMake::Tile ? Mix(C, Is.B, Gap * .62f) : C * ((.95f + .08f * FPalmBrush::Clouds(U * .05f + 90.f, V * .05f + 90.f, 8u)) * (1.f - .22f * Gap));
    }
    case EMake::Stone: return Mix(Is.A, Is.B, FPalmBrush::Clouds(U / Is.Size * 2.f + 50.f, V / Is.Size * 2.f + 50.f, Seed) * 1.5f - .25f) * (.95f + .1f * FPalmBrush::Noise(U * 1.6f + 300.f, V * 1.6f + 300.f, 3u));
    case EMake::Picture:
    {
        const float Px = Q.X / (2.f * T.Half.X) + .5f, Py = .5f - Q.Z / (2.f * T.Half.Z), Aside = FMath::Min(FMath::Min(Px, 1.f - Px) * 2.f * T.Half.X, FMath::Min(Py, 1.f - Py) * 2.f * T.Half.Z), Mat = FMath::Min(T.Half.X, T.Half.Z) * .13f;
        if (Aside < Mat) return Ink(0xEFE8DA) * (Aside > Mat - .7f ? .7f : 1.f);
        return Drawn(Is, (Px * 2.f * T.Half.X - Mat) / (2.f * (T.Half.X - Mat)), (Py * 2.f * T.Half.Z - Mat) / (2.f * (T.Half.Z - Mat)), (T.Half.X - Mat) / (T.Half.Z - Mat), Seed);
    }
    case EMake::Mirror: return Is.A * .03f;
    default: return Is.A * (.97f + .06f * FPalmBrush::Clouds(U * .02f + 60.f, V * .02f + 60.f, Seed));
    }
}

/** The same, once and for all of it. */
FAt Plainly(const FPaint& Is)
{
    switch (Is.Make)
    {
    case EMake::Wood: case EMake::Planks: case EMake::Checks: case EMake::Stone: case EMake::Picture: return (Is.A + Is.B) * .48f;
    case EMake::Mirror: return FAt(.3f);
    default: return Is.A;
    }
}

class FPainter
{
public:
    explicit FPainter(int32 InKind) : Kind(InKind), S(Stage(InKind)), Tree(S.Things) { Measure(); }

    /** One of the pictures: from At, U to its right side and V to its lower one. */
    void Draw(const FAt& At, const FAt& U, const FAt& V, ESees Sees, FPalmPicture& Into, const FIntRect& Cell);

private:
    struct FSpread { float A, B; };
    static FSpread Spread(int32 I, float A, float B) { return {FMath::Frac(A + (I + 1) * .7548777f), FMath::Frac(B + (I + 1) * .5698403f)}; }

    /** What the lamps throw on it. */
    FAt Lit(const FAt& P, const FAt& N, int32 Rays, FLuck& Luck, bool bOne = false) const
    {
        FAt Sum(0.f);
        const int32 Many = S.Shines.Num(), From = bOne ? FMath::Min(Many - 1, int32(Luck.Next() * Many)) : 0;
        for (int32 I = From; I < (bOne ? From + 1 : Many); ++I)
        {
            const FShine& L = S.Shines[I];
            const float A = Luck.Next(), B = Luck.Next();
            float Got = 0.f;
            // Whoever gives next to nothing is not asked, and who gives little only once.
            const FAt Mid = L.Mid - P;
            const float Away = Mid.SizeSquared() * 1.e-4f + .05f, Most = (L.Colour.X + L.Colour.Y + L.Colour.Z) / Away, Aims = L.Faces.SizeSquared() > .5f ? FMath::Pow(FMath::Clamp(.12f - (Mid.GetSafeNormal() | L.Faces), 0.f, 1.f), L.Tight) : 1.f;
            if (Most * Aims < .006f * Whole) continue;
            const int32 Asked = Most * Aims < .10f * Whole ? FMath::Min(Rays, 2) : Rays;
            for (int32 K = 0; K < Asked; ++K)
            {
                const FSpread R = Spread(K, A, B);
                const FAt To = L.Mid + L.Across * (2.f * R.A - 1.f) + L.Down * (2.f * R.B - 1.f) - P;
                const float Long = FMath::Max(To.Size(), .5f);
                const FAt Way = To / Long;
                const float Cos = N | Way;
                if (Cos <= .002f) continue;
                float Power = 1.f;
                if (L.Faces.SizeSquared() > .5f) { Power = -(Way | L.Faces); if (Power <= .001f) continue; Power = FMath::Pow(Power, L.Tight); }
                if (Power < .004f || Tree.Cast<ESees::Light>(P + N * .4f, Way, Long - 1.2f, nullptr)) continue;
                Got += Cos * Power / (Long * Long * 1.e-4f + .05f);
            }
            Sum += L.Colour * (Got / Asked);
        }
        return bOne ? Sum * float(Many) : Sum;
    }

    /** What comes back from all the rest. */
    FAt Back(const FAt& P, const FAt& N, int32 Rays, FLuck& Luck) const
    {
        const FAt Side2 = ((FMath::Abs(N.Z) > .9f ? FAt(1.f, 0.f, 0.f) : FAt(0.f, 0.f, 1.f)) ^ N).GetSafeNormal(), Up = N ^ Side2;
        const float A = Luck.Next(), B = Luck.Next();
        FAt Sum(0.f);
        for (int32 K = 0; K < Rays; ++K)
        {
            const FSpread R = Spread(K, A, B);
            const float Turn = R.A * 2.f * UE_PI, Out = FMath::Sqrt(R.B);
            const FAt Way = Side2 * (FMath::Cos(Turn) * Out) + Up * (FMath::Sin(Turn) * Out) + N * FMath::Sqrt(FMath::Max(0.f, 1.f - R.B));
            FSeen Seen;
            if (!Tree.Cast<ESees::All>(P + N * .4f, Way, 2000.f, &Seen)) { Sum += S.Street + Still * .25f; continue; }
            const FPaint& Is = S.Things[Seen.Who].Is;
            if (Is.Make == EMake::Glow) continue;
            Sum += Plainly(Is) * (Lit(Seen.P, Seen.N, 1, Luck, true) + Still);
        }
        return Sum / float(Rays);
    }

    /** What a ray finds that a shining thing has thrown back: with shadows in a mirror, and roughly in what is only polished. */
    FAt Thrown(const FAt& From, const FAt& Way, bool bMirror) const
    {
        FSeen Seen;
        if (!Tree.Cast<ESees::All>(From, Way, 3000.f, &Seen)) return Town(Way);
        const FThing& T = S.Things[Seen.Who];
        if (T.Is.Make == EMake::Glow) return T.Is.A * (T.Is.Glow * 1.2f / Exposed);
        FAt Light = Still * 1.5f;
        for (const FShine& L : S.Shines)
        {
            const FAt To = L.Mid - Seen.P;
            const float Long = FMath::Max(To.Size(), .5f), Cos = (Seen.N | To) / Long;
            if (Cos <= .01f) continue;
            float Power = Cos / (Long * Long * 1.e-4f + .05f);
            if (L.Faces.SizeSquared() > .5f) Power *= FMath::Pow(FMath::Max(0.f, -(To | L.Faces) / Long), L.Tight);
            const float Gives = (L.Colour.X + L.Colour.Y + L.Colour.Z) * Power;
            Power *= FMath::Clamp(Gives / (.02f * Whole) - 1.f, 0.f, 1.f);
            if (Power <= 0.f || (bMirror && Tree.Cast<ESees::Light>(Seen.P + Seen.N * .4f, To / Long, Long - 1.2f, nullptr))) continue;
            Light += L.Colour * (bMirror ? Power : Power * .7f);
        }
        if (!bMirror) return Plainly(T.Is) * Light;
        FAt N = Seen.N;
        return Skin(T, Seen.P, N) * Light;
    }

    /** The street through the window, by night, as a mirror in the room shows it: dark, with the lamps and signs of the other side a long way off. */
    FAt Town(const FAt& Way) const
    {
        const float U = Way.X / FMath::Max(.05f, -Way.Y), V = Way.Z / FMath::Max(.05f, -Way.Y);
        FAt C = Mix(Ink(0x1C1A2E), Ink(0x3A3560), FMath::Clamp(V * 1.6f + .4f, 0.f, 1.f)) * .3f;
        const float X = U * 17.f + 40.f, Y = V * 21.f + 40.f;
        const int32 Cx = int32(X), Cy = int32(Y);
        const uint32 Signs[] = {0xFF5F9A, 0x46C8E8, 0xFFB45A, 0xFFD9A8, 0x9A78FF};
        if (V > -.12f && V < .5f && Chance(Cx, Cy, 31u) > .74f)
        {
            const float Dx = X - Cx - .5f, Dy = Y - Cy - .5f, R = .22f + .2f * Chance(Cx, Cy, 32u);
            C += Ink(Signs[int32(Chance(Cx, Cy, 33u) * 4.99f)]) * (FMath::Clamp((R - FMath::Sqrt(Dx * Dx + Dy * Dy)) * 6.f, 0.f, 1.f) * .55f);
        }
        return C / Exposed;
    }

    /** How much light there is in the room at all, and how long the picture has to be exposed for that. */
    void Measure()
    {
        FLuck Luck(uint32(Kind) + 77u);
        FAt Sum(0.f);
        int32 Met = 0;
        for (int32 I = 0; I < 256; ++I)
        {
            const FAt From(Luck.In(-180.f, 180.f), Luck.In(40.f, 380.f), Luck.In(40.f, 260.f)), Way = FAt(Luck.In(-1.f, 1.f), Luck.In(-1.f, 1.f), Luck.In(-1.f, 1.f)).GetSafeNormal();
            FSeen Seen;
            if (!Tree.Cast<ESees::All>(From, Way, 2000.f, &Seen)) continue;
            const FPaint& Is = S.Things[Seen.Who].Is;
            if (Is.Make == EMake::Glow) continue;
            Sum += Plainly(Is) * Lit(Seen.P, Seen.N, 1, Luck);
            ++Met;
        }
        Still = Sum / float(FMath::Max(1, Met)) * .7f;
        for (const FShine& L : S.Shines) Whole += (L.Colour.X + L.Colour.Y + L.Colour.Z) / ((L.Mid - FAt(0.f, Deep * .6f, 110.f)).SizeSquared() * 1.e-4f + .5f);
        float Bright = 0.f, Took = 0.f;
        for (int32 I = 0; I < 320; ++I)
        {
            const FAt To(Luck.In(-RoomSide, RoomSide) * .94f, Deep, Luck.In(20.f, High - 30.f));
            FSeen Seen;
            if (!Tree.Cast<ESees::All>(RoomEye, (To - RoomEye).GetSafeNormal(), 2000.f, &Seen)) continue;
            FAt N = Seen.N;
            const FThing& T = S.Things[Seen.Who];
            if (T.Is.Make == EMake::Glow || T.Is.Make == EMake::Mirror) continue;
            const FAt L = Skin(T, Seen.P, N) * (Lit(Seen.P, Seen.N, 2, Luck) + Back(Seen.P, Seen.N, 4, Luck));
            Bright += FMath::Min(1.f, .3f * L.X + .59f * L.Y + .11f * L.Z);
            Took += 1.f;
        }
        Exposed = S.Open * 1.18f / FMath::Max(.002f, Bright / FMath::Max(1.f, Took));
    }

    int32 Kind;
    FStage S;
    FTree Tree;
    FAt Still = FAt(0.f);
    float Exposed = 1.f, Whole = 0.f;       // Whole: how much light there is on something in the middle
};

void FPainter::Draw(const FAt& At, const FAt& U, const FAt& V, ESees Sees, FPalmPicture& Into, const FIntRect& Cell)
{
    const int32 W = Cell.Width(), H = Cell.Height();
    const auto Look = [&](float X, float Y, FSeen& Seen, FAt& Way)
    {
        Way = (At + U * (X / W) + V * (Y / H) - RoomEye).GetSafeNormal();
        return Sees == ESees::Near ? Tree.Cast<ESees::Near>(RoomEye, Way, 1.e5f, &Seen) : Tree.Cast<ESees::Walls>(RoomEye, Way, 1.e5f, &Seen);
    };
    TArray<FSeen> All;
    All.SetNum(W * H);
    FAt Way;
    for (int32 Y = 0; Y < H; ++Y) for (int32 X = 0; X < W; ++X) Look(X + .5f, Y + .5f, All[Y * W + X], Way);

    // Light changes slowly along a wall: every fourth point is asked, with many rays, and then neighbours that lie in one plane are made even.
    constexpr int32 Step = 4;
    const int32 Gw = W / Step, Gh = H / Step;
    TArray<FAt> Got, Next;
    Got.Init(FAt(0.f), Gw * Gh);
    const auto Knot = [&](int32 Gx, int32 Gy) -> const FSeen& { return All[(Gy * Step + Step / 2) * W + Gx * Step + Step / 2]; };
    for (int32 Gy = 0; Gy < Gh; ++Gy) for (int32 Gx = 0; Gx < Gw; ++Gx)
    {
        const FSeen& Is = Knot(Gx, Gy);
        if (Is.Who == INDEX_NONE) continue;
        FLuck Luck(uint32(Gy * 7919 + Gx) + uint32(Cell.Min.X) * 104729u);
        Got[Gy * Gw + Gx] = Lit(Is.P, Is.N, 5, Luck) + Back(Is.P, Is.N, 16, Luck);
    }
    for (int32 Wider = 1; Wider < 3; ++Wider)
    {
        Next = Got;
        for (int32 Gy = 0; Gy < Gh; ++Gy) for (int32 Gx = 0; Gx < Gw; ++Gx)
        {
            const FSeen& Is = Knot(Gx, Gy);
            if (Is.Who == INDEX_NONE) continue;
            FAt Sum(0.f);
            float Weight = 0.f;
            for (int32 Oy = -2; Oy <= 2; ++Oy) for (int32 Ox = -2; Ox <= 2; ++Ox)
            {
                const int32 Px = Gx + Ox * Wider, Py = Gy + Oy * Wider;
                if (Px < 0 || Py < 0 || Px >= Gw || Py >= Gh) continue;
                const FSeen& Other = Knot(Px, Py);
                const float Same = Other.Who == INDEX_NONE ? 0.f : Other.N | Is.N;
                if (Same < .9f) continue;
                const float K = FMath::Exp(-.35f * (Ox * Ox + Oy * Oy) - FMath::Abs((Other.P - Is.P) | Is.N) * .5f);
                Sum += Got[Py * Gw + Px] * K;
                Weight += K;
            }
            Next[Gy * Gw + Gx] = Sum / Weight;
        }
        Swap(Got, Next);
    }

    const auto Falls = [&](float X, float Y, const FSeen& Is, FLuck& Luck)
    {
        const float Gx = FMath::Clamp((X - Step * .5f - .5f) / Step, 0.f, Gw - 1.001f), Gy = FMath::Clamp((Y - Step * .5f - .5f) / Step, 0.f, Gh - 1.001f);
        const int32 Ix = int32(Gx), Iy = int32(Gy);
        FAt Sum(0.f);
        float Weight = 0.f;
        for (int32 K = 0; K < 4; ++K)
        {
            const int32 Px = Ix + (K & 1), Py = Iy + (K >> 1);
            const FSeen& Other = Knot(Px, Py);
            const float Same = Other.Who == INDEX_NONE ? 0.f : Other.N | Is.N;
            if (Same < .8f) continue;
            const float Is2 = ((K & 1) ? Gx - Ix : 1.f - Gx + Ix) * ((K >> 1) ? Gy - Iy : 1.f - Gy + Iy) + .01f, Off = FMath::Abs((Other.P - Is.P) | Is.N);
            if (Off > 9.f) continue;
            const float K2 = Is2 * FMath::Square(Same) * FMath::Exp(-Off * .5f);
            Sum += Got[Py * Gw + Px] * K2;
            Weight += K2;
        }
        return Weight > .02f ? Sum / Weight : Lit(Is.P, Is.N, 2, Luck) + Back(Is.P, Is.N, 6, Luck);
    };
    const auto Shows = [&](float X, float Y, const FSeen& Is, const FAt& To, FLuck& Luck)
    {
        const FThing& T = S.Things[Is.Who];
        const FPaint& Paint = T.Is;
        if (Paint.Make == EMake::Glow) return Paint.A * (Paint.Glow * 1.5f / Exposed * (.62f + .38f * FMath::Square(Is.N | To)));     // its middle is brighter than its edge
        FAt N = Is.N;
        const FAt C = Skin(T, Is.P, N), Ends = To - N * (2.f * (To | N));
        if (Paint.Make == EMake::Mirror) return C + Thrown(Is.P + N * .5f, Ends, true) * Paint.A * .84f;
        const FAt Light = Falls(X, Y, Is, Luck);
        FAt L = C * Light * (Paint.bMetal ? .38f : 1.f);
        if (Paint.Make == EMake::Cloth && Paint.Size > .5f) L *= FMath::Clamp(.7f + .5f * (N | FAt(0.f, -.7f, .7f)), .4f, 1.3f);
        if (Paint.Gloss > .015f)
        {
            // Lamps in its polish, and the room.
            const float Tight = Paint.Gloss > .15f ? 220.f : 60.f;
            FAt Shine(0.f);
            for (const FShine& Each : S.Shines)
            {
                const FAt Lamp2 = Each.Mid - Is.P;
                const float Long = Lamp2.Size();
                if ((Each.Colour.X + Each.Colour.Y + Each.Colour.Z) < .05f * Whole * (Long * Long * 1.e-4f + .4f)) continue;
                const float Hot = N | (Lamp2 / Long - To).GetSafeNormal();
                if (Hot > .7f) Shine += Each.Colour * (FMath::Pow(Hot, Tight) / (Long * Long * 1.e-4f + .4f));
            }
            const float Seen = FMath::Min(1.f, (Light.X + Light.Y + Light.Z) * .8f), Grazing = FMath::Pow(1.f - FMath::Min(1.f, FMath::Abs(N | To)), 5.f), F = Paint.Gloss + (1.f - Paint.Gloss) * Grazing * FMath::Min(1.f, Paint.Gloss * 5.f);
            L += Shine * (Paint.Gloss * 1.6f * Seen) * (Paint.bMetal ? Paint.A : FAt(1.f));
            if (Paint.Gloss > .07f) L += Thrown(Is.P + N * .5f, Ends, false) * F * (Paint.bMetal ? Paint.A : FAt(1.f));
        }
        return L;
    };
    for (int32 Y = 0; Y < H; ++Y) for (int32 X = 0; X < W; ++X)
    {
        const FSeen& Mid = All[Y * W + X];
        bool bEdge = Mid.Who != INDEX_NONE && S.Things[Mid.Who].Is.Make == EMake::Mirror;
        for (int32 K = 0; K < 4 && !bEdge; ++K)
        {
            const int32 Px = X + (K == 0) - (K == 1), Py = Y + (K == 2) - (K == 3);
            if (Px < 0 || Py < 0 || Px >= W || Py >= H) continue;
            const FSeen& Other = All[Py * W + Px];
            bEdge = Other.Who != Mid.Who || (Other.N | Mid.N) < .94f;
        }
        FLuck Luck(uint32(Y * 4099 + X) + uint32(Cell.Min.X) * 15485863u);
        FAt Sum(0.f);
        float There = 0.f;
        const int32 Many = bEdge ? 5 : 1;
        for (int32 K = 0; K < Many; ++K)
        {
            FSeen Is = Mid;
            const FSpread R = bEdge ? Spread(K, .37f, .61f) : FSpread{.5f, .5f};
            if (!bEdge) { if (Mid.Who == INDEX_NONE) break; Way = (Mid.P - RoomEye).GetSafeNormal(); }
            else { Is = FSeen(); if (!Look(X + R.A, Y + R.B, Is, Way)) continue; }
            const FAt L = Shows(X + R.A, Y + R.B, Is, Way, Luck) * Exposed;
            const FAt Film(1.f - FMath::Exp(-L.X), 1.f - FMath::Exp(-L.Y), 1.f - FMath::Exp(-L.Z));
            Sum += Mix(FAt(.3f * Film.X + .59f * Film.Y + .11f * Film.Z), Film, .80f);
            There += 1.f;
        }
        const auto Shown = [](float L) { return L <= .0031308f ? L * 12.92f : 1.055f * FMath::Pow(L, 1.f / 2.4f) - .055f; };
        const float Dither = (Chance(X, Y, 21u) - .5f) / 255.f;
        Sum = Sum / float(Many);
        Into.Px[(Cell.Min.Y + Y) * Into.Wide + Cell.Min.X + X] = FLinearColor(Shown(Sum.X) + Dither, Shown(Sum.Y) + Dither, Shown(Sum.Z) + Dither, There / Many).GetClamped().QuantizeRound();
    }
}
}

uint32 Mark()
{
    uint32 Is = 2166136261u;
    const auto Add = [&Is](float V) { Is = (Is ^ uint32(FMath::RoundToInt32(V * 512.f))) * 16777619u; };
    for (int32 Kind = 0; Kind < Rooms; ++Kind)
    {
        const FStage S = Stage(Kind);
        for (const FThing& T : S.Things) { for (const FAt& Each : {T.Mid, T.Half, T.X, T.Z, T.Is.A, T.Is.B}) { Add(Each.X); Add(Each.Y); Add(Each.Z); } Add(T.Is.Size); Add(T.Is.Gloss); Add(T.Is.Glow); Add(float(T.Is.Make)); Add(T.Edge); Add(T.Top); }
        for (const FShine& L : S.Shines) for (const FAt& Each : {L.Mid, L.Across, L.Down, L.Colour, L.Faces}) { Add(Each.X); Add(Each.Y); Add(Each.Z); }
        Add(S.Open);
    }
    return Is;
}

void Halves(const FPalmPicture& Row, TArray<FPalmPicture>& Into)
{
    // Light is added up, not the numbers it is written down with.
    static const TStaticArray<float, 256> Light = []() { TStaticArray<float, 256> Is; for (int32 I = 0; I < 256; ++I) { const float S = I / 255.f; Is[I] = S <= .04045f ? S / 12.92f : FMath::Pow((S + .055f) / 1.055f, 2.4f); } return Is; }();
    static const TArray<uint8> Written = []() { TArray<uint8> Is; Is.SetNum(4097); for (int32 I = 0; I <= 4096; ++I) { const float L = I / 4096.f; Is[I] = uint8(FMath::Clamp((L <= .0031308f ? L * 12.92f : 1.055f * FMath::Pow(L, 1.f / 2.4f) - .055f) * 255.f + .5f, 0.f, 255.f)); } return Is; }();
    Into.SetNum(Copies);
    Into[0] = Row;
    for (int32 M = 1; M < Copies; ++M)
    {
        const FPalmPicture& From = Into[M - 1];
        FPalmPicture& To = Into[M];
        To.Start(From.Wide / 2, From.High / 2);
        for (int32 Y = 0; Y < To.High; ++Y) for (int32 X = 0; X < To.Wide; ++X)
        {
            float R = 0.f, G = 0.f, B = 0.f;
            int32 A = 2;
            for (int32 K = 0; K < 4; ++K) { const FColor& C = From.Px[(Y * 2 + (K >> 1)) * From.Wide + X * 2 + (K & 1)]; R += Light[C.R]; G += Light[C.G]; B += Light[C.B]; A += C.A; }
            To.Px[Y * To.Wide + X] = FColor(Written[int32(R * 1024.f)], Written[int32(G * 1024.f)], Written[int32(B * 1024.f)], uint8(A / 4));
        }
    }
}

void Pack(const FPalmPicture& From, TArray<uint8>& To)
{
    const auto Short = [](const FAt& C) { return uint16((FMath::Clamp(FMath::RoundToInt32(C.X * 31.f / 255.f), 0, 31) << 11) | (FMath::Clamp(FMath::RoundToInt32(C.Y * 63.f / 255.f), 0, 63) << 5) | FMath::Clamp(FMath::RoundToInt32(C.Z * 31.f / 255.f), 0, 31)); };
    const auto Long = [](uint16 S) { const int32 R = S >> 11, G = (S >> 5) & 63, B = S & 31; return FAt(float((R << 3) | (R >> 2)), float((G << 2) | (G >> 4)), float((B << 3) | (B >> 2))); };
    for (int32 By = 0; By < From.High; By += 4) for (int32 Bx = 0; Bx < From.Wide; Bx += 4)
    {
        FAt C[16], Mean(0.f);
        int32 A[16], Low = 255, High2 = 0;
        for (int32 K = 0; K < 16; ++K)
        {
            const FColor& Is = From.Px[(By + K / 4) * From.Wide + Bx + K % 4];
            C[K] = FAt(Is.R, Is.G, Is.B);
            Mean += C[K];
            A[K] = Is.A;
            Low = FMath::Min(Low, A[K]);
            High2 = FMath::Max(High2, A[K]);
        }
        Mean = Mean / 16.f;
        // The line through the colours along which they differ most, and its two ends.
        float Xx = 0.f, Xy = 0.f, Xz = 0.f, Yy = 0.f, Yz = 0.f, Zz = 0.f;
        for (const FAt& Is : C) { const FAt D = Is - Mean; Xx += D.X * D.X; Xy += D.X * D.Y; Xz += D.X * D.Z; Yy += D.Y * D.Y; Yz += D.Y * D.Z; Zz += D.Z * D.Z; }
        FAt Line(.6f, .7f, .4f);
        for (int32 K = 0; K < 5; ++K) { const FAt L(Xx * Line.X + Xy * Line.Y + Xz * Line.Z, Xy * Line.X + Yy * Line.Y + Yz * Line.Z, Xz * Line.X + Yz * Line.Y + Zz * Line.Z); const float Size = L.Size(); if (Size < 1.e-4f) break; Line = L / Size; }
        Line = Line.GetSafeNormal();
        float From2 = 1.e9f, To2 = -1.e9f;
        for (const FAt& Is : C) { const float T = (Is - Mean) | Line; From2 = FMath::Min(From2, T); To2 = FMath::Max(To2, T); }
        FAt Ends[2] = {Mean + Line * To2, Mean + Line * From2};
        uint16 Best[2] = {0, 0};
        uint32 Picks = 0;
        float Off = 1.e18f;
        for (int32 Try = 0; Try < 3; ++Try)
        {
            const uint16 S0 = Short(Ends[0]), S1 = Short(Ends[1]);
            const FAt P0 = Long(S0), P1 = Long(S1), Four[4] = {P0, P1, (P0 * 2.f + P1) / 3.f, (P0 + P1 * 2.f) / 3.f};
            uint32 Now = 0;
            float Sum = 0.f, Aa = 0.f, Ab = 0.f, Bb = 0.f;
            FAt Ca(0.f), Cb(0.f);
            for (int32 K = 0; K < 16; ++K)
            {
                int32 Pick = 0;
                float Least = 1.e18f;
                for (int32 I = 0; I < 4; ++I) { const FAt D = C[K] - Four[I]; const float E = D.X * D.X * 2.f + D.Y * D.Y * 4.f + D.Z * D.Z; if (E < Least) { Least = E; Pick = I; } }
                Now |= uint32(Pick) << (K * 2);
                Sum += Least;
                const float W = Pick == 0 ? 1.f : Pick == 1 ? 0.f : Pick == 2 ? 2.f / 3.f : 1.f / 3.f;
                Aa += W * W;
                Ab += W * (1.f - W);
                Bb += (1.f - W) * (1.f - W);
                Ca += C[K] * W;
                Cb += C[K] * (1.f - W);
            }
            if (Sum < Off) { Off = Sum; Best[0] = S0; Best[1] = S1; Picks = Now; }
            // Better ends for those picks.
            const float Det = Aa * Bb - Ab * Ab;
            if (Off < 1.f || FMath::Abs(Det) < 1.e-4f) break;
            Ends[0] = (Ca * Bb - Cb * Ab) / Det;
            Ends[1] = (Cb * Aa - Ca * Ab) / Det;
        }
        uint64 There = 0;
        if (High2 > Low)
        {
            for (int32 K = 0; K < 16; ++K)
            {
                const int32 Step = FMath::RoundToInt32((High2 - A[K]) * 7.f / (High2 - Low));      // 0 the highest, 7 the lowest
                There |= uint64(Step == 0 ? 0 : Step == 7 ? 1 : Step + 1) << (K * 3);
            }
        }
        To.Add(uint8(High2));
        To.Add(uint8(Low));
        for (int32 K = 0; K < 6; ++K) To.Add(uint8(There >> (K * 8)));
        for (const uint16 Each : Best) { To.Add(uint8(Each)); To.Add(uint8(Each >> 8)); }
        for (int32 K = 0; K < 4; ++K) To.Add(uint8(Picks >> (K * 8)));
    }
}

void Row(int32 Kind, FPalmPicture& Into)
{
    Into.Start(RowWide, Tall, FColor(0, 0, 0, 0));
    FPainter Painter(FMath::Clamp(Kind, 0, Rooms - 1));
    constexpr float W = RoomSide;
    const FAt Down(0.f, 0.f, -High), Right(Wide, 0.f, 0.f), In(0.f, Deep, 0.f);
    Painter.Draw(FAt(-W, Deep, High), Right, Down, ESees::Walls, Into, FIntRect(0, 0, Far, Tall));
    Painter.Draw(FAt(-W, 0.f, High), In, Down, ESees::Walls, Into, FIntRect(Far, 0, Far + Side, Tall));
    Painter.Draw(FAt(W, 0.f, High), In, Down, ESees::Walls, Into, FIntRect(Far + Side, 0, Far + 2 * Side, Tall));
    Painter.Draw(FAt(-W, 0.f, High), Right, In, ESees::Walls, Into, FIntRect(Far + 2 * Side, 0, Far + 3 * Side, Tall / 2));
    Painter.Draw(FAt(-W, 0.f, 0.f), Right, In, ESees::Walls, Into, FIntRect(Far + 2 * Side, Tall / 2, Far + 3 * Side, Tall));
    Painter.Draw(FAt(-W, Card, High), Right, Down, ESees::Near, Into, FIntRect(Far + 3 * Side, 0, RowWide, Tall));
}
}
