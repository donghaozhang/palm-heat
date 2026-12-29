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
        {0.,{-39.,172.,99.}}, {0.07,{-38.,170.,97.6}}, {0.14,{-35.,165.5,93.4}},
        {0.2,{-31.,157.5,89.3}}, {0.27,{-26.,142.,81.3}}, {0.33,{-23.5,128.5,72.}},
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
        {0.2,{-50.2,169.,14.9}}, {0.25,{-45.,147.,26.8}}, {0.3,{-33.,123.5,40.}},
        {0.345,{-13.5,101.5,45.}}, {0.385,{7.1,82.6,43.1}}, {0.408,{19.2,73.9,40.3}},
        {0.432,{29.8,63.6,38.}}, {0.475,{40.,59.,19.8}}, {0.585,{40.,59.,19.8}},
        {0.625,{46.7,51.7,35.1}}, {0.665,{61.4,29.9,35.}}, {0.69,{78.2,15.2,40.4}},
        {0.71,{90.9,9.1,41.1}}, {0.74,{97.2,0.,34.}}, {0.765,{102.9,-5.,29.3}},
        {0.82,{110.5,-9.1,23.8}}, {0.88,{111.,-9.,21.6}}};
    static const FKey LeadTurn[]{
        {0.,{-0.495,-0.98,0.}}, {0.15,{-0.495,-0.98,0.}}, {0.205,{-1.1,-0.96,0.}},
        {0.275,{-0.78,-0.84,0.}}, {0.345,{-0.2,-0.547,0.}}, {0.385,{-0.081,-0.421,0.}},
        {0.422,{-0.399,-0.346,0.}}, {0.475,{-0.495,-0.22,0.}},
        {0.585,{-0.495,-0.22,0.}}, {0.63,{-0.528,-0.149,0.}}, {0.67,{-0.167,-0.006,0.}},
        {0.7,{-0.198,0.129,0.}}, {0.75,{0.214,0.116,0.}}, {0.8,{0.454,0.01,0.}},
        {0.88,{0.29,0.,0.}}};
    static const FKey Trail[]{
        {0.,{-18.1,128.2,9.1}}, {0.44,{-18.1,128.2,9.1}}, {0.485,{-17.2,127.2,11.3}},
        {0.53,{-15.3,125.6,14.9}}, {0.56,{-12.5,125.,22.3}}, {0.59,{-1.5,120.,30.8}},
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
        {0.53,{-14.5,130.7,13.8}}, {0.56,{-16.5,128.5,21.9}}, {0.59,{-3.,121.,30.4}},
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
// The way out is only played to see whether it is free. Nobody gets out yet.
bool Rehearses=false;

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
// Over another car his shoe goes down later (Ankles). It clears that car by so little that the way out is played finer for it: PalmVehicleBoarding.cpp asks for this.
constexpr bool bLateDown=true;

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

// He keeps his shoes level. Across a slope the edge on the upper side would
// go into the ground: rest that on it, not the middle of the sole.
double SoleRest(const FHitResult& Hit)
{
    return Hit.ImpactPoint.Z+5.5*Hit.ImpactNormal.Size2D()/Hit.ImpactNormal.Z;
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
// How far in towards the car a shoe comes down there as he gets out, clear of the side of a kerb.
double Nudge[2]={};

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
            if (Look(At,Hit) && Hit.ImpactNormal.Z>.65f && FMath::Abs(Hit.ImpactPoint.Z-Middle)<40.) Floor[Leg]=FMath::Max(Floor[Leg],SoleRest(Hit));
        }
        if (Floor[Leg]==-UE_BIG_NUMBER) Floor[Leg]=Middle;
        if (!Leaving) continue;
        const FVector Heel=Stance.TransformPosition(Joint(Leg ? TEXT("foot_r") : TEXT("foot_l"))), Ball=Stance.TransformPosition(Joint(Leg ? TEXT("ball_r") : TEXT("ball_l")));
        const FVector Along=(Ball-Heel)*FVector(1.,1.,0.), Aside=FVector(-Along.Y,Along.X,0.).GetSafeNormal();
        const double Side=Ball.Y<0. ? -1. : 1., Width=Aside.Y*Side<0. ? -5.4 : 5.4;
        double Top=Floor[Leg];
        const auto Clear=[&](double In)
        {
            for (const double Part : {.66,0.,-.7,-1.3})
            {
                FVector At=Model.TransformPosition(Ball+Part*Along+(Part>0. ? 0. : Width)*Aside-FVector(0.,Side*In,0.));
                At.Z=Middle;
                FHitResult Hit;
                if (Look(At,Hit) && Hit.ImpactNormal.Z>.65f && Hit.ImpactPoint.Z>Floor[Leg]+4. && Hit.ImpactPoint.Z<Middle+40.) { Top=SoleRest(Hit); return false; }
            }
            return true;
        };
        if (Clear(0.)) continue;
        // In the end he stands as the game has him, up on it.
        if (Spot==0) Floor[Leg]=Top;
        else for (double In=1.; In<=8.; In+=1.) if (Clear(In)) { Nudge[Leg]=-Side*In; break; }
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
// How much further out than the tables that print lies as he gets out. With the
// edge of a kerb close outside of it his shin would lean into the edge.
double PrintOut=0.;

template <typename FLook>
void Underfoot(const FTransform& Model, double Side, double Middle, const FLook& Look)
{
    Beside=PrintOut=Nudge[0]=Nudge[1]=0.;
    constexpr double Held=.3;       // that shoe is down
    const FWay W=Way(Leaving);
    if (!W.Close) return;
    FVector Ankle=Path(W.Trail,Held,Side);
    if (Leaving)
    {
        const auto High=[&](double Out, double Along)
        {
            FVector At=Model.TransformPosition(FVector(Ankle.X+Along,Ankle.Y+Side*Out,0.));
            At.Z=Middle;
            FHitResult Hit;
            return Look(At,Hit) && Hit.ImpactNormal.Z>.65f && FMath::Abs(Hit.ImpactPoint.Z-Middle)<40. ? Model.InverseTransformPosition(Hit.ImpactPoint).Z : -UE_BIG_NUMBER;
        };
        for (const double Along : {0.,16.7})
        {
            const double Here=High(0.,Along);
            if (Here<-100.) continue;
            const auto Up=[&](double Out) { const double Step=High(Out,Along)-Here; return Step>=1.5 && Step<=40. ? Step : 0.; };
            for (double Far=4.; Far<=16.; Far+=4.)
            {
                double Step=Up(Far);
                if (Step<=0.) continue;
                double Out=Far-4.;                       // the edge is between the two
                for (double Half=2.; Half>.2; Half*=.5)
                    if (Up(Out+Half)<=0.) Out+=Half;
                const double Room=Step<5. ? 5.8 : 13.2+.4*FMath::Clamp(Step-17.5,0.,8.5);      // his shin needs that much, and more by a higher edge
                // Right under the sole: all of it goes up there. Else a little nearer to the sill.
                const double Shift=Out<4. ? Out+3. : FMath::Min(0.,Out-Room);
                if (PrintOut==0. || FMath::Abs(Shift)>FMath::Abs(PrintOut)) PrintOut=Shift;
                break;
            }
        }
        Ankle.Y+=Side*PrintOut;
    }
    double Top=-UE_BIG_NUMBER;
    for (const FVector& Spot : {Ankle,Ankle+16.7*Along(Path(W.TrailTurn,Held,Side))})
    {
        FVector At=Model.TransformPosition(FVector(Spot.X,Spot.Y,0.));
        At.Z=Middle;
        FHitResult Hit;
        if (!Look(At,Hit) || Hit.ImpactNormal.Z<=.65f || FMath::Abs(Hit.ImpactPoint.Z-Middle)>=40.) continue;
        double High=Model.InverseTransformPosition(FVector(Hit.ImpactPoint.X,Hit.ImpactPoint.Y,SoleRest(Hit))).Z;
        const FVector Lies=Model.InverseTransformVectorNoScale(Hit.ImpactNormal);
        if (const double Tilts=Lies.Size2D(); Leaving && Tilts>.05 && Lies.Z>.5)
        {
            // The car leans over the road: what lies along its own upright under the shoe, and its lower edge clear of it.
            const FVector Met=Model.InverseTransformPosition(Hit.ImpactPoint);
            High=Met.Z+((Met.X-Spot.X)*Lies.X+(Met.Y-Spot.Y)*Lies.Y)/Lies.Z+4.*Tilts;
        }
        Top=FMath::Max(Top,High);
    }
    Beside=FMath::Abs(Top)<40. ? Top : 0.;
    if (!Rehearses) UE_LOG(LogTemp,Display,TEXT("PALM_CALIMA_STEP close=%d out=%d side=%.0f ground=%.1f"),GPalmCalimaClose,int32(Leaving),Side,Beside);
}

// The car as his marks on the ground were last laid out from it.
FTransform Laid;
// How far those marks have been brought over since his walk last took it up.
FTransform Swayed=FTransform::Identity;

// The marks belong to the road, not to the car. It may still lean on its springs
// as the key is pressed, or lean over as he leaves the seat: before each picture
// bring them over to where it is now. Where it is pushed along he goes with it.
void Steady(const FTransform& Model, float Side, FTransform& Start, FTransform& Door, TArray<FVector>& Points)
{
    FTransform Was=Laid;
    Laid=Model;
    const FVector Up=Model.TransformVectorNoScale(FVector::UpVector);
    if (FMath::Abs(Was.GetLocation().Z-Model.GetLocation().Z)>6. || FVector::DotProduct(Was.TransformVectorNoScale(FVector::UpVector),Up)<.9994) return;     // 2 degrees in one picture: put elsewhere
    const FVector Ahead=Was.TransformVectorNoScale(FVector::XAxisVector), Nose=Model.TransformVectorNoScale(FVector::XAxisVector);
    Was.SetRotation((FQuat(FVector::UpVector,FMath::FindDeltaAngleRadians(FMath::Atan2(Ahead.Y,Ahead.X),FMath::Atan2(Nose.Y,Nose.X)))*Was.GetRotation()).GetNormalized());
    Was.SetLocation(FVector(Model.GetLocation().X,Model.GetLocation().Y,Was.GetLocation().Z));
    const FTransform Over=Was.GetRelativeTransform(Model);
    Start=Start*Over;
    Door=Door*Over;
    Swayed=Swayed*Over;
    for (FVector& At : Points) At=Over.TransformPosition(At);
    const FVector Print=Path(Way(Leaving).Trail,.3,Side);
    Beside=Over.TransformPosition(FVector(Print.X,Print.Y,Beside)).Z;
}

// Caught at a run, he is held in the pose of a stride: one shoe comes down on
// its heel or its edge, the other is up on its toes. On their prints at the door
// he stands: lay them flat about the ball, or part of them goes into the road.
// Both bones are in the space of the figure.
bool Flatten(const FReferenceSkeleton& Ref, FName Ankle, FName Toe, FTransform& Heel, FTransform& Ball)
{
    const FTransform Rest=Held(Ref,Ref.GetRefBonePose(),Ankle), Tip=Held(Ref,Ref.GetRefBonePose(),Toe);
    const FVector Shoe=Ball.GetLocation()-Heel.GetLocation(), Lies=Tip.GetLocation()-Rest.GetLocation();
    if (Shoe.Size2D()<.01 || Lies.Size2D()<.01 || FMath::Abs(Lies.Z/Lies.Size2D()-Level)>.1) return false;      // no level shoes to go by
    const FQuat Turn(FVector::UpVector,FMath::FindDeltaAngleRadians(FMath::Atan2(Lies.Y,Lies.X),FMath::Atan2(Shoe.Y,Shoe.X)));
    const FVector Lie=Turn.RotateVector(Lies).GetSafeNormal(), Bears=(Lie-FVector(0.,0.,.022)).GetSafeNormal();      // a touch more on the ball than on the heel, as he stands
    const FQuat Flat=(FQuat::FindBetweenNormals(Lie,Bears)*Turn*Rest.GetRotation()).GetNormalized();
    if (Flat.AngularDistance(Heel.GetRotation())<.03) return false;      // so he does already
    Heel.SetRotation(Flat);
    Heel.SetLocation(Ball.GetLocation()-Shoe.Size()*Bears);
    Ball.SetRotation((Turn*Tip.GetRotation()).GetNormalized());
    return true;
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

// From further away than the two steps reach he walks to the door here. The
// shoes stand on prints and the body travels over them. PoseBoarding gives
// the place of the root on its way; how many steps, where they fall and how
// he turns is settled here.
struct FStride
{
    FVector Ball=FVector::ZeroVector;           // in the space of the car
    FQuat Heel=FQuat::Identity, Toe=FQuat::Identity;
};
struct FStroll
{
    static constexpr int Marks=48;
    bool On=false, Bends=false;                  // Bends: the way goes round the end of the car
    double Total=0., Clock=0.;
    int Steps=0, First=0;                       // First: the leg of the first step
    bool Counted=false;
    double Sunk=0.;                             // how far his hips are down for the sake of his legs
    double Hips=0., Rise[2]={}, Peel[2]={}, Roll[2]={};                 // how high the hips and the shoes were in the last picture
    int Done[2]={-1,-1};                        // the last step each shoe has finished
    double Air[2]={};                           // how high each shoe was over its ground as he began
    double Sinks[2]={};                         // or how far it was in it: some of his strides press a shoe into the road
    FVector Pace=FVector::ZeroVector, Way=FVector::ZeroVector, Last=FVector::ZeroVector;
    FTransform Start;
    FStride Print[2];
    FStride Aim[2];                             // where the shoe in the air comes down, settled halfway there
    int Aimed[2]={-1,-1};                       // for which step
    double Lift[2]={-1.,-1.};                   // when a shoe had to leave its print before its turn
    FVector Swing[2]={FVector::ZeroVector,FVector::ZeroVector};     // how far it swings out round an edge
    double Veer=0.;
    bool Edge=false;                            // even his two steps go over a kerb
    bool Laid=false;                            // the times below are settled
    TArray<double> Leans;                       // to which side of an edge each step has been put
    TArray<double> When;                        // when each step begins, where one of them goes over a kerb
    FVector Over[2]={FVector::ZeroVector,FVector::ZeroVector};      // from where a shoe would be at the door to where the next pose wants it
    double Stand=0.;                            // and how much higher both his shoes are there than where he was to stand
    double Left=0.;                             // how much of the way down or up his hips still have to go
    double Brake=0., Mark[Marks+1]={};           // Mark: the share of his steps done by each part of the time
};
FStroll Stroll;

// The part of the boarding after the approach, as TryEnter times it.
constexpr double Transfer=2.52;

// One of his steps takes about this long.
constexpr double Stride=.2;

// How he came up to the car, in its own space. His velocity is gone by now;
// the movement component remembers the last one.
FVector Arriving(const UPoseableMeshComponent* Rider)
{
    const auto* Car=Cast<APalmVehicle>(Rider->GetOwner());
    const ACharacter* Who=Car ? Car->GetDriverCharacter() : nullptr;
    if (!Who || !Who->GetCharacterMovement() || !Rider->GetAttachParent()) return FVector::ZeroVector;
    return Rider->GetAttachParent()->GetComponentTransform().InverseTransformVectorNoScale(Who->GetCharacterMovement()->GetLastUpdateVelocity())*FVector(1.,1.,0.);
}

// How far the last picture took him on, if the car says so.
double Took=-1.;

// Seconds since he began, and since the last picture.
double Elapsed(const UPoseableMeshComponent* Rider, double& Into)
{
    const auto* Car=Cast<APalmVehicle>(Rider->GetOwner());
    Into=Car ? double(Car->GetBoardingProgress()) : 0.;
    if (Took>=0.) return Took;
    return Rider->GetWorld() ? FMath::Max(0.,double(Rider->GetWorld()->GetDeltaSeconds())) : 0.;
}

// The height of the ground under a print, or the height it has.
double Under(const UPoseableMeshComponent* Rider, const FVector& At)
{
    const auto* Car=Cast<APalmVehicle>(Rider->GetOwner());
    if (!Car || !Rider->GetWorld() || !Rider->GetAttachParent()) return At.Z;
    const FTransform Model=Rider->GetAttachParent()->GetComponentTransform();
    const FVector Here=Model.TransformPosition(At);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmCalimaStroll),false,Car);
    if (Car->GetDriverCharacter()) Query.AddIgnoredActor(Car->GetDriverCharacter());
    FHitResult Hit;
    if (!Rider->GetWorld()->LineTraceSingleByObjectType(Hit,Here+FVector(0.,0.,45.),Here-FVector(0.,0.,45.),FCollisionObjectQueryParams(ECC_WorldStatic),Query) || Hit.ImpactNormal.Z<.65f) return At.Z;
    return Model.InverseTransformPosition(FVector(Hit.ImpactPoint.X,Hit.ImpactPoint.Y,SoleRest(Hit))).Z;
}

