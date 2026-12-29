#include "PalmChase.h"

FVector2D FPalmChase::Turned(const FVector2D& Way, double By)
{
    const double C = FMath::Cos(By), S = FMath::Sin(By);
    return FVector2D(Way.X * C - Way.Y * S, Way.X * S + Way.Y * C);
}

double FPalmChase::Between(const FVector2D& From, const FVector2D& To) { return FMath::RadiansToDegrees(FMath::Atan2(From ^ To, From | To)); }

void FPalmChase::Reaches(const FVector2D& Half, const FVector2D& Way, const FVector2D& Along, double& Long, double& Wide)
{
    const double C = FMath::Min(1., FMath::Abs(Way | Along)), S = FMath::Sqrt(1. - C * C);
    Long = Half.X * C + Half.Y * S;
    Wide = Half.X * S + Half.Y * C;
}

const TCHAR* FPalmChase::Say(EPart Part)
{
    switch (Part)
    {
    case EPart::Tail: return TEXT("tail");
    case EPart::Flank: return TEXT("flank");
    case EPart::Front: return TEXT("front");
    case EPart::Cut: return TEXT("cut");
    case EPart::Block: return TEXT("block");
    case EPart::Hold: return TEXT("hold");
    case EPart::Seek: return TEXT("seek");
    default: return TEXT("none");
    }
}

// ---------------------------------------------------------------- the streets

void FPalmChase::FStreets::Where(int32 Lane, const FVector2D& At, double& Along, double& Aside) const
{
    const FLane& L = Lanes[Lane];
    const FVector2D To = At - L.A;
    Along = To | L.Way;
    Aside = L.Way ^ To;
}

int32 FPalmChase::FStreets::Nearest(const FVector2D& At, const FVector2D* Goes, double Wide, double Past, double& Along, double& Aside) const
{
    int32 Best = -1;
    double Least = Wide;
    for (int32 I = 0; I < Lanes.Num(); ++I)
    {
        double On = 0., Off = 0.;
        Where(I, At, On, Off);
        const FLane& L = Lanes[I];
        if (On < -Past || On > L.Long + Past || (Goes && (*Goes | L.Way) < .5)) continue;
        const double Beyond = On < 0. ? -On : FMath::Max(0., On - L.Long), Away = FMath::Abs(Off) + Beyond * .25;
        if (Away >= Least) continue;
        Least = Away;
        Best = I;
        Along = On;
        Aside = Off;
    }
    return Best;
}

double FPalmChase::FStreets::Route(int32 From, const FVector2D& At, int32 To, double AlongTo, bool bAbout, TArray<int32>& Out) const
{
    Out.Reset();
    const int32 N = Lanes.Num();
    if (From < 0 || To < 0 || From >= N || To >= N) return -1.;
    double Along = 0., Aside = 0.;
    Where(From, At, Along, Aside);
    if (From == To && AlongTo >= Along - 300.) { Out.Add(From); return FMath::Max(0., AlongTo - Along); }

    constexpr double Crossing = 2800., Turning = 3500.;        // what a crossing and a turn in the road cost, in centimetres of driving
    TArray<double, TInlineAllocator<64>> Far;                   // to the end of each lane
    TArray<int32, TInlineAllocator<64>> Via;                    // -1: it begins there
    TArray<uint8, TInlineAllocator<64>> Done;
    Far.Init(Never, N);
    Via.Init(-1, N);
    Done.Init(0, N);
    double Best = Never;
    int32 Last = -1;                    // the lane before the one he is on; -2: the lane beside is that one
    Far[From] = FMath::Max(0., Lanes[From].Long - Along);
    if (const int32 Back = Lanes[From].Back; bAbout && Back >= 0)
    {
        double On = 0., Off = 0.;
        Where(Back, At, On, Off);
        Far[Back] = Turning + FMath::Max(0., Lanes[Back].Long - On);
        if (Back == To && AlongTo >= On) { Best = Turning + AlongTo - On; Last = -2; }
    }
    for (int32 Round = 0; Round < N; ++Round)
    {
        int32 I = -1;
        for (int32 K = 0; K < N; ++K) if (!Done[K] && Far[K] < Never && (I < 0 || Far[K] < Far[I])) I = K;
        if (I < 0 || Far[I] >= Best) break;
        Done[I] = 1;
        for (const int32 K : Lanes[I].Next)
        {
            if (K < 0) continue;
            if (K == To && Far[I] + Crossing + FMath::Max(0., AlongTo) < Best) { Best = Far[I] + Crossing + FMath::Max(0., AlongTo); Last = I; }
            const double Then = Far[I] + Crossing + Lanes[K].Long;
            if (!Lanes[K].bLeaves && Then < Far[K]) { Far[K] = Then; Via[K] = I; }
        }
    }
    if (Best >= Never) return -1.;
    Out.Add(To);
    for (int32 I = Last, Guard = 0; I >= 0 && Guard < N; I = Via[I], ++Guard) Out.Insert(I, 0);
    return Best;
}

int32 FPalmChase::FStreets::GoesOn(int32 Lane, const FVector2D& Goes) const
{
    int32 Best = -1;
    double Most = -.4;
    if (Lane < 0) return -1;
    for (const int32 I : Lanes[Lane].Next)
    {
        if (I < 0) continue;
        const double Like = (Lanes[I].Way | Goes) - (Lanes[I].bLeaves ? .05 : 0.);
        if (Like > Most) { Most = Like; Best = I; }
    }
    return Best;
}

bool FPalmChase::FStreets::GoesStraight(int32 Lane) const
{
    for (const int32 I : Lanes[Lane].Next) if (I >= 0 && (Lanes[I].Way | Lanes[Lane].Way) > .8) return true;
    return false;
}

// ---------------------------------------------------------------- a way to drive

void FPalmChase::FLine::Add(const FVector2D& At, double Left, double Right, double Bend)
{
    FPoint New;
    New.At = At;
    New.Left = Left;
    New.Right = Right;
    New.Bend = Bend;
    if (P.Num() > 0)
    {
        const double Step = FVector2D::Distance(P.Last().At, At);
        if (Step < 1.) { if (Bend != 0.) P.Last().Bend = Bend; return; }
        New.S = P.Last().S + Step;
    }
    P.Add(New);
}

void FPalmChase::FLine::Straight(const FVector2D& From, const FVector2D& Way, double Long, double Left, double Right)
{
    P.Reset();
    Add(From, Left, Right, 0.);
    Add(From + Way * FMath::Max(Long, 10.), Left, Right, 0.);
}

void FPalmChase::FLine::Lay(const FStreets& Map, const TArray<int32>& Lanes, double From, double To)
{
    P.Reset();
    double Start = From;
    for (int32 I = 0; I < Lanes.Num(); ++I)
    {
        const FLane& L = Map.Lanes[Lanes[I]];
        const FLane* const N = I + 1 < Lanes.Num() ? &Map.Lanes[Lanes[I + 1]] : nullptr;
        double End = N ? L.Long : To, Then = 0., Radius = 0., Turn = 0.;
        if (N)
        {
            Turn = FMath::Atan2(L.Way ^ N->Way, L.Way | N->Way);
            if (FMath::Abs(Turn) > .25 && FMath::Abs(Turn) < 2.8)
            {
                // Where the middles of the two cross, and a piece of a circle that cuts that corner; a little wider than the lanes' ends ask for, as one drives it in a hurry.
                const FVector2D Over = N->A - L.A;
                const double X = (Over ^ N->Way) / (L.Way ^ N->Way), Y = (L.A + L.Way * X - N->A) | N->Way;
                const double Leg = FMath::Clamp(FMath::Min(X - L.Long, -Y) * 1.2, 500., 2400.);
                Radius = Leg / FMath::Tan(FMath::Abs(Turn) * .5);
                End = X - Leg;
                Then = Y + Leg;
            }
        }
        if (End > Start)
        {
            Add(L.A + L.Way * Start, L.Left, L.Right, 0.);
            Add(L.A + L.Way * End, L.Left, L.Right, 0.);
        }
        if (Radius > 0.)
        {
            const double Sign = FMath::Sign(Turn), In = 135., Out = 300.;
            const FVector2D Middle = L.A + L.Way * End + RightOf(L.Way) * (Sign * Radius);
            const int32 Steps = FMath::Clamp(FMath::CeilToInt32(FMath::Abs(Turn) / .2), 3, 14);
            for (int32 K = 0; K <= Steps; ++K)
                Add(Middle - RightOf(Turned(L.Way, Turn * K / Steps)) * (Sign * Radius), Sign > 0. ? Out : In, Sign > 0. ? In : Out, Sign * Radius);
        }
        Start = Then;
    }
}

int32 FPalmChase::FLine::Before(double S) const
{
    int32 Low = 0, High = P.Num() - 2;
    while (Low < High)
    {
        const int32 Mid = (Low + High + 1) / 2;
        if (P[Mid].S <= S) Low = Mid; else High = Mid - 1;
    }
    return FMath::Max(Low, 0);
}

void FPalmChase::FLine::At(double S, FVector2D& Where, FVector2D& Way) const
{
    if (P.Num() < 2) { Where = P.Num() > 0 ? P[0].At : FVector2D::ZeroVector; Way = FVector2D(1., 0.); return; }
    const int32 I = Before(S);
    Way = (P[I + 1].At - P[I].At) / (P[I + 1].S - P[I].S);
    Where = P[I].At + Way * (S - P[I].S);
}

void FPalmChase::FLine::Room(double S, double& Left, double& Right) const
{
    Left = Right = 120.;
    if (P.Num() < 2) return;
    const int32 I = Before(S);
    const double T = FMath::Clamp((S - P[I].S) / (P[I + 1].S - P[I].S), 0., 1.);
    // From a wide lane into a bend it narrows over the last stretch only.
    const double Ends = FMath::Max(0., 1. - (1. - T) * (P[I + 1].S - P[I].S) / 900.), Begins = FMath::Max(0., 1. - T * (P[I + 1].S - P[I].S) / 900.);
    const FPoint& A = P[I];
    const FPoint& B = P[I + 1];
    const double MidL = FMath::Max(A.Left, B.Left), MidR = FMath::Max(A.Right, B.Right);
    Left = FMath::Min(FMath::Lerp(MidL, A.Left, Begins), FMath::Lerp(MidL, B.Left, Ends));
    Right = FMath::Min(FMath::Lerp(MidR, A.Right, Begins), FMath::Lerp(MidR, B.Right, Ends));
}

bool FPalmChase::FLine::Find(const FVector2D& Where, double From, double To, double& S, double& Aside) const
{
    if (P.Num() < 2) return false;
    const int32 First = Before(From), Last = Before(To);
    double Least = UE_BIG_NUMBER;
    for (int32 I = First; I <= Last; ++I)
    {
        const double Long = P[I + 1].S - P[I].S;
        const FVector2D Way = (P[I + 1].At - P[I].At) / Long, Off = Where - P[I].At;
        // Beyond either end of the whole line it goes straight on.
        double On = Off | Way;
        if (I > 0 || On > 0.) On = FMath::Max(On, 0.);
        if (I + 2 < P.Num() || On < Long) On = FMath::Min(On, Long);
        const double Away = (Off - Way * On).SizeSquared();
        if (Away >= Least) continue;
        Least = Away;
        S = P[I].S + On;
        Aside = Way ^ Off;
    }
    return true;
}

// ---------------------------------------------------------------- where everybody is

