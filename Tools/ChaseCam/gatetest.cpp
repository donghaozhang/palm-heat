// gatetest [-v case | -nolinger]   A car drives out of the gate of a yard and turns, or drives straight on past the end of a yard's wall while the player looks to the side: seen from above,
// with the game's own boom, its own four looks ahead and its own way round things (PalmDriveRig.h, PalmBoomEase.h). Built by run.sh.
// Before: palm.ChaseCam.Corner 0. After: 1, and palm.ChaseCam.Linger 1 (-nolinger: 0). A step is how much the length of the boom changes in one frame of a thirtieth of a second.
#include "PalmBoomEase.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

struct FV { float X, Y; };
struct FBox { float X0, Y0, X1, Y1; };
typedef std::vector<FBox> FWalls;
static const float Soon[4] = {.15f, .3f, .5f, .8f};
static const float Ball = .18f, Gap = .12f;
static FV Dir(float Deg) { return {std::cos(Deg / 57.29578f), std::sin(Deg / 57.29578f)}; }
static float Off(const FWalls& W, FV P) { float D = 99.f; for (const FBox& B : W) { const float X = std::clamp(P.X, B.X0, B.X1) - P.X, Y = std::clamp(P.Y, B.Y0, B.Y1) - P.Y; D = std::min(D, std::sqrt(X * X + Y * Y)); } return D; }
// How far a ball gets from there. Steps by what is free all round: as exact as a sweep, and quick.
static float Rolls(const FWalls& W, FV At, FV Way, float From, float To)
{
    float L = From;
    for (int I = 0; I < 200 && L < To; ++I) { const float D = Off(W, {At.X + Way.X * L, At.Y + Way.Y * L}) - Ball; if (D < .002f) return L; L += D; }
    return To;
}
// Room() of the game, with its ThinThing(): what leaves 70 cm free on both sides of the boom is let past, unless the lens would stand in it.
static float Room(const FWalls& W, FV At, FV Way, float Want)
{
    if (Off(W, At) < Ball) return Want;                          // it begins in the wall: the game lets that one go
    float From = 0.f, Met = Want;
    for (int Try = 0; Try < 6; ++Try)
    {
        Met = Rolls(W, At, Way, From, Want); if (Met >= Want) return Want;
        if (From > 0.f && Off(W, {At.X + Way.X * From, At.Y + Way.Y * From}) < Ball) break;         // no post: it goes on
        bool bThin = Met <= Want - .8f;
        for (float Aside : {-.7f, .7f}) if (bThin) { const FV Beside{At.X - Way.Y * Aside, At.Y + Way.X * Aside}; const float To = std::min(Want, Met + 1.f), D0 = std::max(0.f, Met - 1.f); bThin = Rolls(W, Beside, Way, D0, To) >= To; }
        if (!bThin) break;
        From = Met + .8f; if (From >= Want) return Want;
    }
    return std::max(.35f, Met - Gap);
}

struct FCase { FWalls Walls; FV From; float Kmh, Radius, After, Side, Look, LookAt, Hand = 145.f; };     // After: where it begins to turn; Look: degrees he looks to the side, LookAt: from there on
struct FOut { float Behind = 0.f, Late = 0.f, Most = 0.f, Least = 99.f, Snap = 0.f, Deep = 0.f, Out = 0.f; int Hidden = 0, Turns = 0; bool bCarHits = false, bPressed = false; std::vector<float> Len; std::vector<FV> Lens; };

