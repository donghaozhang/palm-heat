    void DrawCoast()
    {
        const auto* Task = PC->GetCoastRun();
        if (!Task || !Task->Ready() || Clear < .15f || Hero->IsWeaponWheelOpen() || PalmClipLook()) return;
        using EPhase = FPalmCoastRun::EPhase;
        const auto& Run = Task->State;
        if (Run.Finished() && Run.Age>10. && Task->RetryHold()<=0.f) return;
        const bool Zh = PalmText::Chinese();
        const bool Active = Run.Phase!=EPhase::Start && !Run.Finished();
        const uint32 Accent = Run.Phase==EPhase::Caught ? 0xff6b57 :
            Run.Phase==EPhase::Cover || Run.Phase==EPhase::Leave ? 0xffbc74 : 0x78eccd;
        const float Pulse = 1.f+float(FMath::Exp(-Run.Age*4.))*.20f;
        constexpr float X = 1220.f, Y = 81.f, W = 1400.f;
        Rect(X,Y,W,115,0x07151d,.80f*Clear);
        Rect(X,Y,7*Pulse,115,Accent,Clear);
        Text(Zh ? TEXT("海滨突围") : TEXT("BREAKAWAY"),X+32,Y+36,35,Accent,Clear);
        const float Rule = Zh ? 264.f : 320.f;
        Rect(X+Rule,Y+29,3.f,57,Accent,.58f*Clear);
        Text(Task->Prompt(Zh,Car),X+Rule+31.f,Y+36,Zh ? 37 : 31,0xfff9e9,Clear);
        if (Active)
        {
            const int32 Seconds = int32(Run.Clock);
            Text(FString::Printf(TEXT("%02d:%02d"), Seconds/60,Seconds%60),X+W-25,Y+35,35,0xcde8ef,.88f*Clear,2);
        }
        Rect(X,Y+110,W,5,0x526174,.68f*Clear);
        const float Progress = Task->Progress();
        if (Progress>0.f) Rect(X,Y+110,W*Progress,5,Accent,Clear);
        if (Run.Phase!=EPhase::Switch || Car || Hero->IsBoardWalking()) return;

        // A direction to a real stopped vehicle. Do not trace its shape
        // through a building, and never imply this is the only escape car.
        auto* Next = Task->GetRide();
        if (!Next || Next->IsHidden() || Next->GetDriverCharacter() || Next->GetSpeedKmh()>2.8f) return;
        FVector Eye;
        FRotator Face;
        PC->GetPlayerViewPoint(Eye,Face);
        const FVector To = Next->GetActorLocation()-Hero->GetActorLocation();
        const FVector Delta = FRotator(0.,Face.Yaw,0.).UnrotateVector(To);
        const FVector2D Dir = FVector2D(Delta.Y,-Delta.X).GetSafeNormal();
        const FVector2D Side(-Dir.Y,Dir.X), Mid(1830.,257.);
        Rect(1770,211,300,92,0x07151d,.75f*Clear);
        Tri(Mid+Dir*29.,Mid-Dir*15.+Side*15.,Mid-Dir*15.-Side*15.,Accent,Clear);
        Text(FString::Printf(TEXT("%d m"),FMath::Max(1,FMath::RoundToInt32(To.Size2D()*.01))),1884,231,42,0xffffff,Clear);
    }
