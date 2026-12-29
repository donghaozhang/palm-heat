// The centre-lock wheel and the brake of the Solano LM, close to: channelled spokes, a two-piece rim,
// a floating disc one can see through, and a caliper that leaves the disc its slot.
// Included by PalmWheelsShape.cpp, inside its nameless namespace. The coarse wheel stays as it was.

/** A sheet whose lit side is told by a direction, not by the order of its points. */
template <typename FPlace> void Patch(FShape& Into, int32 Cols, int32 Rows, const FVector3f& Seen, FPlace&& Place)
{
    FPoint A, B, C;
    Place(Cols / 2, Rows / 2 - 1, A); Place(Cols / 2 + 1, Rows / 2 - 1, B); Place(Cols / 2, Rows / 2, C);
    const bool bAway = FVector3f::DotProduct(FVector3f::CrossProduct(B.P - A.P, C.P - A.P), Seen) < 0.f;
    Sheet(Into, Cols, 0, Rows - 1, Rows, bAway ? -1.f : 1.f, Place);
}

void SolanoWheel(FShape& Into)
{
    const FSize& S = Sizes[EnduranceTen];
    const FFace& Face = Faces[EnduranceTen];
    const FPaint& Paint = Paints[EnduranceTen];
    const FVector3f Out(0.f, 1.f, 0.f);

    // Two rails and the milled channel between them make an H of every spoke. All of it gives way to the blur, as the spokes do.
    constexpr int32 Long = 6;
    static const float Rail[4][2] = { { 1.02f, -.26f }, { .95f, .40f }, { .52f, .43f }, { .43f, -.04f } };
    for (int32 I = 0; I < Face.Times; ++I)
    {
        const float At = Tau * I / Face.Times;
        const auto On = [&](int32 C, float X, float Y, FPoint& Is)
        {
            const float T = FMath::Clamp(float(C) / Long, 0.f, 1.f), R = FMath::Lerp(7.7f, 21.9f, T);
            Is.P = Turned(R, At + X / R, Front(Face, R) + (C <= 0 || C >= Long ? FMath::Min(Y, -.06f) : Y));
        };
        for (const float Side : { -1.f, 1.f })
            Patch(Into, Long, 4, Out, [&](int32 C, int32 R, FPoint& Is) { Is = Dressed(Paint.Face, Spoke); On(C, Side * Rail[R][0], Rail[R][1], Is); });
        Patch(Into, Long, 2, Out, [&](int32 C, int32 R, FPoint& Is) { Is = Dressed(Paint.Pocket, Spoke); On(C, R ? .46f : -.46f, .03f, Is); Is.N = FVector3f(0.f, 1.f, 0.f); });
        // Bolts of the split rim, one behind each spoke and one in each gap, and the drive pins round the nut.
        for (int32 K = 0; K < 2; ++K)
            Stud(Into, 23.15f, At + Tau * (K + .25f) / 20.f, Front(Face, 23.15f) - .1f, .43f, .52f, 5, Dressed(Paint.Nut, Spoke));
        if (I & 1) Stud(Into, 5.45f, At, Front(Face, 5.45f) - .1f, .46f, .62f, 5, Dressed(Paint.Lip, Spoke));
    }

    // The disc: a plate with real holes, a second plate behind the vanes, and bobbins that carry it on the hat.
    const float At = DiscAt(EnduranceTen), Hat = S.Brake * .47f;
    const auto Ground = [&](float R, float Angle, float Y, float Hot, FPoint& Is)
    {
        Is = Dressed(Iron, Disc, Hot, 1.f);
        Is.P = Turned(R, Angle, Y);
        // The picture has its drawn holes elsewhere. This stretch shows the turned rings alone.
        Is.Uv = FVector2f(Angle / Tau, FMath::Lerp(DiscFrom, DiscTo, FMath::Lerp(.365f, .505f, (R - Hat) / (S.Brake - Hat))) / High);
    };
    constexpr int32 Holes = 20;
    constexpr float Bore = .62f;
    Patch(Into, 2 * Holes, 2, Out, [&](int32 C, int32 R, FPoint& Is) { Ground(R ? 9.6f : Hat, Tau * C / (2 * Holes), At, R ? .6f : .1f, Is); });
    const FCoat Cut = { { .045f, .040f, .036f }, .5f, .6f };
    for (int32 Row = 0; Row < 2; ++Row)
    {
        const float From = Row ? 13.9f : 9.6f, To = Row ? S.Brake : 13.9f, Middle = .5f * (From + To), Step = Tau / Holes;
        for (int32 I = 0; I < Holes; ++I)
        {
            const float A = Step * (I + (Row ? .5f : 0.f));
            const auto Round = [&](int32 C, float& X, float& Y) { const float F = Tau * C / 8.f; X = FMath::Cos(F); Y = FMath::Sin(F); };
            Patch(Into, 8, 2, Out, [&](int32 C, int32 R, FPoint& Is)
            {
                float X, Y; Round(C, X, Y);
                const float Most = FMath::Max(FMath::Abs(X), FMath::Abs(Y));
                if (R) Ground(Middle + .5f * (To - From) * Y / Most, A + .5f * Step * X / Most, At, 1.f, Is);
                else Ground(Middle + Bore * Y, A + Bore * X / Middle, At, 1.f, Is);
                Is.N = Out;
            });
            float X, Y; Round(4, X, Y);
            Patch(Into, 8, 2, Turned(Middle, A, 0.f) - Turned(Middle + Bore * Y, A + Bore * X / Middle, 0.f), [&](int32 C, int32 R, FPoint& Is)
            {
                float X2, Y2; Round(C, X2, Y2);
                Is = Dressed(Cut, Plain);
                Is.P = Turned(Middle + Bore * Y2, A + Bore * X2 / Middle, At - .85f * R);
            });
        }
    }
    FPoint Edge = Dressed(Iron, Disc, .7f); Edge.Colour = Root({ { .16f, .13f, .11f }, .6f, .7f });
    Lathe(Into, { FVector2f(S.Brake, At), FVector2f(S.Brake, At - .75f) }, 40, FVector2f(90.f, 0.f), Edge);
    Lathe(Into, { FVector2f(S.Brake, At - 1.75f), FVector2f(S.Brake, At - 2.5f) }, 40, FVector2f(90.f, 0.f), Edge);
    Lathe(Into, { FVector2f(9.6f, At - 1.75f), FVector2f(S.Brake, At - 1.75f) }, 40, FVector2f(14.f, 60.f), Dressed(Cut, Plain));
    for (int32 I = 0; I < 2 * Holes; ++I)
    {
        const float A = Tau * (I + .5f) / (2 * Holes);
        Patch(Into, 1, 2, Turned(1.f, A + .25f * Tau, 0.f), [&](int32 C, int32 R, FPoint& Is) { Is = Dressed(Iron, Plain); Is.P = Turned(C > 0 ? S.Brake - .1f : 14.2f, A, At - .75f - R); });
    }
    FPoint Bell = Dressed(Iron, Plain); Bell.Colour = Root({ { .12f, .10f, .09f }, .5f, .7f });
    Lathe(Into, { FVector2f(Hat, At), FVector2f(Hat - .3f, At + 2.6f), FVector2f(Hat - .3f, At + 2.6f), FVector2f(0.f, At + 2.8f) }, 32, FVector2f(40.f, 60.f), Bell);
    for (int32 I = 0; I < 10; ++I) Stud(Into, 9.05f, Tau * (I + .5f) / 10.f, At - .06f, .56f, .46f, 5, Dressed(Paint.Lip, Plain));
}

