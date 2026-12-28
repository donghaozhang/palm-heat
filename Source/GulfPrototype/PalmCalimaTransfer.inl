// Centimetres in the coupe's model space. Positive lateral coordinates
// are distances toward the open side. Both exits run the same paths in
// reverse. The unmodified standing and driving poses own the endpoints.
namespace CalimaTransfer
{
struct FKey
{
    double Time;
    FVector P;
};

// A cubic with tangents measured in normalized seat time.
// Stop each axis at a reversal, so a planted foot cannot overshoot the
// pavement when the other foot starts climbing over the sill.
FVector Path(TConstArrayView<FKey> Keys, double T, double Side)
{
    const int N=Keys.Num();
    int I=1;
    while (I<N-1 && T>Keys[I].Time) ++I;
    const FKey& A=Keys[I-1];
    const FKey& B=Keys[I];
    const FKey& Prev=Keys[FMath::Max(0,I-2)];
    const FKey& Next=Keys[FMath::Min(N-1,I+1)];
    const double Step=B.Time-A.Time;
    const double U=FMath::Clamp((T-A.Time)/Step,0.,1.);
    const FVector Span=B.P-A.P;
    FVector Start=(B.P-Prev.P)*(Step/(B.Time-Prev.Time));
    FVector End=(Next.P-A.P)*(Step/(Next.Time-A.Time));
    for (int K=0; K<3; ++K)
    {
        if ((A.P[K]-Prev.P[K])*Span[K]<=0.) Start[K]=0.;
        if ((Next.P[K]-B.P[K])*Span[K]<=0.) End[K]=0.;
    }
    FVector Now=A.P+Span*(U*U*(3.-2.*U))+U*(1.-U)*((1.-U)*Start-U*End);
    Now.Y*=Side;
    return Now;
}

static const FKey Hips[]{
    {0.,{-39.,172.,99.}}, {0.14,{-38.,169.,91.}}, {0.27,{-32.,157.,77.}},
    {0.38,{-23.,134.,60.}}, {0.49,{-11.,101.,51.2}}, {0.56,{0.,78.,49.7}},
    {0.62,{13.2,58.3,46.8}}, {0.67,{30.5,45.,42.7}}, {0.7,{36.8,33.9,41.6}},
    {0.73,{39.4,22.1,40.4}}, {0.795,{40.3,6.8,39.7}}, {0.88,{40.2,0.,39.6}}};
// From the lowest spine joint to the head. Lean into the opening first,
// then back into the shape of the seat. Never pass through upright.
static const FKey Spine[]{
    {0.,{3.,-2.,56.}}, {0.16,{5.,-9.,56.}}, {0.25,{1.,-14.,56.}},
    {0.355,{-11.,-17.,54.}}, {0.45,{-22.,-16.,50.}}, {0.54,{-29.,-6.,48.5}},
    {0.6,{-30.1,-1.1,48.}}, {0.65,{-26.5,2.,49.9}}, {0.7,{-22.2,2.6,52.3}},
    {0.745,{-22.9,0.2,52.7}}, {0.79,{-23.1,-0.2,54.}}, {0.88,{-21.,0.,56.}}};
// Shoes. An ankle path, then the slope of the sole from ankle to ball
// (rise over run) with its heading in radians, negative toward the car.
// The leading shoe crosses the sill, stands on the cabin floor while the
// hips travel over it, then goes to the pedals.
static const FKey Lead[]{
    {0.,{-52.,172.,9.1}}, {0.1,{-52.,172.,9.1}}, {0.125,{-51.2,170.8,11.5}},
    {0.15,{-50.2,169.,13.8}}, {0.21,{-45.,145.,28.}}, {0.27,{-33.,122.,40.}},
    {0.325,{-14.,101.,45.}}, {0.38,{7.1,82.6,43.1}}, {0.405,{19.2,73.9,40.3}},
    {0.43,{29.8,63.6,38.}}, {0.475,{40.,59.,19.8}}, {0.585,{40.,59.,19.8}},
    {0.625,{46.7,51.7,35.1}}, {0.665,{61.4,29.9,35.}}, {0.69,{78.2,15.2,40.4}},
    {0.71,{90.9,9.1,41.1}}, {0.74,{97.2,0.,34.}}, {0.765,{102.9,-5.,29.3}},
    {0.82,{110.5,-9.1,23.8}}, {0.88,{111.,-9.,21.6}}};
static const FKey LeadTurn[]{
    {0.,{-0.495,-0.98,0.}}, {0.1,{-0.495,-0.98,0.}}, {0.16,{-1.1,-0.96,0.}},
    {0.23,{-0.75,-0.85,0.}}, {0.33,{-0.2,-0.547,0.}}, {0.38,{-0.081,-0.421,0.}},
    {0.42,{-0.399,-0.346,0.}}, {0.475,{-0.495,-0.22,0.}}, {0.585,{-0.495,-0.22,0.}},
    {0.63,{-0.528,-0.149,0.}}, {0.67,{-0.167,-0.006,0.}}, {0.7,{-0.198,0.129,0.}},
    {0.75,{0.214,0.116,0.}}, {0.8,{0.454,0.01,0.}}, {0.88,{0.29,0.,0.}}};
// The other ball of the foot holds its print on the pavement, heel up,
// until the leading shoe is down.
static const FKey Trail[]{
    {0.,{-29.,180.,9.1}}, {0.36,{-29.,180.,9.1}}, {0.4,{-28.9,179.5,9.9}},
    {0.44,{-28.5,178.2,11.9}}, {0.48,{-27.2,175.3,15.}}, {0.515,{-26.4,173.5,16.2}},
    {0.57,{-10.,145.3,24.5}}, {0.6,{5.6,125.,34.1}}, {0.625,{21.1,108.3,39.5}},
    {0.65,{32.1,93.5,42.6}}, {0.67,{39.,79.3,41.4}}, {0.69,{51.3,69.7,42.}},
    {0.715,{65.4,56.4,40.1}}, {0.74,{77.3,45.3,39.5}}, {0.77,{90.3,32.1,35.3}},
    {0.806,{102.3,16.3,28.1}}, {0.88,{111.,9.,21.6}}};
static const FKey TrailTurn[]{
    {0.,{-0.495,-0.98,0.}}, {0.36,{-0.495,-0.98,0.}}, {0.45,{-0.85,-0.92,0.}},
    {0.515,{-1.75,-0.8,0.}}, {0.57,{-0.94,-0.666,0.}}, {0.61,{-0.897,-0.323,0.}},
    {0.64,{-0.45,-0.143,0.}}, {0.67,{0.076,-0.228,0.}}, {0.7,{0.229,-0.077,0.}},
    {0.75,{0.169,-0.073,0.}}, {0.88,{0.1,0.,0.}}};
static const FKey Brace[]{
    {0.,{-26.,177.,98.}}, {0.22,{-27.,173.,83.}}, {0.34,{-24.,157.,68.}},
    {0.45,{-23.,132.,59.}}, {0.54,{-15.,116.,53.}}, {0.61,{-10.,93.,51.}},
    {0.7,{26.,66.,54.}}, {0.795,{57.,34.,61.}}, {0.88,{70.,19.5,71.}}};
static const FKey Inner[]{
    {0.,{-55.,164.,98.}}, {0.22,{-53.,145.,83.}}, {0.34,{-40.,111.,74.}},
    {0.43,{-22.,83.,68.}}, {0.545,{18.8,51.,64.}}, {0.64,{49.3,30.7,62.9}},
    {0.7,{63.4,18.,65.}}, {0.77,{62.4,1.9,67.}}, {0.88,{70.,-19.5,71.}}};
// The same way in and out with one more, shorter step. From the cabin floor
// to his own stance is 135 cm: a split, with the hips 75 cm from either shoe.
// Here the outside shoe comes down 20 cm from the sill, he rises over it and
// brings the other one out behind him. Only then does it step to his stance.
namespace Close
{
    static const FKey Hips[]{
        {0.,{-39.,172.,99.}}, {0.07,{-38.,170.,97.6}}, {0.14,{-35.,165.5,93.8}},
        {0.2,{-31.,157.5,89.}}, {0.27,{-26.,142.,80.5}}, {0.33,{-23.5,128.5,72.}},
        {0.38,{-20.,117.5,64.2}}, {0.44,{-14.5,106.5,56.6}}, {0.49,{-8.5,96.5,52.2}},
        {0.56,{0.,78.5,49.7}}, {0.62,{13.2,58.3,46.8}}, {0.67,{30.5,45.,42.7}},
        {0.7,{36.8,33.9,41.6}}, {0.73,{39.4,22.1,40.4}}, {0.795,{40.3,6.8,39.7}},
        {0.88,{40.2,0.,39.6}}};
    static const FKey Spine[]{
        {0.,{3.,-2.,56.}}, {0.16,{2.,-7.,56.}}, {0.25,{-3.,-12.,56.}},
        {0.355,{-13.,-16.5,54.}}, {0.45,{-22.,-16.,50.}}, {0.54,{-29.,-6.,48.5}},
        {0.6,{-30.1,-1.1,48.}}, {0.65,{-26.5,2.,49.9}}, {0.7,{-22.2,2.6,52.3}},
        {0.745,{-22.9,0.2,52.7}}, {0.79,{-23.1,-0.2,54.}}, {0.88,{-21.,0.,56.}}};
    static const FKey Lead[]{
        {0.,{-52.,172.,9.1}}, {0.15,{-52.,172.,9.1}}, {0.175,{-51.2,170.8,11.5}},
        {0.2,{-50.2,169.,13.8}}, {0.25,{-45.,147.,28.}}, {0.3,{-33.,123.5,40.}},
        {0.345,{-13.5,101.5,45.}}, {0.385,{7.1,82.6,43.1}}, {0.408,{19.2,73.9,40.3}},
        {0.432,{29.8,63.6,38.}}, {0.475,{40.,59.,19.8}}, {0.585,{40.,59.,19.8}},
        {0.625,{46.7,51.7,35.1}}, {0.665,{61.4,29.9,35.}}, {0.69,{78.2,15.2,40.4}},
        {0.71,{90.9,9.1,41.1}}, {0.74,{97.2,0.,34.}}, {0.765,{102.9,-5.,29.3}},
        {0.82,{110.5,-9.1,23.8}}, {0.88,{111.,-9.,21.6}}};
    static const FKey LeadTurn[]{
        {0.,{-0.495,-0.98,0.}}, {0.15,{-0.495,-0.98,0.}}, {0.205,{-1.1,-0.96,0.}},
        {0.265,{-0.75,-0.85,0.}}, {0.345,{-0.2,-0.547,0.}}, {0.385,{-0.081,-0.421,0.}},
        {0.422,{-0.399,-0.346,0.}}, {0.475,{-0.495,-0.22,0.}},
        {0.585,{-0.495,-0.22,0.}}, {0.63,{-0.528,-0.149,0.}}, {0.67,{-0.167,-0.006,0.}},
        {0.7,{-0.198,0.129,0.}}, {0.75,{0.214,0.116,0.}}, {0.8,{0.454,0.01,0.}},
        {0.88,{0.29,0.,0.}}};
    static const FKey Trail[]{
        {0.,{-18.1,128.2,9.1}}, {0.44,{-18.1,128.2,9.1}}, {0.485,{-17.2,127.2,11.3}},
        {0.53,{-15.3,125.6,14.1}}, {0.56,{-12.5,125.,22.5}}, {0.59,{-1.5,120.,32.5}},
        {0.62,{16.5,110.,38.8}}, {0.65,{32.1,93.5,42.6}}, {0.67,{39.,79.3,41.4}},
        {0.69,{51.3,69.7,42.}}, {0.715,{65.4,56.4,40.1}}, {0.74,{77.3,45.3,39.5}},
        {0.77,{90.3,32.1,35.3}}, {0.806,{102.3,16.3,28.1}}, {0.88,{111.,9.,21.6}}};
    static const FKey TrailTurn[]{
        {0.,{-0.495,-0.5,0.}}, {0.44,{-0.495,-0.5,0.}}, {0.485,{-0.7,-0.47,0.}},
        {0.53,{-1.1,-0.42,0.}}, {0.57,{-0.94,-0.38,0.}}, {0.61,{-0.897,-0.323,0.}},
        {0.64,{-0.45,-0.143,0.}}, {0.67,{0.076,-0.228,0.}}, {0.7,{0.229,-0.077,0.}},
        {0.75,{0.169,-0.073,0.}}, {0.88,{0.1,0.,0.}}};
    static const FKey Brace[]{
        {0.,{-26.,177.,98.}}, {0.1,{-26.,176.,94.}}, {0.22,{-23.,165.,86.}},
        {0.34,{-19.,142.,75.}}, {0.45,{-20.,124.,61.}}, {0.54,{-15.,116.,53.}},
        {0.61,{-10.,93.,51.}}, {0.7,{26.,66.,54.}}, {0.795,{57.,34.,61.}},
        {0.88,{70.,19.5,71.}}};
    static const FKey Inner[]{
        {0.,{-55.,164.,98.}}, {0.1,{-54.,158.,93.}}, {0.22,{-49.,139.,86.}},
        {0.34,{-37.,105.,77.}}, {0.43,{-21.,83.,68.}}, {0.545,{18.8,51.,64.}},
        {0.64,{49.3,30.7,62.9}}, {0.7,{63.4,18.,65.}}, {0.77,{62.4,1.9,67.}},
        {0.88,{70.,-19.5,71.}}};
}

// On the way out he does not turn to the car and back again. He faces the
// road, a little toward the opening, brings head and chest out over the shoe
// beside the sill, pushes off that knee, and the third step is the last one.
namespace Leave
{
    static const FKey Hips[]{
        {0.,{-41.,172.5,98.5}}, {0.05,{-41.,171.5,97.8}}, {0.1,{-39.,169.,95.9}},
        {0.15,{-36.5,163.,93.4}}, {0.2,{-32.5,153.5,90.}}, {0.27,{-28.5,141.,83.3}},
        {0.33,{-26.,130.5,75.2}}, {0.38,{-23.,120.,67.}}, {0.44,{-17.,108.5,58.}},
        {0.49,{-10.,97.,52.7}}, {0.56,{0.,78.5,49.7}}, {0.62,{13.2,58.3,46.8}},
        {0.67,{30.5,45.,42.7}}, {0.7,{36.8,33.9,41.6}}, {0.73,{39.4,22.1,40.4}},
        {0.795,{40.3,6.8,39.7}}, {0.88,{40.2,0.,39.6}}};
    static const FKey Spine[]{
        {0.,{4.,0.,56.}}, {0.16,{4.,1.,56.}}, {0.25,{1.,2.,55.5}},
        {0.355,{-6.,3.,53.5}}, {0.45,{-16.,2.,50.5}}, {0.5,{-21.,1.,49.5}},
        {0.54,{-26.5,-1.5,48.5}}, {0.6,{-30.1,-1.1,48.}}, {0.65,{-26.5,2.,49.9}},
        {0.7,{-22.2,2.6,52.3}}, {0.745,{-22.9,0.2,52.7}}, {0.79,{-23.1,-0.2,54.}},
        {0.88,{-21.,0.,56.}}};
    static const FKey Lead[]{
        {0.,{-54.9,149.8,9.1}}, {0.15,{-54.9,149.8,9.1}}, {0.175,{-53.6,149.6,11.3}},
        {0.2,{-51.4,149.4,13.8}}, {0.25,{-50.,138.,26.5}}, {0.3,{-38.,120.5,38.}},
        {0.345,{-14.,101.5,45.}}, {0.385,{7.1,82.6,43.1}}, {0.408,{19.2,73.9,40.3}},
        {0.432,{29.8,63.6,38.}}, {0.475,{40.,59.,19.8}}, {0.585,{40.,59.,19.8}},
        {0.625,{46.7,51.7,35.1}}, {0.665,{61.4,29.9,35.}}, {0.69,{78.2,15.2,40.4}},
        {0.71,{90.9,9.1,41.1}}, {0.74,{97.2,0.,34.}}, {0.765,{102.9,-5.,29.3}},
        {0.82,{110.5,-9.1,23.8}}, {0.88,{111.,-9.,21.6}}};
    static const FKey LeadTurn[]{
        {0.,{-0.495,-0.12,0.}}, {0.15,{-0.495,-0.12,0.}}, {0.175,{-0.7,-0.12,0.}},
        {0.205,{-1.05,-0.14,0.}}, {0.265,{-0.75,-0.3,0.}}, {0.345,{-0.2,-0.45,0.}},
        {0.385,{-0.081,-0.421,0.}}, {0.422,{-0.399,-0.346,0.}},
        {0.475,{-0.495,-0.22,0.}}, {0.585,{-0.495,-0.22,0.}}, {0.63,{-0.528,-0.149,0.}},
        {0.67,{-0.167,-0.006,0.}}, {0.7,{-0.198,0.129,0.}}, {0.75,{0.214,0.116,0.}},
        {0.8,{0.454,0.01,0.}}, {0.88,{0.29,0.,0.}}};
    static const FKey Trail[]{
        {0.,{-17.9,130.9,9.1}}, {0.44,{-17.9,130.9,9.1}}, {0.485,{-16.7,130.8,11.3}},
        {0.53,{-14.5,130.7,13.8}}, {0.56,{-16.5,128.5,21.5}}, {0.59,{-3.,121.,32.}},
        {0.62,{15.5,110.,38.8}}, {0.65,{32.1,93.5,42.6}}, {0.67,{39.,79.3,41.4}},
        {0.69,{51.3,69.7,42.}}, {0.715,{65.4,56.4,40.1}}, {0.74,{77.3,45.3,39.5}},
        {0.77,{90.3,32.1,35.3}}, {0.806,{102.3,16.3,28.1}}, {0.88,{111.,9.,21.6}}};
    static const FKey TrailTurn[]{
        {0.,{-0.495,-0.06,0.}}, {0.44,{-0.495,-0.06,0.}}, {0.485,{-0.7,-0.06,0.}},
        {0.53,{-1.05,-0.06,0.}}, {0.57,{-0.94,-0.18,0.}}, {0.61,{-0.897,-0.3,0.}},
        {0.64,{-0.45,-0.143,0.}}, {0.67,{0.076,-0.228,0.}}, {0.7,{0.229,-0.077,0.}},
        {0.75,{0.169,-0.073,0.}}, {0.88,{0.1,0.,0.}}};
    static const FKey Brace[]{
        {0.,{-39.,192.,98.}}, {0.1,{-36.,186.,93.}}, {0.2,{-27.,172.,85.}},
        {0.3,{-14.,151.,75.5}}, {0.38,{-6.,136.,68.5}}, {0.45,{-4.,124.,62.5}},
        {0.54,{-12.,114.,54.5}}, {0.61,{-10.,93.,51.}}, {0.7,{26.,66.,54.}},
        {0.795,{57.,34.,61.}}, {0.88,{70.,19.5,71.}}};
    static const FKey Inner[]{
        {0.,{-39.,150.,96.}}, {0.1,{-36.,150.,92.}}, {0.2,{-35.,134.,86.}},
        {0.3,{-33.,108.,78.}}, {0.36,{-29.,97.,73.}}, {0.43,{-20.,83.,67.5}},
        {0.545,{18.8,51.,64.}}, {0.64,{49.3,30.7,62.9}}, {0.7,{63.4,18.,65.}},
        {0.77,{62.4,1.9,67.}}, {0.88,{70.,-19.5,71.}}};
}

int32 GPalmCalimaClose = 2;
FAutoConsoleVariableRef CVarPalmCalimaClose(TEXT("palm.Calima.CloseStep"), GPalmCalimaClose,
    TEXT("1: beside the coupe his outside shoe comes down close to the sill, he rises over it and takes one more step to where he stands. 2 (default): and he leaves the car facing the road, in three steps. 0: one long step from the cabin floor to that place, and he turns to the car on the way out."));

// This exit is laid out for a man who faces the road.
bool Leaving=false;

struct FWay
{
    TConstArrayView<FKey> Hips, Spine, Lead, LeadTurn, Trail, TrailTurn, Brace, Inner;
    FVector Mark;       // where the outside shoe is when he stands there
    bool Close, Out;
};

FWay Way(bool Out)
{
    if (Out)
        return {Leave::Hips,Leave::Spine,Leave::Lead,Leave::LeadTurn,Leave::Trail,Leave::TrailTurn,Leave::Brace,Leave::Inner,{-31.,195.,1.7},true,true};
    if (GPalmCalimaClose)
        return {Close::Hips,Close::Spine,Close::Lead,Close::LeadTurn,Close::Trail,Close::TrailTurn,Close::Brace,Close::Inner,{-20.7,167.6,1.7},true,false};
    return {Hips,Spine,Lead,LeadTurn,Trail,TrailTurn,Brace,Inner,FVector::ZeroVector,false,false};
}
constexpr double Level=-.495;

// The balls of the feet are this far over the ground in level shoes.
constexpr double Tread=1.7;

// A bone in the space of the figure. The pose is held bone by bone in the
// space of each parent.
FTransform Held(const FReferenceSkeleton& Ref, const TArray<FTransform>& Pose, FName Bone)
{
    FTransform At=FTransform::Identity;
    for (int32 I=Ref.FindBoneIndex(Bone); Pose.IsValidIndex(I); I=Ref.GetParentIndex(I)) At=At*Pose[I];
    return At;
}

double LowShoe(const FReferenceSkeleton& Ref, const TArray<FTransform>& Pose)
{
    return FMath::Min(Held(Ref,Pose,TEXT("ball_l")).GetLocation().Z,Held(Ref,Pose,TEXT("ball_r")).GetLocation().Z);
}

// Which way the knee points now, square to the line from hip to ankle.
FVector Bent(const FVector& Hip, const FVector& Knee, const FVector& Ankle)
{
    return FVector::VectorPlaneProject(Knee-Hip,(Ankle-Hip).GetSafeNormal()).GetSafeNormal();
}

// The way a sole points: its slope, then its heading.
FVector Along(const FVector& Turn)
{
    return FVector(FMath::Cos(Turn.Y),FMath::Sin(Turn.Y),Turn.X).GetSafeNormal();
}

// Rest the figure on its shoes at the door, not on its root. The root
// was up to five centimetres high, and he fell that far at the handover.
void Stand(FTransform& Stance, const FTransform& Model, double Ground, double Low, double Most=12.)
{
    const double Off=Ground+Tread-Low-(Stance*Model).GetLocation().Z;
    if (FMath::Abs(Off)<Most) Stance.AddToTranslation(Model.InverseTransformVectorNoScale(FVector(0.,0.,Off)));
}

// How far each ball of the foot is off its height in the standing pose, at
// the start of the two steps and at the door: one shoe is up on a kerb and
// the other down on the road, or it was in the air as he stopped to get in.
double Raise[2][2]={};

// Stand him on the ground under each of his shoes. The hips go by the lower
// shoe, so no leg has to reach further than it does. By the edge of a kerb
// his capsule stands on the kerb: it says nothing about his feet.
template <typename FJoint, typename FLook>
void Settle(FTransform& Stance, const FTransform& Model, int Spot, double Middle, const FJoint& Joint, const FLook& Look)
{
    const FTransform Place=Stance*Model;
    double Floor[2];
    for (int Leg=0; Leg<2; ++Leg)
    {
        Raise[Spot][Leg]=0.;
        Floor[Leg]=-UE_BIG_NUMBER;
        for (const TCHAR* Name : {Leg ? TEXT("foot_r") : TEXT("foot_l"),Leg ? TEXT("ball_r") : TEXT("ball_l")})
        {
            FVector At=Place.TransformPosition(Joint(Name));
            At.Z=Middle;
            FHitResult Hit;
            if (Look(At,Hit) && Hit.ImpactNormal.Z>.65f && FMath::Abs(Hit.ImpactPoint.Z-Middle)<40.) Floor[Leg]=FMath::Max(Floor[Leg],double(Hit.ImpactPoint.Z));
        }
        if (Floor[Leg]==-UE_BIG_NUMBER) Floor[Leg]=Middle;
    }
    const double Low=FMath::Min(Joint(TEXT("ball_l")).Z,Joint(TEXT("ball_r")).Z);
    const double Off=FMath::Min(Floor[0],Floor[1])+Tread-Low-Place.GetLocation().Z;
    if (FMath::Abs(Off)>=40.) return;
    Stance.AddToTranslation(Model.InverseTransformVectorNoScale(FVector(0.,0.,Off)));
    for (int Leg=0; Leg<2; ++Leg)
    {
        const double Up=Floor[Leg]+Tread-Place.TransformPosition(Joint(Leg ? TEXT("ball_r") : TEXT("ball_l"))).Z-Off;
        if (Up>2.5 ? Up<30. : Up<-2.5 && Up>-60.) Raise[Spot][Leg]=Up;
    }
}

// How high the ground is under the print beside the sill, over the road under
// the tyres. The edge of a kerb may run between that print and his stance.
double Beside=0.;

template <typename FLook>
void Underfoot(const FTransform& Model, double Side, double Middle, const FLook& Look)
{
    Beside=0.;
    constexpr double Held=.3;       // that shoe is down
    const FWay W=Way(Leaving);
    if (!W.Close) return;
    const FVector Ankle=Path(W.Trail,Held,Side);
    double Top=-UE_BIG_NUMBER;
    for (const FVector& Spot : {Ankle,Ankle+16.7*Along(Path(W.TrailTurn,Held,Side))})
    {
        FVector At=Model.TransformPosition(FVector(Spot.X,Spot.Y,0.));
        At.Z=Middle;
        FHitResult Hit;
        if (Look(At,Hit) && Hit.ImpactNormal.Z>.65f && FMath::Abs(Hit.ImpactPoint.Z-Middle)<40.)
            Top=FMath::Max(Top,Model.InverseTransformPosition(Hit.ImpactPoint).Z);
    }
    Beside=FMath::Abs(Top)<40. ? Top : 0.;
    UE_LOG(LogTemp,Display,TEXT("PALM_CALIMA_STEP close=%d out=%d side=%.0f ground=%.1f"),GPalmCalimaClose,int32(Leaving),Side,Beside);
}

// The door sweeps up in front of him, out to 133 cm from the middle of the
// car. An arm still swung forward from his run would be in its way: hold the
// wrist the length of a hand outside of that until the door has gone by.
void DrawBack(UPoseableMeshComponent* Rider, const FTransform& Root, float Side, double Ready)
{
    constexpr double Lane=153., Soft=8.;
    if (Ready<=0.) return;
    const double Line=Lane-60.*(1.-Ready);
    const auto Point=[&](FName Name) { return Root.TransformPosition(Rider->GetBoneTransformByName(Name,EBoneSpaces::ComponentSpace).GetLocation()); };
    for (int Arm=0; Arm<2; ++Arm)
    {
        const FName Upper=Arm ? TEXT("upperarm_r") : TEXT("upperarm_l"), Fore=Arm ? TEXT("lowerarm_r") : TEXT("lowerarm_l"),
            Hand=Arm ? TEXT("hand_r") : TEXT("hand_l");
        if (Rider->GetBoneIndex(Upper)==INDEX_NONE || Rider->GetBoneIndex(Fore)==INDEX_NONE || Rider->GetBoneIndex(Hand)==INDEX_NONE) continue;
        FVector Wrist=Point(Hand);
        const double Past=Side*Wrist.Y-Line;
        if (Past>=Soft) continue;
        const FVector Elbow=Bent(Point(Upper),Point(Fore),Wrist);
        Wrist.Y=Side*(Line+FMath::Square(FMath::Max(0.,Past+Soft))/(4.*Soft));
        PlaceLimb(Rider,Upper,Fore,Hand,Wrist,Elbow);
    }
}

// The walk ends a short way from the mark. Cover that in two steps, the
// outside shoe first. The other keeps its print and lifts only its heel
// before it leaves, so neither of them glides.
void Shuffle(UPoseableMeshComponent* Rider, FTransform& Root, const FTransform& From, const FTransform& To,
    float Side, float Time)
{
    constexpr auto Space=EBoneSpaces::ComponentSpace;
    for (const TCHAR* Joint : {TEXT("foot_l"),TEXT("foot_r"),TEXT("ball_l"),TEXT("ball_r")})
    {
        if (Rider->GetBoneIndex(Joint)==INDEX_NONE) return;
    }
    const double Far=FMath::Min(1.,FVector::Dist2D(From.GetLocation(),To.GetLocation())/60.);
    Root.AddToTranslation(FVector(0.,0.,-6.5*Far*FMath::Sin(Ramp(Time,0.f,1.f)*PI)));
    Rider->SetRelativeTransform(Root);
    const FVector Front=Root.TransformVectorNoScale(FVector::YAxisVector);
    const FQuat Into=Root.GetRotation().Inverse();
    const double Easy=FMath::Min(1.,6.*FMath::Min(Time,1.f-Time));      // the knees as he stands at either end
    const auto Joint=[&](const TCHAR* Name) { return Root.TransformPosition(Rider->GetBoneTransformByName(Name,Space).GetLocation()); };
    for (int Leg=0; Leg<2; ++Leg)
    {
        const FName Heel=Leg ? TEXT("foot_r") : TEXT("foot_l"), Toe=Leg ? TEXT("ball_r") : TEXT("ball_l");
        const FTransform Foot=Rider->GetBoneTransformByName(Heel,Space), Ball=Rider->GetBoneTransformByName(Toe,Space);
        FTransform A=Foot*From, B=Foot*To, BallA=Ball*From, BallB=Ball*To;
        for (FTransform* Part : {&A,&BallA}) Part->AddToTranslation(FVector(0.,0.,Raise[0][Leg]));
        for (FTransform* Part : {&B,&BallB}) Part->AddToTranslation(FVector(0.,0.,Raise[1][Leg]));
        const bool Outside=(Leg==0)==(Side<0.f);
        const float Off=Outside ? .09f : .46f, Long=Outside ? .45f : .48f;
        const double Step=Ramp(Time,Off,Off+Long), Gap=FVector::Distance(BallA.GetLocation(),BallB.GetLocation());
        const FQuat Flat=FQuat::Slerp(A.GetRotation(),B.GetRotation(),Step);
        const FVector Sole=Flat.RotateVector(A.GetRotation().UnrotateVector(BallA.GetLocation()-A.GetLocation()));
        const double Peel=.7*FMath::Min(1.,Gap/60.)*Ramp(Time,FMath::Max(Off-.26f,0.f),Off+.05f)*(1.f-Ramp(Time,Off,Off+.75f*Long));
        const FQuat Tilt(FVector::CrossProduct(FVector::UpVector,Sole).GetSafeNormal(),Peel);
        FVector Print=FMath::Lerp(BallA.GetLocation(),BallB.GetLocation(),Step);
        Print.Z+=FMath::Min(8.,.34*Gap)*FMath::Sin(Step*PI);
        const TCHAR* const Thigh=Leg ? TEXT("thigh_r") : TEXT("thigh_l");
        const TCHAR* const Calf=Leg ? TEXT("calf_r") : TEXT("calf_l");
        const FVector Knee=FMath::Lerp(Bent(Joint(Thigh),Joint(Calf),Root.TransformPosition(Foot.GetLocation())),Front,GPalmCalimaClose ? Easy*FMath::Min(1.,Gap/8.) : Easy);
        PlaceLimb(Rider,Thigh,Calf,Heel,Print-Tilt.RotateVector(Sole),Knee);
        FTransform Shoe=Rider->GetBoneTransformByName(Heel,Space);
        Shoe.SetRotation((Into*Tilt*Flat).GetNormalized());
        Rider->SetBoneTransformByName(Heel,Shoe,Space);
        FTransform Tip=Rider->GetBoneTransformByName(Toe,Space);
        Tip.SetRotation((Into*FQuat::Slerp(BallA.GetRotation(),BallB.GetRotation(),Step)).GetNormalized());
        Rider->SetBoneTransformByName(Toe,Tip,Space);
    }
    if (!Leaving) DrawBack(Rider,Root,Side,Ramp(Time,0.f,.8f));
}

// Curb is the height of the pavement at the door over the road under the
// tyres. Whatever is still outside the car stands on that. Door and
// Standing are how he stands beside the car, before or after. Stepped: he
// has come there in the two steps, which end with his shoes on the ground.
void Pose(UPoseableMeshComponent* Rider, FTransform& Root, float Side, float Phase, double Curb, bool Stepped, bool Out,
    const FTransform& Door, const TArray<FTransform>& Standing)
{
    const float Hold=1.f-Ramp(Phase,.82f,.94f), Join=Ramp(Phase,0.f,.16f), Weight=Join*Hold;
    const double Wary=Out ? 0. : (Stepped ? 1. : Ramp(Phase,0.f,.04f))*(1.-Ramp(Phase,.09f,.16f));
    if (Weight<=.0001f)
    {
        DrawBack(Rider,Root,Side,Wary);
        return;
    }
    constexpr auto Space=EBoneSpaces::ComponentSpace;
    auto Bone=[&](FName Name) { return Rider->GetBoneTransformByName(Name,EBoneSpaces::ComponentSpace); };
    auto Point=[&](FName Name) { return Root.TransformPosition(Bone(Name).GetLocation()); };
    const auto Outdoors=[Curb](FVector P, double Near, double Far)
    {
        P.Z+=Curb*FMath::SmoothStep(Near,Far,FMath::Abs(P.Y));
        return P;
    };
    const bool Left=Side<0.f;
    const FWay W=Way(Out);
    for (const TCHAR* Joint : {TEXT("pelvis"),TEXT("spine_01"),TEXT("head"),
                              TEXT("foot_l"),TEXT("foot_r"),TEXT("ball_l"),TEXT("ball_r")})
    {
        if (Rider->GetBoneIndex(Joint)==INDEX_NONE) return;
    }

    // Up a kerb his hips follow once the first shoe is on it. Down from one
    // they give way before that shoe has to reach the road.
    const double Rise=Beside+(Curb-Beside)*(1.f-(Curb>Beside+3. ? Ramp(Phase,-.08f,.34f) : Ramp(Phase,.14f,.42f)));
    const auto Carried=[&](FVector P)
    {
        if (!W.Close) return Outdoors(P,98.,166.);
        P.Z+=Rise*FMath::SmoothStep(92.,140.,FMath::Abs(P.Y));
        return P;
    };
    if (W.Out)
    {
        // Turn him to the opening about his own hips.
        const FVector Hip=Point(TEXT("pelvis"));
        const double Veer=FMath::DegreesToRadians(22.)*Ramp(Phase,.03f,.3f)*(1.f-Ramp(Phase,.56f,.8f));
        Root.SetRotation(FQuat(FVector::UpVector,Side*Veer)*Root.GetRotation());
        Root.AddToTranslation(Hip-Point(TEXT("pelvis")));
        Rider->SetRelativeTransform(Root);
    }

    // Rotate to the road before dropping below the roof rail. Translate
    // the whole rig, never the bones of the arms or legs individually.
    Root.AddToTranslation((Carried(Path(W.Hips,Phase,Side))-Point(TEXT("pelvis")))*Weight);
    Rider->SetRelativeTransform(Root);
    FTransform Lumbar=Bone(TEXT("spine_01"));
    const FVector Neck=Point(TEXT("head"))-Root.TransformPosition(Lumbar.GetLocation());
    const FVector Aim=FMath::Lerp(Neck,Path(W.Spine,Phase,Side),Weight);
    const FQuat Bow=FQuat::FindBetweenNormals(
        Root.InverseTransformVectorNoScale(Neck).GetSafeNormal(),
        Root.InverseTransformVectorNoScale(Aim).GetSafeNormal());
    Lumbar.SetRotation((Bow*Lumbar.GetRotation()).GetNormalized());
    Rider->SetBoneTransformByName(TEXT("spine_01"),Lumbar,Space);

    // Keep the near knee below the raised latch, then turn it toward
    // the steering column only after the heel is over the sill.
    const FReferenceSkeleton& Ref=Rider->GetSkinnedAsset()->GetRefSkeleton();
    const FQuat Into=Root.GetRotation().Inverse();
    for (int Leg=0; Leg<2; ++Leg)
    {
        const bool Outside=(Leg==0)==Left;
        const FName Thigh=Leg ? TEXT("thigh_r") : TEXT("thigh_l"), Calf=Leg ? TEXT("calf_r") : TEXT("calf_l");
        const FName Heel=Leg ? TEXT("foot_r") : TEXT("foot_l"), Toe=Leg ? TEXT("ball_r") : TEXT("ball_l");
        const FQuat Initial=Bone(Heel).GetRotation(), Tip=Bone(Toe).GetRotation();
        const FVector Shoe=Bone(Toe).GetLocation()-Bone(Heel).GetLocation();
        const double Long=Shoe.Size();
        const FVector Front=Shoe.GetSafeNormal();
        const bool Again=Outside && W.Close;       // this shoe has a print beside the sill, too
        // The ball of the foot as the tables have it.
        const auto Step=[&](double T, FVector& Turn)
        {
            Turn=Path(Outside ? W.TrailTurn : W.LeadTurn,T,Side);
            FVector Ankle=Path(Outside ? W.Trail : W.Lead,T,Side);
            if (Again) Ankle.Z+=Beside*FMath::SmoothStep(92.,118.,FMath::Abs(Ankle.Y));
            else Ankle=Outdoors(Ankle,92.,150.);
            return Ankle+Long*Along(Turn);
        };
        FVector Turn, Began;
        const FVector First=Step(0.,Began);
        FVector Print=Step(Phase,Turn);
        // He stands where his own steps have brought him. That print holds
        // until the shoe is in the air; only there it joins the tables. One
        // far from theirs, as of a running man, goes over to them at once.
        FTransform HeelAt=Held(Ref,Standing,Heel)*Door, BallAt=Held(Ref,Standing,Toe)*Door;
        for (FTransform* Part : {&HeelAt,&BallAt}) Part->AddToTranslation(FVector(0.,0.,Raise[1][Leg]*(Stepped ? 1.f : Ramp(Phase,0.f,.1f))));
        const FVector Stood=BallAt.GetLocation()-HeelAt.GetLocation(), Off=BallAt.GetLocation()-First;
        const FVector Miss=Again ? BallAt.GetLocation()-FVector(W.Mark.X,Side*W.Mark.Y,W.Mark.Z+Curb) : Off;
        const bool Near=Miss.SizeSquared2D()<FMath::Square(35.) && FMath::Abs(Miss.Z)<30.;
        const double Gone=!Near ? Join : Again ? Ramp(Phase,.015f,W.Out ? .21f : .185f) : Outside ? Ramp(Phase,.515f,.615f) :
            W.Close ? Ramp(Phase,.2f,.32f) : Ramp(Phase,.15f,.28f);
        const double Keep=1.-Gone;
        Turn.X+=Keep*(Stood.Z/FMath::Max(1.,Stood.Size2D())-Began.X);
        Turn.Y+=Keep*FMath::FindDeltaAngleRadians(Began.Y,FMath::Atan2(Stood.Y,Stood.X));
        Print+=Keep*Off;
        if (Again)
        {
            // The step between the two prints. He pushes off with the ball of the foot.
            Print.Z+=FMath::Sin(Gone*PI)*(6.+FMath::Min(10.,.6*FMath::Abs(Off.Z)));
            Turn.X-=(.62+.5*FMath::Min(1.,FMath::Abs(Off.Z)/15.))*Ramp(Phase,.02f,.11f)*(1.f-(W.Out ? Ramp(Phase,.19f,.32f) : Ramp(Phase,.17f,.285f)));
        }
        const FVector Goal=Along(Turn);

        const double Pass=Outside ? Ramp(Phase,.52f,.613f)*(1.f-Ramp(Phase,.65f,.735f)) : 0.;
        const FVector Pole(1.,Side*((Outside ? .34 : -.34)-.33*Pass),.42+.36*Pass);
        PlaceLimb(Rider,Thigh,Calf,Heel,Print-Long*Goal,
            FMath::Lerp(Bent(Point(Thigh),Point(Calf),Point(Heel)),Pole.GetSafeNormal(),double(Join)),Hold);

        const auto Swung=[&](const FVector& To, const FQuat& From) { return FQuat::FindBetweenNormals(Front,Into.RotateVector(To))*From; };
        // On the ground a shoe turns about the upright, or it would stand on its edge.
        const double Flat=Again ? 1.-Ramp(Phase,.515f,.615f) : Keep;
        const FQuat Swivel=Again ? FQuat(FVector::UpVector,FMath::FindDeltaAngleRadians(FMath::Atan2(Stood.Y,Stood.X),Turn.Y)) : FQuat::Identity;
        const FQuat Planted=Into*FQuat::FindBetweenNormals(Swivel.RotateVector(Stood.GetSafeNormal()),Goal)*Swivel*HeelAt.GetRotation();
        FTransform Foot=Bone(Heel);
        Foot.SetRotation(FQuat::Slerp(Initial,FQuat::Slerp(Swung(Goal,Initial),Planted,Flat),Hold).GetNormalized());
        Rider->SetBoneTransformByName(Heel,Foot,Space);
        // When the heel is up, the toes stay flat and bend at the ball.
        const FVector Floor=Along(FVector(FMath::Max(Turn.X,Level),Turn.Y,0.));
        FTransform Ball=Bone(Toe);
        Ball.SetRotation(FQuat::Slerp(Ball.GetRotation(),FQuat::Slerp(Swung(Floor,Tip),Into*Swivel*BallAt.GetRotation(),Flat),Hold).GetNormalized());
        Rider->SetBoneTransformByName(Toe,Ball,Space);
    }

    // Keep the outside elbow behind the moving door. The inside arm
    // passes over the first thigh, not straight through the raised knee.
    for (int Arm=0; Arm<2; ++Arm)
    {
        const bool Outside=(Arm==0)==Left;
        const FName Upper=Arm ? TEXT("upperarm_r") : TEXT("upperarm_l"), Fore=Arm ? TEXT("lowerarm_r") : TEXT("lowerarm_l"),
            Hand=Arm ? TEXT("hand_r") : TEXT("hand_l");
        if (Rider->GetBoneIndex(Upper)==INDEX_NONE || Rider->GetBoneIndex(Fore)==INDEX_NONE || Rider->GetBoneIndex(Hand)==INDEX_NONE) continue;
        // Never ask for more than the arm has. The elbow snapped straight.
        const FVector Shoulder=Point(Upper), Elbow=Point(Fore);
        const FVector Ask=Carried(Path(Outside ? W.Brace : W.Inner,Phase,Side))-Shoulder;
        const double Reach=.95*(FVector::Distance(Shoulder,Elbow)+FVector::Distance(Elbow,Point(Hand)));
        PlaceLimb(Rider,Upper,Fore,Hand,Shoulder+Ask.GetClampedToMaxSize(Reach),
            FVector(-1.,Side*(Outside ? .46 : -.45),-.65),Weight);
    }
    DrawBack(Rider,Root,Side,Wary);
}
}
