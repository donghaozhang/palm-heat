// turntest   A car turns out of a gate, turns round the corner of a house, weaves along a wall: seen from above, with the game's own boom (PalmDriveRig.h, PalmBoomEase.h).
// The boom comes round later than the car and cuts the corner. The wall is really there: the lens has to come in, the question is only how.
#include "PalmBoomEase.h"
#include <cstdio>
#include <vector>

struct FV { float X, Y; };
struct FBox { float X0, Y0, X1, Y1; };
static const float Soon[4] = {.15f, .3f, .5f, .8f};
static FV Dir(float Deg) { return {std::cos(Deg / 57.29578f), std::sin(Deg / 57.29578f)}; }
static bool In(const std::vector<FBox>& W, FV P, float R) { for (const FBox& B : W) { const float X = std::clamp(P.X, B.X0, B.X1) - P.X, Y = std::clamp(P.Y, B.Y0, B.Y1) - P.Y; if (X * X + Y * Y < R * R) return true; } return false; }
static float Room(const std::vector<FBox>& W, FV At, FV Way, float Want) { for (float L = .3f; L < Want; L += .02f) if (In(W, {At.X + Way.X * L, At.Y + Way.Y * L}, .18f)) return std::max(.35f, L - .14f); return Want; }

struct FOut { float Most = 0.f, Snap = 0.f, Deep = 0.f; int Turns = 0; bool bCarHits = false; };
enum EScene { Gate, Corner, Weave };

// Mode 0: before. 1: eased, looks as before. 2: eased, with the front wheels. 3: and it feels for the corner (palm.ChaseCam.Corner). bHeed: stop when the car itself would be in the wall, which no game lets happen.
static FOut Drive(EScene Scene, float Wide, float Speed, float Radius, float After, float Side, int Mode, bool bHeed = true)
{
    std::vector<FBox> W;
    if (Scene == Gate) W = {{-40.f, -.2f, -Wide * .5f, .2f}, {Wide * .5f, -.2f, 40.f, .2f}};
    else W = {{Wide, -40.f, 60.f, Scene == Corner ? 0.f : 90.f}};
    const float Dt = 1.f / 30.f; PalmDriveRig::FShape A; A.DistRest = 5.6f; A.DistFast = 5.f; A.Weight = 1.f; A.Give = 2.7f; A.TurnRest += .49f; A.TurnFast += .32f;
    PalmDriveRig::FCar C; C.Top = 50.f; C.Speed = C.Forward = Speed; C.Heading = 90.f; PalmDriveRig::FRig Rig; Rig.Snap(A, C);
    PalmDriveRig::FSpring Short; FPalmBoomEase Ease; FPalmBoomCorner Corner; float Clear = 0.f, Near[4] = {}, YawWas = 90.f, YawRate = 0.f; int Next = 0, Going = 0; FV At{0.f, -10.f}; FOut Out; float Turned = 0.f, Peak = 0.f;
    for (float T = 0.f; T < 5.f; T += Dt)
    {
        const float Full = Side * Speed / Radius * 57.29578f, Rolls = Turned + C.YawRate * .16f + C.SteerRate * std::fabs(C.SteerRate) / 800.f;          // it straightens in time, and does not turn past the lane
        const float Ask = Scene == Weave ? Full * std::sin(T * 6.2832f / 1.6f) : At.Y > After && std::fabs(Rolls) < 88.f ? Full : 0.f;
        C.SteerRate += std::clamp(Ask - C.SteerRate, -400.f * Dt, 400.f * Dt); C.YawRate += (C.SteerRate - C.YawRate) * (1.f - std::exp(-Dt / .16f));
        C.Heading = FMath::UnwindDegrees(C.Heading + C.YawRate * Dt); Turned += C.YawRate * Dt; const FV F = Dir(C.Heading); At.X += F.X * Speed * Dt; At.Y += F.Y * Speed * Dt;
        if (In(W, At, .95f)) { Out.bCarHits = true; if (bHeed) return Out; }
        Rig.Move(A, C, Dt); const float Len = Rig.Dist; const FV Back = Dir(Rig.Yaw + 180.f);
        YawRate += (std::clamp(FMath::FindDeltaAngleDegrees(YawWas, Rig.Yaw) / Dt, -240.f, 240.f) - YawRate) * (1.f - std::exp(-14.f * Dt)); YawWas = Rig.Yaw;
        const float Straight = Room(W, At, Back, Len), Turning = Mode >= 2 ? .55f * C.YawRate + .45f * std::clamp(C.SteerRate, C.YawRate - 40.f, C.YawRate + 40.f) : C.YawRate;
        const auto Shorter = [&](float S)
        {
            const FV Way = Dir(C.Heading + Turning * S * .5f);
            const float Round = Mode >= 2 ? FPalmBoomCorner::Round(S, Turning, YawRate, 0.f) : std::clamp(YawRate * S, -45.f, 45.f);
            return Len - Room(W, {At.X + Way.X * Speed * S, At.Y + Way.Y * Speed * S}, Dir(Rig.Yaw + 180.f + Round), Len);
        };
        for (int K = 0; K < 2; ++K) { const int I = Next; Next = (Next + 1) % 4; Near[I] = Shorter(Soon[I]); }
        float Was, X, Must = Len - Straight;
        if (Mode) { Was = Ease.X; float N[4]; for (int I = 0; I < 4; ++I) N[I] = std::min(Near[I], Len - 1.f); if (Mode == 3) Corner.Look(N, Soon, 4, Ease.X, Dt, 2, [&](float S) { return std::min(Shorter(S), Len - 1.f); }); Ease.Move(Must, N, Soon, 4, Len - 2.85f, Dt, Mode == 3 ? &Corner : nullptr); if (Must > Ease.X + .05f) Out.Snap = std::max(Out.Snap, Must - Ease.X); if (Must > Ease.X) { Ease.X = Must; Ease.V = std::max(0.f, Ease.V); } X = Ease.X; }
        else
        {
            Was = Short.X; float G = Must; for (int I = 0; I < 4; ++I) G = std::max(G, std::min(Near[I], Len - 1.f) - 3.f * (Soon[I] - .15f));
            if (G > Short.X - .02f) { Clear = 0.f; Short.To(std::max(0.f, G), 18.f, Dt); } else { Clear += Dt; if (Clear > .25f) Short.To(std::max(0.f, G), 2.8f, Dt); else Short.Coast(18.f, Dt); }
            if (Must > Short.X + .05f) Out.Snap = std::max(Out.Snap, Must - Short.X); if (Must > Short.X) { Short.X = Must; Short.V = std::max(0.f, Short.V); } X = Short.X;
        }
        Out.Most = std::max(Out.Most, std::fabs(X - Was)); Out.Deep = std::max(Out.Deep, X);
        if (Going >= 0) { Peak = std::max(Peak, X); if (X < Peak - .15f) { Going = -1; Peak = X; ++Out.Turns; } } else { Peak = std::min(Peak, X); if (X > Peak + .15f) { Going = 1; Peak = X; ++Out.Turns; } }
    }
    return Out;
}

