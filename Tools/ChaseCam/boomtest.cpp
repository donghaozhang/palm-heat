// boomtest cases.txt [-v name]   The chase camera's boom, before and after, on what the logs have recorded. Built by run.sh with the game's own headers.
// cases.txt is written by cases.py from the PALM_DRIVECAM / PALM_CHASECAM / PALM_DRIVERIDE lines of a game.log:
//   boom <name> <kmh> <dt> <n>          then n lines: wanted logged give look must     (look -1: nothing asks; must -1: nothing directly in the way)
//   blow <name> <dt> <seconds> <v0> <n> then n lines: at kmh nose after_kmh
#include "PalmBoomEase.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static const float Soon[4] = {.15f, .3f, .5f, .8f};

struct FSeen { float Most = 0.f, Back = -1.f, Deep = 0.f; int Turns = 0; };

// The largest step of one frame, how long it takes from the deepest point back to within 10 cm, and how often it changes its mind by more than 6 cm.
static FSeen Look(const std::vector<float>& Off, float Dt)
{
    FSeen S; int Deepest = 0;
    for (int I = 0; I < int(Off.size()); ++I)
    {
        if (I) S.Most = std::max(S.Most, std::fabs(Off[I] - Off[I - 1]));
        if (Off[I] > Off[Deepest] + .001f) Deepest = I;
    }
    S.Deep = Off.empty() ? 0.f : Off[Deepest];
    for (int I = Deepest; I < int(Off.size()); ++I) if (Off[I] < .1f) { S.Back = (I - Deepest) * Dt; break; }
    float Peak = Off.empty() ? 0.f : Off[0]; int Way = 0;
    for (float X : Off)
    {
        if (Way >= 0 && X > Peak) Peak = X; else if (Way <= 0 && X < Peak) Peak = X;
        else if (std::fabs(X - Peak) > .06f) { const int New = X > Peak ? 1 : -1; if (Way && New != Way) ++S.Turns; Way = New; Peak = X; }
    }
    return S;
}

struct FRow { float Want, Boom, Give; int LookAt; float Must; };

static std::vector<float> Boom(const std::vector<FRow>& Rows, float Dt, float Nearest, bool bNew, bool bOut)
{
    PalmDriveRig::FSpring Short; float Clear = 0.f; FPalmBoomEase Ease; std::vector<float> Off;
    const auto One = [&](float Want, float Give, int At, float Must)
    {
        if (bNew)
        {
            float Needs[4] = {};
            for (int I = 0; I < 4; ++I) if (At >= 0 && I >= At) Needs[I] = std::min(Want - 1.f, Give + 3.f * (Soon[At] - .15f));
            Ease.Move(0.f, Needs, Soon, 4, std::max(0.f, Want - Nearest), Dt);
            if (Must > Ease.X) { Ease.X = Must; Ease.V = std::max(0.f, Ease.V); }
            Off.push_back(Ease.X); return;
        }
        const float G = At >= 0 ? Give : 0.f;
        if (G > Short.X - .02f) { Clear = 0.f; Short.To(std::max(0.f, G), 18.f, Dt); }
        else { Clear += Dt; if (Clear > .25f) Short.To(std::max(0.f, G), 2.8f, Dt); else Short.Coast(18.f, Dt); }
        if (Must > Short.X) { Short.X = Must; Short.V = std::max(0.f, Short.V); }
        Off.push_back(Short.X);
    };
    for (const FRow& R : Rows) One(R.Want, R.Give, R.LookAt, R.Must);
    if (bOut) for (int I = 0; I < int(4.f / Dt); ++I) One(Rows.back().Want, 0.f, -1, -1.f);
    return Off;
}

struct FHit { float At, Kmh; bool bNose; float After; };