// Mode 0: palm.ChaseCam.Ease 0. 1: as it is, Corner 0. 2: Corner 1.
static bool GLinger = true;       // palm.ChaseCam.Linger
static FOut Drive(const FCase& Is, int Mode, bool bTell = false)
{
    using namespace PalmDriveRig;
    const float Dt = 1.f / 30.f, Speed = Is.Kmh / 3.6f; FShape A; A.DistRest = 5.6f; A.DistFast = 5.f; A.Weight = 1.f; A.Give = 2.7f; A.TurnRest += .49f; A.TurnFast += .32f;
    FCar C; C.Top = 50.f; C.Speed = C.Forward = Speed; C.Heading = 90.f; FRig Rig; Rig.Snap(A, C); FDodge Dodge;
    FSpring Short; FPalmBoomEase Ease; FPalmBoomCorner Corner; FPalmBoomLinger Linger; float Clear = 0.f, Near[4] = {}, YawWas = 90.f, YawRate = 0.f, Free = 0.f, Free1 = 0.f, Hand1 = 0.f, Turned = 0.f, X = 0.f, Peak = 0.f; int Next = 0, Going = 1; FV At = Is.From; FOut O;
    for (float T = 0.f; T < 5.f; T += Dt)
    {
        const float Full = Is.Side * Speed / Is.Radius * 57.29578f, Rolls = Turned + C.YawRate * .16f + C.SteerRate * std::fabs(C.SteerRate) / 800.f;
        const float Ask = Is.Side != 0.f && At.Y > Is.After && std::fabs(Rolls) < 88.f ? Full : 0.f;
        C.SteerRate += std::clamp(Ask - C.SteerRate, -400.f * Dt, 400.f * Dt); C.YawRate += (C.SteerRate - C.YawRate) * (1.f - std::exp(-Dt / .16f));
        C.Heading = FMath::UnwindDegrees(C.Heading + C.YawRate * Dt); Turned += C.YawRate * Dt; const FV F = Dir(C.Heading); At.X += F.X * Speed * Dt; At.Y += F.Y * Speed * Dt;
        for (float Along : {-1.6f, 0.f, 1.6f}) if (Off(Is.Walls, {At.X + F.X * Along, At.Y + F.Y * Along}) < .95f) { O.bCarHits = true; return O; }
        if (Is.Look != 0.f && At.Y > Is.LookAt && std::fabs(Free) < std::fabs(Is.Look)) Free += std::copysign(std::min(Is.Hand * Dt, std::fabs(Is.Look) - std::fabs(Free)), Is.Look);
        const float FreeWas = Free1; Free1 = Free; Hand1 += ((Free - FreeWas) / Dt - Hand1) * (1.f - std::exp(-(GLinger && Mode == 2 && std::fabs(Free - FreeWas) / Dt > std::fabs(Hand1) ? 40.f : 14.f) * Dt));
        Rig.Move(A, C, Dt); const float Len = Rig.Dist; float Yaw = Rig.Yaw + Free;
        const float Hand = Smooth(5.f, 30.f, std::fabs(Free)), Turns = std::clamp(C.YawRate * .4f * .6f, -30.f, 30.f); const FV Went = Dir(C.Heading + C.YawRate * .4f * .5f);
        Dodge.Move([&](float Deg)
        {
            float Is1 = Room(Is.Walls, At, Dir(Yaw + Deg + 180.f), Len);
            Is1 = std::min(Is1, Room(Is.Walls, {At.X + Went.X * Speed * .4f, At.Y + Went.Y * Speed * .4f}, Dir(Yaw + Deg + 180.f + Turns), Len));
            return std::clamp(Is1 / Len, 0.f, 1.f);
        }, Dt, 2, 1.f + .8f * Hand);
        Yaw += Dodge.Slide.X;
        if (Mode == 2 && GLinger) Linger.Move(Free - FreeWas, Ease.X, Dt, Corner, Near, Soon, 4, [&](float Deg) { return Len - Room(Is.Walls, At, Dir(Yaw + Deg + 180.f), Len); });
        const float View = Yaw + Linger.Behind; const FV Back = Dir(View + 180.f); O.Behind = std::max(O.Behind, std::fabs(Linger.Behind));
        if (std::fabs(Free) >= std::fabs(Is.Look) && std::fabs(Linger.Behind) > 3.f) O.Late += Dt;
        YawRate += (std::clamp(FMath::FindDeltaAngleDegrees(YawWas, Yaw) / Dt, -240.f, 240.f) - YawRate) * (1.f - std::exp(-14.f * Dt)); YawWas = Yaw;
        const float Straight = Room(Is.Walls, At, Back, Len), Turning = Mode ? .55f * C.YawRate + .45f * std::clamp(C.SteerRate, C.YawRate - 40.f, C.YawRate + 40.f) : C.YawRate;
        const auto Need = [&](float S)
        {
            const FV Way = Dir(C.Heading + Turning * S * .5f); float Far = Speed * S;
            for (float L = 0.f; L < Far; L += .1f) if (Off(Is.Walls, {At.X + Way.X * L, At.Y + Way.Y * L}) < .01f) { Far = std::max(0.f, L - .5f); break; }
            const float Round = Mode ? FPalmBoomCorner::Round(S, Turning, YawRate, Mode == 2 ? Hand1 : 0.f) : std::clamp(YawRate * S, -45.f, 45.f);
            return Len - Room(Is.Walls, {At.X + Way.X * Far, At.Y + Way.Y * Far}, Dir(View + 180.f + Round + Linger.Soon(S)), Len);
        };
        for (int K = 0; K < (Linger.bOn ? 4 : 2); ++K) { const int I = Next; Next = (Next + 1) % 4; Near[I] = Need(Soon[I]); }
        const float Was = X, Must = Len - Straight; float N[4]; for (int I = 0; I < 4; ++I) N[I] = std::min(Near[I], Len - 1.f);
        if (Mode == 2) Corner.Look(N, Soon, 4, Ease.X, Dt, Linger.bOn ? 4 : 2, [&](float S) { return std::min(Need(S), Len - 1.f); });
        if (Mode) { Ease.Move(Must, N, Soon, 4, Len - 2.85f, Dt, Mode == 2 ? &Corner : nullptr); if (Linger.bOn && Ease.X > Was + Linger.Pace * Dt) { Ease.X = Was + Linger.Pace * Dt; Ease.V = std::min(Ease.V, Linger.Pace); } if (Must > Ease.X) { O.Snap = std::max(O.Snap, Must - Ease.X); Ease.X = Must; Ease.V = std::max(0.f, Ease.V); } X = Ease.X; }
        else
        {
            float G = Must; for (int I = 0; I < 4; ++I) G = std::max(G, N[I] - 3.f * (Soon[I] - .15f));
            if (G > Short.X - .02f) { Clear = 0.f; Short.To(std::max(0.f, G), 18.f, Dt); } else { Clear += Dt; if (Clear > .25f) Short.To(std::max(0.f, G), 2.8f, Dt); else Short.Coast(18.f, Dt); }
            if (Must > Short.X) { O.Snap = std::max(O.Snap, Must - Short.X); Short.X = Must; Short.V = std::max(0.f, Short.V); } X = Short.X;
        }
        if (X - Was > 0.f) O.Most = std::max(O.Most, X - Was); else O.Out = std::max(O.Out, Was - X);
        O.Deep = std::max(O.Deep, X); O.bPressed |= Must > .1f;
        if (Going > 0) { Peak = std::max(Peak, X); if (X < Peak - .15f) { Going = -1; Peak = X; ++O.Turns; } } else { Peak = std::min(Peak, X); if (X > Peak + .15f) { Going = 1; Peak = X; ++O.Turns; } }
        const FV Lens{At.X + Back.X * (Len - X), At.Y + Back.Y * (Len - X)}; const float D = Off(Is.Walls, Lens); O.Least = std::min(O.Least, D);
        if (D < Ball || Room(Is.Walls, At, Back, Len - X) < Len - X - Gap - .01f) ++O.Hidden;          // in the wall, or the car behind it
        O.Len.push_back(Len - X); O.Lens.push_back(Lens);
        if (bTell && (X > .01f || Corner.Known())) printf("   %3d y %5.2f 头 %4.0f 杆 %4.0f 车离 %.2f | 杆长 %.2f 收 %.2f 这帧 %+5.1f | 现在要 %.2f 提前看 %.2f %.2f %.2f %.2f | 墙角 %.2f 秒后要 %.2f\n", int(T / Dt + .5f), At.Y, C.Heading, Yaw, Off(Is.Walls, At), Len - X, X, (X - Was) * 100, Must, N[0], N[1], N[2], N[3], Corner.Comes, Corner.Needs());
    }
    return O;
}