void FPalmChase::See(double Now)
{
    const double Dt = SeenAt < 0. || Now < SeenAt ? 0. : FMath::Min(Now - SeenAt, .5);
    SeenAt = Now;
    const double Fast = Him.Goes.Size();
    HisQuick += (FMath::Max(Fast, 700.) - HisQuick) * (1. - FMath::Exp(-Dt / 1.6));
    if (Dt > 0.) HisGains += (FMath::Clamp((Fast - HisLast) / Dt, -900., 900.) - HisGains) * (1. - FMath::Exp(-Dt / .8));
    HisLast = Fast;
    if (HisLine.P.Num() < 2) { HisPace = 0.; return; }
    double S = HisS, Aside = 0.;
    HisLine.Find(Him.At, HisS - 900., HisS + 1500., S, Aside);
    HisS = S;
    HisAside = Aside;
    FVector2D Where, Way;
    HisLine.At(S, Where, Way);
    HisPace = FMath::Max(0., Him.Goes | Way);
    if (Now - Was[WasAt].At > .05 || Now < Was[WasAt].At)
    {
        WasAt = (WasAt + 1) % int32(UE_ARRAY_COUNT(Was));
        Was[WasAt].At = Now;
        Was[WasAt].Aside = Aside;
    }
}

double FPalmChase::TimeFor(double Far) const
{
    const double From = FMath::Max(Quick(), 700.), Gains = FMath::Clamp(HisGains, 0., 500.), Most = FMath::Max(From, 2100.);
    if (Gains < 80. || Him.Goes.Size() < 250.) return Far / From;
    const double Start = FMath::Max(Him.Goes.Size(), 500.), Takes = (Most - Start) / Gains, Way = (Start + Most) * .5 * Takes;
    return Far > Way ? Takes + (Far - Way) / Most : (FMath::Sqrt(Start * Start + 2. * Gains * Far) - Start) / Gains;
}

double FPalmChase::AsideAgo(double Now, double Ago) const
{
    const int32 Many = int32(UE_ARRAY_COUNT(Was));
    for (int32 K = 0; K < Many; ++K)
    {
        const FWas& W = Was[(WasAt - K + Many) % Many];
        if (W.At <= Now - Ago && W.At > Now - Ago - 1.) return W.Aside;
        if (W.At > Now || W.At < Now - 5.) break;
    }
    return HisAside;
}

void FPalmChase::FindHim(double Now)
{
    const double Fast = Him.Goes.Size();
    const FVector2D Heads = Fast > 250. ? Him.Goes / Fast : Him.Way;
    double Along = 0., Aside = 0.;
    const int32 Old = HisLane;
    bool bKeep = false, bCrosses = false;
    if (Old >= 0)
    {
        Streets.Where(Old, Him.At, Along, Aside);
        const FLane& L = Streets.Lanes[Old];
        bKeep = Along > -900. && Along < L.Long + 200. && FMath::Abs(Aside) < 1300. && (Heads | L.Way) > .2;
        bCrosses = Along >= L.Long - 100. && Along < L.Long + 5500. && FMath::Abs(Aside) < 4500.;
    }
    if (!bKeep)
    {
        double On = 0., Off = 0.;
        int32 New = Streets.Nearest(Him.At, &Heads, 1300., 350., On, Off);
        if (New < 0 && !bCrosses) New = Streets.Nearest(Him.At, &Heads, 3000., 2500., On, Off);
        if (New < 0 && !bCrosses) New = Streets.Nearest(Him.At, nullptr, 6000., 2500., On, Off);
        if (New >= 0 && New != Old)
        {
            bool bAfter = false;
            if (Old >= 0) for (const int32 I : Streets.Lanes[Old].Next) bAfter |= I == New;
            if (bAfter) { Came.Add(Old); if (Came.Num() > 3) Came.RemoveAt(0); }
            else Came.Reset();
            HisLane = New;
            Along = On;
            Aside = Off;
        }
        else if (New < 0 && !bCrosses) { HisLane = -1; Came.Reset(); }
    }
    Onward.Reset();
    HisCross = -1;
    if (HisLane < 0) { HisLine.P.Reset(); HisSoon = Never; return; }
    HisAlong = Along;
    const FLane& L = Streets.Lanes[HisLane];
    HisCross = L.To;
    HisFar = FMath::Max(0., L.Long - Along + (HisCross >= 0 ? Streets.Crosses[HisCross].Reach : 0.));
    HisSoon = Him.Goes.Size() > 300. ? TimeFor(HisFar) : Never;

    // Straight on, unless he is turning already.
    const FVector2D Then = Along > L.Long - 700. ? Turned(Heads, FMath::Clamp(Him.Turns * .5, -.8, .8)) : L.Way;
    FVector2D Heading = Then;
    for (int32 I = HisLane, K = 0; K < 2; ++K)
    {
        I = Streets.GoesOn(I, Heading);
        if (I < 0 || I == HisLane || Came.Contains(I)) break;
        Onward.Add(I);
        Heading = Streets.Lanes[I].Way;
    }
    TArray<int32> All = Came;
    All.Add(HisLane);
    All.Append(Onward);
    HisLine.Lay(Streets, All, 0., Streets.Lanes[All.Last()].Long);
    double S = 0., Off = 0.;
    if (HisLine.Find(Him.At, -Never, Never, S, Off)) { HisS = S; HisAside = Off; }
}

void FPalmChase::FindUnit(FUnit& U) const
{
    const double Fast = U.Goes.Size();
    double Along = 0., Aside = 0.;
    U.Lane = Streets.Nearest(U.At, &U.Way, 1300., 1700., Along, Aside);
    if (U.Lane < 0) U.Lane = Streets.Nearest(U.At, nullptr, 4000., 2600., Along, Aside);
    U.Along = Along;
    U.bOn = false;
    U.Gap = Never;
    const bool bOwn = U.Part == EPart::Cut || U.Part == EPart::Block || U.Part == EPart::Hold || U.Part == EPart::Seek;
    if (HisLane >= 0)
    {
        double S = 0., D = 0.;
        FVector2D Where, Way;
        if (HisLine.Find(U.At, -Never, Never, S, D))
        {
            HisLine.At(S, Where, Way);
            const double Like = Fast > 400. ? FMath::Min(U.Way | Way, (U.Goes / Fast) | Way) : U.Way | Way;
            const bool bNear = FMath::Abs(D) < (bOwn ? 420. : 1100.) && Like > (bOwn ? .8 : .3);
            if (bNear && S > -300. && S < HisLine.Long() + 300.)
            {
                U.bOn = true;
                if (!bOwn) { U.S = S; U.D = D; }
                U.Gap = HisS - S - Him.Half.X - U.Half.X;
            }
            // It comes towards him: once it has turned about it is before him, and not a whole way round behind.
            else if (!bOwn && S > HisS + 1500. && FMath::Abs(D) < 1300.) U.Gap = HisS - S - Him.Half.X - U.Half.X;
        }
        if (U.Gap == Never)
        {
            TArray<int32> Way2;
            const double Far = Streets.Route(U.Lane, U.At, HisLane, HisAlong, true, Way2);
            if (Far >= 0.) U.Gap = FMath::Max(Far, FVector2D::Distance(U.At, Him.At)) - Him.Half.X - U.Half.X;
        }
    }
    U.bFar = !U.AtCrossing() && (U.Gap > 13000. || U.Gap < (HisPace < 500. ? -15000. : -11500.));
    if (Him.bLost && Him.bSpread) U.bFar = FVector2D::DistSquared(U.At, Him.At) > FMath::Square(32000.);        // it is meant to look elsewhere
}

// ---------------------------------------------------------------- who does what

void FPalmChase::Give(FUnit& U, EPart Part, double Now)
{
    if (U.Part == Part) return;
    const bool Joins = (U.Part == EPart::Block || U.Part == EPart::Cut || U.Part == EPart::Hold || U.Part == EPart::Seek)
        && (Part == EPart::Tail || Part == EPart::Flank || Part == EPart::Front);
    U.Part = Part;
    if (Joins)
    {
        // The first steering step after merging must use metres along his
        // route. The previous S belongs to the side street or search route.
        U.LookAt = 0.;
        U.Held = 0.;
        FindUnit(U);
        if (U.bOn) U.Held = U.D;
    }
    U.Since = Now;
    U.Due = -1.;
    U.Stop = -1.;
    U.bThere = false;
    U.Push = FUnit::Comes;
    U.PushAt = Now;
    U.PushNext = FMath::Max(U.PushNext, Now + 1.);
    if (Part != EPart::Cut && Part != EPart::Block) U.Cross = U.Out = -1;
    U.bLets = false;
}

double FPalmChase::SideRoom(double Side) const
{
    double Left = 0., Right = 0.;
    HisLine.Room(HisS, Left, Right);
    return Side < 0. ? Left + HisAside - Him.Half.Y : Right - HisAside - Him.Half.Y;
}

void FPalmChase::Think(double Now)
{
    FindHim(Now);
    for (FUnit& U : Units) if (U.bHere) FindUnit(U);
    ShareOut(Now);
    for (FUnit& U : Units) if (U.bHere) LayWay(U, Now);
}

void FPalmChase::PlanBlock(double Now)
{
    // Those who were put across his road by hand go again once he is by.
    for (FUnit& U : Units)
    {
        double S = 0., Off = 0.;
        if (!U.bHere || U.Part != EPart::Block || U.Cross >= 0 || U.bLets || !(Now - U.Since > 45. || (HisLine.Find(U.At, -Never, Never, S, Off) && HisS > S + 700.))) continue;
        U.bLets = true;
        U.PushAt = Now;
        if (!News.Contains(ENews::Through)) News.Add(ENews::Through);
    }
    const auto Leads = [this](int32 Lane) { return Streets.Lanes[Lane].To == BlockCross; };
    if (BlockCross >= 0)
    {
        int32 Many = 0;
        for (const FUnit& U : Units) Many += U.bHere && U.Part == EPart::Block && U.Cross == BlockCross;
        // Update the arrival time on a turn or after an abrupt change of
        // speed. The first junction is not necessarily the selected one.
        double Travel = HisFar;
        if (HisCross != BlockCross)
            for (const int32 Next : Onward)
            {
                const FLane& Step = Streets.Lanes[Next];
                Travel += Step.Long + (Step.To >= 0 ? Streets.Crosses[Step.To].Reach*2. : 0.);
                if (Step.To == BlockCross) break;
            }
        BlockDue = Now + TimeFor(Travel);
        const bool bBy = Came.Num() > 0 && Leads(Came.Last()) && HisAlong > -300., bComes = HisCross == BlockCross || Onward.ContainsByPredicate(Leads);
        if (bBy || !bComes || Now - BlockAt > 30. || (Now - BlockAt > 4. && Many == 0))
        {
            if (bBy && Many > 0) News.Add(ENews::Through);
            for (FUnit& U : Units)
                if (U.Part == EPart::Block && U.Cross == BlockCross)
                {
                    if (!U.bHere) Give(U, EPart::None, Now);
                    else { U.bLets = true; U.PushAt = Now; }
                }
            if (Many == 0) BlockAt = Now - 22.;         // nobody could get there: again soon
            BlockCross = -1;
        }
        return;
    }
    if (Him.Level < 3 || HisQuick < 900. || Him.Goes.Size() < 700. || Now - BlockAt < (Him.Level >= 5 ? 24. : 34.) || HisLane < 0) return;
    int32 Free = 0;
    for (const FUnit& U : Units) Free += !U.bHeavy && U.Available(Now);
    if (Free < 2) return;
    // At the next crossing, or the one after it: he must not be there before them, and not so late that they stand about. And only where his road goes on.
    double Soon = HisSoon, Far = HisFar;
    for (int32 K = 0; K <= Onward.Num(); ++K)
    {
        const FLane& His = Streets.Lanes[K == 0 ? HisLane : Onward[K - 1]];
        if (K > 0) { Far += His.Long + (His.To >= 0 ? Streets.Crosses[His.To].Reach * 2. : 0.); Soon = TimeFor(Far); }
        if (His.To < 0 || Soon < 6.5 || Soon > 13. || !Streets.GoesStraight(K == 0 ? HisLane : Onward[K - 1])) continue;
        for (const FLane& L : Streets.Lanes)
        {
            if (L.To != His.To || FMath::Abs(L.Way ^ His.Way) < .8 || L.Long < 6000.) continue;
            BlockCross = His.To;
            BlockAt = Now;
            BlockDue = Now + Soon;
            // Aim the opening down the lane. A passing swerve in the
            // previous street must not put it on a pavement further on.
            const double Margin = Opens()+25.;
            BlockAside = FMath::Clamp(K == 0 ? HisAside*.50 : 0.,
                FMath::Min(0., Margin-His.Left), FMath::Max(0., His.Right-Margin));
            return;
        }
    }
}