// The lens behind a car of 4.5 m that runs into something: PalmDriveRig as the game drives it, with the kick and the run up to the car.
static std::vector<float> Blows(const std::vector<FHit>& Hits, float V0, float Seconds, float Dt, bool bNew)
{
    using namespace PalmDriveRig;
    FShape A; const float Usual = std::max(4.6f, 4.5f * 1.12f + .4f), High = 1.3f, Roof = High + .1f;
    A.DistRest = Usual * 1.03f; A.DistFast = Usual * .875f * 1.05f; A.HighRest = std::max(1.9f, High + .95f); A.HighFast = std::max(1.5f, High + .4f);
    A.Weight = 1.f; A.Give = 2.7f;
    FRig Rig; FCar C; C.Top = 50.f; C.Speed = C.Forward = V0 / 3.6f; Rig.Snap(A, C); Rig.Blow.bGraded = bNew;
    FSpring Kick; std::vector<float> Far; float V = V0 / 3.6f, Was = V, Accel = 0.f; size_t Next = 0; float From = V, To = V, Left = 0.f;
    for (float T = -1.f; T < Seconds; T += Dt)
    {
        if (Next < Hits.size() && T >= Hits[Next].At)
        {
            const FHit& H = Hits[Next++]; From = V; To = H.After / 3.6f; Left = .1f;
            if (bNew)
            {
                Rig.Blow.Hit(Smooth(9.f, 62.f, H.Kmh) * (H.bNose ? 1.f : .5f), 0.f);
                const float Push = std::min(5.5f, H.Kmh * .1f) * .45f * Smooth(4.f, 30.f, H.Kmh);
                if (H.bNose) Kick.V = std::max(Kick.V, Push);
            }
            else
            {
                Rig.Blow.Hit(Smooth(6.f, 52.f, H.Kmh) * (H.bNose ? 1.f : .5f), 0.f);
                if (H.bNose) Kick.V += std::min(5.5f, H.Kmh * .1f) * .45f;
            }
        }
        if (Left > 0.f) { V += (To - From) * std::min(Dt, Left) / .1f; Left -= Dt; }
        Accel += (std::clamp((V - Was) / Dt, -40.f, 40.f) - Accel) * (1.f - std::exp(-9.f * Dt)); Was = V;
        C.Speed = std::fabs(V); C.Forward = V; C.LongAccel = Accel;
        Rig.Move(A, C, Dt, 1.f);
        Kick.To(0.f, 11.f, Dt, bNew ? .8f : .55f); Kick.X = std::clamp(Kick.X, -.4f, .4f);
        const float Up = Rig.High - Roof; float Len = std::sqrt(Rig.Dist * Rig.Dist + Up * Up) - Kick.X;
        Len -= Rig.Blow.Near() * std::clamp(Len - 2.25f - 1.75f, 0.f, bNew ? 1.15f : 1.7f);
        if (T >= -.2f) Far.push_back(Len);
    }
    return Far;
}

// A wall that does come: first seen Ahead seconds before it cuts the boom down by Depth, there for Stays seconds. Returns the largest step, and how much of it was a snap at the wall itself.
static void Wall(float Depth, float Ahead, float Stays, float Dt, bool bNew, float& Most, float& Snap, float& Back)
{
    const float Want = 6.4f, Nearest = 2.85f; std::vector<FRow> Rows; std::vector<float> Off; Most = Snap = 0.f;
    PalmDriveRig::FSpring Short; FPalmBoomEase Ease; float Clear = 0.f; int Out = 0;
    for (float T = -Ahead; T < Stays + 5.f; T += Dt)
    {
        const bool bThere = T >= 0.f && T < Stays, bGone = T >= Stays; float Needs[4] = {}, Was;
        for (int I = 0; I < 4; ++I) if (!bGone && T + Soon[I] >= 0.f && T + Soon[I] < Stays + Soon[I]) Needs[I] = Depth;
        const float Must = bThere ? Depth : -1.f; float X;
        if (bNew) { Was = Ease.X; Ease.Move(std::max(0.f, Must), Needs, Soon, 4, Want - Nearest, Dt); if (Must > Ease.X) { Snap = std::max(Snap, Must - Ease.X); Ease.X = Must; Ease.V = std::max(0.f, Ease.V); } X = Ease.X; }
        else
        {
            Was = Short.X; float G = std::max(0.f, Must); for (int I = 0; I < 4; ++I) G = std::max(G, Needs[I] - 3.f * (Soon[I] - .15f));
            if (G > Short.X - .02f) { Clear = 0.f; Short.To(G, 18.f, Dt); } else { Clear += Dt; if (Clear > .25f) Short.To(std::max(0.f, G), 2.8f, Dt); else Short.Coast(18.f, Dt); }
            if (Must > Short.X) { Snap = std::max(Snap, Must - Short.X); Short.X = Must; Short.V = std::max(0.f, Short.V); } X = Short.X;
        }
        Most = std::max(Most, std::fabs(X - Was)); if (bGone && X > .1f) ++Out;
    }
    Back = Out * Dt;
}