// The rim of a sole that must not come down on an edge, from the ball: the
// share of the way from the heel to the ball, and to either side.
constexpr int Rims=9;
constexpr double Rim[Rims][2]={{0.,0.},{.66,0.},{-1.48,0.},{0.,5.3},{0.,-5.3},{-.7,5.3},{-.7,-5.3},{-1.3,4.2},{-1.3,-4.2}};
FVector AtRim(const FVector& Ball, const FVector& Sole, int I)
{
    const FVector Along=Sole*FVector(1.,1.,0.), Aside=FVector(-Along.Y,Along.X,0.).GetSafeNormal();
    return Ball+Rim[I][0]*Along+Rim[I][1]*Aside;
}

// The highest ground under a shoe. What it stands over at the end of its way
// (Leave) does not count, as far as that is higher than its own print.
double Highest(const UPoseableMeshComponent* Rider, const FVector& Ball, const FVector& Sole, const bool* Leave=nullptr)
{
    double Top=-1.e9;
    for (int I=0; I<Rims; ++I)
        if (!Leave || !Leave[I]) Top=FMath::Max(Top,Under(Rider,AtRim(Ball,Sole,I)));
    return Top;
}

// A shoe that would come down across an edge with nothing under the ball of it
// goes a little further on to the higher ground, or clear of it, whichever is
// nearer, and keeps to that (Lean). Gives the ground it stands on.
double Firm(const UPoseableMeshComponent* Rider, FVector& Ball, const FVector& Sole, double& Lean)
{
    double Lies[Rims], Top=-1.e9;
    for (int I=0; I<Rims; ++I) Top=FMath::Max(Top,Lies[I]=Under(Rider,AtRim(Ball,Sole,I)));
    FVector High=FVector::ZeroVector, Low=FVector::ZeroVector;
    int Ups=0;
    for (int I=0; I<Rims; ++I)
    {
        const bool Up=Lies[I]>Top-4.;
        (Up ? High : Low)+=AtRim(Ball,Sole,I);
        Ups+=Up;
    }
    if (Ups==Rims || (Lies[0]>Top-4. && Lies[1]>Top-4.)) return Top;
    const FVector Out=((Low/double(Rims-Ups)-High/double(Ups))*FVector(1.,1.,0.)).GetSafeNormal();
    const auto Holds=[&](double By)
    {
        for (int I=0; I<Rims; ++I)
        {
            if (By<0. ? I>1 : Lies[I]<=Top-4.) continue;
            if ((Under(Rider,AtRim(Ball+Out*By,Sole,I))>Top-4.)!=(By<0.)) return false;
        }
        return true;
    };
    for (int Look=Lean==0. ? 1 : 0; Look<2; ++Look)
        for (int I=0; I<12; ++I)
        {
            const double Sign=Look==0 ? Lean : I%2 ? -1. : 1., Far=Look==0 ? 2.*(I+1) : 4.*(I/2+1);
            if (!Holds(Sign*Far)) continue;
            Lean=Sign;
            double Least=Far;
            for (const double Less : {2.,1.,.5}) if (Holds(Sign*(Least-Less))) Least-=Less;
            Ball+=Out*(Sign<0. ? -Least : Least+2.2);        // the rubber is a little wider
            return Sign<0. ? Top : Highest(Rider,Ball,Sole);
        }
    return Top;
}