void FPalmChase::ShareOut(double Now)
{
    if (!Him.bDrives || Him.bLost || HisLane < 0)
    {
        if (Him.bLost && Him.bSpread)
        {
            // The nearest one has the place where he was seen last. Who has a street to look into keeps it.
            TArray<FUnit*, TInlineAllocator<8>> New;
            for (FUnit& U : Units) if (U.bHere && U.Part != EPart::Seek) New.Add(&U);
            New.Sort([](const FUnit& A, const FUnit& B) { return FMath::Abs(A.Gap) < FMath::Abs(B.Gap); });
            for (FUnit* const U : New)
            {
                int32 Rank = 0;
                for (bool bUsed = true; bUsed; Rank += bUsed)
                {
                    bUsed = false;
                    for (const FUnit& W : Units) bUsed |= &W != U && W.bHere && W.Part == EPart::Seek && W.Rank == Rank;
                }
                U->Rank = Rank;
                Give(*U, EPart::Seek, Now);
            }
        }
        for (FUnit& U : Units) if (U.bHere) Give(U, Him.bLost ? EPart::Seek : EPart::Hold, Now);
        BlockCross = -1;
        return;
    }
    PlanBlock(Now);

    TArray<FUnit*, TInlineAllocator<8>> Free;
    for (FUnit& U : Units)
    {
        if (!U.bHere) continue;
        if (U.Part == EPart::Block)
        {
            // It stands until those have gone by who are right behind him.
            if (!U.bLets) continue;
            if (OneComes(U) && Now - U.PushAt < 6.) continue;
        }
        else if (U.Part == EPart::Cut)
        {
            // Until it is on his road, or he does not come there any more.
            const bool bThere = U.bOn, bGone = U.Cross != HisCross && !(U.bLets && Came.Num() > 0 && Streets.Lanes[Came.Last()].To == U.Cross);
            if (!bThere && !bGone && Now - U.Since < 14.) continue;
        }
        Free.Add(&U);
    }
    // Whoever has something to do goes on with it, unless somebody else is much nearer.
    const auto Worth = [](const FUnit& U) { return FMath::Abs(U.Gap + 300.) - (U.Part == EPart::Flank ? 1100. : 0.) + (U.Gap < -900. ? 3000. : 0.); };
    Free.Sort([&Worth](const FUnit& A, const FUnit& B) { return Worth(A) < Worth(B); });

    const bool bStands = HisPace < 220.;
    int32 Fronts = 0, Flanks = 0, Tails = 0;
    double Taken = 0.;
    // Before him: the one that is least far ahead, and whoever has it keeps it. One that he is about to pass at the edge of the road is none.
    FUnit* Front = nullptr;
    const auto Leads = [this](const FUnit& U) { return U.Gap + (U.Part == EPart::Front ? 2500. : 0.) - (FMath::Abs(U.D - HisAside) > 320. ? 3000. : 0.); };
    for (FUnit* const U : Free)
        if (U->bOn && U->Gap < -(2. * U->Half.X + 2. * Him.Half.X) - (U->Part == EPart::Front ? -150. : 60.) && U->Gap > -14000. && (!Front || Leads(*U) > Leads(*Front))) Front = U;
    if (Front && !Front->bHeavy) { Give(*Front, EPart::Front, Now); ++Fronts; }
    const int32 Most = Him.Level < 4 ? 1 : 2;
    for (FUnit* const U : Free)
    {
        if (U->Part == EPart::Front && U == Front && Fronts > 0) continue;
        const double Needs = 2. * U->Half.Y + 105.;
        bool bFlank = Flanks < Most && !U->bHeavy && U->bOn && U->Gap < 5500. && U->Gap > -2500. && !(bStands && Him.Level < 3 && Flanks > 0);
        if (bFlank)
        {
            const bool bLeft = SideRoom(-1.) > Needs && Taken != -1., bRight = SideRoom(1.) > Needs && Taken != 1.;
            if (!bLeft && !bRight) bFlank = false;
            else
            {
                const double Want = U->Part == EPart::Flank ? U->Side : SideRoom(1.) > SideRoom(-1.) + 60. ? 1. : -1.;
                U->Side = Want < 0. ? (bLeft ? -1. : 1.) : (bRight ? 1. : -1.);
                Taken = U->Side;
                ++Flanks;
            }
        }
        if (bFlank) Give(*U, EPart::Flank, Now);
        else
        {
            Give(*U, EPart::Tail, Now);
            U->Rank = Tails++;
            U->bFar |= Fronts + Flanks + Tails > Heels(Him.Level) && U->Gap > 3500. && !U->bHeavy;
        }
    }

    // He stands, and there is somebody on three sides of him.
    int32 AtHim = 0;
    for (const FUnit& U : Units) AtHim += U.bHere && U.Goes.Size() < 250. && FVector2D::Distance(U.At, Him.At) < 1300.;
    if (HisPace < 150. && AtHim >= 3)
    {
        if (BoxedAt < 0.) BoxedAt = Now;
        if (Now - BoxedAt > 1.5 && Now - BoxedSaid > 25.) { BoxedSaid = Now; News.Add(ENews::Boxed); }
    }
    else BoxedAt = -1.;
}

void FPalmChase::LayWay(FUnit& U, double Now)
{
    double Off = 0.;
    const auto Finds = [&U, &Off] { double S = 0.; if (U.Line.Find(U.At, -Never, Never, S, Off)) { U.S = S; U.D = Off; } };
    if (U.Part == EPart::Tail || U.Part == EPart::Flank || U.Part == EPart::Front)
    {
        if (U.bOn) return;
        TArray<int32> Way;
        if (U.Lane < 0 || HisLane < 0 || Streets.Route(U.Lane, U.At, HisLane, HisAlong, true, Way) < 0.) { U.Line.P.Reset(); return; }
        double On = 0.;
        Streets.Where(Way[0], U.At, On, Off);
        U.Line.Lay(Streets, Way, On - 400., FMath::Min(HisAlong + 3000., Streets.Lanes[HisLane].Long + 400.));
        Finds();
        return;
    }
    if (U.Part == EPart::Cut || U.Part == EPart::Block)
    {
        if (U.Line.P.Num() < 2) return;
        Finds();
        return;
    }
    // With no line there is no way left to the place: he was lost in the middle of a crossing, and that is where it stands itself.
    if (U.Part == EPart::Seek && !U.bLets && U.Stop >= 0. && (U.Line.P.Num() >= 2 ? U.S > U.Stop - 400. : Him.bSpread) && Now - U.Since > 2.) U.bLets = true;
    if (U.bLets)
    {
        // It has been where he was seen last. From there round the blocks, slowly, and always where nobody has looked for the longest time.
        Finds();
        if (U.Lane < 0 || (U.Line.P.Num() >= 2 && U.Stop < 0. && U.Line.Long() - U.S > 3000.)) return;
        if (Looked.Num() != Streets.Lanes.Num()) Looked.Init(-1.e6, Streets.Lanes.Num());
        TArray<int32> Way;
        Way.Add(U.Lane);
        for (int32 K = 0; K < 2; ++K)
        {
            int32 Best = -1;
            for (const int32 I : Streets.Lanes[Way.Last()].Next) if (I >= 0 && !Streets.Lanes[I].bLeaves && !Way.Contains(I) && (Best < 0 || Looked[I] < Looked[Best])) Best = I;
            if (Best < 0) break;
            Looked[Best] = Now;
            Way.Add(Best);
        }
        Looked[U.Lane] = Now;
        double On = 0.;
        Streets.Where(U.Lane, U.At, On, Off);
        U.Line.Lay(Streets, Way, On - 400., Streets.Lanes[Way.Last()].Long);
        U.Stop = -1.;
        Finds();
        return;
    }
    // On foot, or lost: to the place by the road, and there it stops; two of them come from either side.
    if (U.Stop >= 0. && U.Line.P.Num() >= 2 && Now - U.Since > 1. && FMath::Abs(U.S - U.Stop) < 300. && FVector2D::DistSquared(U.Aims, Him.At) < FMath::Square(3000.)) { Finds(); return; }
    double On = 0.;
    int32 Lane = Streets.Nearest(Him.At, nullptr, 9000., 2600., On, Off);
    if (Lane < 0 || U.Lane < 0) { U.Line.P.Reset(); return; }
    TArray<int32> Way, Other;
    if (U.Part == EPart::Seek && Him.bSpread && U.Rank > 0 && HisLane >= 0)
    {
        // Where he can have gone from there: straight on first, then what goes off to the sides, and back the way he came.
        TArray<int32> Out;
        const FLane& His = Streets.Lanes[HisLane];
        for (const int32 I : His.Next) if (I >= 0 && !Streets.Lanes[I].bLeaves) Out.Add(I);
        Out.Sort([this, &His](const int32& A, const int32& B) { return (Streets.Lanes[A].Way | His.Way) > (Streets.Lanes[B].Way | His.Way); });
        if (His.Back >= 0) Out.Insert(His.Back, FMath::Min(2, Out.Num()));
        if (U.Rank <= Out.Num())
        {
            const int32 To = Out[U.Rank - 1];
            double At = FMath::Min(Streets.Lanes[To].Long * .5, 6000.);
            if (To == His.Back) { double Side = 0.; Streets.Where(To, Him.At, At, Side); At = FMath::Min(At + 6000., Streets.Lanes[To].Long * .9); }
            if (Streets.Route(U.Lane, U.At, To, At, To == His.Back, Way) >= 0. || Streets.Route(U.Lane, U.At, To, At, true, Way) >= 0.)
            {
                double Start = 0.;
                Streets.Where(Way[0], U.At, Start, Off);
                U.Out = To;
                U.Aims = Him.At;
                U.Line.Lay(Streets, Way, Start - 400., At + 200.);
                U.Stop = FMath::Max(0., U.Line.Long() - 200.);
                Finds();
                return;
            }
        }
    }
    double Far = Streets.Route(U.Lane, U.At, Lane, On, true, Way);
    if (const int32 Back = Streets.Lanes[Lane].Back; Back >= 0)
    {
        double On2 = 0.;
        Streets.Where(Back, Him.At, On2, Off);
        const double Far2 = Streets.Route(U.Lane, U.At, Back, On2, true, Other);
        // The other side of the street, if one of them has this one already and it is not a drive round the block to get there.
        bool bTaken = false;
        for (const FUnit& W : Units) bTaken |= &W != &U && W.bHere && W.Part == U.Part && W.Out == Lane && W.Gap < U.Gap;
        if (Far2 >= 0. && (Far < 0. || (bTaken && Far2 < Far + 4500.) || (Far2 < Far - 500. && U.Out != Lane))) { Far = Far2; Way = Other; Lane = Back; On = On2; }
    }
    if (Far < 0.) { U.Line.P.Reset(); return; }
    U.Out = Lane;
    U.Aims = Him.At;
    int32 Ahead = 0;
    for (const FUnit& W : Units) Ahead += &W != &U && W.bHere && W.Part == U.Part && W.Out == Lane && W.Gap < U.Gap;
    double Keep = U.Part == EPart::Seek ? 500. * Ahead : 2600. + 1150. * Ahead, End = On + 200.;
    // He runs the way it drives: past him then, and across the street before him.
    if (const double Pace = Him.Runs.Size(); U.Part == EPart::Hold && Pace > 250. && (Him.Runs | Streets.Lanes[Lane].Way) > Pace * .8 && Streets.Lanes[Lane].Long - On > 4000.)
    {
        Keep = 0.;
        End = FMath::Min(On + 3300. + 1150. * Ahead, Streets.Lanes[Lane].Long - 300.) + 200.;
    }
    double Start = 0.;
    Streets.Where(Way[0], U.At, Start, Off);
    U.Line.Lay(Streets, Way, Start - 400., End);
    U.Stop = FMath::Max(0., U.Line.Long() - 200. - Keep);
    Finds();
}