/** Three cast lobes a side, bridged over the rim of the disc. It keeps inside the outline of the shared one. */
void SolanoCaliper(FShape& Into)
{
    const FSize& S = Sizes[EnduranceTen];
    const FPaint& Paint = Paints[EnduranceTen];
    const FPoint Like = Dressed(Paint.Caliper, Plain), Dark = Dressed(Paint.Pocket, Plain), Bright = Dressed(Paint.Lip, Plain);
    const float Out = DiscAt(EnduranceTen), Top = Reach(EnduranceTen), Low = S.Brake - 5.6f, Near = Out + 3.5f, Far = Out - 5.4f;
    constexpr int32 Cols = 24;
    constexpr float Half = .56f, Apart = .315f;
    const auto Lobe = [](float X) { const float A = FMath::Abs(X); return FMath::SmoothStep(0.f, 1.f, 1.f - FMath::Min(A, FMath::Abs(A - Apart / Half)) / .29f); };
    const auto Shape = [&](int32 C, int32 R, FPoint& Is)
    {
        const float X = FMath::Clamp(-1.f + 2.f * C / Cols, -1.001f, 1.001f), L = Lobe(X), Ends = FMath::SmoothStep(.62f, 1.f, FMath::Abs(X));
        const float Foot = Low + 1.35f * (1.f - L) + .5f * Ends, Face = Near - .95f + 1.05f * L - .5f * Ends;
        const float Line[][2] = { { Foot, Out + .42f }, { Foot, Face - .75f }, { Foot + .7f, Face - .12f }, { Foot + 2.1f, Face + .12f }, { Top - 3.0f, Face }, { Top - 1.9f, Near - 1.05f }, { Top - .5f, Near - 1.25f },
            { Top, Near - 1.9f }, { Top, Far + 1.4f }, { Top - 1.f, Far }, { Low, Far } };
        Is = Like;
        Is.P = Turned(Line[R][0], .5f * Tau + X * Half, Line[R][1]);
    };
    Patch(Into, Cols, 11, Turned(1.f, .5f * Tau, 0.f), Shape);
    // Each end is closed on both sides of the disc, and above it, but not across it.
    for (const float End : { -1.f, 1.f })
    {
        const float Angle = .5f * Tau + End * Half;
        const auto Shut = [&](float R0, float R1, float Y0, float Y1)
        {
            Patch(Into, 1, 2, Turned(1.f, Angle + End * .25f * Tau, 0.f), [&](int32 C, int32 R, FPoint& Is) { Is = Like; Is.P = Turned(R ? R1 : R0, Angle, C > 0 ? Y1 : Y0); });
        };
        Shut(Low + 1.85f, Top - .5f, Out + .42f, Near - 1.4f);
        Shut(Low, Top - .8f, Far, Out - 2.95f);
        Shut(S.Brake + .4f, Top, Out - 2.95f, Out + .42f);
    }
    // Pressure caps with a dark seal, the cross-over bolts and two bleed screws.
    const float Middle = Low + 3.1f;
    for (int32 I = -1; I <= 1; ++I)
    {
        const float A = .5f * Tau + Apart * I;
        Stud(Into, Middle, A, Near - .12f, 1.95f, .34f, 14, Dark);
        Stud(Into, Middle, A, Near + .08f, 1.55f, .36f, 14, Like);
        Stud(Into, Middle, A, Near + .36f, .62f, .2f, 6, Bright);
    }
    for (const float Side : { -1.f, 1.f })
    {
        Stud(Into, Top - 1.2f, .5f * Tau + .157f * Side, Near - 1.35f, .52f, .62f, 6, Bright);
        Stud(Into, Top - 1.15f, .5f * Tau + .47f * Side, Near - 1.4f, .3f, .95f, 5, Bright);
    }
}