// A man caught in his stride has his feet far apart. His last two steps put
// them where he gets in from, or both would have to go there at once.
FVector Nearer(bool Outside, float Side, const FTransform& Heel, const FTransform& Ball)
{
    const FWay W=Way(false);
    if (!W.Close) return FVector::ZeroVector;
    const double Long=FVector::Distance(Heel.GetLocation(),Ball.GetLocation());
    const FVector Mark=Outside ? FVector(W.Mark.X,Side*W.Mark.Y,0.) : Path(W.Lead,0.,Side)+Long*Along(Path(W.LeadTurn,0.,Side));
    const FVector Miss=(Mark-Ball.GetLocation())*FVector(1.,1.,0.);
    const double Far=Miss.Size();
    return Far<28. ? FVector::ZeroVector : Miss*(1.-28./Far);
}

void Begin(UPoseableMeshComponent* Rider, const FTransform& Root, const TArray<FTransform>& Standing)
{
    const FReferenceSkeleton& Ref=Rider->GetSkinnedAsset()->GetRefSkeleton();
    Stroll=FStroll();
    Swayed=FTransform::Identity;
    Stroll.On=true;
    Stroll.Start=Root;
    Stroll.Last=Root.GetLocation();
    Stroll.Hips=Root.GetLocation().Z;
    Stroll.Pace=Arriving(Rider);
    for (int Leg=0; Leg<2; ++Leg)
    {
        const FTransform Heel=Held(Ref,Standing,Leg ? TEXT("foot_r") : TEXT("foot_l"))*Root, Ball=Held(Ref,Standing,Leg ? TEXT("ball_r") : TEXT("ball_l"))*Root;
        Stroll.Rise[Leg]=Ball.GetLocation().Z;
        Stroll.Print[Leg]={Ball.GetLocation(),Heel.GetRotation(),Ball.GetRotation()};
        FVector Low=Ball.GetLocation();
        Low.Z=Root.GetLocation().Z;
        const double Clear=Ball.GetLocation().Z-FMath::Max(Under(Rider,Low),Low.Z)-Tread;
        Stroll.Air[Leg]=FMath::Max(0.,Clear);      // out over the edge of a kerb it is not in the air
        Stroll.Sinks[Leg]=FMath::Clamp(Under(Rider,Low)+Tread-Ball.GetLocation().Z,0.,2.5);
    }
}

