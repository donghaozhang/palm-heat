#include "PalmGreens.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformTime.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmGreens, Log, All);

// All of a bush, and of a tree what is not its trunk. Grass, flowers and the lamps that are wound round a palm hide nobody.
const FPalmGreens::FKind* FPalmGreens::Of(const UStaticMesh& Mesh)
{
    if (const int32* const Its = KindOf.Find(FObjectKey(&Mesh))) return Kinds.IsValidIndex(*Its) ? &Kinds[*Its] : nullptr;
    int32& Its = KindOf.Add(FObjectKey(&Mesh), INDEX_NONE);
    const FString Path = Mesh.GetPathName();
    if (!Path.Contains(TEXT("/Foliage/")) && !Path.Contains(TEXT("/Plants/"))) return nullptr;
    const FBoxSphereBounds Box = Mesh.GetBounds();
    const FVector3f Half(Box.BoxExtent);
    const float Tall = Half.Z * 2.f, Broad = FMath::Max(Half.X, Half.Y);
    const bool bTree = Tall > 450.f;
    if (Tall < 60.f || FMath::Min(Half.X, Half.Y) < (bTree ? 120.f : 15.f)) return nullptr;
    const float Leaves = bTree ? FMath::Min(Tall * .75f, Broad * 1.35f) : Tall * .95f;
    FKind& Kind = Kinds.AddDefaulted_GetRef();
    Kind.Middle = FVector3f(Box.Origin) + FVector3f(0.f, 0.f, bTree ? Half.Z - Leaves * .5f : Leaves * .5f - Half.Z);
    Kind.Half = FVector3f(Half.X * (bTree ? .8f : .88f), Half.Y * (bTree ? .8f : .88f), Leaves * .5f);      // the corners of a box are air
    Kind.Thick = bTree ? 240.f : 45.f;
    Its = Kinds.Num() - 1;
    return &Kind;
}

void FPalmGreens::Put(const FKind& Kind, const FTransform& There)
{
    const double Yaw = FMath::DegreesToRadians(There.Rotator().Yaw);
    FPlant& Plant = All.AddDefaulted_GetRef();
    Plant.At = FVector3f(There.TransformPosition(FVector(Kind.Middle)));
    Plant.Half = Kind.Half * FVector3f(There.GetScale3D().GetAbs());
    Plant.Cos = float(FMath::Cos(Yaw));
    Plant.Sin = float(FMath::Sin(Yaw));
    Plant.Thick = Kind.Thick;
    Plant.Reach = Plant.Half.Size();
}

void FPalmGreens::Take(const AActor& Actor)
{
    TInlineComponentArray<UStaticMeshComponent*> Parts;
    Actor.GetComponents(Parts);
    for (const UStaticMeshComponent* const Part : Parts)
    {
        const UStaticMesh* const Mesh = Part ? Part->GetStaticMesh() : nullptr;
        const FKind* const Kind = Mesh ? Of(*Mesh) : nullptr;
        if (!Kind || !Part->IsVisible()) continue;
        if (const UInstancedStaticMeshComponent* const Many = Cast<UInstancedStaticMeshComponent>(Part))
        {
            FTransform There;
            for (int32 I = 0; I < Many->GetInstanceCount(); ++I) if (Many->GetInstanceTransform(I, There, true)) Put(*Kind, There);
        }
        else Put(*Kind, Part->GetComponentTransform());
    }
}

void FPalmGreens::Look(const UWorld& World)
{
    if (Frames++ % 64 == 0)
    {
        ULevel* const First = World.PersistentLevel;
        if (First && LevelAt >= Levels.Num())
        {
            Levels.Reset();
            LevelAt = 0;
            ActorAt = Always = FMath::Min(Always, First->Actors.Num());         // now and then the gaps are taken out of that list
            Known.Add(First->GetOutermost()->GetFName());
            if (Always < First->Actors.Num()) Levels.Add(First);
            else ActorAt = 0;
        }
        for (ULevel* const Each : World.GetLevels())        // what has come in since
        {
            if (!Each || !Each->bIsVisible) continue;
            bool bWas = false;
            Known.Add(Each->GetOutermost()->GetFName(), &bWas);
            if (!bWas) Levels.Add(Each);
        }
    }
    if (LevelAt >= Levels.Num()) return;
    const uint64 Began = FPlatformTime::Cycles64();
    double Took = 0.;
    ++Worked;
    for (int32 K = 1; LevelAt < Levels.Num() && Took < .1; ++K)
    {
        const ULevel* const Its = Levels[LevelAt].Get();
        if (!Its || ActorAt >= Its->Actors.Num())
        {
            if (Its && Its == World.PersistentLevel) Always = ActorAt;
            ++LevelAt;
            ActorAt = 0;
        }
        else if (const AActor* const Each = Its->Actors[ActorAt++]) Take(*Each);
        if (K % 8 == 0) Took = FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - Began);
    }
    Spent += FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - Began);
    if (LevelAt < Levels.Num() || All.Num() == Listed) return;
    UE_LOG(LogPalmGreens, Display, TEXT("PALM_GREENS plants=%d new=%d kinds=%d levels=%d frames=%u ms=%.1f"), All.Num(), All.Num() - Listed, Kinds.Num(), Known.Num(), Worked, Spent);
    Listed = All.Num();
    NearAt = FVector(1.e9);
}