// ---------------------------------------------------------------- where they come from

void FPalmChase::Places(const FUnit& U, double Now, TArray<FPlace>& Out) const
{
    Out.Reset();
    if (HisLane < 0 || !U.Available(Now)) return;
    const FLane& His = Streets.Lanes[HisLane];
    const double Fast = Him.Goes.Size();
    const bool bDrives = Him.bDrives && !Him.bLost;

    if (bDrives && BlockCross >= 0 && !U.bHeavy && BlockDue-Now > 4.25)
    {
        int32 Many = 0, From = -1;
        for (const FUnit& W : Units) if (&W != &U && W.bHere && W.Part == EPart::Block && W.Cross == BlockCross) { ++Many; From = W.Out; }
        if (Many < 2)
        {
            // Out of a side street, the second one from the other side if there is one there.
            FVector2D Way = His.Way, On = His.A;
            if (BlockCross != HisCross) for (const int32 I : Onward) if (Streets.Lanes[I].To == BlockCross) { Way = Streets.Lanes[I].Way; On = Streets.Lanes[I].A; }
            On += RightOf(Way) * BlockAside;
            for (int32 Pass = 0; Pass < 2; ++Pass)
                for (int32 I = 0; I < Streets.Lanes.Num(); ++I)
                {
                    const FLane& L = Streets.Lanes[I];
                    if (L.To != BlockCross || FMath::Abs(L.Way ^ Way) < .8 || L.Long < 6000.) continue;
                    const bool bOther = From < 0 || (L.Way | Streets.Lanes[From].Way) < 0.;
                    if ((Pass == 0) != bOther) continue;
                    bool bTwoSides = false;
                    for (int32 J = 0; J < Streets.Lanes.Num(); ++J) bTwoSides |= J != I && Streets.Lanes[J].To == BlockCross && (Streets.Lanes[J].Way | L.Way) < -.8 && Streets.Lanes[J].Long > 6000.;
                    const double Meets = ((On - L.A) ^ Way) / (L.Way ^ Way);
                    // The first of two that come from the same side drives across, and the second stops short of the gap.
                    const double Stop = Meets + (bTwoSides || From >= 0 ? -1. : 1.) * (Opens() + U.Half.X);
                    for (const double Back : { 5600., 6500., 7400., 8300., 4800. })
                    {
                        const double Along = L.Long - Back;
                        if (Along < 500.) continue;
                        FPlace One;
                        One.At = L.A + L.Way * Along;
                        One.Way = L.Way;
                        One.Pace = 1300.;
                        One.Part = EPart::Block;
                        One.Lane = I;
                        One.Cross = BlockCross;
                        One.Along = Along;
                        One.Stop = Stop;
                        One.Due = (Stop - Along) / 1250. + 1.;
                        if (One.Due+.38 <= BlockDue-Now) Out.Add(One);
                    }
                }
            if (Out.Num() > 0) return;
        }
    }

    // How many are at him, and how many on their way out of a side street.
    int32 Heeled = 0, Cuts = 0;
    for (const FUnit& W : Units)
        if (&W != &U && W.bHere) { Heeled += !W.bFar && W.Part != EPart::Cut && W.Part != EPart::Block; Cuts += W.Part == EPart::Cut; }

    if (bDrives && Fast > 1100. && !U.bHeavy && HisCross >= 0 && Onward.Num() > 0 && Cuts < (Him.Level >= 4 ? 2 : 1) && HisSoon > 3.2 && HisSoon < 11. && Heeled > 0)
    {
        const double Lead = LeadOf(U), Then = HisSoon - Lead;
        // A delivery van or a line of sight may veto the best point.
        // Keep the next few candidates in order of their arrival error.
        TArray<FPlace, TInlineAllocator<8>> Options;
        for (int32 I = 0; I < Streets.Lanes.Num(); ++I)
        {
            const FLane& L = Streets.Lanes[I];
            if (L.To != HisCross || FMath::Abs(L.Way ^ His.Way) < .8 || L.Long < 5200.) continue;
            bool bThere = false, bUsed = false;
            for (const int32 K : L.Next) bThere |= K == Onward[0];
            for (const FUnit& W : Units) bUsed |= &W != &U && W.bHere && W.Out == I && W.Cross == HisCross;
            if (!bThere || bUsed) continue;
            for (double Back = 4400.; Back < FMath::Min(L.Long - 500., 11500.); Back += 700.)
            {
                const double Takes = (Back + Streets.Crosses[HisCross].Reach) / 1500. + .7;
                if (FMath::Abs(Takes-Then) >= 1.3 || Takes+.39 >= HisSoon) continue;
                FPlace One;
                One.At = L.A + L.Way * (L.Long - Back);
                One.Way = L.Way;
                One.Pace = 1200.;
                One.Part = EPart::Cut;
                One.Lane = I;
                One.Cross = HisCross;
                One.Along = L.Long - Back;
                One.Due = Takes;
                Options.Add(One);
            }
        }
        Options.Sort([Then](const FPlace& A, const FPlace& B)
        {
            return FMath::Abs(A.Due-Then) < FMath::Abs(B.Due-Then);
        });
        for (int32 I=0; I<FMath::Min(6,Options.Num()); ++I) Out.Add(Options[I]);
    }

    // Round one who is on foot there are enough of them soon. The others are kept for when he gets into a car: they come out of the side streets then.
    if (!Him.bDrives && !Him.bLost && Heeled >= Heels(Him.Level) + (U.bHeavy ? 1 : 0)) return;

    // From behind, along the road he came by; and if he hardly moves, from the other side as well.
    const bool bStands = !bDrives || Fast < 500.;
    if (Heeled < Heels(Him.Level) + (U.bHeavy ? 1 : 0) || bStands)
    {
        const auto From = [&](double Back)
        {
            const double S = HisS - Back;
            if (S < 200.) return;
            FPlace One;
            FVector2D Way;
            HisLine.At(S, One.At, Way);
            double Along = 0., Aside = 0.;
            const int32 I = Streets.Nearest(One.At, &Way, 200., 0., Along, Aside);
            if (I < 0 || Along < 400. || Along > Streets.Lanes[I].Long - 400.) return;
            One.Way = Way;
            One.Pace = FMath::Clamp(Fast + 500., 900., 2300.);
            One.Lane = I;
            One.Along = Along;
            One.Due = Back / FMath::Max(400., 2500. - Fast);
            Out.Add(One);
        };
        // Not all of them in a row behind him while he is still getting in: with enough of them there one comes from before him, and the others wait until he
        // drives and it is clear which way. Round one who is on foot they come from either side in turn.
        // If he runs, the first one from before him.
        const bool bRuns = !bDrives && !Him.bLost && Him.Runs.Size() > 250. && !U.bHeavy;
        const bool bOther = bStands && (bDrives ? Heeled >= Heels(Him.Level) && !U.bHeavy : ((Heeled & 1) != 0) != bRuns);
        if (bOther && bRuns && HisCross >= 0 && HisFar > 3500. && HisFar < 17000. && (Him.Runs | His.Way) > 0.)
            for (const double Back : { 4400., 5600., 7000., 8600. })
                for (int32 I = 0; I < Streets.Lanes.Num(); ++I)
                {
                    // Round the corner of the next crossing, or straight over it.
                    const FLane& L = Streets.Lanes[I];
                    if (L.To != HisCross || (L.Way | His.Way) > .5 || L.Long < Back + 500.) continue;
                    FPlace One;
                    One.At = L.A + L.Way * (L.Long - Back);
                    One.Way = L.Way;
                    One.Pace = 1200.;
                    One.Lane = I;
                    One.Along = L.Long - Back;
                    One.Due = (Back + HisFar) / 1700.;
                    Out.Add(One);
                }
        if (bOther && bDrives)
        {
            bool bAhead = Heeled > Heels(Him.Level);
            for (const FUnit& W : Units)
                if (&W != &U && W.bHere) { const FVector2D Off = W.At - Him.At; const double Before = Off | Him.Way; bAhead |= Before > 1500. && Before < 18000. && FMath::Abs(Him.Way ^ Off) < 2000.; }
            if (bAhead) return;
        }
        if (!bOther) for (const double Back : { 7200., 8200., 9300., 10500., 11800., 13000., 6400. }) From(Back);
        if (bStands)
            for (int32 I = 0; I < Streets.Lanes.Num(); ++I)
            {
                // Any lane that comes towards him, from as near as nobody sees it.
                const FLane& L = Streets.Lanes[I];
                double Along = 0., Aside = 0.;
                Streets.Where(I, Him.At, Along, Aside);
                if (L.bLeaves || Along < 5000. || FMath::Abs(Aside) > 4000.) continue;
                const double Same = L.Way | His.Way;
                if (bOther && (Same > .5 || (bDrives && Same > -.5 && ((L.B - Him.At) | His.Way) < 1500.))) continue;
                for (const double Back : { 7600., 9000., 10500., 12000., 13500. })
                {
                    const double On = Along - Back;
                    if (On < 400. || On > L.Long - 400.) continue;
                    FPlace One;
                    One.At = L.A + L.Way * On;
                    One.Way = L.Way;
                    One.Pace = 1200.;
                    One.Lane = I;
                    One.Along = On;
                    One.Due = Back / 1500.;
                    Out.Add(One);
                }
            }
        if (bOther && !bDrives) for (const double Back : { 7200., 9300., 11800. }) From(Back);
    }
}

void FPalmChase::Put(FUnit& U, const FPlace& Place, double Now)
{
    U.bHere = true;
    U.At = Place.At;
    U.Way = Place.Way;
    U.Goes = Place.Way * Place.Pace;
    U.Turns = 0.;
    U.About = FUnit::None;
    U.BackUntil = U.StoodAt = -1.;
    U.Backed = 0;
    U.bStuck = U.bFar = false;
    U.Held = U.LookAt = 0.;
    U.Part = EPart::None;
    U.Line.P.Reset();
    Give(U, Place.Part, Now);
    U.Lane = Place.Lane;
    U.Along = Place.Along;
    U.Due = Place.Due;
    if (Place.Part == EPart::Cut || Place.Part == EPart::Block)
    {
        U.Cross = Place.Cross;
        U.Out = Place.Lane;
        const FLane& L = Streets.Lanes[Place.Lane];
        if (Place.Part == EPart::Block)
        {
            U.Line.Straight(L.A + L.Way * (Place.Along - 400.), L.Way, L.Long - Place.Along + 5500., 330., L.Right);
            U.Stop = 400. + Place.Stop - Place.Along;
        }
        else if (Onward.Num() > 0)
        {
            U.Line.Lay(Streets, { Place.Lane, Onward[0] }, Place.Along - 400., Streets.Lanes[Onward[0]].Long);
            // Where the bend ends it is on his road.
            U.Meets = U.Line.Long();
            for (int32 I = U.Line.P.Num() - 1; I > 0; --I) if (U.Line.P[I].Bend != 0.) { U.Meets = U.Line.P[I].S; break; }
        }
        double S = 0., D = 0.;
        if (U.Line.Find(U.At, -Never, Never, S, D)) { U.S = S; U.D = D; }
        News.Add(Place.Part == EPart::Cut ? ENews::Cut : ENews::Block);
    }
    else
    {
        FindUnit(U);
        LayWay(U, Now);
    }
}

