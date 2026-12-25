#include "PalmDentShape.h"

namespace
{
float Smooth(float A, float B, float X) { const float T = FMath::Clamp((X - A) / (B - A), 0.f, 1.f); return T * T * (3.f - 2.f * T); }

uint32 Mix(int32 X, int32 Y, int32 Z)
{
    uint32 H = uint32(X) * 0x8da6b343u ^ uint32(Y) * 0xd8163841u ^ uint32(Z) * 0xcb1ab31fu;
    H ^= H >> 13; H *= 0x5bd1e995u;
    return H ^ (H >> 15);
}

/** Up and down between -1 and 1 with an edge at both ends: sheet metal folds, it does not ripple. A little rounded, or the light breaks on it like on paper. */
float Fold(float X)
{
    const float F = FMath::Abs(2.f * (X - FMath::FloorToFloat(X)) - 1.f) * 2.f - 1.f;
    return F * (1.18f - .18f * F * F);
}

struct FFace { float U, W, Q, A; };         // how far in from the front of what touched it, how far aside, how far that front has come here, how much of its width is left

/** Where one of them has put its front, at this place. */
FFace Meet(const FPalmDent& D, const FVector3f& P)
{
    FFace F;
    const FVector3f R = P - D.At;
    const float Shift = float(D.Seed % 97u);
    F.U = R.X * D.In.X + R.Y * D.In.Y;
    F.W = -R.X * D.In.Y + R.Y * D.In.X;
    const float Wave = PalmDentShape::Noise(P.Z / 19.f, F.W / 60.f, Shift);
    const float Aside = FMath::Abs(F.W + 4.f * Wave) - D.Half;
    const float Draws = 9.f + (D.Side < 2 ? .9f : 1.5f) * D.Deep * (1.f + .3f * PalmDentShape::Noise(P.Z / 27.f, Shift, 3.f));       // a door is drawn in further round a post than a wing
    F.A = Aside <= 0.f ? 1.f : FMath::Max(0.f, 1.f - Aside / Draws);
    const float Tall = 8.f + .7f * D.Deep, Over = FMath::Max(P.Z - D.High, D.Low - P.Z);
    F.A *= Over <= 0.f ? 1.f : FMath::Max(0.f, 1.f - Over / Tall);
    if (F.A <= 0.f) { F.Q = 0.f; return F; }
    const float Round = D.Half < 45.f ? FMath::Min(.42f * D.Half, .3f * D.Deep) * FMath::Square(FMath::Min(1.f, FMath::Abs(F.W) / D.Half)) : 0.f;          // a post
    F.Q = FMath::Max(0.f, D.Deep - Round) * F.A * (1.f + .13f * PalmDentShape::Noise(F.W / 21.f, P.Z / 25.f, Shift + 9.f));
    // A bumper is the first thing that goes into a flank: a groove from end to end at its height, and the sheet leans into that from above and below.
    if (D.Side > 1 && D.Half >= 45.f) F.Q *= 1.f - .45f * FMath::Min(1.f, FMath::Abs(P.Z - 48.f - .03f * F.W) / 34.f);
    return F;
}
}

float PalmDentShape::Noise(float X, float Y, float Z)
{
    const float Fx = FMath::FloorToFloat(X), Fy = FMath::FloorToFloat(Y), Fz = FMath::FloorToFloat(Z);
    const int32 Ix = int32(Fx), Iy = int32(Fy), Iz = int32(Fz);
    const auto Ease = [](float T) { return T * T * (3.f - 2.f * T); };
    const float U = Ease(X - Fx), V = Ease(Y - Fy), W = Ease(Z - Fz);
    const auto At = [&](int32 A, int32 B, int32 C) { return float(Mix(Ix + A, Iy + B, Iz + C) & 0xffffu) * (2.f / 65535.f) - 1.f; };
    const auto Row = [&](int32 B, int32 C) { const float L = At(0, B, C); return L + (At(1, B, C) - L) * U; };
    const auto Sheet = [&](int32 C) { const float L = Row(0, C); return L + (Row(1, C) - L) * V; };
    const float Low = Sheet(0);
    return Low + (Sheet(1) - Low) * W;
}