// Dt of his walk, of the Whole he has till he sits. False: there is no such walk, and the pose stays as it is.
bool Tread1(UPoseableMeshComponent* Rider, FTransform& Root, float Side, FTransform Door, const TArray<FTransform>& Standing,
    double Dt, double Whole, bool Last)
{
    constexpr auto Space=EBoneSpaces::ComponentSpace;
    FStroll& S=Stroll;
    if (!S.On) return false;
    // The car rocks on its springs. His prints stay on the road.
    S.Start=S.Start*Swayed;
    S.Last=Swayed.TransformPosition(S.Last);
    for (int Leg=0; Leg<2; ++Leg)
    {
        S.Rise[Leg]+=Swayed.TransformPosition(S.Print[Leg].Ball).Z-S.Print[Leg].Ball.Z;
        for (FStride* Part : {&S.Print[Leg],&S.Aim[Leg]})
        {
            Part->Ball=Swayed.TransformPosition(Part->Ball);
            Part->Heel=Swayed.GetRotation()*Part->Heel;
            Part->Toe=Swayed.GetRotation()*Part->Toe;
        }
    }
    Swayed=FTransform::Identity;
    const FVector Given=Root.GetLocation();
    Door.AddToTranslation(FVector(0.,0.,S.Stand));
    const FVector From=S.Start.GetLocation();
    FVector Straight=Door.GetLocation()-From;
    // Out of a run the body carries on and slows down. It makes up in the rest of the time what that leaves of the way.
    const auto Glide=[&S](double At) { const double U=S.Brake>0. ? FMath::Min(1.,At/S.Brake) : 0.; return S.Brake*(U-U*U*U+.5*U*U*U*U); };
    const auto Gone=[&S](double At) { return double(Ramp(float(At/S.Total),0.f,1.f)); };
    const auto Carry=[&](double At) { return S.Pace*(Glide(At)-Glide(S.Total)*Gone(At)); };
    if (S.Steps==0)
    {
        if (FMath::Abs(Straight.Z)>40.) { S.On=false; return false; }      // down from the roof
        S.Total=Whole-Transfer;
        if (S.Total<.4 || S.Total>30.) { S.On=false; return false; }
        const double Far=Straight.Size2D(), Pace=S.Pace.Size2D();
        S.Bends=S.Total>.53 && 156.*S.Total>1.03*Straight.Size();
        S.Way=S.Bends ? (Given-S.Last).GetSafeNormal2D() : Straight.GetSafeNormal2D();
        if (Pace>20.)
        {
            const double Onward=FVector::DotProduct(S.Pace,S.Way), Aside=(S.Pace-S.Way*FMath::Max(0.,Onward)).Size2D();
            S.Brake=FMath::Clamp(FMath::Min(1.2*Far/FMath::Max(1.,Onward),142./FMath::Max(1.,Aside)),.16,S.Bends ? .16 : .8*S.Total);
        }
        const bool Calm=Pace<225. && Far<40.;       // two steps do
        // Steps as he covers ground, and none too slow.
        FVector Was=From;
        for (int I=1; I<=S.Marks; ++I)
        {
            const double At=S.Total*I/S.Marks;
            const FVector Is=From+Straight*Gone(At)+Carry(At);
            S.Mark[I]=S.Mark[I-1]+FVector::Dist2D(Is,Was)+(S.Bends ? 1.e3 : 156.*S.Total/S.Marks);
            Was=Is;
        }
        S.Steps=FMath::Max(Calm ? 2 : 3,int(FMath::Max(S.Total/(Calm ? .26 : Stride),(S.Mark[S.Marks]-156.*S.Total)/85.*(S.Bends ? 0. : 1.))+.5));
        const double All=S.Mark[S.Marks];
        for (double& M : S.Mark) M/=All;
        // The shoe that is in the air goes first, or else the one further back.
        const FVector Ahead=Pace>60. ? S.Pace.GetSafeNormal2D() : S.Way;
        const double High=S.Air[1]-S.Air[0], Back=FVector::DotProduct(S.Print[0].Ball-S.Print[1].Ball,Ahead);
        S.First=FMath::Abs(High)>3. ? int(High>0.) : int(Back>0.);
    }
    const double T=S.Total;
    S.Clock=FMath::Min(T,S.Clock+Dt);
    const double Now=S.Clock;
    if (S.Bends && FVector::Dist2D(Given,S.Last)>.02)
    {
        S.Way+=((Given-S.Last).GetSafeNormal2D()-S.Way)*(1.-FMath::Exp(-Dt/.09));
        S.Last=Given;
    }

    // On a longer way he faces where he goes, and turns to the car at the end of it.
    const auto Facing=[&](double At) { return FQuat::Slerp(S.Start.GetRotation(),Door.GetRotation(),Gone(At)); };
    const double Turned=FMath::Clamp((T-.75)/.6,0.,1.);
    const auto Bend=[&](double At) { return Turned*Ramp(float(At),0.f,float(FMath::Min(.7,.45*T)))*(1.f-Ramp(float(At),float(T-FMath::Min(.8,.5*T)),float(T))); };
    const FVector Front=Facing(Now).RotateVector(FVector::YAxisVector);
    S.Veer+=FMath::FindDeltaAngleRadians(S.Veer,FMath::Atan2(S.Way.Y,S.Way.X)-FMath::Atan2(Front.Y,Front.X));
    const auto Stance=[&](double At)
    {
        const FVector Place=S.Bends ? Given+S.Way*(156.*T*(Gone(At)-Gone(Now))) : From+Straight*Gone(At);
        return FTransform((FQuat(FVector::UpVector,S.Veer*Bend(At))*Facing(At)).GetNormalized(),Place+Carry(FMath::Min(At,T)));
    };
    Root=Stance(Now);

    const FReferenceSkeleton& Ref=Rider->GetSkinnedAsset()->GetRefSkeleton();
    // Each leg as he stood when the key was pressed, in the space of the figure.
    struct FLimb { FTransform Heel, Ball; FVector Thigh, Sole; double Long, Reach; };
    const auto Marked=[&](int Leg, const FTransform& Part) { FTransform At=Part*Door; At.AddToTranslation(S.Over[Leg]+FVector(0.,0.,Raise[1][Leg])); return At; };
    const auto Limb=[&](int Leg)
    {
        FLimb L;
        L.Heel=Held(Ref,Standing,Leg ? TEXT("foot_r") : TEXT("foot_l"));
        L.Ball=Held(Ref,Standing,Leg ? TEXT("ball_r") : TEXT("ball_l"));
        L.Thigh=Held(Ref,Standing,Leg ? TEXT("thigh_r") : TEXT("thigh_l")).GetLocation();
        const FVector Knee=Held(Ref,Standing,Leg ? TEXT("calf_r") : TEXT("calf_l")).GetLocation();
        L.Long=FVector::Distance(L.Thigh,Knee)+FVector::Distance(Knee,L.Heel.GetLocation());
        Flatten(Ref,Leg ? TEXT("foot_r") : TEXT("foot_l"),Leg ? TEXT("ball_r") : TEXT("ball_l"),L.Heel,L.Ball);
        L.Sole=L.Heel.GetRotation().UnrotateVector(L.Ball.GetLocation()-L.Heel.GetLocation());
        // Neither leg gets straighter than this on the way. How he stands at either end is left alone.
        const double Ends[]={FVector::Distance(L.Thigh,L.Heel.GetLocation()),FVector::Distance(L.Thigh,L.Heel.GetLocation()+FVector(0.,0.,Raise[1][Leg]))};
        L.Reach=FMath::Max(.992*L.Long,
            FMath::Max(Ends[0]*(1.-.06*Ramp(float(Now),0.f,.2f)),Ends[1]*(1.-.06*(1.f-Ramp(float(Now),float(T-.2),float(T))))));
        return L;
    };
    const FLimb Limbs[2]={Limb(0),Limb(1)};
    const FVector Hip=Held(Ref,Standing,TEXT("pelvis")).GetLocation();
    if (!S.Laid)
    {
        double Rest[2], Low=1.e9;
        for (int Leg=0; Leg<2; ++Leg)
        {
            const FTransform Heel=Limbs[Leg].Heel*Door, Ball=Limbs[Leg].Ball*Door;
            S.Over[Leg]=Nearer((Leg==0)==(Side<0.f),Side,Heel,Ball);
            // The whole of the shoe goes up on a kerb, or none of it.
            FVector At=Ball.GetLocation()+S.Over[Leg];
            double Lean=-1.;        // on to the kerb: how high he stands there is settled
            Rest[Leg]=Firm(Rider,At,Ball.GetLocation()-Heel.GetLocation(),Lean)+Tread;
            S.Over[Leg]=At-Ball.GetLocation();
            Raise[1][Leg]=Rest[Leg]-At.Z;
            Low=FMath::Min(Low,At.Z);
        }
        // The hips go by the lower ground.
        S.Stand=FMath::Min(Rest[0],Rest[1])-Low;
        if (FMath::Abs(S.Stand)>=40.) S.Stand=0.;
        for (double& Up : Raise[1])
        {
            Up-=S.Stand;
            if (FMath::Abs(Up)>=60.) Up=0.;
        }
        Door.AddToTranslation(FVector(0.,0.,S.Stand));
        Straight.Z+=S.Stand;
    }
    // When the step after so many begins, and the one before it is down.
    const auto Off=[&](double Step)
    {
        if (S.When.Num())
        {
            const int I=FMath::Min(int(Step),S.When.Num()-2);
            return FMath::Lerp(S.When[I],S.When[I+1],FMath::Min(1.,Step-I));
        }
        const double Share=.02+.96*FMath::Min(1.,Step/S.Steps);
        int I=1;
        while (I<S.Marks && S.Mark[I]<Share) ++I;
        // However fast he comes, no step is over in less than this.
        const double Least=FMath::Min(.14*FMath::Min(1.,Step)+.09*FMath::Max(0.,Step-1.),.98*T-.09*(S.Steps-FMath::Min(double(Step),double(S.Steps))));
        return FMath::Max(Least,T*(I-1+(Share-S.Mark[I-1])/(S.Mark[I]-S.Mark[I-1]))/S.Marks);
    };
    // His first shoe may only come down by the door once he is near it himself.
    if (!S.Counted)
    {
        const auto Short=[&](int Leg)
        {
            const FVector Mark=Marked(Leg,Limbs[Leg].Heel).GetLocation();
            return FVector::Dist2D(Stance(Off(S.Steps-1)).TransformPosition(Limbs[Leg].Thigh),Mark)>44.;
        };
        const int Most=FMath::Max(S.Steps,int(T/.1));
        while (S.Steps<Most && Short(S.Steps%2 ? 1-S.First : S.First)) ++S.Steps;
        S.Counted=true;
    }
    // Where a step comes down: under the middle of his way over it, and the last two on his marks by the door.
    const auto Goal=[&](int Leg, int Step)
    {
        const FLimb& L=Limbs[Leg];
        if (Step>=S.Steps-2)
        {
            const FTransform Heel=Marked(Leg,L.Heel), Ball=Marked(Leg,L.Ball);
            return FStride{Ball.GetLocation(),Heel.GetRotation(),Ball.GetRotation()};
        }
        const FTransform Over=Stance(Off(Step+1.5));
        const double Out=(L.Thigh.X>Hip.X ? 1. : -1.)*FMath::Max(8.,.8*FMath::Abs(L.Thigh.X-Hip.X));
        FStride To{Over.TransformPosition(FVector(Hip.X+Out,Hip.Y+6.,Tread)),Over.GetRotation()*L.Heel.GetRotation(),Over.GetRotation()*L.Ball.GetRotation()};
        // Next to a kerb he treads on top of it, not into its side.
        while (S.Leans.Num()<=Step) S.Leans.Add(0.);
        const double Ground=Firm(Rider,To.Ball,To.Heel.RotateVector(L.Sole),S.Leans[Step]);
        To.Ball.Z=Ground+Tread;
        // A shoe caught in the middle of his run points up or down. This one stands.
        const FVector Sole=To.Heel.RotateVector(L.Sole), Flat(Sole.X,Sole.Y,Level*Sole.Size2D());
        To.Heel=(FQuat::FindBetweenNormals(Sole.GetSafeNormal(),Flat.GetSafeNormal())*To.Heel).GetNormalized();
        return To;
    };

    // A step up or down a kerb takes as long as the shoe needs for the height.
    constexpr double Speed=140.;
    if (!S.Laid)
    {
        S.Laid=true;
        // Where a step comes down hangs on when it does, and with that how long it takes. Look again until that stays so.
        TArray<double> First, Need;
        for (int Step=0; Step<=S.Steps; ++Step) First.Add(Off(Step));
        for (int Look=0; Look<6; ++Look)
        {
            double Floor[2]={S.Print[0].Ball.Z,S.Print[1].Ball.Z}, All=0.;
            bool Kerb=false, More=false;
            for (int Step=0; Step<S.Steps; ++Step)
            {
                const int Leg=Step%2 ? 1-S.First : S.First;
                const double Z=Goal(Leg,Step).Ball.Z, High=FMath::Abs(Z-Floor[Leg])-(Step<2 ? S.Air[Leg] : 0.);
                Floor[Leg]=Z;
                Kerb|=High>4.;
                const double Takes=High>4. ? .11+(High+3.)/Speed : .1;
                if (Look==0) Need.Add(Takes);
                else if (Takes>Need[Step]+.01) { Need[Step]=Takes; More=true; }
                All+=Need[Step];
            }
            if (Look==0 ? !Kerb : !More) break;
            // More of them than there is time for: one less, and the others in their own time.
            if (S.Steps>2 && All>1.15*(First[S.Steps]-First[0]))
            {
                --S.Steps;
                S.When.Reset();
                S.Leans.Reset();
                First.Reset();
                Need.Reset();
                for (int Step=0; Step<=S.Steps; ++Step) First.Add(Off(Step));
                Look=-1;
                continue;
            }
            const int N=S.Steps;
            TArray<double> When=First;
            const double Share=FMath::Min(1.,.999*(When[N]-When[0])/All);
            for (int I=0; I<N; ++I) When[I+1]=FMath::Max(When[I+1],When[I]+Share*Need[I]);
            When[N]=FMath::Min(When[N],First[N]);
            for (int I=N-1; I>0; --I) When[I]=FMath::Min(When[I],When[I+1]-Share*Need[I]);
            S.When=When;
        }
    }

    FStride Shoe[2];
    FVector Ankle[2];
    // The body gets ahead of a shoe that is down: he comes up on the ball of that foot.
    const auto Roll=[&](int Leg, const FTransform& At, const FStride& Print, double* Before=nullptr)
    {
        const FVector Thigh=At.TransformPosition(Limbs[Leg].Thigh), Sole=Print.Heel.RotateVector(Limbs[Leg].Sole);
        const FVector Hinge=FVector::CrossProduct(FVector::UpVector,Sole).GetSafeNormal();
        double Best=FVector::Distance(Thigh,Print.Ball-Sole), Up=0.;
        for (int I=1; I<=48 && Best>Limbs[Leg].Reach; ++I)
        {
            const double Far=FVector::Distance(Thigh,Print.Ball-FQuat(Hinge,I*.025).RotateVector(Sole));
            if (Far>=Best) continue;
            Up=.025*(I-(Far<Limbs[Leg].Reach ? (Limbs[Leg].Reach-Far)/(Best-Far) : 0.));
            Best=Far;
        }
        if (Before) Up=*Before=FMath::Clamp(Up,*Before-9.*Dt,*Before+9.*Dt);        // the heel does not snap up or down
        return FQuat(Hinge,Up)*Print.Heel;
    };
    // How far the hips must come down for a leg to get there.
    const auto Low=[&](int Leg, const FTransform& At, const FVector& Heel)
    {
        const FVector Thigh=At.TransformPosition(Limbs[Leg].Thigh);
        return Thigh.Z-Heel.Z-FMath::Sqrt(FMath::Max(0.,FMath::Square(Limbs[Leg].Reach)-FMath::Square(FVector::Dist2D(Thigh,Heel))));
    };
    double Drop=0.;
    // How far up or down a shoe goes in one picture, a slow one too.
    const double Quick=FMath::Min(155.*FMath::Min(1.,.05+(Now-.5*Dt)/.085)*Dt,FMath::Max(5.2,98.*Dt));
    for (int Leg=0; Leg<2; ++Leg)
    {
        int Step=S.Done[Leg]<0 ? (Leg==S.First ? 0 : 1) : S.Done[Leg]+2;
        for (; Step<S.Steps && Now>=Off(Step+1); Step+=2)
        {
            S.Print[Leg]=S.Aimed[Leg]==Step ? S.Aim[Leg] : Goal(Leg,Step);
            S.Done[Leg]=Step;
            S.Lift[Leg]=-1.;
            S.Peel[Leg]=0.;
            S.Swing[Leg]=FVector::ZeroVector;
        }
        const bool Fresh=S.Done[Leg]<0;
        FStride Was=S.Print[Leg];
        // One that was off the ground and is not next comes down where it is.
        if (Fresh && Leg!=S.First)
        {
            // It is laid flat on the way, or its toes go into the road.
            const float Laying=Ramp(float(Now),.02f,.18f);
            Was.Ball.Z+=S.Sinks[Leg]*Ramp(float(Now),0.f,.12f)-S.Air[Leg]*Ramp(float(Now),0.f,.18f);
            Was.Heel=FQuat::Slerp(Was.Heel,S.Start.GetRotation()*Limbs[Leg].Heel.GetRotation(),Laying);
            Was.Toe=FQuat::Slerp(Was.Toe,S.Start.GetRotation()*Limbs[Leg].Ball.GetRotation(),Laying);
        }
        FStride& To=Shoe[Leg]=Was;
        double Loose=0., Stands=1.;
        if (Step<S.Steps)
        {
            const FStride Next=S.Aimed[Leg]==Step ? S.Aim[Leg] : Goal(Leg,Step);
            const float Up=float(Fresh && Leg==S.First ? 0. : S.Lift[Leg]>=0. ? FMath::Min(S.Lift[Leg],Off(Step)) : Off(Step)), Down=float(Off(Step+1));
            // The first one sets out as slowly, or as fast, as it was going.
            const double Part=FMath::Clamp(double((float(Now)-Up)/(Down-Up)),0.,1.);
            if (Part>.45 && S.Aimed[Leg]!=Step) { S.Aim[Leg]=Next; S.Aimed[Leg]=Step; }
            const bool Going=Fresh && Leg==S.First;
            Stands=Going ? 0. : 1.-Part;
            const double Gap=FVector::Dist2D(Was.Ball,Next.Ball), Dur=Down-Up;
            // Up a kerb the shoe rises before any of it is over the edge, and down from one it is past the edge first.
            const double High=Next.Ball.Z-Was.Ball.Z+(Going ? S.Air[Leg] : 0.);
            const bool Kerb=FMath::Abs(High)>4.;
            bool Rests[Rims]={};
            if (Kerb)
            {
                const FVector Lies=Next.Heel.RotateVector(Limbs[Leg].Sole)*FVector(1.,1.,0.);
                for (int I=0; I<Rims; ++I) Rests[I]=Under(Rider,AtRim(Next.Ball,Lies,I))>Next.Ball.Z-Tread+3.;
            }
            const auto Ground=[&](const FVector& At, const FQuat& Heel) { return Highest(Rider,FVector(At.X,At.Y,FMath::Max(Was.Ball.Z,Next.Ball.Z)),Heel.RotateVector(Limbs[Leg].Sole),Rests); };
            double Begins=.08, Ends=.84;
            if (Going) { Begins=.035+.06*FMath::Clamp((Gap-70.)/70.,0.,1.); Ends=.8; }
            const auto Pace=[&](double At) { return Going ? At*At : At; };
            if (Kerb)
            {
                constexpr int Looks=16;
                double Edge=High>0. ? 1. : 0.;
                for (int I=0; I<=Looks; ++I)
                {
                    const double At=double(I)/Looks;
                    const bool Above=Ground(FMath::Lerp(Was.Ball,Next.Ball,At),FQuat::Slerp(Was.Heel,Next.Heel,At))>FMath::Min(Was.Ball.Z-(Going ? S.Air[Leg] : 0.),Next.Ball.Z)-Tread+3.;
                    if (High>0. && Above) { Edge=FMath::Max(0.,double(I-1)/Looks); break; }
                    if (High<0. && Above) Edge=FMath::Min(1.,double(I+1)/Looks);
                }
                // The share of the smooth way that is Edge.
                double X=Edge;
                for (int I=0; I<6; ++I) X=FMath::Clamp(X-(X*X*(3.-2.*X)-Edge)/FMath::Max(.3,6.*X*(1.-X)),0.,1.);
                const double Takes=(FMath::Max(0.,FMath::Abs(Next.Ball.Z-Was.Ball.Z))+3.)/Speed;
                if (High>0.)
                {
                    Ends=.95;
                    const double At=Pace(FMath::Min(1.,(Takes+.012+FMath::Max(0.,.07-Up))/Dur));
                    Begins=FMath::Clamp((At-X*Ends)/FMath::Max(.05,1.-X),Begins,.7);
                }
                else if (X>.02)
                {
                    const double At=Pace(FMath::Max(.1,1.-(Takes+.012)/Dur));
                    Begins=.03;
                    Ends=FMath::Clamp(Begins+(At-Begins)/X,.35,Ends);
                }
            }
            const double U=Ramp(float(Pace(Part)),float(Begins),float(Ends));
            To.Ball=FMath::Lerp(Was.Ball,Next.Ball,U);
            if (Going) To.Ball.Z=FMath::Lerp(Was.Ball.Z,Next.Ball.Z,FMath::Pow(Part,1.1));
            Loose=FMath::Min(1.,30.*(S.Lift[Leg]>=0. ? 1. : Part)*(1.-Part));
            if (Going && S.Air[Leg]>2.) To.Ball+=S.Pace*(Dur*Part*(1.-U));
            // Up at once and down at the very end: near the ground a shoe has no way left to go.
            const double Over=FMath::Clamp(Was.Ball.Z-Next.Ball.Z,0.,S.Air[Leg]);
            const double Least=FMath::Min(Going ? FMath::Clamp(13.-Over,.5,5.) : 3.,.1*Gap), Most=FMath::Min(FMath::Min(9.,.34*Gap),30.*(Down-Up))-(Going ? .5*Over : 0.);
            To.Ball.Z+=FMath::Max(Least,Most)*FMath::Lerp(4.*U*(1.-U),FMath::Pow(4.*Part*(1.-Part),.8),Going ? Part : 1.);
            const double Left=FMath::Max(0.,double(Down)-Now);
            if (Kerb)
            {
                // Up to the higher ground at once, or on it until nothing of the shoe is over it any more.
                const double Top=Ground(To.Ball,FQuat::Slerp(Was.Heel,Next.Heel,U))+Tread;
                if (High>0.) To.Ball.Z=FMath::Max(To.Ball.Z,FMath::Min(Was.Ball.Z+Speed*(Now-Up),Next.Ball.Z+FMath::Min(3.,Speed*Left)));
                To.Ball.Z=FMath::Min(To.Ball.Z,Next.Ball.Z+Speed*Left);
                if (Top>FMath::Min(Was.Ball.Z,Next.Ball.Z)+3.) To.Ball.Z=FMath::Max(To.Ball.Z,Top+FMath::Min(FMath::Min(3.,Speed*(Now-Up)),Speed*Left));
            }
            else To.Ball.Z=FMath::Min(To.Ball.Z,Next.Ball.Z+125.*Left);      // down in time
            // On its way along a kerb it swings out round the edge, and not through it.
            if (!Kerb && S.When.Num() && !Going)
            {
                double Lean=1.;
                FVector Clear=To.Ball;
                Firm(Rider,Clear,FQuat::Slerp(Was.Heel,Next.Heel,U).RotateVector(Limbs[Leg].Sole),Lean);
                S.Swing[Leg]+=((Clear-To.Ball)*FVector(1.,1.,0.)-S.Swing[Leg]).GetClampedToMaxSize(300.*Dt*FMath::Clamp((To.Ball.Z-FMath::Max(Was.Ball.Z,Next.Ball.Z)-1.)/2.,0.,1.));
                S.Swing[Leg]=S.Swing[Leg].GetClampedToMaxSize(300.*FMath::Max(0.,Left-.03));
                To.Ball+=S.Swing[Leg];
            }
            // The hips begin to go down for it while it is in the air.
            Drop=FMath::Max(Drop,Low(Leg,Stance(Down),Next.Ball-Roll(Leg,Stance(Down),Next).RotateVector(Limbs[Leg].Sole))*Part);
            // The first one has turned to its print before it is near the ground.
            const double Turn=Going ? Ramp(float(Part),.2f,.86f) : U;
            To.Toe=FQuat::Slerp(Was.Toe,Next.Toe,Turn);
            const double Peel=(Going && S.Air[Leg]>2. ? .2 : .8)*FMath::Min(1.,Gap/60.)*Ramp(float(Now),FMath::Max(0.f,Up-.6f*(Down-Up)),Up+(Going ? .8f : .12f)*(Down-Up))*(1.f-Ramp(float(Now),Up,Up+.75f*(Down-Up)));
            S.Peel[Leg]=FMath::Clamp(Peel,S.Peel[Leg]-10.*Dt,S.Peel[Leg]+10.*Dt);
            const FQuat Flat=FQuat::Slerp(Was.Heel,Next.Heel,Turn);
            To.Heel=FQuat(FVector::CrossProduct(FVector::UpVector,Flat.RotateVector(Limbs[Leg].Sole)).GetSafeNormal(),S.Peel[Leg])*Flat;
        }
        To.Heel=Roll(Leg,Root,To,&S.Roll[Leg]);
        // With the heel up it stands on the front edge of the ball, a little higher.
        To.Ball.Z+=1.6*Stands*FMath::Sin(FMath::Clamp(S.Roll[Leg]+S.Peel[Leg],0.,1.2));
        const FVector Thigh=Root.TransformPosition(Limbs[Leg].Thigh);
        const double Best=FVector::Distance(Thigh,To.Ball-To.Heel.RotateVector(Limbs[Leg].Sole));
        // By a kerb he waits for his hips to come down, as long as that is all it takes.
        const bool Waits=S.When.Num() && Low(Leg,Root,To.Ball-To.Heel.RotateVector(Limbs[Leg].Sole))<24.;
        if (Best>Limbs[Leg].Reach && !Waits && Step<S.Steps && S.Lift[Leg]<0. && Now<Off(Step)) { S.Lift[Leg]=Now; Loose=1.; }
        // Off a kerb his hips come down until he can stand on the road again.
        if (S.When.Num()) Drop=FMath::Max(Drop,FMath::Min(24.,Low(Leg,Root,To.Ball-To.Heel.RotateVector(Limbs[Leg].Sole))));
        // In the air it comes along with him.
        if (Loose>0. && Best>Limbs[Leg].Reach) To.Ball+=(Thigh-(To.Ball-To.Heel.RotateVector(Limbs[Leg].Sole)))*(Loose*(1.-Limbs[Leg].Reach/Best));
        // Neither up nor down faster than a shoe goes in a quick step.
        To.Ball.Z=FMath::Clamp(To.Ball.Z,S.Rise[Leg]-Quick,S.Rise[Leg]+Quick);
        Ankle[Leg]=To.Ball-To.Heel.RotateVector(Limbs[Leg].Sole);
    }

    // The hips go no higher than both legs reach.
    for (int Leg=0; Leg<2; ++Leg) Drop=FMath::Max(Drop,Low(Leg,Root,Ankle[Leg]));
    S.Sunk=FMath::Min(24.,FMath::Max(Drop,S.Sunk-36.*Dt));
    if (T-Now<.25) S.Sunk=FMath::Max(FMath::Min(Drop,24.),FMath::Min(S.Sunk,36.*(T-Now)));
    // In time for how he stands at the door, and never with a jerk.
    const double Height=FMath::Clamp(Root.GetLocation().Z-S.Sunk,Door.GetLocation().Z-40.*(T-Now),Door.GetLocation().Z+40.*(T-Now));
    S.Hips=FMath::Clamp(Height,S.Hips-43.*Dt,S.Hips+43.*Dt);
    S.Sunk=Root.GetLocation().Z-S.Hips;
    S.Left=S.Hips-Door.GetLocation().Z;
    Root.AddToTranslation(FVector(0.,0.,-S.Sunk));
    Rider->SetRelativeTransform(Root);

    const FVector Ahead=Root.TransformVectorNoScale(FVector::YAxisVector);
    const FQuat Local=Root.GetRotation().Inverse();
    const double Easy=FMath::Min(1.,FMath::Min(Now,T-Now)/.12);
    const auto Joint=[&](const TCHAR* Name) { return Root.TransformPosition(Held(Ref,Standing,Name).GetLocation()); };
    for (int Leg=0; Leg<2; ++Leg)
    {
        const TCHAR* const Thigh=Leg ? TEXT("thigh_r") : TEXT("thigh_l");
        const TCHAR* const Calf=Leg ? TEXT("calf_r") : TEXT("calf_l");
        const TCHAR* const Heel=Leg ? TEXT("foot_r") : TEXT("foot_l");
        const TCHAR* const Toe=Leg ? TEXT("ball_r") : TEXT("ball_l");
        // Where the leg does not get to it, the shoe is on its way there.
        const FVector Top=Root.TransformPosition(Limbs[Leg].Thigh);
        const double Most=.999*Limbs[Leg].Long, Sole=Shoe[Leg].Heel.RotateVector(Limbs[Leg].Sole).Z;
        FVector By=(Ankle[Leg]-Top).GetClampedToMaxSize(Most);
        const double Deep=FMath::Clamp(Top.Z+By.Z+Sole,S.Rise[Leg]-Quick,S.Rise[Leg]+Quick)-Sole-Top.Z;
        if (FMath::Abs(Deep-By.Z)>.01 && FMath::Abs(Deep)<Most)
        {
            const FVector Flat=FVector(By.X,By.Y,0.).GetClampedToMaxSize(FMath::Sqrt(Most*Most-Deep*Deep));
            By=FVector(Flat.X,Flat.Y,Deep);
        }
        Ankle[Leg]=Top+By;
        S.Rise[Leg]=Ankle[Leg].Z+Sole;
        PlaceLimb(Rider,Thigh,Calf,Heel,Ankle[Leg],FMath::Lerp(Bent(Joint(Thigh),Joint(Calf),Joint(Heel)),Ahead,Easy));
        FTransform Foot=Rider->GetBoneTransformByName(Heel,Space);
        Foot.SetRotation((Local*Shoe[Leg].Heel).GetNormalized());
        Rider->SetBoneTransformByName(Heel,Foot,Space);
        FTransform Tip=Rider->GetBoneTransformByName(Toe,Space);
        Tip.SetRotation((Local*Shoe[Leg].Toe).GetNormalized());
        Rider->SetBoneTransformByName(Toe,Tip,Space);
    }
    // Not before he is on the straight to the door.
    const float Late=S.Bends ? 1.f-Ramp(float(FVector::Dist2D(Root.GetLocation(),Door.GetLocation())),10.f,110.f) : 1.f;
    if (Last) DrawBack(Rider,Root,Side,Ramp(float(Now/T),.5f,.95f)*Late);
    return true;
}