bool FPalmChase::Barrier(double Ahead, const FVector2D& Half, FVector2D (&At)[2], FVector2D (&Way)[2]) const
{
    if (HisLine.P.Num() < 2) return false;
    FVector2D Where, Along;
    HisLine.At(HisS + Ahead, Where, Along);
    const FVector2D Right = RightOf(Along);
    for (int32 K = 0; K < 2; ++K)
    {
        // On his right there is little road: that one looks towards him and only a little inwards. The other one stands nearly straight across.
        const double Turn = FMath::DegreesToRadians(K == 0 ? -152. : 108.);
        double Long = 0., Wide = 0.;
        Way[K] = Turned(Along, Turn);
        Reaches(Half, Way[K], Along, Long, Wide);
        At[K] = Where + Right * (HisAside + (K == 0 ? 1. : -1.) * (Opens() + Wide)) + Along * (K == 0 ? 0. : 180.);
    }
    return true;
}

void FPalmChase::Stand(FUnit& U, double Now)
{
    U.bHere = true;
    U.Part = EPart::None;
    Give(U, EPart::Block, Now);
    U.Cross = -1;
    U.Goes = FVector2D::ZeroVector;
    U.Line.Straight(U.At - U.Way * 400., U.Way, 1200., 200., 200.);
    U.S = U.Stop = 400.;
    U.D = 0.;
}

void FPalmChase::Gone(FUnit& U)
{
    U.bHere = false;
    U.Part = EPart::None;
    U.About = FUnit::None;
    U.Line.P.Reset();
    U.Wheel = U.Pace = 0.;
    U.bHand = U.bOn = U.bStuck = U.bFar = false;
}

// ---------------------------------------------------------------- how they are driven

bool FPalmChase::Anybody(const FVector2D& At, const FVector2D& Way, double Ahead, double Aside, double Soon, int32 But, bool bMenOnly) const
{
    for (const FThing& T : Things)
    {
        if (T.Id == But || (bMenOnly && T.Kind != FThing::Man)) continue;
        const FVector2D Off = T.At + T.Goes * Soon - At;
        const double On = Off | Way, Side = Way ^ Off;
        if (On > -T.Half.X && On < Ahead + T.Half.X && FMath::Abs(Side) < Aside + T.Half.Y) return true;
    }
    return false;
}

bool FPalmChase::OneComes(const FUnit& U) const
{
    for (const FUnit& W : Units)
    {
        if (&W == &U || !W.bHere || W.Part == EPart::Block || W.About != FUnit::None) continue;
        const FVector2D To = U.At + U.Way * 500. - W.At;
        const double Fast = W.Goes.Size(), On = To | W.Way;
        if (Fast > 350. && On > 0. && On < Fast * 2.8 + 300. && FMath::Abs(W.Way ^ To) < 1500.) return true;
    }
    return false;
}

double FPalmChase::Bends(const FUnit& U, const FLine& L) const
{
    // What the tyres hold in there, and how far before it the brakes have to be on.
    const double Slows = U.Brakes * .62, Far = U.Goes.SizeSquared() / (2. * Slows) + 1500.;
    double Most = Never;
    for (const FLine::FPoint& P : L.P)
    {
        if (P.Bend == 0. || P.S < U.S - 150.) continue;
        if (P.S > U.S + Far) break;
        const double Holds = (.92 + .14 * U.Nerve) * U.Grip * FMath::Abs(P.Bend);        // more than the bend itself would bear: it is not driven along its middle
        Most = FMath::Min(Most, FMath::Sqrt(Holds + 2. * Slows * FMath::Max(0., P.S - U.S - 150.)));
    }
    return Most;
}

double FPalmChase::Swings(const FUnit& U, const FLine& L) const
{
    for (const FLine::FPoint& P : L.P)
    {
        if (P.Bend == 0. || P.S < U.S) continue;
        const double Far = P.S - U.S;
        return -FMath::Sign(P.Bend) * 210. * FMath::Clamp((4200. - Far) / 1500., 0., 1.) * FMath::Clamp((Far + 300.) / 900., 0., 1.);
    }
    return 0.;
}

bool FPalmChase::MayShove(const FUnit& U, double Now) const
{
    if (Him.Level < 3 || U.bHeavy || Now < U.PushNext || Now - U.Since < 5. || HisPace < 500. || HisPace > 2500.) return false;
    for (const FUnit& W : Units) if (&W != &U && W.bHere && (W.Push == FUnit::Swings || W.Push == FUnit::Shoves)) return false;
    // Not just before their own block: there is a gap in it, and he is to have a chance of getting through.
    if (BlockCross >= 0 && BlockCross == HisCross && HisSoon < 3.6) return false;
    for (const FUnit& W : Units)
        if (W.bHere && W.Part == EPart::Block)
        {
            const FVector2D To = W.At - Him.At;
            const double Before = To | Him.Way;
            if (Before > 0. && Before < HisPace * 3.2 + 1200. && FMath::Abs(Him.Way ^ To) < 1500.) return false;
        }
    // Where he would go there has to be road, and nobody on foot, neither there nor before the two.
    if (SideRoom(-U.Side) < 70.) return false;
    for (const FLine::FPoint& P : HisLine.P) if (P.Bend != 0. && P.S > HisS - 300. && P.S < HisS + HisPace * 1.2 + 600.) return false;
    return !Anybody(Him.At, Him.Way, HisPace * 1.6 + 700., 620., .6, -1, true);
}

FPalmChase::FAsk FPalmChase::Asks(FUnit& U, double Now)
{
    FAsk A;
    const auto Closes = [](double Far) { return Far > 0. ? FMath::Min(1700., FMath::Sqrt(2. * 430. * Far)) : FMath::Max(-750., 1.5 * Far); };
    const auto StopsAt = [&U](double Far, double Most) { return Far < 25. ? 0. : FMath::Min(Most, FMath::Sqrt(2. * .5 * U.Brakes * Far)); };
    const double Ahead = U.S - HisS;        // from middle to middle
    const double Fast = FMath::Max(0., U.Goes | U.Way);
    // So far it still has to go, and by how much it gets nearer.
    const auto Says = [&U](double Far, double Closing) { U.bThere = Far <= 0.; U.Due = U.bThere ? 0. : Far / FMath::Max(Closing, 150.); };
    switch (U.Part)
    {
    case EPart::Tail:
    {
        if (!U.bOn) { A.Pace = U.Top; Says(FMath::Max(FMath::Abs(U.Gap) - 900., 1.), Fast); break; }
        const double Keep = (Him.Level < 3 ? 900. : Him.Level < 4 ? 650. : Him.Level < 5 ? 420. : 320.) + .12 * HisPace + 750. * U.Rank;
        A.Pace = FMath::Max(0., HisPace + Closes(U.Gap - (HisPace < 150. ? 380. + 620. * U.Rank : Keep)));
        if (HisPace < 150. && U.Gap < 420. + 620. * U.Rank) A.Pace = 0.;
        Says(U.Gap - Keep - 350., Fast - HisPace);
        // Close up it follows him from side to side, a little late; the second one looks past the first.
        const double Near = FMath::Clamp((4500. - U.Gap) / 2500., 0., 1.);
        A.Aside = Near * AsideAgo(Now, .3 + .2 * (1. - U.Nerve)) + (U.Rank == 0 ? 0. : (U.Rank & 1) ? 190. : -190.);
        if (U.Gap < -700.)
        {
            // Before him there is one already. This one runs on well ahead of the two in the other lane; with few stars it goes to the edge of the road and lets
            // him and the one beside him by.
            double Left = 0., Right = 0.;
            HisLine.Room(U.S, Left, Right);
            A.Aside = Him.Level >= 3 ? HisAside - 270. : U.D > HisAside + 200. ? Right : -Left;
            if (Him.Level >= 3 && U.Gap < -2200.) A.Pace = HisPace + FMath::Clamp((U.Gap + 5000.) * .3, -480., 350.);
        }
        break;
    }
    case EPart::Flank:
    {
        if (!U.bOn) { A.Pace = U.Top; Says(FMath::Max(U.Gap, 1.), Fast); break; }
        const double Beside = Him.Half.Y + U.Half.Y + 105., Goal = HisAside + U.Side * Beside, Late = AsideAgo(Now, .2) + U.Side * Beside;
        const double In = Now - U.PushAt;
        const auto Turns = [&U, Now](FUnit::EPush To) { U.Push = To; U.PushAt = Now; };
        A.Aside = Late;
        switch (U.Push)
        {
        case FUnit::Comes:
            A.Pace = HisPace + Closes(30. - Ahead);
            if (FMath::Abs(Ahead - 30.) < 190. && FMath::Abs(U.D - Goal) < 130.) { Turns(FUnit::Beside); if (U.Pushes == 0) News.Add(ENews::Beside); }
            break;
        case FUnit::Beside:
            A.Pace = HisPace + FMath::Clamp((30. - Ahead) * 1.7, -500., 600.);
            if (FMath::Abs(Ahead) > 520.) Turns(FUnit::Comes);
            else if (In > (Him.Level >= 5 ? .7 : 1.3) && MayShove(U, Now)) Turns(FUnit::Swings);
            else if (Him.Level < 3 && In > 4.) Turns(FUnit::Drops);
            break;
        case FUnit::Swings:
            // Out a little first, so that one sees it coming.
            A.Aside = Goal + U.Side * 75.;
            A.Pace = HisPace + FMath::Clamp((30. - Ahead) * 1.7, -400., 500.);
            if (In > .35) { Turns(FUnit::Shoves); ++U.Pushes; News.Add(ENews::Shove); }
            break;
        case FUnit::Shoves:
        {
            // Against his door; from four stars on every second time against his rear wheel, which turns him about.
            const bool bRear = Him.Level >= 4 && !(U.Pushes & 1);
            const double To = bRear ? -(Him.Half.X + U.Half.X - 190.) : 20.;
            A.bTouch = true;
            A.Aside = HisAside + U.Side * (Him.Half.Y + U.Half.Y - 70.);
            A.Pace = HisPace + FMath::Clamp((To - Ahead) * 1.7, -350., 350.);
            if (In > .95 || FMath::Abs(Ahead) > 640.)
            {
                Turns(FUnit::Drops);
                U.PushNext = Now + (Him.Level >= 5 ? 4. : Him.Level >= 4 ? 6. : 9.) * (1.25 - .5 * U.Nerve);
            }
            break;
        }
        case FUnit::Drops:
            A.Aside = Goal + U.Side * 60.;
            A.Pace = HisPace + FMath::Clamp((-(Him.Half.X + U.Half.X + 260.) - Ahead) * 1.2, -420., 200.);
            if (In > (Him.Level < 3 ? 3. : 1.6)) Turns(FUnit::Comes);
            break;
        }
        if (HisPace < 150.) A.Pace = FMath::Abs(Ahead - 60.) < 160. ? 0. : FMath::Max(A.Pace, 0.);
        A.Pace = FMath::Max(A.Pace, 0.);
        Says(U.Push == FUnit::Comes ? FMath::Abs(Ahead - 30.) - 190. : 0., FMath::Abs(Fast - HisPace));
        break;
    }
    case EPart::Front:
    {
        const double Room = Ahead - Him.Half.X - U.Half.X, Wants = 560. + .22 * HisPace;
        const double Eases = FMath::Clamp((Now - U.Since - 1.5) / 5., 0., 1.), Slower = (Him.Level >= 5 ? 360. : Him.Level >= 4 ? 260. : Him.Level >= 3 ? 140. : 60.) * Eases;
        A.Aside = AsideAgo(Now, .5 - .15 * U.Nerve) + (Him.Level < 3 ? 120. : 0.);         // with two stars half of the way stays free
        if (Room > Wants + 500.) A.Pace = HisPace - 480.;
        else if (Room > 240.) A.Pace = HisPace - Slower + FMath::Clamp((Wants - Room) * .25, -120., 60.);
        else A.Pace = HisPace + 90. - (Room < 110. && Him.Level < 5 ? 0. : .7 * Slower);      // it holds him up and does not hang on his bumper
        A.Pace = HisPace < 200. ? (Room > 420. ? 0. : 350.) : FMath::Max(A.Pace, 420.);
        // While boxing him in, preserve a short headway. An escort that
        // brakes in front of a faster car can otherwise sit on its nose
        // indefinitely. Anticipate the closing distance during turn-in.
        if (HisPace > 400. && !Him.bLost)
        {
            const double Closing = FMath::Max(0., HisPace - Fast);
            const double Buffer = 145. + .25 * HisPace;
            const double Free = Room - Closing * 1.48;
            if (Free < Buffer)
                A.Pace = FMath::Max(A.Pace, HisPace + FMath::Min(540., 1.45 * (Buffer - Free)));
        }
        // It has to stop for a queue: beside his way then, and not in it. To the other side if this one is too narrow and there is still time.
        if (HisPace > 900. && U.Most < HisPace - 450. && Room < 5000.)
        {
            const double Needs = 2. * U.Half.Y + 60., Here = U.D < HisAside ? -1. : 1.;
            const bool bOver = SideRoom(Here) < Needs && SideRoom(-Here) > Needs && Room > (HisPace - Fast) * 1.6;
            A.Aside = HisAside + (bOver ? -Here : Here) * (Him.Half.Y + U.Half.Y + 60.);
        }
        // He comes up much too fast: as quick as it can, and out of his way.
        if (HisPace - Fast > 350. && Room < (HisPace - Fast) * 1.1) { A.Pace = U.Top; A.Aside = HisAside + (U.D < HisAside ? -1. : 1.) * (Him.Half.Y + U.Half.Y + 60.); }
        Says(Room - Wants - 500., HisPace - Fast);
        break;
    }
    case EPart::Cut:
    {
        const double Far = U.Meets - U.S, Lead = LeadOf(U), Last = FMath::Min(Far, 1500.);
        const bool bComes = HisCross == U.Cross && HisSoon < 60.;
        double S = 0., D = 0.;
        U.Line.Find(Streets.Lanes[U.Out].B, -Never, Never, S, D);
        // As long as it can still stop at the corner it may think better of it. After that it goes, or it would stand right in his way.
        const double Corner = S - U.Half.X - 250. - U.S, Stops = Fast * Fast / (1.4 * U.Brakes) + 60.;
        const bool bCan = Corner > Stops, bNow = Corner < Stops + Fast * .4;
        if (!U.bLets && bComes && bCan && (HisSoon - Lead < (Far - 200.) / 2100. - .45 || (bNow && HisSoon - Far / FMath::Max(Fast, 950.) < Lead - .25))) U.bLets = true;
        if (!U.bLets && bComes)
        {
            // The bend at the end takes it as long as a bend takes.
            A.Pace = bCan ? FMath::Clamp((Far - Last) / FMath::Max(HisSoon - Lead - Last / 1050., .3), 450., 2300.) : U.Top;
            if (!bCan) A.HisRoom = -3000.;
        }
        else if (bCan && (bComes || (U.bLets && OneComes(U)))) A.Pace = StopsAt(Corner, 1900.);      // too late to be before him: it waits there and comes after him
        else A.Pace = U.Top;
        Says(Far - 200., Fast);
        break;
    }
    case EPart::Block:
    case EPart::Hold:
        A.Pace = StopsAt(U.Stop - U.S, U.Part == EPart::Block ? 1650. : 1900.);
        if (U.Part == EPart::Hold && U.Stop - U.S < 900.) A.Aside = (U.Id & 1) ? -170. : 110.;
        Says(U.Stop - U.S - 60., Fast);
        break;
    case EPart::Seek:
        A.Pace = U.bLets ? (Him.bSpread && !Him.bDrives && FVector2D::DistSquared(U.At, Him.At) < FMath::Square(9000.) ? 480. : 800.) : StopsAt(U.Stop - U.S, Him.bSpread && U.Rank > 0 ? 1600. : 2100.);      // he is on foot, not far from here: slowly past every entrance
        Says(U.bLets ? 0. : U.Stop - U.S - 400., Fast);
        break;
    default: break;
    }
    return A;
}

