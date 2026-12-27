#pragma once

#include "CoreMinimal.h"

/**
 * A chase as the police drive it: who of them does what, and how each car is driven.
 *
 * Nothing in here knows an actor. Cars and people come in as boxes on a plane (X and Y of the world, centimetres, seconds; aside is positive to the right),
 * and what goes out for each police car is a wheel, a pace and a hand brake. So it can be tried out without the engine. PalmPoliceChase.cpp fetches the one
 * and does the other, puts cars on the road where nobody sees it, and says on the radio what is written down here.
 */
struct FPalmChase
{
    /** What a car is there for. Tail: behind him. Flank: beside him, and into him if the stars allow. Front: before him, slower and slower.
        Cut: out of a side street just before he comes by. Block: across his road at a crossing. Hold: he is on foot, it shuts the street. Seek: they have lost him. */
    enum class EPart : uint8 { None, Tail, Flank, Front, Cut, Block, Hold, Seek };
    static const TCHAR* Say(EPart Part);

    static constexpr double Never = 1.e9;
    static FVector2D RightOf(const FVector2D& Way) { return FVector2D(-Way.Y, Way.X); }
    static FVector2D Turned(const FVector2D& Way, double By);
    /** Degrees from one way to another, to the right positive. */
    static double Between(const FVector2D& From, const FVector2D& To);
    /** How long a box is along a way, and how wide across it, each from its middle. */
    static void Reaches(const FVector2D& Half, const FVector2D& Way, const FVector2D& Along, double& Long, double& Wide);

    // ---- the streets ----

    struct FLane
    {
        FVector2D A, B, Way;            // from A to B
        double Long = 0.;
        double Right = 120., Left = 120.;       // from its middle, how far the flank of a car may go
        int32 Next[4] = { -1, -1, -1, -1 };
        int32 Back = -1;                // the one beside it that goes the other way
        int32 To = -1;                  // the crossing at its end
        bool bLeaves = false;           // it leads out of the city
    };
    struct FCross { FVector2D At; double Reach = 0.; };

    struct FStreets
    {
        TArray<FLane> Lanes;
        TArray<FCross> Crosses;

        /** The lane nearest to a place, of those that go about as Goes does if that is given. -1: none within Wide of its middle and Past beyond its ends. */
        int32 Nearest(const FVector2D& At, const FVector2D* Goes, double Wide, double Past, double& Along, double& Aside) const;
        void Where(int32 Lane, const FVector2D& At, double& Along, double& Aside) const;
        /** The lanes from one place to another, both of them among it, and how far that is; -1: no way. bAbout: it may turn about where it is, then the first is the lane beside. */
        double Route(int32 From, const FVector2D& At, int32 To, double AlongTo, bool bAbout, TArray<int32>& Out) const;
        bool GoesStraight(int32 Lane) const;
        /** Of those that follow a lane the one that goes on most like this; -1: none does. */
        int32 GoesOn(int32 Lane, const FVector2D& Goes) const;
    };

    /** A way to drive: lanes and the bends between them. */
    struct FLine
    {
        struct FPoint
        {
            FVector2D At;
            double S = 0., Left = 120., Right = 120.;
            double Bend = 0.;           // the radius of the bend it lies in, to the right positive; 0: straight
        };
        TArray<FPoint> P;

        void Lay(const FStreets& Map, const TArray<int32>& Lanes, double From, double To);
        void Straight(const FVector2D& From, const FVector2D& Way, double Long, double Left, double Right);
        double Long() const { return P.Num() > 0 ? P.Last().S : 0.; }
        void At(double S, FVector2D& Where, FVector2D& Way) const;
        void Room(double S, double& Left, double& Right) const;
        /** The place on it nearest to Where, between From and To. False: it has no points. */
        bool Find(const FVector2D& Where, double From, double To, double& S, double& Aside) const;

    private:
        void Add(const FVector2D& At, double Left, double Right, double Bend);
        int32 Before(double S) const;
    };

    // ---- what stands and moves there ----

    struct FThing
    {
        enum EKind : uint8 { Car, Police, Man, Wall };
        FVector2D At, Way = FVector2D(1., 0.), Goes, Half = FVector2D(230., 95.);
        int32 Id = 0;
        EKind Kind = Car;
    };
    TArray<FThing> Things;              // without him, unless he is lost and bSpread: then his car, or he himself, is one of them