// A picture that took long is walked in short ones: what he keeps from one to the next does not take a jump.
bool Walk(UPoseableMeshComponent* Rider, FTransform& Root, float Side, const FTransform& Door, const TArray<FTransform>& Standing)
{
    double Into=0.;
    const double Dt=Elapsed(Rider,Into);
    if (Into<=0.) { Begin(Rider,Root,Standing); return true; }
    if (!Stroll.On) return false;
    const int Parts=Dt>1./15.+.001 ? FMath::Clamp(int(Dt*60.+.99),2,30) : 1;
    if (Parts==1) return Tread1(Rider,Root,Side,Door,Standing,Dt,Dt/Into,true);
    // Standing may be the very bones that each part moves.
    const TArray<FTransform> Stood=Standing, Bones=Rider->BoneSpaceTransforms;
    const FTransform Given=Root;
    const FVector Was=Stroll.Last;
    for (int I=1; I<=Parts; ++I)
    {
        Root=Given;
        Rider->BoneSpaceTransforms=Bones;
        if (I<Parts) Root.SetLocation(FMath::Lerp(Was,Given.GetLocation(),double(I)/Parts));
        if (!Tread1(Rider,Root,Side,Door,Stood,Dt/Parts,Dt/Into,I==Parts)) return false;
    }
    return true;
}