double FPalmChase::Look(FUnit& U, const FLine& L, const FAsk& Ask)
{
    // Everything near as it lies along the way: S on, D aside, and what it does of both in a second.
    struct FNear
    {
        double S = 0., D = 0., Goes = 0., Slips = 0., Long = 0., Wide = 0., Aims = 0., Late = 0.;      // Late more than nothing: one of ours, and that is how it gets to where it aims
        double Then(double T) const { return Late > 0. ? D + (Aims - D) * (1. - FMath::Exp(-FMath::Max(0., T - .15) / Late)) : D + Slips * T; }
    };
    TArray<FNear, TInlineAllocator<24>> Near;
    FVector2D Where, Way;
    L.At(U.S, Where, Way);
    const double Fast = FMath::Max(0., U.Goes | Way), Slows = U.Brakes * .55, Runs = FMath::Max(Fast, FMath::Min(Ask.Pace, Fast + 450.));
    constexpr double Horizon = 2.6;
    const double Far = FMath::Max(Runs * Horizon, Fast * Fast / (2. * Slows)) + 900.;
    double Long = 0., Wide = 0.;
    Reaches(U.Half, U.Way, Way, Long, Wide);
    Wide = FMath::Min(Wide, U.Half.Y + 70.);
    const auto LateAt = [](double Pace) { return FMath::Clamp(.48 * Pace + 330., 430., 1500.) / FMath::Max(Pace, 300.) * 1.1; };
    const auto Adds = [&](const FVector2D& At, const FVector2D& Its, const FVector2D& Moves, const FVector2D& Half, double Room, const FUnit* Mate = nullptr)
    {
        if (FVector2D::DistSquared(At, U.At) > FMath::Square(Far + 1200.)) return;
        FNear N;
        if (!L.Find(At, U.S - 1500., U.S + Far, N.S, N.D) || FMath::Abs(N.D) > 1500.) return;
        FVector2D There, Along;
        L.At(N.S, There, Along);
        N.Goes = Moves | Along;
        N.Slips = Along ^ Moves;
        Reaches(Half, Its, Along, N.Long, N.Wide);
        N.Long += Long + 40.;
        N.Wide += Wide + Room;
        // Where one of ours means to be is known: it does not slide on for ever because it changes over now.
        if (Mate && &L == &HisLine && Mate->bOn && (Mate->Part == EPart::Tail || Mate->Part == EPart::Flank || Mate->Part == EPart::Front) && Mate->About == FUnit::None) { N.Aims = Mate->Held; N.Late = LateAt(FMath::Max(N.Goes, 0.)); }
        // One that is turning round needs the whole circle.
        if (Mate && Mate->About != FUnit::None) { N.Long = FMath::Max(N.Long, U.Half.X + Half.X + 70.); N.Wide = FMath::Max(N.Wide, U.Half.Y + Half.X + 50.); }
        Near.Add(N);
    };
    for (const FThing& T : Things)
        if (T.Id != U.Id) Adds(T.At, T.Way, T.Goes, T.Half, T.Kind == FThing::Man ? 80. : T.Kind == FThing::Police ? 45. : 40., T.Kind == FThing::Police ? Units.FindByPredicate([&T](const FUnit& W) { return W.Id == T.Id && W.bHere; }) : nullptr);
    // When they look for him elsewhere nothing stands where he was seen last, and most of them have to get past there. If his car is about all the same, it is one of the things.
    if (!Ask.bTouch && !(Him.bLost && Him.bSpread)) Adds(Him.At, Him.Way, Him.bLost ? FVector2D::ZeroVector : Him.Goes, Him.Half, Him.bDrives ? Ask.HisRoom : 120.);
    // Where the road is about to be shut, as if it were already.
    for (const FUnit& W : Units)
        if (&W != &U && W.bHere && W.Part == EPart::Block && !W.bLets && W.Stop - W.S > 60. && W.Line.P.Num() > 1)
        {
            FVector2D There, Along;
            W.Line.At(W.Stop, There, Along);
            Adds(There, Along, FVector2D::ZeroVector, W.Half, 45.);
        }

    double Left = 0., Right = 0., Left2 = 0., Right2 = 0.;
    L.Room(U.S, Left, Right);
    L.Room(U.S + Fast * .9 + 300., Left2, Right2);
    const double Own = U.Half.Y + 15.;
    double Low = Own - FMath::Min(Left, Left2), High = FMath::Min(Right, Right2) - Own;
    if (Low > High) Low = High = (Low + High) * .5;

    double Best = Never, BestMost = 0., BestAside = U.Held;
    const auto Tries = [&](double Aside)
    {
        Aside = FMath::Clamp(Aside, Low, High);
        double Most = Never, Cost = .006 * FMath::Abs(Aside - FMath::Clamp(Ask.Aside, Low, High)) + .004 * FMath::Abs(Aside - U.Held);
        // It gets there as the steering does it: quickly at first, and the last of it slowly.
        const double Over = Aside - U.D, Late = LateAt(Runs);
        const auto At = [&](double T) { return U.D + Over * (1. - FMath::Exp(-FMath::Max(0., T - .15) / Late)); };
        for (const FNear& N : Near)
        {
            const double Gap = N.S - U.S, Closing = Runs - N.Goes;
            const bool bBeside = FMath::Abs(Gap) < N.Long;
            double From = 0., To = Horizon;
            if (FMath::Abs(Closing) > 20.)
            {
                const double T1 = (Gap - N.Long) / Closing, T2 = (Gap + N.Long) / Closing;
                From = FMath::Max(0., FMath::Min(T1, T2));
                To = FMath::Min(Horizon, FMath::Max(T1, T2));
            }
            else if (!bBeside) continue;
            if (To <= 0. || From >= Horizon || From > To) continue;
            double Hits = -1.;
            double Previous = At(From) - N.Then(From);
            for (int32 K = 0; K <= 4 && Hits < 0.; ++K)
            {
                const double T = FMath::Lerp(From, To, K / 4.);
                const double Side = At(T) - N.Then(T);
                if (FMath::Abs(Side) < N.Wide || Side * Previous < 0.) Hits = T;
                Previous = Side;
            }
            if (Hits < 0.) continue;
            if (bBeside)
            {
                // It is next to this one already: keep off it, and drop back if it leans over.
                const double Off = U.D - N.D, Then = At(.8) - N.Then(.8);
                if (FMath::Abs(Then) >= FMath::Abs(Off) && Then * Off > 0.) continue;
                Cost += 9.;
                if (Gap > -.2 * N.Long) Most = FMath::Min(Most, FMath::Max(0., N.Goes - 150.));
                continue;
            }
            if (Gap < 0.) { if (FMath::Abs(Over) > 60.) Cost += 5.; continue; }      // it comes from behind: do not turn out in front of it
            const double Crossing = FMath::Abs(N.Slips) > FMath::Max(150., FMath::Abs(N.Goes) * .55) ? .24 :
                FMath::Clamp((Fast - N.Goes) / 5200., .035, .14);
            const double Free = FMath::Max(0., Gap - N.Long - 90. - Crossing * Fast);
            if (N.Goes < -200.) { Cost += 14.; Most = FMath::Min(Most, FMath::Sqrt(2. * Slows * Free * .45)); }
            // So fast that it could still stop behind it if that one braked now.
            else Most = FMath::Min(Most, FMath::Sqrt(2. * .75 * U.Brakes * (Free + FMath::Square(FMath::Max(0., N.Goes)) / 1800.)));
        }
        Cost += FMath::Max(0., FMath::Min(Ask.Pace, U.Top) - Most) / 100.;
        if (Cost < Best) { Best = Cost; BestMost = Most; BestAside = Aside; }
    };
    Tries(U.Held);
    Tries(Ask.Aside);
    if (!Ask.bTouch || Best > 9.)
    {
        const int32 Steps = FMath::Clamp(FMath::CeilToInt32((High - Low) / 110.), 1, 10);
        for (int32 K = 0; K <= Steps; ++K) Tries(FMath::Lerp(Low, High, double(K) / Steps));
        // And close by either side of what stands there: the best way through a gap is seldom one of those.
        for (const FNear& N : Near)
            if (N.S > U.S + N.Long)
                for (const double By : { N.D - N.Wide - 12., N.D + N.Wide + 12. }) if (By > Low && By < High) Tries(By);
        if (Ask.bTouch) { U.Push = FUnit::Drops; U.PushAt = SeenAt; }
    }
    // Once blocked at walking pace the lane approximation can reject every
    // offset, even a clear way past a parked bumper. Try the actual swept
    // footprint at low speed before committing to another reversing turn.
    if (BestMost < 210. && Ask.Pace > 310. && Fast < 340. && !Ask.bTouch &&
        (U.Part == EPart::Tail || U.Part == EPart::Cut || U.Part == EPart::Flank) &&
        (U.Way | Way) > .65 && !Him.bLost && (Him.At - U.At).SizeSquared() > FMath::Square(1350.))
    {
        const double Wheelbase = FMath::Max(120., U.Axles), Speed = 285.;
        const double MaxBend = FMath::Tan(FMath::DegreesToRadians(U.Lock * .88)) / Wheelbase;
        const double RollSpeed = FMath::Max(250., Fast);
        double BestPath = -Never;
        // Separate the two oriented hulls on either pair of axes,
        // allowing for the motion between consecutive samples.
        const auto Passes = [&](const FVector2D& At, const FVector2D& Facing, const FVector2D& Other,
            const FVector2D& Along, const FVector2D& Half, double Pad)
        {
            const FVector2D D = Other - At;
            if (D.SizeSquared() > FMath::Square(U.Half.X + Half.X + U.Half.Y + Half.Y + Pad)) return true;
            double A = 0., B = 0.;
            Reaches(Half, Along, Facing, A, B);
            if (FMath::Abs(D | Facing) > U.Half.X + A + Pad || FMath::Abs(D ^ Facing) > U.Half.Y + B + Pad) return true;
            Reaches(U.Half, Facing, Along, A, B);
            return FMath::Abs(D | Along) > Half.X + A + Pad || FMath::Abs(D ^ Along) > Half.Y + B + Pad;
        };
        FVector2D Aim, Parallel;
        L.At(U.S + 460., Aim, Parallel);
        const auto Creep = [&](double Target)
        {
            const FVector2D Offset = Aim + RightOf(Parallel) * Target - U.At + U.Way * (Wheelbase * .5);
            const double Bend = FMath::Clamp(2. * (U.Way ^ Offset) / FMath::Max(Offset.SizeSquared(), 1.e4), -MaxBend, MaxBend);
            double Free = 0.;
            for (int32 K = 1; K <= 12; ++K)
            {
                const double Travel = K * 46.;
                const double Seconds = Travel / RollSpeed;
                const double Angle = Bend * Travel;
                const FVector2D Facing = Turned(U.Way, Angle);
                const FVector2D At = U.At + Turned(U.Way, Angle * .5) * Travel + (Facing - U.Way) * (Wheelbase * .5);
                const double Side = U.D + (Way ^ (At - U.At));
                if (Side < Low - 15. || Side > High + 15.) break;
                bool bFits = true;
                for (const FThing& T : Things)
                {
                    if (T.Id == U.Id) continue;
                    const double Margin = (T.Kind == FThing::Man ? 108. : 21.) + T.Goes.Size() * .10;
                    if (!Passes(At, Facing, T.At + T.Goes * Seconds, T.Way, T.Half, Margin))
                    {
                        bFits = false;
                        break;
                    }
                }
                if (!bFits || !Passes(At, Facing, Him.At + Him.Goes * Seconds, Him.Way, Him.Half,
                    (Him.bDrives ? 115. : 180.) + Him.Goes.Size() * .10)) break;
                Free = Travel;
            }
            // Prefer the previous opening if another is only marginally better.
            const double Score = Free - .14 * FMath::Abs(Target - U.Held) - .055 * FMath::Abs(Target - Ask.Aside);
            if (Free >= 230. && Score > BestPath)
            {
                BestPath = Score;
                BestAside = Target;
                BestMost = FMath::Min(Speed, (Free - 100.) * 1.5);
            }
        };
        Creep(FMath::Clamp(U.Held, Low, High));
        for (int32 K = 0; K <= 5; ++K) Creep(FMath::Lerp(Low, High, K / 5.));
    }
    U.Held = BestAside;
    return BestMost;
}