void PalmDentShape::Sort(FSkin& Skin, FFrame& Frame)
{
    const int32 Count = Skin.Verts.Num();
    TArray<int32> Up;
    Up.SetNumUninitialized(Count);
    TMap<FIntVector, int32> Same;
    Same.Reserve(Count);
    FVector3f Low(1.e9f, 1.e9f, 1.e9f), High(-1.e9f, -1.e9f, -1.e9f);
    for (int32 I = 0; I < Count; ++I)
    {
        const FVector3f& P = Skin.Verts[I].P;
        Up[I] = Same.FindOrAdd(FIntVector(FMath::RoundToInt32(P.X * 50.f), FMath::RoundToInt32(P.Y * 50.f), FMath::RoundToInt32(P.Z * 50.f)), I);
        Low = FVector3f(FMath::Min(Low.X, P.X), FMath::Min(Low.Y, P.Y), FMath::Min(Low.Z, P.Z));
        High = FVector3f(FMath::Max(High.X, P.X), FMath::Max(High.Y, P.Y), FMath::Max(High.Z, P.Z));
    }
    const auto Root = [&Up](int32 A) { while (Up[A] != A) { Up[A] = Up[Up[A]]; A = Up[A]; } return A; };
    for (const FTri& T : Skin.Tris)
        for (int32 K = 1; K < 3; ++K)
        {
            const int32 A = Root(T.V[0]), B = Root(T.V[K]);
            Up[B] = A;
        }
    struct FIsland { FVector3f Low = FVector3f(1.e9f, 1.e9f, 1.e9f), High = FVector3f(-1.e9f, -1.e9f, -1.e9f); int32 Tris = 0, Painted = 0; uint8 Part = Shell; };
    TMap<int32, FIsland> All;
    for (const FTri& T : Skin.Tris)
    {
        FIsland& Is = All.FindOrAdd(Root(T.V[0]));
        ++Is.Tris;
        if (Skin.Slots.IsValidIndex(T.Slot) && Skin.Slots[T.Slot] == Paint) ++Is.Painted;
        for (const int32 V : T.V)
        {
            const FVector3f& P = Skin.Verts[V].P;
            Is.Low = FVector3f(FMath::Min(Is.Low.X, P.X), FMath::Min(Is.Low.Y, P.Y), FMath::Min(Is.Low.Z, P.Z));
            Is.High = FVector3f(FMath::Max(Is.High.X, P.X), FMath::Max(Is.High.Y, P.Y), FMath::Max(Is.High.Z, P.Z));
        }
    }
    Frame.Nose = High.X; Frame.Tail = Low.X; Frame.Half = High.Y; Frame.Roof = High.Z;
    Frame.Hinge = .4f * High.X; Frame.Lip = .94f * High.X; Frame.Belt = .56f * High.Z;

    // The big ones first: what lies on a bonnet or in a bumper goes with it.
    FIsland Hood, Ends[2], Boot;
    for (auto& Each : All)
    {
        FIsland& Is = Each.Value;
        const FVector3f S = Is.High - Is.Low;
        const bool bWide = S.Y > 1.35f * High.Y, bPainted = 2 * Is.Painted > Is.Tris;
        if (bPainted && bWide && Is.High.X > .6f * High.X && Is.Low.X > .22f * High.X && S.X > .3f * High.X && S.Z < 34.f && Is.Low.Z > .42f * High.Z && Is.Tris > Hood.Tris) { Is.Part = Bonnet; Hood = Is; }
        else if (S.Y > 1.5f * High.Y && Is.Low.X > High.X - 55.f && Is.High.Z < .56f * High.Z && Is.Tris > 200) { Is.Part = Nose; if (Is.Tris > Ends[0].Tris) Ends[0] = Is; }
        else if (S.Y > 1.5f * High.Y && Is.High.X < Low.X + 45.f && Is.High.Z < .68f * High.Z && Is.Tris > 200) { Is.Part = Stern; if (Is.Tris > Ends[1].Tris) Ends[1] = Is; }
        else if (bPainted && bWide && S.Z < 22.f && S.X > 45.f && Is.Low.X < Low.X + 30.f && Is.Low.Z > .5f * High.Z && Is.High.X < 0.f) { Is.Part = Lid; if (Is.Tris > Boot.Tris) Boot = Is; }
    }
    if (Hood.Tris) { Frame.Hinge = Hood.Low.X; Frame.Lip = Hood.High.X; Frame.Belt = Hood.Low.Z; }
    if (Ends[0].Tris) Frame.Bumper[0] = Ends[0].Low.Z;
    if (Ends[1].Tris) Frame.Bumper[1] = Ends[1].Low.Z;
    if (Boot.Tris) { Frame.LidFrom = Boot.High.X; Frame.LidZ = Boot.Low.Z; Frame.bLid = true; }
    for (auto& Each : All)
    {
        FIsland& Is = Each.Value;
        if (Is.Part != Shell) continue;
        const FVector3f M = (Is.Low + Is.High) * .5f;
        const auto Within = [&Is](const FIsland& Big, float Slack) { return Is.Low.Y > Big.Low.Y - Slack && Is.High.Y < Big.High.Y + Slack && Is.Low.Z > Big.Low.Z - Slack && Is.High.Z < Big.High.Z + Slack; };
        if (Hood.Tris && Is.Low.X > Hood.Low.X - 2.f && Is.High.X < Hood.High.X + 1.f && Is.Low.Y > Hood.Low.Y - 1.f && Is.High.Y < Hood.High.Y + 1.f && Is.Low.Z > Hood.Low.Z - 1.f) Is.Part = Bonnet;
        else if (Ends[0].Tris && Is.Low.X > FMath::Lerp(Ends[0].Low.X, Ends[0].High.X, .45f) && Within(Ends[0], 4.f)) Is.Part = Nose;
        else if (Ends[1].Tris && Is.High.X < FMath::Lerp(Ends[1].High.X, Ends[1].Low.X, .4f) && Within(Ends[1], 4.f)) Is.Part = Stern;
        else if (Boot.Tris && M.X < Boot.High.X && Is.Low.X > Boot.Low.X - 4.f && Is.Low.Z > Boot.Low.Z - 5.f && FMath::Abs(M.Y) < Boot.High.Y && Is.High.Z < Boot.High.Z + 25.f) Is.Part = Lid;
    }
    for (const FTri& T : Skin.Tris) for (const int32 V : T.V) Skin.Verts[V].Part = All[Root(T.V[0])].Part;
}