// The short way, too, when he comes to it faster than two steps can take up.
bool Sprint(UPoseableMeshComponent* Rider, FTransform& Root, float Side, const FTransform& From, const FTransform& Door)
{
    double Into=0.;
    Elapsed(Rider,Into);
    FTransform At=From;
    const double Fast=Stroll.Pace.Size2D(), Far=FVector::Dist2D(From.GetLocation(),Door.GetLocation());
    if (Into>0. && Stroll.On && Stroll.Steps==0)
    {
        // Two steps that go up or down a kerb need the care of the walk, too.
        const FReferenceSkeleton& Ref=Rider->GetSkinnedAsset()->GetRefSkeleton();
        double Low=1.e9, High=-1.e9;
        for (int Leg=0; Leg<2; ++Leg)
            for (const FTransform& Spot : {From,Door})
            {
                const FVector Heel=(Held(Ref,Rider->BoneSpaceTransforms,Leg ? TEXT("foot_r") : TEXT("foot_l"))*Spot).GetLocation(), Ball=(Held(Ref,Rider->BoneSpaceTransforms,Leg ? TEXT("ball_r") : TEXT("ball_l"))*Spot).GetLocation();
                for (int I=0; I<Rims; ++I)
                {
                    const double Ground=Under(Rider,AtRim(Ball,Ball-Heel,I));
                    Low=FMath::Min(Low,Ground);
                    High=FMath::Max(High,Ground);
                }
            }
        Stroll.Edge=High-Low>4.;
    }
    if (Into>0. && !Stroll.On) return false;
    if (Into>0. && !Stroll.Edge && (Fast<30. || (Fast<150. && Far<12. && FMath::Min(Stroll.Air[0],Stroll.Air[1])<3.))) return false;
    if (!Walk(Rider,At,Side,Door,Rider->BoneSpaceTransforms) || Into<=0.) return false;
    Root=At;
    return true;
}