void FPalmChase::Steer(FUnit& U, const FLine& L) const
{
    // The rear axle follows a point that runs before it on the line.
    const double Fast = FMath::Max(0., U.Goes | U.Way), Ahead = FMath::Clamp(.48 * Fast + 330., 430., 1500.);
    double Left = 0., Right = 0.;
    FVector2D Where, Way;
    L.At(U.S + Ahead, Where, Way);
    L.Room(U.S + Ahead, Left, Right);
    const double Own = U.Half.Y + 15. + FMath::Clamp((Fast - 720.) * .037, 0., 55.), Aside = Left + Right > 2. * Own ? FMath::Clamp(U.Held, Own - Left, Right - Own) : 0.;
    const FVector2D To = Where + RightOf(Way) * Aside - (U.At - U.Way * (U.Axles * .5));
    const double Holds = .95 * U.Grip / FMath::Max(Fast * Fast, 250. * 250.);
    const double Curve = FMath::Clamp(2. * (U.Way ^ To) / FMath::Max(To.SizeSquared(), 1.e4), -Holds, Holds);
    const double Lock = FMath::Lerp(U.Lock, 8., FMath::Clamp(Fast / 2800., 0., 1.));
    U.Bend = Curve;
    U.Wheel = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan(Curve * (U.Axles + .0076 * Fast))) / Lock, -1., 1.);
}

bool FPalmChase::GoesAbout(FUnit& U, double Off, double Now)
{
    const double Fast = U.Goes | U.Way, In = Now - U.AboutAt;
    const auto Then = [&U, Now](FUnit::EAbout Next) { U.About = Next; U.AboutAt = Now; };
    if (U.About == FUnit::None)
    {
        if (FMath::Abs(Off) < 105.) return false;
        // To the side where there is more road, the other half of it as a rule.
        double Along = 0., Aside = 0.;
        U.AboutLane = Streets.Nearest(U.At, &U.Way, 1500., 2500., Along, Aside);
        U.AboutSide = Off > 0. ? 1. : -1.;
        if (U.AboutLane >= 0 && FMath::Abs(Off) > 140.)
        {
            const FLane& R = Streets.Lanes[U.AboutLane];
            U.AboutSide = R.Left + Aside > R.Right - Aside ? -1. : 1.;
        }
        U.Turned = 0.;
        U.TurnedAt = U.AboutFor = Now;
        ++U.Abouts;
        Then(FUnit::Rolls);
    }
    U.Turned += FMath::Abs(FMath::RadiansToDegrees(U.Turns)) * FMath::Clamp(Now - U.TurnedAt, 0., .1);
    U.TurnedAt = Now;
    if (Now - U.AboutFor > 11.) { U.About = FUnit::None; U.bStuck = true; return false; }
    U.bHand = false;
    const FVector2D Side = RightOf(U.Way) * U.AboutSide;
    double Nose = 0., Tail = 0., Low = -Never, High = Never;
    if (U.AboutLane >= 0)
    {
        const FLane& R = Streets.Lanes[U.AboutLane];
        double On = 0.;
        Streets.Where(U.AboutLane, U.At + U.Way * (U.Half.X + 60.), On, Nose);
        Streets.Where(U.AboutLane, U.At - U.Way * (U.Half.X + 40.), On, Tail);
        Low = -R.Left;
        High = R.Right;
    }
    switch (U.About)
    {
    case FUnit::Rolls:
    {
        // Not before his bonnet: if he comes this way it lets him go by first, and rolls on in its own half of the road.
        const FVector2D To = Him.At - U.At;
        const double Before = To | U.Way, Comes = (U.Goes - Him.Goes) | U.Way;
        const bool bQuick = Fast > 1100., bWaits = Him.bDrives && !Him.bLost && Before > -150. && Comes > 350. && Before < Comes * (bQuick ? 2.3 : 4.) + 500. && FMath::Abs(U.Way ^ To) < 1500.;
        const bool bFree = !Anybody(U.At + Side * 260., U.Way, 1700., 560., .8, U.Id, false);
        U.Wheel = 0.;
        if (U.AboutLane >= 0)
        {
            const FVector2D Lane = Streets.Lanes[U.AboutLane].Way;
            U.Wheel = FMath::Clamp(Between(U.Way, (Lane | U.Way) > 0. ? Lane : Lane * -1.) / 20., -.5, .5);
        }
        // It rolls blind otherwise: as fast as it can still stop behind whoever is before it.
        double Stops = Never;
        for (const FThing& T : Things)
        {
            const FVector2D Off2 = T.At - U.At;
            const double On = Off2 | U.Way;
            if (T.Id == U.Id || On < 0. || On > 5000. || FMath::Abs(U.Way ^ Off2) > U.Half.Y + T.Half.Y + 70.) continue;
            Stops = FMath::Min(Stops, FMath::Max(0., T.Goes | U.Way) + FMath::Sqrt(2. * U.Brakes * .55 * FMath::Max(0., On - U.Half.X - T.Half.X - 150.)));
        }
        if (bWaits || OneComes(U))      // nor before the bonnet of one of their own
        {
            U.Pace = FMath::Min(bQuick ? 1500. : 380., Stops);
            U.AboutAt = U.AboutFor = Now;
            break;
        }
        // Two that stand together turn one after the other.
        bool bAfter = false;
        for (const FUnit& W : Units)
            bAfter |= &W != &U && W.bHere && (W.About > FUnit::Rolls || (W.About == FUnit::Rolls && &W < &U)) && FVector2D::DistSquared(W.At, U.At) < FMath::Square(1300.);
        if (bAfter && Fast < 500.)
        {
            U.Pace = 0.;
            U.AboutAt = U.AboutFor = Now;
            break;
        }
        // With the hand brake if it is quick enough and nobody is in the way, otherwise it stops for it.
        U.Pace = Fast > 1000. ? FMath::Min(FMath::Clamp(Fast, 1250., 1750.), Stops) : 0.;
        if (bQuick && bFree && Fast < 1900.) Then(FUnit::Slides);
        else if (Fast < 420.) Then(FUnit::Arcs);
        else if (bQuick && In > .7) U.Pace = 0.;
        break;
    }
    case FUnit::Slides:
        U.bHand = true;
        U.Wheel = U.AboutSide;
        U.Pace = Fast;
        if (U.Turned > 118.) Then(FUnit::Catches);
        else if (In > 1.6 || U.Goes.Size() < 260.) Then(FUnit::Arcs);
        break;
    case FUnit::Catches:
        U.Wheel = FMath::Clamp(Off / 30. - U.Turns * .25, -1., 1.);
        U.Pace = 1700.;
        if ((FMath::Abs(Off) < 22. && FMath::Abs(U.Turns) < .6) || In > 2.4) U.About = FUnit::None;
        break;
    case FUnit::Arcs:
    {
        const bool bOut = (Nose < Low && (U.Way ^ Streets.Lanes[FMath::Max(U.AboutLane, 0)].Way) > 0.) || (Nose > High && (U.Way ^ Streets.Lanes[FMath::Max(U.AboutLane, 0)].Way) < 0.);
        U.Wheel = U.AboutSide;
        U.Pace = 520.;
        if (FMath::Abs(Off) < 55.) U.About = FUnit::None;
        // Whoever stands where the bonnet swings to in the next half second counts as well as who is right before it.
        else if (In > .35 && ((bOut && Fast > 125.) || Anybody(U.At, U.Way, U.Half.X + 130., U.Half.Y, 0., U.Id, false) || (In > 1. && FMath::Abs(Fast) < 40.) ||
            (Fast > 120. && Anybody(U.At + U.Way * 150. + Side * 50., (U.Way + Side * .55).GetSafeNormal(), U.Half.X + 60., U.Half.Y, 0., U.Id, false))))
            Then(!RoomBehind || RoomBehind(U, 700.) > 180. ? FUnit::Backs : FUnit::Arcs);
        break;
    }
    case FUnit::Backs:
    {
        // The tail can start over the line. Only cut a reversing arc
        // short when it is travelling farther out of the street.
        const bool bOut = (Tail < Low && Tail < Nose) || (Tail > High && Tail > Nose);
        U.Wheel = -U.AboutSide;
        U.Pace = -480.;
        if (FMath::Abs(Off) < 50.) U.About = FUnit::None;
        else if (In > 1.7 || (In > .5 && ((bOut && Fast < -165.) || (In > 1.1 && FMath::Abs(Fast) < 40.)))) Then(FUnit::Arcs);
        break;
    }
    default: break;
    }
    return U.About != FUnit::None;
}