float PalmDentShape::FBend::Row(const float (&Of)[Steps], float Y) const
{
    const float At = FMath::Clamp((Y / FMath::Max(1.f, Frame.Half) + 1.f) * .5f, 0.f, 1.f) * float(Steps - 1);
    const int32 I = FMath::Min(int32(At), Steps - 2);
    return FMath::Lerp(Of[I], Of[I + 1], At - float(I));
}

void PalmDentShape::FBend::Settle()
{
    for (float& Each : Back) Each = 0.f;
    for (float& Each : Lift) Each = 0.f;
    LidUp = LidSkew = Skew = 0.f;
    const float Length = FMath::Max(40.f, Frame.Lip - Frame.Hinge);
    float Raw[Steps];
    for (int32 I = 0; I < Steps; ++I)
    {
        const float Y = (2.f * float(I) / float(Steps - 1) - 1.f) * Frame.Half;
        const FVector3f Edge(Frame.Lip - 2.f, Y, Frame.Belt + 1.f);
        Raw[I] = FMath::Clamp(Edge.X - Crushed(Edge, Bonnet).X, 0.f, .5f * Length);
    }
    // A sheet of steel does not bulge. It breaks along one line from side to side and stays flat before and behind it: highest where the blow was, and the far end comes up too, so it leaves the wings on both sides.
    float Most = 0.f, Mean = 0.f, Lead = 0.f, Leads = 0.f;
    for (int32 I = 0; I < Steps; ++I) { Back[I] = Raw[I]; Most = FMath::Max(Most, Raw[I]); Mean += Raw[I] / float(Steps); }
    for (int32 I = 0; I < Steps; ++I) if (Raw[I] > .8f * Most) { Lead += float(I); Leads += 1.f; }
    if (Most > 3.f)
    {
        Lead /= Leads;
        const float Even = FMath::Clamp(Mean / Most, 0.f, 1.f), Up = FMath::Min(27.f, .46f * FMath::Sqrt((Most - 3.f) * Length)), Slope = FMath::Lerp(.78f, .14f, Even);
        Skew = (2.f * Lead / float(Steps - 1) - 1.f) * (1.f - Even);
        for (int32 I = 0; I < Steps; ++I) Lift[I] = Up * (1.f - Slope * FMath::Abs(float(I) - Lead) / float(Steps - 1));
    }
    if (Frame.bLid)
        for (const FPalmDent& D : Dents)
            if (D.Kind == FPalmDent::Crush && D.Side == 1 && D.Deep > 9.f)
            {
                const float Up = FMath::Min(.30f, .011f * (D.Deep - 5.f));
                if (Up > LidUp) { LidUp = Up; LidSkew = FMath::Clamp(D.At.Y / FMath::Max(1.f, Frame.Half), -1.f, 1.f) * (D.Half < .7f * Frame.Half ? .45f : .12f); }
            }
}