struct FTally { float Behind = 0.f, Late = 0.f, Worst[3] = {}, Sum[3] = {}, Out[3] = {}, Least[3] = {99.f, 99.f, 99.f}; int Hidden[3] = {}, Turns[3] = {}, Over[3] = {}, N = 0, All = 0, Hits = 0, Worse = 0; FCase Case, Now; };
static void Count(FTally& S, const FCase& Is)
{
    FOut O[3]; ++S.All; for (int M = 0; M < 3; ++M) O[M] = Drive(Is, M);
    if (O[0].bCarHits) { ++S.Hits; return; }
    if (!O[0].bPressed && !O[1].bPressed && !O[2].bPressed && O[1].Deep < .1f && O[2].Deep < .1f) return;
    ++S.N; S.Behind = std::max(S.Behind, O[2].Behind); S.Late = std::max(S.Late, O[2].Late); S.Worse += O[2].Most > O[1].Most + .03f;
    for (int M = 0; M < 3; ++M)
    {
        if (M == 1 && O[1].Most > S.Worst[1]) S.Case = Is;
        if (M == 2 && O[2].Most > S.Worst[2]) S.Now = Is;
        S.Worst[M] = std::max(S.Worst[M], O[M].Most); S.Out[M] = std::max(S.Out[M], O[M].Out); S.Sum[M] += O[M].Most; S.Least[M] = std::min(S.Least[M], O[M].Least); S.Hidden[M] += O[M].Hidden; S.Turns[M] += O[M].Turns; S.Over[M] += O[M].Most > .35f;
    }
}
static void Tell(const char* Name, const FTally& S)
{
    if (!S.N) { printf("%-34s | %3d 种，车会撞墙 %3d，没有一种挡住\n", Name, S.All, S.Hits); return; }
    printf("%-34s | %3d %3d %3d | %5.1f %5.1f %3d | %5.1f %5.1f %3d | %5.1f %5.1f %3d | %4.1f %4.1f | %4.1f %4.1f | %2d %2d | %3d %3d | %2d | %2.0f 度 %.2f 秒\n", Name, S.All, S.Hits, S.N, S.Worst[0] * 100, S.Sum[0] / S.N * 100, S.Over[0], S.Worst[1] * 100, S.Sum[1] / S.N * 100, S.Over[1],
        S.Worst[2] * 100, S.Sum[2] / S.N * 100, S.Over[2], S.Out[1] * 100, S.Out[2] * 100, S.Least[1] * 100, S.Least[2] * 100, S.Hidden[1], S.Hidden[2], S.Turns[1], S.Turns[2], S.Worse, S.Behind, S.Late);
}