    struct FHim
    {
        FVector2D At, Way = FVector2D(1., 0.), Goes, Half = FVector2D(230., 95.);
        double Turns = 0.;              // radians a second
        int32 Level = 0;
        bool bDrives = false;           // otherwise he is on foot
        bool bLost = false;             // nobody sees him: At is where somebody saw him last, and Goes is nothing
        FVector2D Runs;                 // on foot: how fast and which way, as far as they know. Nothing: they come to where he is and stop there
        bool bSpread = false;           // lost: one looks where he was seen last and the others where he can have gone from there, not all of them there
    } Him;

    // ---- the police ----

    struct FUnit
    {
        int32 Id = 0;
        FVector2D At, Way = FVector2D(1., 0.), Goes, Half = FVector2D(230., 90.);
        double Turns = 0.;
        double Grip = 900., Lock = 34., Axles = 285., Brakes = 1100., Top = 2950.;
        bool bHere = false;             // out on the street; otherwise it waits to be sent for
        bool bHeavy = false;            // too wide and slow to go beside him
        double Nerve = .5;              // 0 to 1: who drives it

        // What comes out.
        double Wheel = 0., Pace = 0., Bend = 0.;       // Bend: how its way curves from here on, 1/cm, to the right
        bool bHand = false;

        // What it is about.
        EPart Part = EPart::None;
        double Since = 0.;              // so long it has had this part
        int32 Rank = 0;                 // the how-manieth of those behind him
        double Side = -1.;              // on his left -1, on his right 1
        double Gap = 0.;                // by the road from its nose to his tail; less than nothing: it is beside him or ahead
        double Due = -1.;               // seconds until it is where it wants to be, as far as it knows
        bool bThere = false;            // and it is
        double ReadyAt = 0.;            // not before then it can be somewhere else
        bool bFar = false;              // of no use where it is: too far off, or one of too many behind him
        bool bStuck = false;            // it has tried everything

        // Road distance to a target on a different street can be many
        // blocks even when our bumper is already at the junction. Stay on
        // that assignment until it is released by ShareOut / PlanBlock.
        bool AtCrossing() const
        {
            return bHere && (Part == EPart::Cut || (Part == EPart::Block && !bLets));
        }
        bool Available(double Now) const
        {
            return Now >= ReadyAt && (!bHere || (!AtCrossing() && (bFar || bStuck)));
        }

        enum EPush : uint8 { Comes, Beside, Swings, Shoves, Drops };
        EPush Push = Comes;
        double PushAt = 0., PushNext = 0.;
        int32 Pushes = 0;

        // The way it takes.
        bool bOn = false;               // on his own line, the same way as he
        FLine Line;                     // otherwise this one
        double S = 0., D = 0.;          // where on it
        double Stop = -1.;              // its way ends there
        double Held = 0.;               // how far aside from the line it means to be
        double LookAt = 0., Most = 0.;  // when it looks again what is before it, and the pace that is good until then
        int32 Lane = -1;
        double Along = 0.;
        int32 Cross = -1, Out = -1;     // Cut, Block: at which crossing, and the lane it comes out by
        double Meets = 0.;              // where its line comes to his
        FVector2D Aims;                 // Hold, Seek: the place its way was laid for
        bool bLets = false;             // Cut: it is too late to be before him and lets him pass. Block: he is through. Seek: nobody is there, it looks round the blocks

        enum EAbout : uint8 { None, Rolls, Slides, Catches, Arcs, Backs };
        EAbout About = None;
        double AboutAt = 0., AboutSide = -1., AboutFor = 0., TurnedAt = 0., Turned = 0.;
        int32 AboutLane = -1, Abouts = 0;
        double StoodAt = -1., BackUntil = -1., BackSide = 0., BackedAt = -100.;
        int32 Backed = 0;
    };
    TArray<FUnit> Units;

    FStreets Streets;

    /** How far a car of theirs could go backwards, up to Most; asked before it does. Not given: all of it. */
    TFunction<double(const FUnit& U, double Most)> RoomBehind;

    /** Where he is now. Each frame, before the cars are driven. */
    void See(double Now);
    /** Who does what. A few times a second. */
    void Think(double Now);
    /** The wheel and the pace of one car. Each step. */
    void Drive(FUnit& U, double Now);

    struct FPlace { FVector2D At, Way; double Pace = 0.; EPart Part = EPart::Tail; int32 Lane = -1, Cross = -1; double Along = 0., Stop = 0., Due = 0.; };
    /** Where a car that is not here, or of no use where it is, could come from; the best first. Empty: not now. */
    void Places(const FUnit& U, double Now, TArray<FPlace>& Out) const;
    /** It has been put there. */
    void Put(FUnit& U, const FPlace& Place, double Now);
    /** Two cars across his road, so far ahead of him, with room for him between them: where they stand and which way they look. False: no road. */
    bool Barrier(double Ahead, const FVector2D& Half, FVector2D (&At)[2], FVector2D (&Way)[2]) const;
    /** This one stands there now, as part of such a thing. */
    void Stand(FUnit& U, double Now);
    /** It is not part of the chase any more. */
    void Gone(FUnit& U);