FVector3f PalmDentShape::FBend::Crushed(const FVector3f& From, uint8 Part) const
{
    FVector3f P = From;
    for (const FPalmDent& D : Dents)
    {
        if (D.Kind == FPalmDent::Hole)
        {
            const FVector3f R = From - D.At;
            const float Off = R.SizeSquared();
            if (Off < 20.f) P += D.In * (D.Deep * FMath::Square(1.f - Off / 20.f));
            continue;
        }
        if (D.Kind == FPalmDent::Scrape)
        {
            const float Along = FMath::Abs(From.X - D.At.X) - D.Half, Into = (From.Y - D.At.Y) * D.In.Y;
            if (Along > 20.f || Into > 22.f || From.Z < D.Low - 9.f || From.Z > D.High + 9.f) continue;
            const float Wander = 1.8f * Noise(From.X / 74.f, 1.7f, float(D.Seed % 97u));
            const float Edge = FMath::Min(From.Z + Wander - D.Low, D.High - From.Z - Wander);
            const float Depth = D.Deep * (1.f - Smooth(0.f, 20.f, Along)) * Smooth(-6.f, 3.f, Edge) * (.9f + .2f * Noise(From.X / 80.f, From.Z / 40.f, 4.f));          // one long hollow: what is in the lacquer shows every wave
            P += D.In * FMath::Max(0.f, Depth - .06f * FMath::Max(0.f, Into) * D.Deep);
            continue;
        }
        const FFace F = Meet(D, From);
        if (F.Q <= .05f) continue;
        const bool bEnd = D.Side < 2;
        const float Zone = bEnd ? 2.15f * F.Q + 8.f : 1.7f * F.Q + 9.f;           // as far in as the metal is squeezed
        if (F.U >= Zone) continue;
        const float V = FMath::Max(0.f, F.U) / Zone, Now = F.Q + (Zone - F.Q) * V;
        P += D.In * (Now - F.U);
        if (Part == Bonnet) continue;               // it folds as a whole
        const float Shift = float(D.Seed % 97u);
        if (bEnd)
        {
            const float Squeezed = FMath::Sin(UE_PI * FMath::Pow(V, .8f)), Swell = FMath::Min(5.2f, .15f * F.Q) * Squeezed;
            const float Top = Smooth(Frame.Belt - 12.f, Frame.Belt + 1.f, From.Z), Flank = Smooth(.72f * Frame.Half, .93f * Frame.Half, FMath::Abs(From.Y)) * (1.f - .7f * Top);
            const float Wave = Fold(F.U / 17.f + .45f * Noise(F.W / 33.f, From.Z / 31.f, Shift) + F.W / 170.f);
            P.Z += Top * Swell * (Wave * .8f + .45f);
            P.Y += (From.Y < 0.f ? -1.f : 1.f) * Flank * (Swell * Wave * .75f + .13f * F.Q * Squeezed);
        }
        else
        {
            // Creases run away from the post where the sheet is drawn towards it.
            const float Ring = F.A * (1.f - F.A) * 4.f;
            P += D.In * (FMath::Min(2.4f, .09f * F.Q) * Ring * Fold(From.Z / 26.f + F.W / 41.f + .5f * Noise(F.W / 30.f, From.Z / 24.f, Shift)));
        }
        // And crumpled everywhere, a little.
        const float Small = FMath::Min(1.5f, .05f * F.Q) * (1.f - V);
        P += FVector3f(Noise(From.X / 9.f, From.Y / 9.f, From.Z / 9.f), Noise(From.Y / 9.f + 7.f, From.Z / 9.f, From.X / 9.f), Noise(From.Z / 9.f + 3.f, From.X / 9.f, From.Y / 9.f)) * Small;
    }
    return P;
}