// A gate in a wall, or the mouth of an alley between two houses: Deep is how thick it is.
static FWalls GateOf(float Wide, float Deep) { return {{-60.f, -Deep, -Wide * .5f, 0.f}, {Wide * .5f, -Deep, 60.f, 0.f}}; }

int main(int Num, char** Arg)
{
    if (Num > 1 && !strcmp(Arg[1], "-nolinger")) { GLinger = false; Num = 1; }
    const bool bTell = Num > 1 && !strcmp(Arg[1], "-v"), bQuiet = Num > 1 && !strcmp(Arg[1], "-log"); const float Speeds[] = {28.f, 30.f, 34.f};
    if (!bTell && !bQuiet) puts("一帧变化（厘米，每秒 30 帧）         |  种 撞墙 挡住 | 放缓前 最坏 平均 超35 | 现在 最坏 平均 超35 | 改后 最坏 平均 超35 | 放回最快 现在 改后 | 镜头离墙最近 现在 改后 | 看不见车的帧 | 来回 | 变差 | 视角最多落后，手停后最多再过");
    struct FWorst { std::string Which; FCase Was, Is; }; std::vector<FWorst> Worst; char Name[96];
    for (int Kind = 0; Kind < 2; ++Kind) for (float Kmh : Speeds)
    {
        FTally S; const float V = Kmh / 3.6f;
        for (float Wide : {3.2f, 3.6f, 4.f, 4.6f, 5.4f}) for (float R : {5.f, 5.5f, 6.f, 7.f, 8.f, 10.f}) for (float After = -4.f; After < 3.1f; After += .5f)
            if (V * V / R < 12.8f) Count(S, {GateOf(Wide, Kind ? 25.f : .35f), {0.f, -14.f}, Kmh, R, After, -1.f, 0.f, 0.f});          // 1.3 g, no car does more
        snprintf(Name, sizeof Name, "%s %.0f", Kind ? "巷口右转" : "院门右转", Kmh); if (!bTell && !bQuiet) Tell(Name, S); Worst.push_back({Name, S.Case, S.Now});
    }
    for (float Side : {3.4f, 2.4f, 1.8f}) for (float Hand : {145.f, 258.f, 290.f}) for (float End : {40.f, 3.f, 1.2f, .8f})
    {
        FTally S;
        for (float Kmh : Speeds) for (float At = -14.f; At < 1.f; At += .25f) Count(S, {{{Side, 0.f, 60.f, End}}, {0.f, -20.f}, Kmh, 99.f, 0.f, 0.f, 88.f, At, Hand});
        snprintf(Name, sizeof Name, "侧看 墙距%.1f 墙长%-3.1f 甩%.0f", Side, End, Hand); if (!bTell && !bQuiet) Tell(Name, S); Worst.push_back({Name, S.Case, S.Now});
    }
    if (bTell) for (const FWorst& W : Worst) if (Num < 3 || W.Which == Arg[2]) for (int M = 1; M < 3; ++M)       // the worst case of each
    {
        const FCase& Is = M == 1 ? W.Was : W.Is;
        printf("%s %s（%s %.1f 弯 %.1f 从 %.1f 开始）\n", W.Which.c_str(), M == 1 ? "现在" : "改后", Is.Walls.size() > 1 ? "门宽" : "墙离车中线", Is.Walls.size() > 1 ? Is.Walls[1].X0 * 2 : Is.Walls[0].X0, Is.Radius, Is.Side != 0.f ? Is.After : Is.LookAt);
        Drive(Is, M, true);
    }
    if (Num > 1 && !strcmp(Arg[1], "-log"))
    {
        // As it was driven and recorded: 28 km/h, the view turned from 10 m before the wall's end on. Prints y and length of the boom, one line a frame.
        const FCase Is{{{3.4f, 0.f, 60.f, 40.f}}, {0.f, -20.f}, 28.6f, 99.f, 0.f, 0.f, 88.f, -10.f}; const FOut A = Drive(Is, 0), B = Drive(Is, 1), D = Drive(Is, 2);
        for (size_t I = 0; I < A.Len.size(); ++I) printf("%.2f %.2f %.2f %.2f\n", -20.f + (I + 1) * 28.6f / 108.f, A.Len[I], B.Len[I], D.Len[I]);
        return 0;
    }
    // Nothing in the way: not one frame may differ.
    float Differs = 0.f; int Frames = 0;
    for (float Kmh : {10.f, 28.f, 50.f, 90.f, 140.f}) for (float R : {0.f, 6.f, 12.f, 30.f, 80.f}) for (float Side : {1.f, -1.f}) for (float Look : {0.f, 60.f})
    {
        const FCase Is{{{-900.f, 900.f, 900.f, 901.f}}, {0.f, -14.f}, Kmh, std::max(1.f, R), 0.f, R > 0.f ? Side : 0.f, Look, -8.f}; const FOut A = Drive(Is, 1), B = Drive(Is, 2);
        for (size_t I = 0; I < A.Lens.size() && I < B.Lens.size(); ++I, ++Frames) Differs = std::max(Differs, std::hypot(A.Lens[I].X - B.Lens[I].X, A.Lens[I].Y - B.Lens[I].Y));
    }
    printf("\n空旷处直路和转弯：%d 帧，镜头位置和改前最多差 %.2f 厘米\n", Frames, Differs * 100);
    return Differs > .01f;
}