    /** So many cars belong to a chase, the truck among them. */
    static int32 Wanted(int32 Level) { return Level < 2 ? 0 : Level >= 5 ? 6 : Level + 1; }
    /** And so many of them stay behind and beside him. The others come out of side streets, or shut the road before him. */
    static int32 Heels(int32 Level) { return Level < 4 ? 2 : 3; }
    /** What its engine gives and where that ends: as good as a sports car near him, and more the further it is behind. */
    static void Engine(const FUnit& U, double& Motor, double& Top)
    {
        const double Pull = U.Part == EPart::Tail || U.Part == EPart::Flank || U.Part == EPart::Seek ? FMath::Clamp((U.Gap - 2200.) / 5000., 0., 1.) : 0.;
        Motor = FMath::Lerp(860., 1250., Pull);
        Top = FMath::Lerp(3150., 3500., Pull);
    }

    /** What has just happened, for the radio. Read and emptied by whoever says it. */
    enum class ENews : uint8 { Begins, Beside, Shove, Cut, Block, Through, Boxed, Lost, Foot };
    TArray<ENews> News;

    int32 HisLane = -1;
    double HisAlong = 0., HisAside = 0., HisS = 0., HisPace = 0.;
    FLine HisLine;                      // the lanes he came by, his own, and those he will most likely take
    int32 HisCross = -1;                // the next crossing before him, how far its middle is, and how soon he will be there
    double HisFar = 0., HisSoon = 0.;
    double TimeToBlock(double Now) const { return BlockCross < 0 ? -1. : BlockDue-Now; }
    int32 BlockCross = -1;              // where they shut the road, if they do

private:
    void FindHim(double Now);
    void FindUnit(FUnit& U) const;
    void ShareOut(double Now);
    void PlanBlock(double Now);
    void LayWay(FUnit& U, double Now);
    void Give(FUnit& U, EPart Part, double Now);
    double AsideAgo(double Now, double Ago) const;
    double SideRoom(double Side) const;
    /** So far he and they stay apart on either side where they shut the road. */
    double Opens() const { return Him.Half.Y + (Him.Level >= 5 ? 95. : Him.Level >= 4 ? 110. : 125.); }
    /** So many seconds before him it means to come out of a side street. */
    double LeadOf(const FUnit& U) const { return Him.Level < 3 ? 1.5 : Him.Level < 5 ? 1.15 + .3 * (1. - U.Nerve) : .95; }
    bool MayShove(const FUnit& U, double Now) const;
    /** So many seconds he needs for a way, if he goes on getting faster as he does. */
    double TimeFor(double Far) const;
    double Quick() const { return FMath::Clamp(FMath::Max(HisQuick, Him.Goes.Size()), 900., 2700.); }

    struct FAsk { double Pace = 0., Aside = 0., HisRoom = 45.; bool bTouch = false; };
    FAsk Asks(FUnit& U, double Now);
    bool GoesAbout(FUnit& U, double Off, double Now);
    bool BacksUp(FUnit& U, double Off) const;
    double Bends(const FUnit& U, const FLine& L) const;
    /** How far out one goes before the next bend, so as to take it in a wider sweep. */
    double Swings(const FUnit& U, const FLine& L) const;
    double Look(FUnit& U, const FLine& L, const FAsk& Ask);
    void Steer(FUnit& U, const FLine& L) const;
    /** One of their own comes by in the next seconds, too fast to pull out in front of it. */
    bool OneComes(const FUnit& U) const;
    bool Anybody(const FVector2D& At, const FVector2D& Way, double Ahead, double Aside, double Soon, int32 But, bool bMenOnly) const;

    TArray<int32> Came, Onward;         // the lanes he came by, the last one last; those he will take
    TArray<double> Looked;              // when one of them last went to look for him in each lane
    struct FWas { double At = -1.e9, Aside = 0.; } Was[32];
    int32 WasAt = 0;
    double HisQuick = 1300., HisGains = 0., HisLast = 0., SeenAt = -1.;      // how fast he is, all in all, and how much faster he gets
    double BlockDue = 0.;   // absolute time the suspect is expected at the chosen junction
    double BlockAt = -100., BlockAside = 0., BoxedAt = -1., BoxedSaid = -100.;
};