FVector3f PalmDentShape::FBend::Of(const FVector3f& From, uint8 Part) const
{
    FVector3f P = Crushed(From, Part);
    if (Part == Bonnet)
    {
        const float Length = FMath::Max(40.f, Frame.Lip - Frame.Hinge), S = FMath::Clamp((From.X - Frame.Hinge) / Length, 0.f, 1.1f);
        const float Took = Row(Back, From.Y), Up = Row(Lift, From.Y);
        if (Took > .05f || Up > .05f)
        {
            const float Ridge = (RidgeAt(From.Y) - Frame.Hinge) / Length;
            const float H = S < Ridge ? S / Ridge : 1.f - .6f * (S - Ridge) / FMath::Max(.1f, 1.f - Ridge);
            P.X = FMath::Min(P.X, From.X - Took * FMath::Pow(S, 1.15f)) - .1f * Up * H;
            // Near its front edge, where it was struck, it is crumpled as well.
            const float Near = Smooth(.72f, 1.f, S) * FMath::Min(1.f, Took / 12.f);
            P.Z = From.Z + Up * H + Near * (FMath::Min(1.6f, .05f * Took) * Fold(From.X / 21.f + .5f * Noise(From.Y / 26.f, From.X / 40.f, 2.f)) + .8f * Noise(From.X / 11.f, From.Y / 11.f, 6.f));
        }
    }
    else if (Part == Lid && LidUp > 0.f)
    {
        const float Off = FMath::Max(0.f, Frame.LidFrom - From.X), Angle = LidUp * (1.f + LidSkew * From.Y / FMath::Max(1.f, Frame.Half));
        P.Z += Off * Angle; P.X += .5f * Off * Angle * Angle;
    }
    else if (Part == Nose || Part == Stern)
    {
        const int32 End = Part == Nose ? 0 : 1;
        if (Drop[End] > 0.f)
        {
            // It still holds at the far end and hangs from there, nearly down to the road.
            const float Far = Loose[End], Wide = 2.f * Frame.Half, T = FMath::Clamp((From.Y * Far + Frame.Half) / Wide, 0.f, 1.f), Fall = Drop[End] * FMath::Max(4.f, Frame.Bumper[End] - 5.f);
            P.Z -= Fall * T * (1.f + .1f * T);
            P.X += (End == 0 ? 1.f : -1.f) * Drop[End] * (9.f * T * T - .1f * (From.Z - Frame.Bumper[End]) * T);
            P.Y -= Far * .5f * Drop[End] * T * T * (From.Z - Frame.Bumper[End]) * -.12f;
        }
    }
    return P;
}