void FPalmGreens::Around(const FVector& Where)
{
    if (FVector::DistSquared2D(Where, NearAt) < FMath::Square(900.)) return;
    NearAt = Where;
    Near.Reset();
    const FVector3f Here(Where);
    for (const FPlant& Each : All) if (FVector3f::DistSquared(Each.At, Here) < FMath::Square(8500.f)) Near.Add(Each);
}

bool FPalmGreens::Cross(const FPlant& Plant, const FVector3f& From, const FVector3f& Way, float Closer, float& OutIn, float& OutOut)
{
    const FVector3f To = From - Plant.At;
    const float Long = Way.SizeSquared(), Beside = Long > 1.f ? FMath::Clamp(-(To | Way) / Long, 0.f, 1.f) : 0.f;
    if ((To + Way * Beside).SizeSquared() > FMath::Square(Plant.Reach + Closer * 2.f)) return false;       // nearly all of them
    const float A[] = {To.X * Plant.Cos + To.Y * Plant.Sin, To.Y * Plant.Cos - To.X * Plant.Sin, To.Z}, B[] = {Way.X * Plant.Cos + Way.Y * Plant.Sin, Way.Y * Plant.Cos - Way.X * Plant.Sin, Way.Z};
    const float Half[] = {Plant.Half.X + Closer, Plant.Half.Y + Closer, Plant.Half.Z + Closer};
    OutIn = 0.f;
    OutOut = 1.f;
    for (int32 I = 0; I < 3; ++I)
    {
        if (FMath::Abs(B[I]) < 1.e-3f)
        {
            if (FMath::Abs(A[I]) > Half[I]) return false;
            continue;
        }
        const float One = (-Half[I] - A[I]) / B[I], Two = (Half[I] - A[I]) / B[I];
        OutIn = FMath::Max(OutIn, FMath::Min(One, Two));
        OutOut = FMath::Min(OutOut, FMath::Max(One, Two));
        if (OutIn >= OutOut) return false;
    }
    return true;
}

bool FPalmGreens::In(const FVector& Eye, double Closer) const
{
    const FVector3f At(Eye);
    float Enters = 0.f, Leaves = 0.f;
    for (const FPlant& Each : Near) if (Cross(Each, At, FVector3f::ZeroVector, float(Closer), Enters, Leaves)) return true;
    return false;
}

float FPalmGreens::Hide(const FVector& Eye, const FVector& Heart) const
{
    const FVector3f At(Eye), Way(Heart - Eye);
    const float Long = Way.Size();
    float Enters = 0.f, Leaves = 0.f, Sum = 0.f;
    for (const FPlant& Each : Near) if (Cross(Each, At, Way, 0.f, Enters, Leaves) && Leaves < 1.f) Sum += (Leaves - Enters) * Long / Each.Thick;
    return Sum;
}

bool FPalmGreens::Touch(const FVector& From, const FVector& To) const
{
    const FVector3f At(From), Way(To - From);
    float Enters = 0.f, Leaves = 0.f;
    for (const FPlant& Each : Near) if (Cross(Each, At, Way, 0.f, Enters, Leaves)) return true;
    return false;
}

float FPalmGreens::Veil(const FVector& Eye, const FVector& Looks, double Across, double Far) const
{
    const FVector3f At(Eye), Ahead(Looks);
    TArray<const FPlant*, TInlineAllocator<24>> There;          // hardly one of all those round him stands before this lens
    for (const FPlant& Each : Near)
    {
        const FVector3f To = Each.At - At;
        if (To.SizeSquared() < FMath::Square(float(Far) + Each.Reach) && (To | Ahead) > -Each.Reach) There.Add(&Each);
    }
    if (There.IsEmpty()) return 0.f;
    constexpr int32 Wide = 7, High = 5;
    const FVector Right = FVector::CrossProduct(FVector::UpVector, Looks).GetSafeNormal(), Over = FVector::CrossProduct(Looks, Right);
    int32 Leaves = 0;
    for (int32 I = 0; I < Wide * High; ++I)
    {
        const double X = Across * ((2. * (I % Wide) + 1.) / Wide - 1.), Y = Across * .5625 * ((2. * (I / Wide) + 1.) / High - 1.);
        const FVector3f Way((Looks + Right * X + Over * Y).GetSafeNormal() * Far);
        float Enters = 0.f, Ends = 0.f;
        for (const FPlant* const Each : There) if (Cross(*Each, At, Way, 0.f, Enters, Ends)) { ++Leaves; break; }
    }
    return float(Leaves) / (Wide * High);
}

double FPalmGreens::Free(const FVector& Heart, const FVector& To) const
{
    const FVector3f At(Heart), Way(To - Heart);
    float Enters = 0.f, Leaves = 0.f, First = 1.f;
    for (const FPlant& Each : Near) if (Cross(Each, At, Way, 0.f, Enters, Leaves) && Enters > 0.f) First = FMath::Min(First, Enters);
    return First;
}
