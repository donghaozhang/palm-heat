// Calima has a long, powered scissor door and a centre seat. The load-bearing
// pin is also the immutable origin of the linkage. Never integrate successive
// offsets, even if the player interrupts an exit halfway through.
namespace PalmCalimaLift
{
FName PinName(float Side)
{
    return Side<0.f ? TEXT("CalimaPivotL") : TEXT("CalimaPivotR");
}

bool Install(AActor& Car,UStaticMeshComponent& Panel,float Side)
{
    auto* Shape = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    const int32 Steel = Panel.GetMaterialIndex(TEXT("Calima_00"));
    const int32 Dark = Panel.GetMaterialIndex(TEXT("Calima_03"));
    if (!Shape || Steel==INDEX_NONE || Dark==INDEX_NONE) return false;
    const auto Part = [&](FName Name,USceneComponent* Parent,int32 Finish)
    {
        auto* Sleeve = NewObject<UStaticMeshComponent>(&Car,Name);
        Car.AddInstanceComponent(Sleeve);
        Sleeve->SetMobility(EComponentMobility::Movable);
        Sleeve->SetupAttachment(Parent);
        Sleeve->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Sleeve->SetGenerateOverlapEvents(false);
        Sleeve->SetCanEverAffectNavigation(false);
        Sleeve->SetStaticMesh(Shape);
        Sleeve->SetMaterial(0,Panel.GetMaterial(Finish));
        Sleeve->SetHiddenInGame(true);
        Sleeve->SetReceivesDecals(false);
        Sleeve->SetCachedMaxDrawDistance(2400.f);
        return Sleeve;
    };
    auto* Pin = Part(PinName(Side),Panel.GetAttachParent(),Dark);
    Pin->SetRelativeLocationAndRotation(Panel.GetRelativeLocation(),FRotator(0.,0.,90.));
    Pin->SetRelativeScale3D(FVector(.079,.079,.051));
    Pin->RegisterComponent();
    auto* Ram = Part(Side<0.f?TEXT("CalimaRamL"):TEXT("CalimaRamR"),&Panel,Steel);
    Ram->ComponentTags.Add(TEXT("CalimaRam"));
    Ram->SetRelativeScale3D(FVector(.042,.042,.012));
    Ram->RegisterComponent();
    return true;
}

void Swing(UStaticMeshComponent& Panel,float Side,float Opening)
{
    USceneComponent* Pivot = nullptr;
    const FName Key = PinName(Side);
    for (USceneComponent* Part : Panel.GetAttachParent()->GetAttachChildren())
        if (Part && Part->GetFName()==Key) { Pivot=Part; break; }
    if (!Pivot) return;
    const auto Ease = [Opening](float From,float To) { return double(FMath::SmoothStep(From,To,Opening)); };
    // 26 mm to clear the seal, 19 cm on the pin, then pitch into the air.
    // The latch twists briefly. The panel stays within 1.33 m of centre.
    const double Unseat = Ease(0.f,.102f);
    const double Yaw = -Side * 4.1 * Ease(0.f,.043f) * (1.-Ease(.103f,.259f));
    const FVector Travel(0.,Side*(2.6*Unseat+19.*Ease(.083f,.335f)),.8*Ease(0.f,.076f));
    const double Angle = 77. * Ease(.286f,1.f);
    const FQuat Rotation = FQuat(FVector::YAxisVector,FMath::DegreesToRadians(Angle)) *
        FQuat(FVector::ZAxisVector,FMath::DegreesToRadians(Yaw+180.));
    Panel.SetRelativeLocationAndRotation(Pivot->GetRelativeLocation()+Travel,Rotation);
    const double Length = Travel.Size();
    Pivot->SetHiddenInGame(Length<3.);
    for (USceneComponent* Rod : Panel.GetAttachChildren())
    {
        if (!Rod || !Rod->ComponentHasTag(TEXT("CalimaRam"))) continue;
        Rod->SetHiddenInGame(Length<2.);
        if (Length<2.) continue;
        const FVector Local = Rotation.UnrotateVector(-Travel);
        Rod->SetRelativeTransform(FTransform(FQuat::FindBetweenNormals(FVector::UpVector,Local/Length),
            Local*.5,FVector(.042,.042,(Length+1.2)*.01)));
    }
}
}