float PalmDentShape::FBend::Pushed(const FVector3f& P) const { return (Crushed(P, Shell) - P).Size(); }

float PalmDentShape::FBend::Most(const FVector3f& P, uint8 Slot) const
{
    const float Fine = Slot == Paint ? 1.f : Slot == Black || Slot == Glass || Slot == LampGlass || Slot == Lamp ? 1.4f : 3.f;
    float Long = 1.e6f;
    for (const FPalmDent& D : Dents)
    {
        if (D.Kind == FPalmDent::Hole)
        {
            const float Off = (P - D.At).Size();
            if (Off < 14.f) Long = FMath::Min(Long, FMath::Max(1.1f, .35f * Off) * Fine);
            continue;
        }
        if (D.Kind == FPalmDent::Scrape)
        {
            if (FMath::Abs(P.X - D.At.X) < D.Half + 24.f && (P.Y - D.At.Y) * D.In.Y < 22.f && P.Z > D.Low - 9.f && P.Z < D.High + 9.f)
                Long = FMath::Min(Long, Slot == Paint && P.Z > D.Low - 5.f && P.Z < D.High + 5.f && (P.Y - D.At.Y) * D.In.Y < 14.f ? 2.6f : 5.f * Fine);           // the paint as fine as its lines
            continue;
        }
        const FVector3f R = P - D.At;
        const float U = R.X * D.In.X + R.Y * D.In.Y, W = FMath::Abs(-R.X * D.In.Y + R.Y * D.In.X) - D.Half, Draws = 14.f + (D.Side < 2 ? 1.2f : 2.f) * D.Deep;
        if (W > Draws || P.Z > D.High + 14.f + D.Deep || P.Z < D.Low - 14.f - D.Deep) continue;
        const float Zone = (D.Side < 2 ? 2.5f : 2.f) * D.Deep + 12.f;
        if (U > Zone) continue;
        // Short where it folds, longer where it only leans.
        Long = FMath::Min(Long, FMath::Clamp(3.1f + .05f * FMath::Max(0.f, W) + .02f * FMath::Max(0.f, U), 3.1f, 7.f) * Fine);
    }
    // The bonnet folds as a whole.
    if (Slot == Paint && P.X > Frame.Hinge - 4.f && P.X < Frame.Lip + 4.f && P.Z > Frame.Belt - 1.f && P.Z < Frame.Belt + 34.f && FMath::Max(Row(Lift, P.Y), Row(Back, P.Y)) > 1.f)
        Long = FMath::Min(Long, FMath::Clamp(.45f * FMath::Abs(P.X - RidgeAt(P.Y)), 2.4f, P.X > Frame.Lip - 30.f ? 4.6f : 6.5f));           // small ones along the break, so that it is a line
    return Long;
}