// Things in a row, posts of an arcade or parked vans: each there for Stays, the next one Gap seconds after it. How often the lens goes in and out while they pass.
static FSeen Row(float Depth, float Gap, float Stays, int Count, float Dt, bool bNew)
{
    std::vector<FRow> Rows;
    for (float T = -.8f; T < Count * Gap + .2f; T += Dt)
    {
        int At = -1;
        for (int I = 3; I >= 0; --I) { const float U = T + Soon[I]; const int K = int(std::floor(U / Gap)); if (U >= 0.f && K < Count && U - K * Gap < Stays) At = I; }
        const int K = int(std::floor(T / Gap)); const bool bThere = T >= 0.f && K < Count && T - K * Gap < Stays;
        Rows.push_back({6.4f, -1.f, At >= 0 ? Depth - 3.f * (Soon[At] - .15f) : 0.f, At, bThere ? Depth : -1.f});
    }
    return Look(Boom(Rows, Dt, 2.85f, bNew, true), Dt);
}

int main(int Num, char** Arg)
{
    FILE* In = Num > 1 ? fopen(Arg[1], "r") : nullptr;
    if (!In) { puts("boomtest cases.txt [-v name]"); return 2; }
    const std::string Show = Num > 3 && !strcmp(Arg[2], "-v") ? Arg[3] : "";
    char Kind[16], Name[96]; int Bad = 0, Boomed = 0, Blown = 0;
    puts("遮挡（输入＝日志逐帧还原）              | 改前 最大一帧cm 最深m 恢复s 来回 | 改后 最大一帧cm 最深m 恢复s 来回 | 日志最大一帧cm");
    while (fscanf(In, "%15s %95s", Kind, Name) == 2)
    {
        if (!strcmp(Kind, "boom"))
        {
            float Kmh, Dt; int N; if (fscanf(In, "%f %f %d", &Kmh, &Dt, &N) != 3) return 2;
            std::vector<FRow> Rows(N); std::vector<float> Log;
            for (FRow& R : Rows) { if (fscanf(In, "%f %f %f %d %f", &R.Want, &R.Boom, &R.Give, &R.LookAt, &R.Must) != 5) return 2; if (R.Boom >= 0.f) Log.push_back(R.Want - R.Boom); }
            const std::vector<float> Was = Boom(Rows, Dt, 2.85f, false, true), Is = Boom(Rows, Dt, 2.85f, true, true);
            const FSeen A = Look(Was, Dt), B = Look(Is, Dt), L = Look(Log, Dt);
            printf("%-30s %3.0fkm/h | %6.1f %5.2f %5.2f %2d | %6.1f %5.2f %5.2f %2d | %6.1f\n", Name, Kmh, A.Most * 100, A.Deep, A.Back, A.Turns, B.Most * 100, B.Deep, B.Back, B.Turns, Log.size() < 2 ? -1.f : L.Most * 100);
            ++Boomed; Bad += B.Most > A.Most + .005f || B.Turns > A.Turns;
            if (Show == Name) for (size_t I = 0; I < Was.size(); ++I) printf("   %3zu 改前 %.2f 改后 %.2f 日志 %.2f\n", I, Was[I], Is[I], I < Rows.size() && Rows[I].Boom >= 0 ? Rows[I].Want - Rows[I].Boom : -1.f);
        }
        else
        {
            float Dt, Sec, V0; int N; if (fscanf(In, "%f %f %f %d", &Dt, &Sec, &V0, &N) != 4) return 2;
            std::vector<FHit> Hits(N); for (FHit& H : Hits) { int Nose; if (fscanf(In, "%f %f %d %f", &H.At, &H.Kmh, &Nose, &H.After) != 4) return 2; H.bNose = Nose != 0; }
            if (!Blown++) puts("\n撞击（输入＝日志里的真实撞击时刻和车速）| 改前 最大一帧cm 靠近m 停稳s 来回 | 改后 最大一帧cm 靠近m 停稳s 来回");
            FSeen S[2]; float Still[2];
            for (int I = 0; I < 2; ++I)
            {
                const std::vector<float> Far = Blows(Hits, V0, Sec, Dt, I != 0); std::vector<float> Off; const float End = Far.back();
                for (float F : Far) Off.push_back(-F); S[I] = Look(Off, Dt); S[I].Deep = Far.front() - *std::min_element(Far.begin(), Far.end());
                int Last = 0; for (int K = 0; K < int(Far.size()); ++K) if (std::fabs(Far[K] - End) > .12f) Last = K; Still[I] = Last * Dt - .2f;
                if (Show == Name) for (size_t K = 0; K < Far.size(); ++K) printf("   %s %3zu %.2f\n", I ? "改后" : "改前", K, Far[K]);
            }
            printf("%-38s | %6.1f %5.2f %5.2f %2d | %6.1f %5.2f %5.2f %2d\n", Name, S[0].Most * 100, S[0].Deep, Still[0], S[0].Turns, S[1].Most * 100, S[1].Deep, Still[1], S[1].Turns);
            Bad += S[1].Most > S[0].Most + .005f || S[1].Turns > S[0].Turns;
        }
    }
    puts("\n墙真的会到（合成：几秒前看见、压短多少、停多久）| 改前 最大一帧cm 到墙时硬拉cm 恢复s | 改后 最大一帧cm 到墙时硬拉cm 恢复s");
    for (float Depth : {1.5f, 2.5f, 3.5f, 4.5f}) for (float Ahead : {.8f, .5f, .3f, .15f, 0.f})
    {
        float M[2], P[2], B[2]; for (int I = 0; I < 2; ++I) Wall(Depth, Ahead, .8f, 1.f / 30.f, I != 0, M[I], P[I], B[I]);
        printf("压短%.1fm 提前%.2fs | %6.1f %6.1f %5.2f | %6.1f %6.1f %5.2f\n", Depth, Ahead, M[0] * 100, P[0] * 100, B[0], M[1] * 100, P[1] * 100, B[1]);
    }
    puts("\n一排东西（合成：压短多少、隔几秒一个）| 改前 最大一帧cm 来回 | 改后 最大一帧cm 来回");
    for (float Depth : {1.5f, 2.5f}) for (float Gap : {.6f, .9f, 1.2f})
    {
        const FSeen A = Row(Depth, Gap, .2f, 6, 1.f / 30.f, false), B = Row(Depth, Gap, .2f, 6, 1.f / 30.f, true);
        printf("压短%.1fm 隔%.1fs 六个 | %6.1f %2d | %6.1f %2d\n", Depth, Gap, A.Most * 100, A.Turns, B.Most * 100, B.Turns);
    }
    printf("\n共 %d 段遮挡、%d 段撞击；改后比改前差的 %d 段\n", Boomed, Blown, Bad);
    return Bad ? 1 : 0;
}
