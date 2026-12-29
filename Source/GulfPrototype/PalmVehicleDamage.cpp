#include "PalmVehicle.h"
#include "PalmClips.h"
#include "PalmCrashFx.h"
#include "PalmDent.h"
#include "PalmDoorShot.h"
#include "PalmImpactFeedback.h"
#include "PalmPaintScar.h"
#include "PalmReact.h"
#include "PalmSolanoCabin.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MaterialShared.h"

namespace
{
FVector ContactVelocity(const FPalmRoadDynamics& Road, const FVector& Offset)
{
    return Road.Velocity + FVector(-Offset.Y, Offset.X, 0) * Road.YawRate;
}
constexpr int32 Front = 0, Rear = 1, Left = 2, Right = 3;
bool bBlastNow = false;             // what DeformAt is told of comes from a blast and not from a bullet
FVector ShotNow = FVector::ZeroVector;          // and which way the bullet went
int32 LeafNow = 0;                  // and in which door, if that stands open: 1 left, 2 right

int32 GCarSkin = 1;
FAutoConsoleVariableRef CVarCarSkin(TEXT("palm.CarSkin"), GCarSkin,
    TEXT("1 = a car hit for the first time keeps its old skin until the one with the dents can be drawn; 0 = as before, the whole body is gone for a frame."), ECVF_Default);

/** SetMaterial has the engine draw nothing at all until the pipelines of the new material are ready, and that is a frame at least. */
void PutOnSkin(UStaticMeshComponent& Piece, int32 Slot, UMaterialInstanceDynamic* Skin)
{
    if (!GCarSkin)
    {
        Piece.SetMaterial(Slot, Skin);
        return;
    }
    if (Piece.OverrideMaterials.Num() <= Slot) Piece.OverrideMaterials.SetNumZeroed(Slot + 1);
    Piece.OverrideMaterials[Slot] = Skin;
}

FLinearColor PaintOf(const UStaticMeshComponent* Body)
{
    FLinearColor Paint(.22f, .22f, .22f);
    // The black trim of the Calima comes before its shell.
    if (const int32 Shell = Body ? Body->GetMaterialIndex(TEXT("Calima_11")) : INDEX_NONE; Shell != INDEX_NONE)
        if (const UMaterialInterface* Skin = Body->GetMaterial(Shell); Skin && Skin->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Car Paint Color")), Paint)) return Paint;
    for (int32 Slot = 0; Body && Slot < Body->GetNumMaterials(); ++Slot)
        if (const UMaterialInterface* Skin = Body->GetMaterial(Slot); Skin && Skin->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Car Paint Color")), Paint)) break;
    return Paint;
}

/** One of the four dents the materials know: a dish of that radius, pushed by that much, and how badly the paint is scratched or the glass is cracked in it. */
struct FDish { FVector Centre = FVector::ZeroVector, Push = FVector::ZeroVector; float Radius = 1.f, Level = 0.f; };
/** What a side of the car has taken. Narrow: 0 from a wall, 1 from a post. Shot: 1 from bullets. Scuff: how badly something has slid along it. */
struct FStruck { FVector Point = FVector::ZeroVector, Inward = FVector::ForwardVector; float Crush = 0.f, Glazing = 0.f, Narrow = .35f, Shot = 0.f, Scuff = 0.f; };
struct FShape { FVector Size; double Hinge = 80., TailPane = -100.; };

// A knock at thirty kilometres an hour is an eighth of the worst one, and shows. Bullets do not push a door in, however many there are.
float SeenOf(const FStruck& Z) { return FMath::Lerp(FMath::Pow(Z.Crush, .62f), Z.Crush, Z.Shot); }
float DepthOf(const FStruck& Z, const FVector& Size, bool bEnd)
{
    return SeenOf(Z) * FMath::Clamp(float(Size.X) * .115f, 28.f, 65.f) * (bEnd ? FMath::Lerp(.92f, 1.08f, Z.Narrow) : .74f);
}

/**
 * One smooth dish on each side, and the ripples the material puts into it, look like clay. What makes sheet metal of it: a post cuts a notch and a wall pushes the whole nose in,
 * two dishes half a ripple apart have no ripples left, the bonnet folds up behind the dent, and the windows crack where they are and not where the bumper is.
 * The materials know four dents and no more, so all this lives off the sides that are whole.
 */
void FoldMetal(const FStruck (&Zones)[4], const FShape& Shape, FDish (&Skin)[4], FDish (&Pane)[4])
{
    const FVector& Size = Shape.Size;
    TArray<int32, TInlineAllocator<4>> Hit, Free;
    for (int32 I = 0; I < 4; ++I)
    {
        const FStruck& Z = Zones[I];
        if (Z.Crush < .008f && Z.Glazing < .02f) { Free.Add(I); continue; }
        Hit.Add(I);
        const float Seen = SeenOf(Z), Wide = I < 2 ? FMath::Lerp(.50f + .42f * Seen, .27f + .30f * Seen, Z.Narrow) : FMath::Lerp(.44f + .36f * Seen, .25f + .28f * Seen, Z.Narrow);
        FDish& D = Skin[I];
        D.Centre = Z.Point;
        D.Radius = FMath::Max(FMath::Clamp(float(Size.Y) * Wide, 34.f, 205.f), 110.f * Z.Scuff);
        D.Push = Z.Inward * DepthOf(Z, Size, I < 2) + FVector(0., 0., I < 2 ? 3. * Seen : 0.);
        D.Level = FMath::Max(FMath::Lerp(.55f * FMath::Pow(Z.Crush, .3f), Z.Crush, Z.Shot), .9f * Z.Scuff);
        Pane[I] = D;
        Pane[I].Level = Z.Glazing;
    }
    const auto Bad = [&Zones](int32 I) { return Zones[I].Crush + .3f * Zones[I].Glazing; };
    Hit.Sort([&Bad](int32 A, int32 B) { return Bad(A) > Bad(B); });
    if (Hit.Num() == 0 || Free.Num() == 0) return;

    // Half a ripple is 13.7 cm: sin(.115 (x + y)) in the material. What has slid along a flank has scratched it over a door and more, so there it is three of them.
    const auto Twin = [&Zones](FDish& One, FDish& Other, int32 I)
    {
        const double Off = (I > 1 && Zones[I].Scuff > .3f ? 1.5 : .5) * UE_PI / .115;
        const FVector Aside = I < 2 ? FVector(0., Off, 0.) : FVector(Off, 0., 0.);
        const float In = FMath::SmoothStep(0.f, 1.f, 1.f - float(Off) / FMath::Max(One.Radius, 34.f));
        One.Push *= .5 / FMath::Max(.6f, In);
        Other = One;
        One.Centre -= Aside; Other.Centre += Aside;
    };

    // The panes first: each window gets its star, and a side that is whole lends its place to the push of the lamps and doors.
    TArray<int32, TInlineAllocator<4>> Room = Free;
    for (const int32 I : Hit)
    {
        if (Room.Num() == 0) break;
        const FStruck& Z = Zones[I];
        const int32 At = Room[0];
        Room.RemoveAt(0);
        Pane[At] = Skin[I];
        Pane[At].Level = I < 2 ? .66f * FMath::SmoothStep(.02f, .22f, Z.Crush) * (1.f - Z.Shot) : 0.f;
        FDish& Star = Pane[I];
        Star.Push = FVector::ZeroVector;
        Star.Radius = float(Size.Y) * (.16f + .42f * Z.Glazing);
        if (Z.Point.Z < .58 * Size.Z)           // otherwise the glass itself was hit, and there it cracks
            Star.Centre = I == Front ? FVector(.1 * Size.X, .4 * Z.Point.Y, .8 * Size.Z) : I == Rear ? FVector(Shape.TailPane, .4 * Z.Point.Y, .76 * Size.Z)
                : FVector(FMath::Clamp(Z.Point.X, -.2 * Size.X, .1 * Size.X), Z.Point.Y * .9, .74 * Size.Z);
    }

    const int32 Worst = Hit[0];
    const float Seen = SeenOf(Zones[Front]), Nose = .47f * float(Size.X) - float(Shape.Hinge);
    const float Up = Zones[Front].Shot < .5f ? 17.f * FMath::SmoothStep(.35f, .95f, Seen) : 0.f;
    const int32 Folds = Up < 1.f ? 0 : Free.Num() > 1 ? Free.Num() - 1 : Zones[Front].Crush > .35f ? 1 : 0;
    int32 Next = 0;
    if (Free.Num() > Folds)
    {
        if (Hit.Num() == 1 && Room.Num() > 0) Twin(Pane[Free[0]], Pane[Room[0]], Worst);
        Twin(Skin[Worst], Skin[Free[Next++]], Worst);
    }
    for (int32 K = 0; K < Folds && Next < Free.Num(); ++K)
    {
        FDish& D = Skin[Free[Next++]];
        const double Aside = Folds > 1 ? (K == 0 ? -.17 : .17) : 0.;
        D.Centre = FVector(Shape.Hinge + .47 * Nose, .3 * Zones[Front].Point.Y + Aside * Size.Y, .61 * Size.Z);
        D.Radius = Folds > 1 ? FMath::Min(.36f * float(Size.Y), .5f * Nose) : FMath::Min(.46f * float(Size.Y), .55f * Nose);
        D.Push = FVector(-.3 * Up, 0., Folds > 1 ? .8 * Up : Up);
    }
}
}

float APalmVehicle::GetBodyDamage() const
{
    float Peak = 0.f;
    for (const FDamageZone& Zone : DamageZones) Peak = FMath::Max(Peak, Zone.Crush);
    return Peak;
}

float APalmVehicle::GetGlassDamage() const
{
    float Peak = 0.f;
    for (const FDamageZone& Zone : DamageZones) Peak = FMath::Max(Peak, Zone.Glazing);
    return Peak;
}

float APalmVehicle::GetWheelDamage() const
{
    float Peak = 0.f;
    for (const FRoadWheel& Wheel : RoadWheels) Peak = FMath::Max(Peak, Wheel.Damage);
    return Peak;
}

float APalmVehicle::GetPowerFactor() const
{
    const bool bMidEngine = ModelId == TEXT("Scythe") || ModelId == TEXT("VantaGT");
    const float AtEngine = DamageZones[bMidEngine ? Rear : Front].Crush;
    const float AtOtherEnd = DamageZones[bMidEngine ? Front : Rear].Crush;
    return 1.f - .50f * AtEngine * AtEngine - .12f * AtOtherEnd - .12f * GetWheelDamage();
}

void APalmVehicle::ReportImpact(const FHitResult& Hit, APalmVehicle* Other, float ObstacleRetention)
{
    const FVector N = Hit.ImpactNormal.GetSafeNormal2D();
    if (N.IsNearlyZero()) return;
    FVector Relative = ContactVelocity(Road, Hit.ImpactPoint - GetActorLocation());
    if (Other) Relative -= ContactVelocity(Other->Road, Hit.ImpactPoint - Other->GetActorLocation());
    const float Closing = FMath::Max(0.f, float(-FVector::DotProduct(Relative, N)));
    const float Tangential = FVector::VectorPlaneProject(Relative, N).Size2D();

    UPalmCrashFx* const Fx = Kind == EPalmVehicleKind::Car ? UPalmCrashFx::In(this) : nullptr;
    if (Fx && !Other && ObstacleRetention < .5f && UPalmCrashFx::IsHydrant(Hit.GetComponent())) ObstacleRetention = .5f;       // cast iron: it gives way, but not for nothing
    const float Share = Other ? Other->Road.MassKg / (Other->Road.MassKg + Road.MassKg) : ObstacleRetention;
    bool bBrokenHere = false, bBrokenThere = false;
    const auto Worn = [](const APalmVehicle* Car)
    {
        FVector2f Sum(0.f, 0.f);
        if (Car) for (const FDamageZone& Zone : Car->DamageZones) Sum += FVector2f(Zone.Crush, Zone.Glazing);
        return Sum;
    };
    const FVector2f WornHere = Worn(this), WornThere = Worn(Other);
    const bool bHere = DeformAt(Hit.ImpactPoint, N, Closing * Share, Tangential * ObstacleRetention,
                                Hit.GetActor(), bBrokenHere);
    const bool bThere = Other && Other->DeformAt(Hit.ImpactPoint, -N, Closing * (1.f-Share), Tangential,
                                                 this, bBrokenThere);
    const bool bAccepted = bHere || bThere;
    if (Fx)
    {
        // What the eye gets of it. Each car loses its own pieces, with the pace it had itself.
        const auto Show = [&](APalmVehicle& Car, const FVector& Out, float Into, float Along, const FVector2f& Was)
        {
            if (Car.Kind != EPalmVehicleKind::Car || !Car.ModelRoot) return;
            const FTransform& Model = Car.ModelRoot->GetComponentTransform();
            const FVector Way = Model.InverseTransformVectorNoScale(Out).GetSafeNormal2D();
            const FVector2f Is = Worn(&Car);
            FPalmBlow Blow;
            Blow.Wall = Fx->Reach(Hit.ImpactPoint, Out, &Car);
            Blow.At = Hit.ImpactPoint;
            Blow.At.Z = FMath::Clamp(Blow.At.Z, Model.GetLocation().Z + 38., Model.GetLocation().Z + .54 * Car.Dimensions.Z);
            Blow.Normal = Out;
            Blow.Motion = ContactVelocity(Car.Road, Hit.ImpactPoint - Car.GetActorLocation());
            Blow.Closing = Into; Blow.Slide = Along;
            Blow.Zone = FMath::Abs(Way.X) > FMath::Abs(Way.Y) ? (Way.X < 0. ? Front : Rear) : (Way.Y > 0. ? Left : Right);
            Blow.Fresh = Is.X - Was.X; Blow.Glass = UPalmDents::Panes(Car) ? 0.f : Is.Y - Was.Y;
            Blow.Paint = PaintOf(Car.Body);
            Blow.Struck = Hit.GetComponent();
            Fx->Blow(Blow);
            if (Blow.Fresh > 0.f && Blow.Wall > 0.f)
            {
                Fx->Face(Car, Blow.Zone, 1.f - (Blow.Wall - 28.f) / 67.f, 0.f, Blow.Fresh / FMath::Max(.01f, Car.DamageZones[Blow.Zone].Crush), (Along - 240.f) / 700.f);
                Car.UpdateDamageMaterials();
            }
            const bool bMidEngine = Car.ModelId == TEXT("Scythe") || Car.ModelId == TEXT("VantaGT");
            Fx->Hurt(Car, Car.ModelRoot, Car.Dimensions, Car.DamageZones[Front].Crush, Car.DamageZones[bMidEngine ? Rear : Front].Crush, bMidEngine);
        };
        if (bHere) Show(*this, N, Closing * Share, Tangential * ObstacleRetention, WornHere);
        if (bThere) Show(*Other, -N, Closing * (1.f-Share), Tangential, WornThere);
        // Head-on into something that stays where it is: the body closes up with it.
        const auto Sunk = [&Fx](const APalmVehicle& Car, const FVector& Out, bool bEnd)
        {
            const FVector Way = Car.ModelRoot->GetComponentTransform().InverseTransformVectorNoScale(Out).GetSafeNormal2D();
            const bool bAtEnd = FMath::Abs(Way.X) > FMath::Abs(Way.Y);
            if (bAtEnd != bEnd) return 0.f;
            const int32 I = bAtEnd ? (Way.X < 0. ? Front : Rear) : (Way.Y > 0. ? Left : Right);
            FVector3f Faces[4] = { { .35f, 0.f, 0.f }, { .35f, 0.f, 0.f }, { .35f, 0.f, 0.f }, { .35f, 0.f, 0.f } };
            Fx->Faces(Car, Faces);
            const FDamageZone& Zone = Car.DamageZones[I];
            if (const float Dent = UPalmDents::Sunk(Car, uint8(I)); Dent >= 0.f) return Dent;
            return DepthOf({ Zone.Point, Zone.Inward, Zone.Crush, Zone.Glazing, Faces[I].X, Faces[I].Y }, Car.Dimensions, bEnd);
        };
        const auto Lean = [&](APalmVehicle& Car, const FVector& Out, const APalmVehicle* Against)
        {
            const float Own = Sunk(Car, Out, true);
            if (Own > 0.f) Fx->Press(Car, Car.ModelRoot, Car.Dimensions, Car.ModelRoot->GetComponentTransform().InverseTransformVectorNoScale(-Out).GetSafeNormal2D(), Own + (Against ? Sunk(*Against, -Out, false) : 0.f));
        };
        if (Tangential < .8f * Closing && ObstacleRetention > .9f && ModelRoot && (!Other || Other->ModelRoot))
        {
            if (bHere) Lean(*this, N, Other);
            if (bThere) Lean(*Other, -N, this);
        }
        // One dent in a third of a second is enough for the damage, but sparks fly for as long as the flank grinds along.
        if (Tangential > 240.f && Tangential > .8f * Closing && ModelRoot && ObstacleRetention > .6f)
            Fx->Scrape(ModelRoot, Hit.ImpactPoint, N, FVector::VectorPlaneProject(ContactVelocity(Road, Hit.ImpactPoint - GetActorLocation()), N), PaintOf(Body));
    }
    // His own crash, from thirty kilometres an hour on, is worth a film.
    if (bAccepted && Closing > 830.f && (IsPlayerControlled() || (Other && Other->IsPlayerControlled())))
    {
        PalmClips::Mark(TEXT("crash"));
        if (UPalmReact* const React = UPalmReact::Of(GetWorld())) React->Happened(Hit.ImpactPoint, TEXT("crash"));
    }
    if (bAccepted)
        if (auto* Feedback = GetWorld()->GetSubsystem<UPalmImpactFeedback>())
            Feedback->CarImpact(Hit.ImpactPoint, N, Closing * ObstacleRetention, Tangential * ObstacleRetention,
                                bBrokenHere || bBrokenThere, GetController() ? GetController() : Other ? Other->GetController() : nullptr, &Hit);
}

bool APalmVehicle::DeformAt(const FVector& WorldPoint, const FVector& Inward, float Closing, float Tangential,
                            AActor* Obstacle, bool& bBrokeGlass, bool bPointDamage)
{
    if (Kind != EPalmVehicleKind::Car || !GetWorld() || !ModelRoot) return false;
    const float Scrape = Tangential > 420.f && Closing > 35.f ? FMath::Clamp((Tangential-420.f)/3600.f, 0.f, .11f) : 0.f;
    const float KineticJoules = .5f * Road.MassKg * FMath::Square(Closing * .01f);
    const float Permanent = FMath::Clamp((KineticJoules / Road.MassKg - 2.5f) / 246.f, 0.f, .96f);
    if (FMath::Max(Permanent, Scrape) < .008f) return false;

    const FTransform& Model = ModelRoot->GetComponentTransform();
    FVector Point = Model.InverseTransformPosition(WorldPoint);
    FVector Direction = Model.InverseTransformVectorNoScale(Inward).GetSafeNormal2D();
    if (Direction.IsNearlyZero()) Direction = (-Point).GetSafeNormal2D();
    if (Direction.IsNearlyZero()) Direction = -FVector::ForwardVector;
    int32 Index = FMath::Abs(Direction.X) > FMath::Abs(Direction.Y)
        ? (Direction.X < 0 ? Front : Rear) : (Direction.Y > 0 ? Left : Right);
    if (const UStaticMeshComponent* const Leaf = !bPointDamage || !LeafNow ? nullptr : LeafNow == 1 ? LeftDoor.Get() : RightDoor.Get())
    {
        // A bullet in a door that stands open is damage to that side, at the place where it is with the door shut, whichever way the door looks now. There is no engine in it.
        const FVector At = Leaf->GetComponentTransform().InverseTransformPosition(WorldPoint);
        Point = Leaf->GetRelativeLocation() + FVector(-At.X, -At.Y, At.Z);
        Point.Y = FMath::Clamp(Point.Y, -.5*Dimensions.Y, .5*Dimensions.Y);         // the one that lifts has gone outwards first
        Index = LeafNow == 1 ? Left : Right;
        Direction = FVector(0., Index == Left ? 1. : -1., 0.);
    }
    FDamageZone& Zone = DamageZones[Index];
    const double Now = GetWorld()->GetTimeSeconds();
    if (!bPointDamage && Zone.LastObstacle == Obstacle && Now - Zone.LastContact < .32) return false;
    Zone.LastObstacle = Obstacle;
    Zone.LastContact = Now;
    if (!bPointDamage)
    {
        Point.X = FMath::Clamp(Point.X, -.49*Dimensions.X, .49*Dimensions.X);
        Point.Y = FMath::Clamp(Point.Y, -.46*Dimensions.Y, .46*Dimensions.Y);
        if (Index < 2) Point.X = (Index == Front ? .47 : -.47)*Dimensions.X;
        else Point.Y = (Index == Left ? -.47 : .47)*Dimensions.Y;
        Point.Z = FMath::Clamp(Point.Z, .24*Dimensions.Z, .55*Dimensions.Z);
    }
    const float Dose = FMath::Max(Permanent, Scrape);
    const float Previous = Zone.Crush;
    const float Blend = Dose / FMath::Max(.001f, Previous + Dose);
    Zone.Point = FMath::Lerp(Zone.Point, Point, Blend);
    Zone.Inward = FMath::Lerp(Zone.Inward, Direction, Blend).GetSafeNormal();
    Zone.Crush = FMath::Min(1.f, Previous + Dose*(1.f-.65f*Previous));
    const float OldGlass = Zone.Glazing;
    const bool AtGlassHeight = Point.Z > Dimensions.Z*.52;
    const float GlassDose = bPointDamage && AtGlassHeight ? FMath::Clamp(Dose*1.9f,.10f,.85f) :
        FMath::Clamp((Closing - (Index < 2 ? 820.f : 680.f)) / 1150.f, 0.f, .90f);
    Zone.Glazing = FMath::Min(1.f, OldGlass + GlassDose*(1.f-OldGlass*.55f));
    bBrokeGlass = OldGlass < .28f && Zone.Glazing >= .28f;

    for (FRoadWheel& Wheel : RoadWheels)
    {
        const float Reach = FMath::Clamp(float(Dimensions.Y*.84), 112.f, 195.f);
        const float Proximity = FMath::Clamp(1.f-float(FVector::Dist2D(Point, Wheel.Rest))/Reach, 0.f, 1.f);
        Wheel.Damage = FMath::Min(1.f, Wheel.Damage + FMath::Max(0.f,Permanent-.08f)*Proximity*1.65f);
    }
    Road.MotorAcceleration = BaseMotorAcceleration * GetPowerFactor();
    Road.TyreGrip = BaseTyreGrip * (1.f-.38f*GetWheelDamage());
    if (bPointDamage)
        if (UPalmCrashFx* const Fx = UPalmCrashFx::In(this)) Fx->Face(*this, Index, 1.f, 1.f, Blend);
    UPalmDents::FBlow Blow;
    {
        Blow.At = WorldPoint; Blow.In = bPointDamage && !bBlastNow && !ShotNow.IsNearlyZero() ? ShotNow : Inward;
        Blow.Closing = Closing; Blow.Along = Tangential;
        Blow.Dose = Dose; Blow.Glass = GlassDose;
        Blow.Thing = Obstacle; Blow.Side = uint8(Index);
        Blow.bShot = bPointDamage && !bBlastNow; Blow.bBlast = bBlastNow;
        Blow.bScrape = Scrape > Permanent;
        UPalmDents::Tell(*this, Blow);
        if (UPalmDents* const Dents = UPalmDents::In(this); Dents && Dents->Take(*this, Blow)) bBrokeGlass = false;           // it has let it be heard
    }
    UpdateDamageMaterials();
    UE_LOG(LogTemp, Display, TEXT("PALM_CAR_DAMAGE model=%s zone=%d normal=%.0f body=%.3f glass=%.3f wheel=%.3f power=%.3f materials=%d"),
        *ModelId,Index,Closing,Zone.Crush,Zone.Glazing,GetWheelDamage(),GetPowerFactor(),bDamageMaterialsReady);
    return true;
}

float APalmVehicle::TakeDamage(float Amount, const FDamageEvent& Event, AController* InstigatorController, AActor* Causer)
{
    const float Applied = Super::TakeDamage(Amount,Event,InstigatorController,Causer);
    if (Applied <= 0.f || Kind != EPalmVehicleKind::Car ||
        (!Event.IsOfType(FPointDamageEvent::ClassID) && !Event.IsOfType(FRadialDamageEvent::ClassID))) return Applied;
    FHitResult Hit;
    FVector Impulse;
    Event.GetBestHitInfo(this,Causer,Hit,Impulse);
    const FVector Inward = Hit.ImpactNormal.IsNearlyZero() ? Impulse.GetSafeNormal() : -Hit.ImpactNormal;
    bool Glass = false;
    float Force = FMath::Clamp(FMath::Sqrt(Applied)*95.f, 220.f, 1800.f);
    // A blast beside a car used to leave it a scratch. What the car gets goes by how far off its hull that was, up to where a blast hurts at all. The damage would not
    // tell: it falls off with the cube.
    const auto* const Blast = Event.IsOfType(FRadialDamageEvent::ClassID) && ModelRoot ? static_cast<const FRadialDamageEvent*>(&Event) : nullptr;
    UPalmCrashFx* const Fx = Blast ? UPalmCrashFx::In(this) : nullptr;
    float Caught = 0.f;
    if (Fx)
    {
        double Off = UE_BIG_NUMBER;
        for (const FHitResult& Each : Blast->ComponentHits) Off = FMath::Min(Off, FVector::Dist(Each.ImpactPoint, Blast->Origin));
        Caught = float(FMath::Clamp((Blast->Params.OuterRadius - Off) / FMath::Max(1.f, Blast->Params.OuterRadius - Blast->Params.InnerRadius), 0., 1.));
    }
    if (Caught > 0.f) Force = FMath::Max(Force, FMath::Lerp(520.f, 1680.f, Caught));
    bBlastNow = Event.IsOfType(FRadialDamageEvent::ClassID);
    ShotNow = bBlastNow ? FVector::ZeroVector : FVector(static_cast<const FPointDamageEvent&>(Event).ShotDirection);
    if (!bBlastNow) UPalmPaintScar::Struck(*this, Hit.ImpactPoint, ShotNow.IsNearlyZero() ? Inward : ShotNow);          // UPalmDents does not tell of shots
    LeafNow = bBlastNow ? 0 : FPalmDoorShot::Leaf(Hit);
    DeformAt(Hit.ImpactPoint, Inward, Force, 0.f, Causer, Glass, true);
    LeafNow = 0;
    bBlastNow = false;
    ShotNow = FVector::ZeroVector;
    if (Caught <= .04f) return Applied;

    // The windows go on all sides, and the paint chars.
    for (int32 I = 0; I < 4; ++I)
    {
        FDamageZone& Zone = DamageZones[I];
        if (Zone.Crush < .06f)
        {
            Zone.Point = I < 2 ? FVector(Dimensions.X*(I == Front ? .2 : -.27), 0., Dimensions.Z*.72)
                               : FVector(Dimensions.X*-.04, Dimensions.Y*(I == Left ? -.42 : .42), Dimensions.Z*.72);
            Zone.Inward = I < 2 ? FVector(I == Front ? -1. : 1., 0., 0.) : FVector(0., I == Left ? 1. : -1., 0.);
            Zone.Crush = FMath::Max(Zone.Crush, .05f * Caught);
        }
        Zone.Glazing = FMath::Max(Zone.Glazing, .35f + .65f * Caught);
        Fx->Face(*this, I, 0.f, 0.f, 1.f);              // it is no bullet, and it presses on the whole side
    }
    UpdateDamageMaterials();
    const FLinearColor Paint = PaintOf(Body);
    TArray<UStaticMeshComponent*, TInlineAllocator<8>> Pieces = {Body.Get(),LeftDoor.Get(),RightDoor.Get()};
    for (UStaticMeshComponent* Extra : Extras) Pieces.Add(Extra);
    for (UStaticMeshComponent* Piece : Pieces) if (Piece) Fx->Char(*this, *Piece, .1f + .82f * Caught);
    const bool bEmpty = !Driver && !IsBoarding() && !IsInTraffic() && !bPatrolUnit;
    if (bEmpty && Caught > .8f && ModelId != TEXT("Calima"))        // a lifting door that is a little open hangs beside the car
    {
        const bool bFromLeft = ModelRoot->GetComponentTransform().InverseTransformPosition(Hit.ImpactPoint).Y < 0.;
        SetDoorOpening(-1.f, bFromLeft ? .1f : .16f + .3f * Caught);
        SetDoorOpening(1.f, bFromLeft ? .16f + .3f * Caught : .1f);
    }
    Fx->Blasted(this, ModelRoot, Dimensions, Blast->Origin, Caught, Paint, bEmpty);
    const bool bMidEngine = ModelId == TEXT("Scythe") || ModelId == TEXT("VantaGT");
    Fx->Hurt(*this, ModelRoot, Dimensions, DamageZones[Front].Crush, FMath::Max(DamageZones[bMidEngine ? Rear : Front].Crush, .3f + .6f * Caught), bMidEngine);
    return Applied;
}

void APalmVehicle::UpdateDamageMaterials()
{
    const bool bInstall = !bDamageMaterialsReady;
    if (!DamagedBodyMaterial || !DamagedGlassMaterial) return;
    bool bWhole = true;
    for (const FDamageZone& Zone : DamageZones) bWhole &= Zone.Crush <= 0.f && Zone.Glazing <= 0.f;
    if (bWhole)          // whoever has put it right
    {
        UPalmDents::Mend(*this);
        UPalmPaintScar::Mend(*this);
    }
    const bool bShaped = UPalmDents::Shaped(*this);
    static const FName Centres[] = {TEXT("CrashC0"),TEXT("CrashC1"),TEXT("CrashC2"),TEXT("CrashC3")};
    static const FName Pushes[] = {TEXT("CrashD0"),TEXT("CrashD1"),TEXT("CrashD2"),TEXT("CrashD3")};
    static const FName StruckName(TEXT("Struck")), WebsName(TEXT("Webs"));

    const bool bFolds = PackRow && UPalmCrashFx::Folds();
    FDish Skin[4], Pane[4];
    if (bFolds)
    {
        FVector3f Faces[4] = { { .35f, 0.f, 0.f }, { .35f, 0.f, 0.f }, { .35f, 0.f, 0.f }, { .35f, 0.f, 0.f } };
        if (const UPalmCrashFx* Fx = UPalmCrashFx::In(this)) Fx->Faces(*this, Faces);
        FStruck Zones[4];
        for (int32 I = 0; I < 4; ++I)
        {
            const FDamageZone& Zone = DamageZones[I];
            Zones[I] = { Zone.Point, Zone.Inward, Zone.Crush, Zone.Glazing, Faces[I].X, Faces[I].Y, Faces[I].Z };
        }
        const FString Shape = GetBodyKey();
        const double Tail = Shape == TEXT("pack:SUV") || Shape == TEXT("pack:Hatchback") ? -.44 : Shape == TEXT("pack:Pickup") ? -.06 : -.27;
        FoldMetal(Zones, { Dimensions, LeftDoor ? LeftDoor->GetRelativeLocation().X : .19 * Dimensions.X, Tail * Dimensions.X }, Skin, Pane);
    }

    TArray<UStaticMeshComponent*, TInlineAllocator<8>> Pieces = {Body.Get(),LeftDoor.Get(),RightDoor.Get()};
    for (UStaticMeshComponent* Extra : Extras) Pieces.Add(Extra);
    int32 Waiting = 0;
    for (UStaticMeshComponent* Piece : Pieces)
    {
        if (!Piece) continue;
        if (bInstall && Piece == Body) PalmSolanoCabin::Yield(*Piece);

        const FTransform Bind(FRotator(0,180,0), Piece->GetRelativeLocation());
        FPalmDish Dishes[4];
        const int32 Which = Piece == Body ? 0 : Piece == LeftDoor ? 1 : Piece == RightDoor ? 2 : 3;
        const bool bDents = PackRow && UPalmDents::Dishes(*this, Which, Dishes);
        FPalmDish Stars[4];
        const bool bStars = PackRow && UPalmDents::Stars(*this, Which, Stars);
        bool bTrimDone = PackRow != nullptr || Which >= 3;
        TMap<UMaterialInterface*, UMaterialInstanceDynamic*> Reuse;
        for (int32 Slot=0; Slot<Piece->GetNumMaterials(); ++Slot)
        {
            UMaterialInterface* Original = Piece->GetMaterial(Slot);
            if (!Original || !Original->GetMaterial()) continue;
            bool bGlass = false;
            UMaterialInstanceDynamic* MID = nullptr;
            // Native clearcoat already implements the four damage dishes. Keep
            // its seam texture and the instance that also receives the rain.
            if (!PackRow && (Original->GetMaterial()->GetFName() == TEXT("M_PalmCarPaint") || Original->GetMaterial()->GetFName() == TEXT("M_PalmGlazing")))
            {
                MID = Cast<UMaterialInstanceDynamic>(Original);
                if (!MID) continue;
                bGlass = IsTranslucentBlendMode(MID->GetBlendMode());
            }
            else if (PackRow)
            {
                MID = Cast<UMaterialInstanceDynamic>(Original);
                if (!MID)
                {
                    FLinearColor Unused;
                    if (!bInstall || !Original->GetVectorParameterValue(FHashedMaterialParameterInfo(Centres[0]),Unused)) continue;
                    if (auto* Found = Reuse.Find(Original)) MID = *Found;
                    else
                    {
                        MID = UMaterialInstanceDynamic::Create(Original, Piece);
                        Reuse.Add(Original, MID);
                    }
                    PutOnSkin(*Piece, Slot, MID);
                }
                bGlass = IsTranslucentBlendMode(MID->GetBlendMode());
            }
            else if (bInstall)
            {
                const FName Master = Original->GetMaterial()->GetFName();
                bGlass = Master == TEXT("M_VehicleGlass");
                if (!bGlass && Master != TEXT("M_VehicleSurface")) continue;
                if (auto* Found = Reuse.Find(Original)) MID = *Found;
                else
                {
                    MID = UMaterialInstanceDynamic::Create(bGlass ? DamagedGlassMaterial.Get() : DamagedBodyMaterial.Get(), Piece);
                    MID->CopyMaterialUniformParameters(Original);
                    Reuse.Add(Original, MID);
                }
                PutOnSkin(*Piece, Slot, MID);
            }
            else
            {
                MID = Cast<UMaterialInstanceDynamic>(Original);
                if (!MID) continue;
                const FName Master = MID->GetMaterial()->GetFName();
                bGlass = Master == TEXT("M_PalmCrashGlass");
                if (!bGlass && Master != TEXT("M_PalmCrashBody")) continue;
            }
            for (int32 I=0; I<4; ++I)
            {
                const FDamageZone& Zone = DamageZones[I];
                FVector Centre = Zone.Point;
                float Level = bGlass ? Zone.Glazing : Zone.Crush;
                float Radius = FMath::Clamp(float(Dimensions.Y)*(.33f+.62f*FMath::Sqrt(Zone.Crush)),36.f,205.f);

                if (bGlass && !PackRow)
                {
                    Centre.Z = Dimensions.Z*.66;
                    if (I<2) Centre.X = Dimensions.X*(I==Front ? .16 : -.235);
                    else Centre.Y = Dimensions.Y*(I==Left ? -.405 : .405);
                    Radius = FMath::Clamp(float(Dimensions.Y)*(.41f+.38f*Level),45.f,170.f);
                }
                FVector Offset = Zone.Inward * (Zone.Crush*FMath::Clamp(float(Dimensions.X)*.115f,28.f,65.f));
                if (I<2) Offset.Z += Zone.Crush*(I==Front ? 7.f : 4.f);
                if (bGlass && !PackRow) Offset *= .20f;
                if (bFolds)
                {
                    const FDish& Dish = bGlass ? Pane[I] : Skin[I];
                    Centre = Dish.Centre; Offset = Dish.Push; Radius = Dish.Radius; Level = Dish.Level;
                }
                if (bDents && !bGlass) { Centre = Dishes[I].Centre; Offset = Dishes[I].Push; Radius = Dishes[I].Radius; Level = Dishes[I].Level; }
                if (bStars && bGlass)
                {
                    // Only the new glass knows how to draw a web; the old one has rays of its own, and lets a side window go from .69 on.
                    float Webs = 0.f;
                    MID->GetScalarParameterValue(FHashedMaterialParameterInfo(WebsName), Webs);
                    const bool bStar = Stars[I].Level > 0.f;           // the places that are left go to the push, for the covers of the lamps
                    Centre = bStar ? Stars[I].Centre : bDents ? Dishes[I].Centre : FVector::ZeroVector; Radius = bStar ? Stars[I].Radius : bDents ? Dishes[I].Radius : 1.f;
                    Level = Webs > 0.f || !bStar ? Stars[I].Level : FMath::Min(.66f, FMath::Frac(Stars[I].Level));
                    Offset = bStar || !bDents || bShaped ? FVector::ZeroVector : Dishes[I].Push;
                    if (bStar && Webs > 0.f) Offset = Stars[I].Push;            // no push: the plane that the web lies in
                }
                else if (bShaped) Offset = FVector::ZeroVector;          // the metal is bent already
                // The frame under the skin of the Calima, its cabin and the pieces on its tail do not bend: a skin that is pushed in lets them out. It is scratched and chipped, and keeps its shape.
                if (!bGlass && !PackRow && ModelId == TEXT("Calima")) Offset = FVector::ZeroVector;
                const FVector LocalCentre = Bind.InverseTransformPosition(Centre);
                const FVector LocalOffset = Bind.InverseTransformVectorNoScale(Offset);
                MID->SetVectorParameterValue(Centres[I],FLinearColor(LocalCentre.X,LocalCentre.Y,LocalCentre.Z,Radius));
                MID->SetVectorParameterValue(Pushes[I],FLinearColor(LocalOffset.X,LocalOffset.Y,LocalOffset.Z,Level));
            }
            // The trim was built in this piece's local frame. Door opening
            // must not rotate the dent a second time. Never include the light
            // guides or the other components attached to a wheel or the body.
            // Glass leads on both doors. Copy once from the first opaque
            // surface that actually received the four vehicle-space pushes.
            if (!bTrimDone && !bGlass)
            {
                bTrimDone = true;
                for (USceneComponent* Child : Piece->GetAttachChildren())
                {
                    if (!Child || !Child->ComponentHasTag(TEXT("CoachTrim"))) continue;
                    UStaticMeshComponent* Added = Cast<UStaticMeshComponent>(Child);
                    UMaterialInstanceDynamic* Trim = Added ? Cast<UMaterialInstanceDynamic>(Added->GetMaterial(0)) : nullptr;
                    if (!Trim) continue;
                    for (int32 I = 0; I < 4; ++I)
                    {
                        FLinearColor Centre, Push;
                        if (MID->GetVectorParameterValue(FHashedMaterialParameterInfo(Centres[I]), Centre))
                            Trim->SetVectorParameterValue(Centres[I], Centre);
                        if (MID->GetVectorParameterValue(FHashedMaterialParameterInfo(Pushes[I]), Push))
                            Trim->SetVectorParameterValue(Pushes[I], Push);
                    }
                }
            }
            if (PackRow && !bGlass) MID->SetScalarParameterValue(StruckName, bShaped ? 1.f : 0.f);        // where the paint is gone is in the colours of the vertices
        }
        if (bInstall && GCarSkin)
        {
            // The piece is drawn as it was until the engine has the pipelines, and then the engine itself makes it anew.
            Piece->bEvaluateWorldPositionOffset = true;
            Piece->bEvaluateWorldPositionOffsetInRayTracing = true;
            Piece->PrecachePSOs();
            if (Piece->IsPSOPrecaching()) ++Waiting;
            else Piece->MarkRenderStateDirty();
        }
        else if (bInstall)
        {
            Piece->SetEvaluateWorldPositionOffset(true);
            Piece->SetEvaluateWorldPositionOffsetInRayTracing(true);
        }
    }
    if (bInstall) UE_LOG(LogTemp, Display, TEXT("PALM_CAR_SKIN model=%s on=%d pieces=%d waiting=%d"), *ModelId, GCarSkin, Pieces.Num(), Waiting);
    bDamageMaterialsReady = true;
}