FVector3f PalmDentShape::FBend::Worn(const FVector3f& P, const FVector3f& N) const
{
    float Gone = 0.f, Raw = 0.f, Dark = 0.f;
    for (const FPalmDent& D : Dents)
    {
        const float Shift = float(D.Seed % 97u);
        if (D.Kind == FPalmDent::Hole)
        {
            const float Off = (P - D.At).Size();
            Gone = FMath::Max(Gone, Smooth(3.4f, 1.6f, Off)); Raw = FMath::Max(Raw, Smooth(2.6f, 1.4f, Off)); Dark = FMath::Max(Dark, Smooth(1.3f, .5f, Off));
            continue;
        }
        const float Faces = Smooth(.1f, .6f, -(N.X * D.In.X + N.Y * D.In.Y));         // only what looks at it is rubbed
        if (D.Kind == FPalmDent::Scrape)
        {
            if ((P.Y - D.At.Y) * D.In.Y > 14.f) continue;
            const float Along = FMath::Abs(P.X - D.At.X) - D.Half, Wander = 2.6f * Noise(P.X / 52.f, 1.7f, Shift);
            const float Edge = FMath::Min(P.Z + Wander - D.Low, D.High - P.Z - Wander), Here = (1.f - Smooth(-26.f, 8.f, Along)) * Smooth(-3.f, 2.f, Edge) * Faces * D.Rub;
            // Long lines one above the other: down to the grey where it was pressed on hardest, with threads of bare steel in that, and hairs full of dirt round it. One goes from end to end.
            // The paint shows the grey only where next to nothing is left of it, so a line is either there or it is not.
            const float Lines = .72f * Noise(P.X / 120.f, P.Z / 3.4f, Shift + 21.f) + .42f * Noise(P.X / 46.f, P.Z / 2.5f, Shift + 33.f) + .55f * Smooth(-1.5f, 6.f, Edge) - .24f;
            const float Longest = Smooth(3.2f, 1.f, FMath::Abs(P.Z + 1.7f * Wander - .5f * (D.Low + D.High) - 1.f));
            const float Bare = FMath::Max(Smooth(-.12f, .34f, Lines), .97f * Longest), Steel = Smooth(.05f, .5f, .8f * Noise(P.X / 90.f, P.Z / 2.6f, Shift + 57.f) + .3f * Lines);
            Gone = FMath::Max(Gone, Here * (.22f + .78f * Bare)); Raw = FMath::Max(Raw, Here * Bare * (.25f + .75f * Steel));
            continue;
        }
        const FFace F = Meet(D, P);
        if (F.A <= 0.f) continue;
        const float Near = 1.f - Smooth(.5f * F.Q + 3.f, 1.1f * F.Q + 9.f, F.U);
        const float Touched = Smooth(.72f, 1.f, F.A) * Near * Faces;
        // What stood out of the rest was rubbed most, in long level lines; the hollows keep their lacquer and some dirty scratches. Bare steel is on the edges of the folds, and in threads.
        const bool bPost = D.Half < 45.f;
        const float Lines = .72f * Noise(F.W / 110.f, P.Z / 4.f, Shift + 21.f) + .42f * Noise(F.W / 42.f, P.Z / 3.f, Shift + 33.f) + (bPost ? .4f : .62f) * Smooth(9.f, 0.f, F.U) - (bPost ? .55f : .5f);
        const float Bare = Smooth(-.1f, .36f, Lines), Steel = Smooth(.6f, 1.f, Bare) * Smooth(.05f, .55f, Noise(F.W / 70.f, P.Z / 3.f, Shift + 57.f)), Much = Touched * FMath::Min(1.f, 1.3f * D.Rub);
        const float Firm = Near * FMath::Min(1.f, F.Q / 14.f), Crease = Smooth(.075f, .015f, FMath::Abs(F.A - .92f)) * Firm, Second = Smooth(.08f, .02f, FMath::Abs(F.A - .5f - .2f * Noise(P.Z / 14.f, P.X / 14.f, Shift))) * Firm;
        Gone = FMath::Max(Gone, Much * (.2f + .8f * Bare) + D.Rub * (.5f * Crease + .24f * Second));
        Raw = FMath::Max(Raw, Much * Bare * (.16f + .8f * Steel) + D.Rub * .5f * Crease);
    }
    return FVector3f(FMath::Clamp(Gone, 0.f, 1.f), FMath::Clamp(Raw, 0.f, 1.f), FMath::Clamp(Dark, 0.f, 1.f));
}