static void Table(const char* Name, EScene Scene, std::vector<float> Wides, std::vector<float> Radii, std::vector<float> Afters)
{
    float Sum[4] = {}, Snaps[4] = {}, Worst[4] = {}; int N = 0, Worse = 0, Less = 0, All = 0, Hits = 0, Turns[4] = {}, Alone[4] = {};
    for (float Wide : Wides) for (float Speed : {4.f, 6.f, 8.f, 10.f, 12.f}) for (float Radius : Radii) for (float After : Afters) for (float Side : {1.f, -1.f})
    {
        if (Scene == Corner && Side > 0.f) continue;
        FOut O[4]; for (int M = 0; M < 4; ++M) O[M] = Drive(Scene, Wide, Speed, Radius, After, Side, M);
        ++All; if (O[0].bCarHits) { ++Hits; continue; }
        if (O[0].Deep < .1f && O[1].Deep < .1f && O[2].Deep < .1f && O[3].Deep < .1f) continue;
        ++N;
        if (O[3].Most > O[0].Most + .03f) { ++Worse; printf("  变大：宽或离墙 %.1f m，%2.0f km/h，弯 %.0f m（侧向 %.1f g）：一帧 %.1f → %.1f cm\n", Wide, Speed * 3.6f, Radius, Speed * Speed / Radius / 9.8f, O[0].Most * 100, O[3].Most * 100); } Less += O[3].Most < O[0].Most - .03f;
        for (int M = 0; M < 4; ++M) { Sum[M] += O[M].Most; Snaps[M] += O[M].Snap; Worst[M] = std::max(Worst[M], O[M].Most); Turns[M] += O[M].Turns; Alone[M] += O[M].Deep > .1f; }
    }
    if (!N) { printf("%s：%d 种，车自己会撞墙 %d 种（不算），其余没有一种挡住镜头\n", Name, All, Hits); return; }
    printf("%s：%d 种，车自己会撞墙 %d 种（不算），挡住 %d 种\n", Name, All, Hits, N);
    const char* Of[4] = {"改前", "只放缓", "放缓＋前轮", "再加找墙角"};
    for (int M = 0; M < 4; ++M) printf("   %-16s 一帧最大平均 %5.1f cm，最坏 %5.1f，当帧硬拉平均 %4.1f，被压 %d 种，进出转向共 %d 次\n", Of[M], Sum[M] / N * 100, Worst[M] * 100, Snaps[M] / N * 100, Alone[M], Turns[M]);
    printf("   最后一种和改前比：小了的 %d 种，大了的 %d 种\n", Less, Worse);
}

int main()
{
    // Cases in which the car itself would touch the wall are left out, and counted. With steering that turned too far, 24 of the 30 presses at the gate
    // were of that kind: the car came back at the wall. The game stops its look ahead short of what the car is about to hit.
    Table("开出门洞就转弯", Gate, {3.2f, 4.f, 5.f, 6.5f}, {4.f, 5.f, 6.f, 8.f}, {-1.f, 0.f, 1.f, 2.f, 3.f});
    Table("贴着楼开、绕过墙角", Corner, {1.3f, 1.6f, 2.f, 2.5f, 3.f}, {4.f, 5.f, 6.f, 8.f}, {-3.f, -2.f, -1.f, 0.f, 1.f});
    Table("贴着长墙左右摆", Weave, {1.6f, 2.f, 2.5f, 3.f, 4.f}, {8.f, 12.f, 18.f, 30.f}, {0.f});
}
