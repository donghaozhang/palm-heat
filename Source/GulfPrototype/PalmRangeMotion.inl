// Included by PalmArmory.cpp. Shot marks and the collision box are children
// of the swinging frame. The wheel truck stays on the straight overhead rail.
void FPalmArmory::CallPaper(double Now)
{
    if (!Feed.Press(Now)) return;
    if (Feed.Phase==FPalmRangeFeed::EPhase::Return)
    {
        RenewPaper(Now,false);
        return;
    }
    DrivePaper(false);
    if (const auto* At=Target[1].Get())
        UPalmSound::Play(At,TEXT("impact_metal"),At->GetComponentLocation(),.29f,.71f,UPalmSound::Passing);
    UE_LOG(LogTemp,Display,TEXT("PALM_BAYS collect t=%.3f shots=%d hits=%d marks=%d total=%d"),
        Now,Attempts,Hits,Holes[0]+Holes[1]+Holes[2],ScoreTotal);
}

void FPalmArmory::RenewPaper(double Now,bool bAutomatic)
{
    UE_LOG(LogTemp,Display,TEXT("PALM_BAYS return t=%.3f auto=%d shots=%d marks=%d points=%d"),
        Now,bAutomatic?1:0,Attempts,Holes[0]+Holes[1]+Holes[2],ScoreTotal);
    for (int32 I=0; I<3; ++I)
    {
        if (auto* Marks=Punctures[I].Get()) Marks->ClearInstances();
        Holes[I]=0;
        Groups[I].Clear();
        Patterns[I]={};
        Touched[I]=-1.;
    }
    DrivePaper(true);
    ScoreTotal=Attempts=Hits=LastPoints=0;
    LastShot=-10.;
    if (const auto* At=Target[1].Get())
        UPalmSound::Play(At,TEXT("impact_metal"),At->GetComponentLocation(),.23f,.91f,UPalmSound::Passing);
}

// Called once per pellet. Return the ring value so a spread scores its best
// hit once and still leaves the complete pattern for the player to inspect.
int32 FPalmArmory::Mark(const FHitResult& Contact,double Now)
{
    if (!Feed.Live()) return -1;
    for (int32 I=0; I<3; ++I)
    {
        const auto* Plate=Target[I].Get();
        if (!Plate || Plate!=Contact.GetComponent()) continue;
        const FVector P=Plate->GetComponentTransform().InverseTransformPosition(Contact.ImpactPoint);
        Touched[I]=Now;
        const int32 Points=FPalmRangeFeed::Points(FMath::Sqrt(P.Y*P.Y+P.Z*P.Z));
        auto* Marks=Punctures[I].Get();
        if (Marks && FMath::Abs(P.Y)<=40. && FMath::Abs(P.Z)<=46.)
        {
            ++Holes[I];
            const int32 Hole=Groups[I].Place(-P.Y,P.Z);
            const double Scale=.72+.059*((Hole*7+I)%8);
            const FTransform Tear(FRotator(0.,0.,(Hole*137+I*49)%360),
                FVector(TideShop::PaperFace+.16+Hole*.002,P.Y,P.Z),FVector(Scale));
            if (Hole>=Marks->GetInstanceCount()) Marks->AddInstance(Tear);
            else Marks->UpdateInstanceTransform(Hole,Tear,false,true,true);
            UE_LOG(LogTemp,Display,TEXT("PALM_BAYS hit t=%.3f lane=%d across=%.2f up=%.2f ring=%d stored=%d"),
                Now,I+1,-P.Y,P.Z,Points,Marks->GetInstanceCount());
        }
        return Points;
    }
    return -1;
}

void FPalmArmory::TrackPaper(double Now)
{
    using namespace TideShop;
    using EFeed=FPalmRangeFeed::EPhase;
    const EFeed Old=Feed.Phase;
    if (Old!=EFeed::Ready)
    {
        auto* Center=Target[1].Get();
        const UWorld* World=Center ? Center->GetWorld() : nullptr;
        const APlayerController* PC=World ? World->GetFirstPlayerController() : nullptr;
        const APawn* Pawn=PC?PC->GetPawn():nullptr;
        if (Feed.Update(Now,Pawn && OnLine(Pawn->GetActorLocation())))
            RenewPaper(Now,true);
        if (Old!=Feed.Phase && (Feed.Phase==EFeed::AtBench || Feed.Live()))
        {
            HaltPaper();
            if (!Feed.Live())
            {
                for (int32 I=0; I<3; ++I)
                {
                    Patterns[I]=Groups[I].Read();
                    const auto& Reading=Patterns[I];
                    UE_LOG(LogTemp,Display,TEXT("PALM_BAYS group lane=%d count=%d across=%.2f up=%.2f span=%.2f"),
                        I+1,Reading.Count,Reading.Across,Reading.Up,Reading.Span);
                }
            }
            const double X=Feed.Live()?PlateDepth:Dock;
            const FVector At=Frame.TransformPosition(Local(Booth,Bull+HangerHeight,X));
            if (Center)
                UPalmSound::Play(Center,TEXT("impact_metal"),At,.18f,1.19f,UPalmSound::Passing);
            UE_LOG(LogTemp,Display,TEXT("PALM_BAYS %s t=%.3f depth=%.1f shots=%d marks=%d"),
                Feed.Live()?TEXT("ready"):TEXT("inspect"),Now,X,Attempts,Holes[0]+Holes[1]+Holes[2]);
        }
    }
    const bool bTravel=Old==EFeed::Collect || Old==EFeed::Return || Old!=Feed.Phase;
    const double X=FMath::Lerp(PlateDepth,Dock,Feed.Position(Now));
    const FVector Hinge(0.,0.,HangerHeight);
    for (int32 I=0; I<3; ++I)
    {
        if (!bTravel && Touched[I]<0.) continue;
        auto* Plate=Target[I].Get();
        if (!Plate) continue;
        const FVector Position=Local(Booth+(I-1)*149.,Bull,X);
        if (bTravel)
            if (auto* Bogie=Trucks[I].Get())
                Bogie->SetWorldLocation(Frame.TransformPosition(Position));
        double Pitch=0.;
        if (Touched[I]>=0.)
        {
            const double T=FMath::Max(0.,Now-Touched[I]);
            if (T<.84) Pitch=-3.42*FMath::Sin(T*17.7)*FMath::Exp(-T*5.8);
            else Touched[I]=-1.;
        }
        if (Feed.Phase==EFeed::Return || Feed.Phase==EFeed::Collect)
        {
            const double T=(Now-Feed.Since)/FPalmRangeFeed::Travel;
            Pitch+=(Feed.Phase==EFeed::Return?1.:-1.)*1.48*FMath::Sin(T*UE_DOUBLE_TWO_PI);
        }
        const FQuat Swing=FRotator(Pitch,0.,0.).Quaternion();
        Plate->SetWorldTransform(FTransform(Swing,Position+Hinge-Swing.RotateVector(Hinge))*Frame);
    }
}