void PalmDentShape::Cut(FSkin& Skin, const FBend& Bend)
{
    TArray<FVert>& Verts = Skin.Verts;
    // Only what is still too long is looked at again.
    TArray<FTri> Live, Done;
    Done.Reserve(Skin.Tris.Num() * 2);
    for (const FTri& T : Skin.Tris) Live.Add(T);
    for (int32 Pass = 0; Pass < 7 && Live.Num() > 0; ++Pass)
    {
        TMap<uint64, int32> Middle;
        TArray<FTri> Next;
        Next.Reserve(Live.Num());
        const auto Long = [&](int32 A, int32 B, int32 Slot)
        {
            const FVector3f &P = Verts[A].P, &Q = Verts[B].P;
            const float Span = (P - Q).SizeSquared();
            if (Span < 1.1f) return false;
            // Both triangles at a seam ask the same places, in the same order, whichever way round they go.
            const float Size = FMath::Sqrt(Span);
            const int32 Looks = FMath::Clamp(int32(Size / 9.f), 1, 12);
            float Most = 1.e6f;
            for (int32 I = 0; I < Looks; ++I) Most = FMath::Min(Most, Bend.Most(FMath::Lerp(P, Q, (float(I) + .5f) / float(Looks)), uint8(Slot)));
            return Size > Most;
        };
        const auto Half = [&](int32 A, int32 B)
        {
            const uint64 Key = (uint64(FMath::Min(A, B)) << 32) | uint64(uint32(FMath::Max(A, B)));
            if (const int32* Had = Middle.Find(Key)) return *Had;
            const FVert P = Verts[A], Q = Verts[B];
            FVert M = P;
            M.P = (P.P + Q.P) * .5f;
            M.N = (P.N + Q.N).GetSafeNormal(1.e-8f, P.N); M.T = (P.T + Q.T).GetSafeNormal(1.e-8f, P.T);
            for (int32 K = 0; K < Skin.Uvs; ++K) M.Uv[K] = (P.Uv[K] + Q.Uv[K]) * .5f;
            M.Ink = FColor(uint8((int32(P.Ink.R) + Q.Ink.R) / 2), uint8((int32(P.Ink.G) + Q.Ink.G) / 2), uint8((int32(P.Ink.B) + Q.Ink.B) / 2), uint8((int32(P.Ink.A) + Q.Ink.A) / 2));
            const int32 I = Verts.Add(M);
            Middle.Add(Key, I);
            return I;
        };
        for (const FTri& T : Live)
        {
            const int32 A = T.V[0], B = T.V[1], C = T.V[2], Slot = Skin.Slots.IsValidIndex(T.Slot) ? Skin.Slots[T.Slot] : 0;
            const bool L[3] = { Long(A, B, Slot), Long(B, C, Slot), Long(C, A, Slot) };
            const int32 N = int32(L[0]) + int32(L[1]) + int32(L[2]);
            const auto Put = [&Next, &T](int32 X, int32 Y, int32 Z) { FTri R; R.V[0] = X; R.V[1] = Y; R.V[2] = Z; R.Slot = T.Slot; Next.Add(R); };
            if (N == 0) { Done.Add(T); continue; }
            if (N == 3) { const int32 X = Half(A, B), Y = Half(B, C), Z = Half(C, A); Put(A, X, Z); Put(X, B, Y); Put(Z, Y, C); Put(X, Y, Z); continue; }
            const int32 S = N == 1 ? (L[0] ? 0 : L[1] ? 1 : 2) : (!L[2] ? 0 : !L[0] ? 1 : 2);
            const int32 P0 = T.V[S], P1 = T.V[(S + 1) % 3], P2 = T.V[(S + 2) % 3], X = Half(P0, P1);
            if (N == 1) { Put(P0, X, P2); Put(X, P1, P2); }
            else { const int32 Y = Half(P1, P2); Put(P0, X, P2); Put(X, Y, P2); Put(X, P1, Y); }
        }
        Live = MoveTemp(Next);
    }
    Done.Append(Live);
    Skin.Tris = MoveTemp(Done);
}