bool FPalmChase::BacksUp(FUnit& U, double Off) const
{
    // He has come to a stop: the one before him goes backwards until it stands at his bumper.
    const double Room = U.S - HisS - Him.Half.X - U.Half.X, Fast = U.Goes | U.Way;
    if (!U.bOn || HisPace > 150. || Room < 300. || Room > 5000. || Fast > 120. || FMath::Abs(Off) > 24.) return false;
    const double Free = FMath::Min(Room - 230., RoomBehind ? RoomBehind(U, FMath::Min(Room, 900.)) - 90. : Never);
    U.Pace = Free > 20. ? -FMath::Min(560., FMath::Sqrt(2. * 260. * Free)) : 0.;
    // Backwards the tail goes where the wheel does not point.
    const double Turned = -FMath::DegreesToRadians(Off), Wants = FMath::Clamp((U.D - HisAside) / 420., -.32, .32);
    U.Wheel = FMath::Clamp((Turned - Wants) * 2.4, -1., 1.);
    return true;
}

void FPalmChase::Drive(FUnit& U, double Now)
{
    U.bHand = false;
    U.Wheel = U.Pace = U.Bend = 0.;
    const bool bOwn = U.Part == EPart::Cut || U.Part == EPart::Block || U.Part == EPart::Hold || U.Part == EPart::Seek;
    const FLine& L = U.bOn && !bOwn ? HisLine : U.Line;
    if (!U.bHere || !L.Find(U.At, U.S - 900., U.S + 1300., U.S, U.D)) return;
    if (U.bOn && !bOwn) U.Gap = HisS - U.S - Him.Half.X - U.Half.X;
    FVector2D Where, Way;
    L.At(U.S, Where, Way);
    const double Off = Between(U.Way, Way), Fast = U.Goes | U.Way;
    // The gap can close during a recovery. Brake for the space left behind the
    // bumper, including the outside corner as the wheel turns.
    const auto BackSafely = [&]()
    {
        if (U.Pace >= 0.) return;
        double Room = RoomBehind ? RoomBehind(U, 740.) : 740.;
        const double Back = FMath::Max(-Fast, 0.);
        const double Ahead = FMath::Clamp(Back / 720. + .18, .25, .8);
        const auto AllowFor = [&](const FVector2D& At, const FVector2D& Along, const FVector2D& Goes,
            const FVector2D& Half, bool bPerson)
        {
            const FVector2D Delta = At - U.At;
            const double Behind = -(Delta | U.Way);
            if (Behind < .60 * U.Half.X || Behind > 1600.) return;
            double Length = 0., Breadth = 0.;
            Reaches(Half, Along, U.Way, Length, Breadth);
            const double Side = U.Way ^ Delta, Later = Side + (U.Way ^ Goes) * Ahead;
            // Vehicles beside the front doors clear the tail as it moves away.
            // Count the extra sweep only on the side the tail moves towards.
            const double Margin = bPerson ? 60. : 8.;
            const double Sweep = FMath::Max(0., (Side > 0. ? 1. : -1.) * U.Wheel) * 48.;
            const double Clearance = U.Half.Y + Breadth + Margin + Sweep;
            if (Side * Later > 0. && FMath::Min(FMath::Abs(Side), FMath::Abs(Later)) > Clearance) return;
            Room = FMath::Min(Room, Behind - Length - U.Half.X - FMath::Max(0., Goes | U.Way) * Ahead);
        };
        for (const FThing& T : Things)
            if (T.Id != U.Id) AllowFor(T.At, T.Way, T.Goes, T.Half, T.Kind == FThing::Man);
        if (!(Him.bLost && Him.bSpread)) AllowFor(Him.At, Him.Way, Him.bLost ? FVector2D::ZeroVector : Him.Goes, Him.Half, !Him.bDrives);
        const double Limit = FMath::Sqrt(2. * 360. * FMath::Max(0., Room - 42. - .14 * Back));
        U.Pace = FMath::Max(U.Pace, -Limit);
        if (Limit < 50.)
        {
            U.Pace = 0.;
            U.BackUntil = Now;
            if (U.About == FUnit::Backs) { U.About = FUnit::Arcs; U.AboutAt = Now; }
        }
    };
    if (Now < U.BackUntil)
    {
        U.Wheel = U.BackSide;
        U.Pace = -480.;
        BackSafely();
        if (FMath::Abs(Fast) < 30. && U.BackUntil - Now < .4) U.BackUntil = Now;
        return;
    }
    if (GoesAbout(U, Off, Now)) { BackSafely(); return; }
    if (U.Part == EPart::Front && BacksUp(U, Off)) { BackSafely(); return; }
    FAsk Ask = Asks(U, Now);
    // A pursuing car gradually unwinds its previous offset before a
    // tight bend. Going three abreast through it tends to lock the street.
    if (U.bOn && !bOwn && HisPace>420. && !Ask.bTouch)
    {
        for (const FLine::FPoint& P : L.P)
        {
            if (P.S < U.S - 250. || P.Bend == 0.) continue;
            const double LookAhead = 600. + FMath::Abs(Fast)*1.30;
            if (P.S-U.S < LookAhead && FMath::Abs(P.Bend)<2400.)
            {
                const double Tight = FMath::Clamp((LookAhead-P.S+U.S)/FMath::Max(600.,LookAhead*.65),0.,1.);
                if (U.Part == EPart::Flank && U.Gap > -190.)
                {
                    Ask.Pace = FMath::Min(Ask.Pace, FMath::Max(480.,HisPace+FMath::Clamp(.83*(U.Gap-385.*Tight),-440.,640.)));
                    Ask.Aside *= 1.-.66*Tight;
                }
                if (U.Part == EPart::Tail && U.Rank>0) Ask.Aside *= 1.-.75*Tight;
            }
            break;
        }
    }
    if (U.Goes.Size() > 900. && !Ask.bTouch && U.Part != EPart::Front && (U.Part != EPart::Flank || U.Gap > 900.)) Ask.Aside += Swings(U, L);
    if (Now >= U.LookAt || Now < U.LookAt - 1. || Ask.bTouch)
    {
        U.LookAt = Now + 1. / 15.;
        U.Most = Look(U, L, Ask);
    }
    U.Pace = FMath::Min(FMath::Min(Ask.Pace, U.Top), FMath::Min(U.Most, Bends(U, L)));
    if (FMath::Abs(Off) > 45.) U.Pace = FMath::Min(U.Pace, 750.);
    // Ease off before a wide swing carries a tyre beyond the kerb.
    // Keep the steering alive when following a corner or rejoining.
    if (Fast > 560. && !Ask.bTouch && FMath::Abs(Off) < 80.)
    {
        double Left = 0., Right = 0.;
        L.Room(U.S, Left, Right);
        const double Drift = Way ^ U.Goes;
        const double Spare = (Drift > 0. ? Right - U.D : Left + U.D) - U.Half.Y;
        if (FMath::Abs(Drift) > 140. && Spare < FMath::Abs(Drift) * .36)
        {
            const double Scale = FMath::Clamp(Spare / FMath::Abs(Drift) + .46, .44, .82);
            U.Pace = FMath::Min(U.Pace, FMath::Max(Fast * Scale, 510.));
        }
    }
    Steer(U, L);
    // It shuts the street: the last bit across it, if there is room for that.
    if (U.Part == EPart::Hold && U.Stop - U.S < 520. && Fast > 90. && FMath::Abs(Off) < 36.)
    {
        double Left = 0., Right = 0.;
        L.Room(U.S, Left, Right);
        if (Left + U.D > 480. && !Anybody(U.At, Way, 700., U.Half.X, .8, U.Id, false)) U.Wheel = -1.;
    }

    // It wants to go and does not: back a little, and another way.
    if (Now - U.BackedAt > 14.) U.Backed = 0;
    const bool bAtHim = HisPace < 150. && !(Him.bLost && Him.bSpread) && FVector2D::Distance(U.At, Him.At) < 1500.;       // where it wanted to be: that one waits
    if (U.Goes.Size()>540. && Now-U.BackedAt>1.5) U.bStuck = false;
    if (Ask.Pace < 250. || U.Goes.Size() > 60. || bAtHim) U.StoodAt = -1.;
    else if (U.StoodAt < 0.) U.StoodAt = Now;
    else if (Now - U.StoodAt > 1.1)
    {
        U.StoodAt = -1.;
        if (U.Backed >= 3) U.bStuck = true;
        else if (!RoomBehind || RoomBehind(U, 600.) > 160.)
        {
            // Pick the exit before backing. Prefer open tarmac on the same
            // road and avoid swinging into the next car in the queue.
            double Left = 0., Right = 0.;
            L.Room(U.S, Left, Right);
            const double Want = FMath::Clamp((U.Held - U.D) / 180., -1., 1.);
            double Best = -Never;
            for (double Sign : {-1., 1.})
            {
                const double Width = (Sign < 0. ? Left + U.D : Right - U.D) - U.Half.Y;
                double Score = FMath::Min(Width, 320.) + 70. * Sign * Want;
                if (U.Backed && U.BackSide * Sign < 0.) Score -= 115.;
                for (const FThing& T : Things)
                {
                    if (T.Id == U.Id) continue;
                    const FVector2D Here = T.At - U.At;
                    const double On = Here | Way, Across = (Way ^ Here) * Sign;
                    if (On < -600. || On > 1050. || FMath::Abs(Across) > 700.) continue;
                    double Length = 0., Breadth = 0.;
                    Reaches(T.Half, T.Way, Way, Length, Breadth);
                    const double Gap = Across - Breadth - U.Half.Y;
                    if (Across > 0. && On > -Length)
                        Score -= FMath::Clamp(295. - Gap, 0., 350.) * FMath::Clamp((1050. - On) / 500., .25, 1.);
                    if (On < -Length && Across < 0. && -Across < Breadth + U.Half.Y + 75.) Score -= 180.;
                }
                if (Score > Best)
                {
                    Best = Score;
                    U.BackSide = -Sign * FMath::Clamp((Width + 45.) / 230., .32, 1.);
                }
            }
            U.BackUntil = Now + (U.Backed == 0 ? 1.38 : 2.1);
            U.BackedAt = Now;
            ++U.Backed;
        }
        else U.StoodAt = Now - .6;
    }
}