// The walk ends a short way from the mark. Cover that in two steps, the
// outside shoe first. The other keeps its print and lifts only its heel
// before it leaves, so neither of them glides.
void Shuffle(UPoseableMeshComponent* Rider, FTransform& Root, const FTransform& From, const FTransform& To,
    float Side, float Time)
{
    // Out of a sprint he cannot stop on the spot.
    if (!Leaving && Sprint(Rider,Root,Side,From,To)) return;
    constexpr auto Space=EBoneSpaces::ComponentSpace;
    for (const TCHAR* Joint : {TEXT("foot_l"),TEXT("foot_r"),TEXT("ball_l"),TEXT("ball_r")})
    {
        if (Rider->GetBoneIndex(Joint)==INDEX_NONE) return;
    }
    const double Far=FMath::Min(1.,FVector::Dist2D(From.GetLocation(),To.GetLocation())/60.);
    // Down from a kerb he goes low enough as it is.
    const double Dip=6.5*Far*FMath::Clamp(1.-(From.GetLocation().Z-To.GetLocation().Z-3.)/9.,0.,1.);
    Root.AddToTranslation(FVector(0.,0.,-Dip*FMath::Sin(Ramp(Time,0.f,1.f)*PI)));
    Rider->SetRelativeTransform(Root);
    const FVector Front=Root.TransformVectorNoScale(FVector::YAxisVector);
    const FQuat Into=Root.GetRotation().Inverse();
    const double Easy=FMath::Min(1.,6.*FMath::Min(Time,1.f-Time));      // the knees as he stands at either end
    const auto Joint=[&](const TCHAR* Name) { return Root.TransformPosition(Rider->GetBoneTransformByName(Name,Space).GetLocation()); };
    for (int Leg=0; Leg<2; ++Leg)
    {
        const FName Heel=Leg ? TEXT("foot_r") : TEXT("foot_l"), Toe=Leg ? TEXT("ball_r") : TEXT("ball_l");
        const FTransform Foot=Rider->GetBoneTransformByName(Heel,Space), Ball=Rider->GetBoneTransformByName(Toe,Space);
        FTransform A=Foot*From, B=Foot, BallA=Ball*From, BallB=Ball;
        Flatten(Rider->GetSkinnedAsset()->GetRefSkeleton(),Heel,Toe,B,BallB);
        B=B*To;
        BallB=BallB*To;
        for (FTransform* Part : {&A,&BallA}) Part->AddToTranslation(FVector(0.,0.,Raise[0][Leg]));
        for (FTransform* Part : {&B,&BallB}) Part->AddToTranslation(FVector(0.,Nudge[Leg],Raise[1][Leg]));
        const bool Outside=(Leg==0)==(Side<0.f);
        // Close to the side of a kerb: straight up past its edge, then over it. The other shoe stays where it is.
        const bool Edges=Leaving && Nudge[Leg]!=0. && Raise[0][Leg]-Raise[1][Leg]+From.GetLocation().Z-To.GetLocation().Z>5.;
        const float Off=Edges ? .05f : Outside ? .09f : .46f, Long=Edges ? .9f : Outside ? .45f : .48f;
        const double Step=Edges ? Ramp(Time,.17f,.42f) : Ramp(Time,Off+.14f*Long,Off+.86f*Long), Gap=FVector::Distance(BallA.GetLocation(),BallB.GetLocation());
        const FQuat Flat=FQuat::Slerp(A.GetRotation(),B.GetRotation(),Step);
        const FVector Sole=Flat.RotateVector(A.GetRotation().UnrotateVector(BallA.GetLocation()-A.GetLocation()));
        const double Peel=.7*FMath::Min(1.,Gap/60.)*Ramp(Time,FMath::Max(Off-.26f,0.f),Off+.075f)*(1.f-Ramp(Time,Off,Off+.75f*Long));
        const FQuat Tilt(FVector::CrossProduct(FVector::UpVector,Sole).GetSafeNormal(),Peel);
        // Off the ground before it goes anywhere, and there before it is down.
        const double Rise=Ramp(Time,Off,Off+Long);
        FVector Print=FMath::Lerp(BallA.GetLocation(),BallB.GetLocation(),Step);
        Print.Z=FMath::Lerp(BallA.GetLocation().Z,BallB.GetLocation().Z,Edges ? Ramp(Time,.3f,.98f) : Rise);
        // A shoe still in the air from his run has less of a lift to make.
        const double Air=FMath::Max(0.,BallA.GetLocation().Z-From.GetLocation().Z-2.);
        Print.Z+=FMath::Max(0.,FMath::Min(7.3,.31*Gap)-.5*Air)*FMath::Sin(Rise*PI);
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
    if (Out || Stepped) Stroll.On=false;
    else if (Phase<=0.f && Walk(Rider,Root,Side,Door,Standing)) return;
    Stepped|=Stroll.On;         // the walk ends like the two steps
    const bool Walked=!Out && Stroll.Laid;
    const double Stand=Walked ? Stroll.Stand : 0.;
    Curb+=Stand;
    if (Walked) Root.AddToTranslation(FVector(0.,0.,(Stand+Stroll.Left)*(1.f-Ramp(Phase,0.f,.16f))));
    const float Hold=1.f-Ramp(Phase,.82f,.94f), Join=Ramp(Phase,0.f,.16f), Weight=Join*Hold;
    const double Wary=Out ? 0. : (Stepped ? 1. : Ramp(Phase,0.f,.04f))*(1.-Ramp(Phase,.09f,.16f));
    // Next to his steps the pose below holds the shoes on their prints, even with no weight yet: else they jump for a picture.
    if (Weight<=.0001f && !(Stepped && Phase>0.f && Phase<.5f))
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
    // Up on the pavement he gives in the knees a little first, or all of the
    // height would go within a few pictures.
    const double Give=Curb>Beside+3. ? 1.5*FMath::Square(1.f-Ramp(Phase,-.04f,.25f)) : 0.;
    const double Rise=Beside+(Curb-Beside)*(1.f-(Curb>Beside+3. ? Ramp(Phase,-.08f,.34f) : Ramp(Phase,.14f,.42f))-Give);
    double High=Rise;
    const bool Lowers=Curb>Beside+3. && W.Close && !W.Out && Phase<.5f;
    if (Lowers)
    {
        // Down from it evenly, until he is as low as from the road: there is little time for that height.
        const double Began=.03, T=FMath::Max(0.f,Phase), Down=113.*(T<Began ? T*T/(2.*Began) : T-.5*Began)+40.*FMath::Max(0.,T-.2);
        const double Flat=Path(W.Hips,Phase,Side).Z, Stands=(Held(Rider->GetSkinnedAsset()->GetRefSkeleton(),Standing,TEXT("pelvis"))*Door).GetLocation().Z+(Walked ? Stand+Stroll.Left : 0.);
        High=FMath::Max(Stands-Down,Flat+Beside-FMath::Max(0.,Path(W.Hips,0.,Side).Z+Beside-Stands)*(1.-Join))-Flat;
    }
    const auto Carried=[&](FVector P)
    {
        if (!W.Close) return Outdoors(P,98.,166.);
        P.Z+=High*FMath::SmoothStep(92.,140.,FMath::Abs(P.Y));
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
    FVector Moves=(Carried(Path(W.Hips,Phase,Side))-Point(TEXT("pelvis")))*Weight;
    if (Lowers) Moves.Z=Path(W.Hips,Phase,Side).Z+High-Point(TEXT("pelvis")).Z;
    Root.AddToTranslation(Moves);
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
        FQuat Initial=Bone(Heel).GetRotation(), Tip=Bone(Toe).GetRotation();
        const FVector Shoe=Bone(Toe).GetLocation()-Bone(Heel).GetLocation();
        const double Long=Shoe.Size();
        FVector Front=Shoe.GetSafeNormal();
        const bool Again=Outside && W.Close;       // this shoe has a print beside the sill, too
        // The ball of the foot as the tables have it.
        const auto Step=[&](double T, FVector& Turn)
        {
            Turn=Path(Outside ? W.TrailTurn : W.LeadTurn,T,Side);
            FVector Ankle=Path(Outside ? W.Trail : W.Lead,T,Side);
            if (Again)
            {
                const double Down=W.Out && Beside<-15. ? FMath::SmoothStep(104.,128.,FMath::Abs(Ankle.Y)) : FMath::SmoothStep(92.,118.,FMath::Abs(Ankle.Y));
                Ankle.Z+=Beside*Down;
                if (W.Out) Ankle.Y+=Side*PrintOut*Down;
            }
            else Ankle=Outdoors(Ankle,92.,150.);
            return Ankle+Long*Along(Turn);
        };
        FVector Turn, Began;
        const FVector First=Step(0.,Began);
        FVector Print=Step(Phase,Turn);
        if (!Outside && W.Close && Phase<.26f) Print.Z=FMath::Max(Print.Z,First.Z);      // the heel comes up over the ball, that does not sink
        // He stands where his own steps have brought him. That print holds
        // until the shoe is in the air; only there it joins the tables. One
        // far from theirs, as of a running man, goes over to them at once.
        FTransform HeelAt=Held(Ref,Standing,Heel), BallAt=Held(Ref,Standing,Toe);
        if (const FTransform Ran=HeelAt, RanTip=BallAt; Stepped && Flatten(Ref,Heel,Toe,HeelAt,BallAt))
        {
            // Nor does the shoe go back to how it was in his stride as it leaves the print.
            const float Yet=1.f-Ramp(Phase,.15f,.57f);
            const auto Even=[Yet](const FTransform& To, const FTransform& Was) { return FQuat::Slerp(FQuat::Identity,(To.GetRotation()*Was.GetRotation().Inverse()).GetNormalized(),Yet); };
            Front=Even(HeelAt,Ran).RotateVector(Front);
            Initial=Even(HeelAt,Ran)*Initial;
            Tip=Even(BallAt,RanTip)*Tip;
        }
        HeelAt=HeelAt*Door;
        BallAt=BallAt*Door;
        if (Walked) for (FTransform* Part : {&HeelAt,&BallAt}) Part->AddToTranslation(Stroll.Over[Leg]+FVector(0.,0.,Stand));
        for (FTransform* Part : {&HeelAt,&BallAt}) Part->AddToTranslation(FVector(0.,Nudge[Leg],Raise[1][Leg]*(Stepped ? 1.f : Ramp(Phase,0.f,.1f))));
        const FVector Stood=BallAt.GetLocation()-HeelAt.GetLocation(), Off=BallAt.GetLocation()-First;
        const FVector Miss=Again ? BallAt.GetLocation()-FVector(W.Mark.X,Side*W.Mark.Y,W.Mark.Z+Curb) : Off;
        const bool Near=Miss.SizeSquared2D()<FMath::Square(35.) && FMath::Abs(Miss.Z)<30.;
        // Out of the car and up on a kerb: first over its edge, then outward.
        const bool Climbs=Again && Near && W.Out && Curb>Beside+6.;
        // It is off the ground before it goes anywhere.
        const double Gone=!Near ? Ramp(Phase,.02f,.17f) : Again ? Ramp(Phase,.032f,Climbs ? .18f : W.Out ? .19f : .172f) : Outside ? Ramp(Phase,.515f,.615f) :
            W.Close ? Ramp(Phase,W.Out ? .209f : .2f,.32f) : Ramp(Phase,.15f,.28f);
        const double Keep=1.-Gone, Lift=Climbs ? Ramp(Phase,.005f,.27f) : !Near ? Ramp(Phase,0.f,.17f) : Again ? Ramp(Phase,.005f,W.Out ? .21f : .185f) : Gone;
        Turn.X+=Keep*(Stood.Z/FMath::Max(1.,Stood.Size2D())-Began.X);
        Turn.Y+=Keep*FMath::FindDeltaAngleRadians(Began.Y,FMath::Atan2(Stood.Y,Stood.X));
        Print+=FVector(Keep*Off.X,Keep*Off.Y,(1.-Lift)*Off.Z);
        if (Again)
        {
            // The step between the two prints. He pushes off with the ball of the foot.
            // On a high kerb the outer toe needs more room to clear the lip before it can settle.
            const double Clearance=Climbs ? FMath::Lerp(7.5,11.5,FMath::SmoothStep(28.,40.,Curb-Beside)) : 10.;
            Print.Z+=FMath::Sin(Lift*PI)*(5.6+FMath::Min(Clearance,.613*FMath::Abs(Off.Z)));
            Turn.X-=(.62+.5*FMath::Min(1.,FMath::Abs(Off.Z)/15.))*Ramp(Phase,.02f,.11f)*(1.f-(W.Out ? Ramp(Phase,.19f,.32f) : Ramp(Phase,.17f,.285f)));
        }
        // Down from a kerb it goes past the edge first.
        if (Again && !W.Out && Off.Z>5.)
        {
            const FVector Sole=BallAt.GetLocation()-HeelAt.GetLocation(), Here=BallAt.GetLocation(), There=First;
            double Last=0.;
            for (int I=0; I<=16; ++I)
            {
                const double At=I/16.;
                FVector Is=FMath::Lerp(Here,There,At);
                Is.Z=Here.Z;
                if (Highest(Rider,Is,FMath::Lerp(Sole,Long*Along(FVector(0.,Began.Y,0.)),At))>There.Z-Tread+3.) Last=FMath::Min(1.,At+1./16.);
            }
            double X=Last;
            for (int I=0; I<6; ++I) X=FMath::Clamp(X-(X*X*(3.-2.*X)-Last)/FMath::Max(.3,6.*X*(1.-X)),0.,1.);
            const float Past=float(.025+.115*X), Fall=float(1.5*(Off.Z+3.)/(116.*Transfer));
            const double Went=Ramp(Phase,.025f,.14f), Fell=Ramp(Phase,Past,Past+Fall);
            FVector Lies;
            Print=Step(Phase,Lies);
            Print+=FVector((1.-Went)*Off.X,(1.-Went)*Off.Y,(1.-Fell)*(Off.Z+3.5*Ramp(Phase,.004f,.03f)));
        }
        // One that goes over to the tables from far away is lifted for it, not dragged.
        else if (!Again && !Near && !W.Out) Print.Z+=FMath::Sin(Lift*PI)*FMath::Min(7.,.16*Miss.Size2D());
        // Getting out onto a pavement he sets this shoe down toe first, not into the edge.
        if (Again && W.Out && Beside>3. && Phase>.44f && Phase<.6f)
        {
            FVector Lies;
            Print.Z=FMath::Max(Print.Z,Step(.44,Lies).Z);
        }
        // The leading shoe, too, comes off the ground first.
        if (!Outside && W.Close) Print.Z+=1.5*Ramp(Phase,.18f,.2f)*(1.f-Ramp(Phase,.24f,.3f));
        const FVector Goal=Along(Turn);

        const double Pass=Outside ? Ramp(Phase,.52f,.613f)*(1.f-Ramp(Phase,.65f,.735f)) : 0.;
        // The leading knee stays low and swings round the steering wheel, not up through its rim.
        const double Tuck=Outside ? 0. : Ramp(Phase,.59f,.68f)*(1.f-Ramp(Phase,.76f,.83f));
        // The other knee keeps clear of the door he has just come past.
        const double Shy=Outside && !W.Out ? Ramp(Phase,.5f,.57f)*(1.f-Ramp(Phase,.62f,.69f)) : 0.;
        const FVector Pole(1.,Side*((Outside ? .34 : -.34)-.33*Pass-.22*Tuck-.2*Shy),.42+.36*Pass-.31*Tuck);
        PlaceLimb(Rider,Thigh,Calf,Heel,Print-Long*Goal,
            FMath::Lerp(Bent(Point(Thigh),Point(Calf),Point(Heel)),Pole.GetSafeNormal(),double(Join)),Hold);

        // On the ground a shoe turns about the upright, or it would stand on its edge.
        const double Upright=Near ? 0. : 1.-Ramp(Phase,.3f,.57f);
        const auto Swung=[&](const FVector& To, const FQuat& From)
        {
            const FVector Now=Root.TransformVectorNoScale(Front);
            const FQuat Yaw(FVector::UpVector,Upright*FMath::FindDeltaAngleRadians(FMath::Atan2(Now.Y,Now.X),FMath::Atan2(To.Y,To.X)));
            return Into*FQuat::FindBetweenNormals(Yaw.RotateVector(Now),To)*Yaw*Root.GetRotation()*From;
        };
        const double Flat=Again ? 1.-Ramp(Phase,.515f,.615f) : Keep;
        const FQuat Swivel=Again || !Near ? FQuat(FVector::UpVector,FMath::FindDeltaAngleRadians(FMath::Atan2(Stood.Y,Stood.X),Turn.Y)) : FQuat::Identity;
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
