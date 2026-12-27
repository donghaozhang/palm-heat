// Reports the real patrols already cached by the minimap. Directions stay
// relative to the car even with the reverse view held. No route spoilers.
void DrawPursuit()
{
    if (!Stars || Clear < .1f || bScenario || !Hero || Hero->IsDead()) return;
    const bool Zh = PalmText::Chinese();
    if (!Car)
    {
        float Held = 0.f;
        for (const auto& Officer : Officers)
            if (Officer.IsValid() && !Officer->IsHidden())
                Held = FMath::Max(Held, Officer->ArrestPressure(Now));
        if (Held > 0.f)
        {
            Notice(Zh ? TEXT("警员正在抓你   ·   按住 Shift 移动挣脱") : TEXT("BEING CUFFED   /   SHIFT + MOVE TO BREAK FREE"), 1686, 40, Clear);
            Rect(1630, 1748, 580, 10, 0x111522, .90f * Clear);
            Rect(1630, 1748, 580.f * Held, 10, Held > .65f ? 0xff4457 : 0xffc26a, Clear);
        }
        return;
    }
    if (Car->IsBoarding() || Hero->IsSearching() || Car->GetVehicleKind() != EPalmVehicleKind::Car) return;
    const FVector Centre = Car->GetActorLocation();
    const FRotator Frame(0., Car->GetActorRotation().Yaw, 0.);
    const float Speed = Car->GetSpeedKmh();
    const auto Lane = [&](const AActor& Unit) { return Frame.UnrotateVector(Unit.GetActorLocation() - Centre); };

    // One genuine attempt owns the meter. A separate prompt while an
    // officer is running up gives a little advance notice before it fills.
    const APalmPed* Nearest = nullptr;
    float Taking = -1.f;
    if (Speed < 9.1f) for (const auto& Officer : Officers)
    {
        if (!Officer.IsValid() || Officer->IsHidden()) continue;
        const float Attempt = FPalmPoliceDoor::Pressure(*Officer.Get(), *Car);
        if (Attempt > Taking) { Taking = Attempt; Nearest = Officer.Get(); }
    }
    if (Nearest && (Taking > 0.f || Nearest->GetSquaredDistanceTo(Car) < 700.f * 700.f))
    {
        const bool Left = Lane(*Nearest).Y < 0.;
        const TCHAR* Side = Zh ? (Left ? TEXT("左门") : TEXT("右门")) : (Left ? TEXT("LEFT") : TEXT("RIGHT"));
        const FString Warning = Zh
            ? FString::Printf(TEXT("%s%s   ·   W 加速脱离"), Side, Taking > 0.f ? TEXT("即将被拉开") : TEXT("有警员靠近"))
            : FString::Printf(TEXT("%s DOOR   /   W  DRIVE AWAY"), Side);
        Notice(Warning, 1686, 42, Clear);
        Rect(1630, 1748, 580, 10, 0x111522, .90f * Clear);
        const float Width = FMath::Max(8.f, 580.f * Taking);
        Rect(Left ? 1630.f : 2210.f - Width, 1748, Width, 10, Taking > .65f ? 0xff4457 : 0xffc26a, Clear);
        return;
    }
    const APalmVehicle* Closest = nullptr;
    FVector Local = FVector::ZeroVector;
    float Best = 1.e6f;
    bool Checkpoint = false;
    for (const auto& Watch : Patrols)
    {
        const APalmVehicle* Unit = Watch.Unit.Get();
        if (!Unit || Unit->IsHidden() || Unit == Car || !Unit->IsResponding() || Unit->GetDriverCharacter()) continue;
        const FVector Gap = Lane(*Unit);
        const float Metres = float(Gap.Size2D() * .01);
        if (FMath::Abs(Gap.Z) > 275. || FMath::Abs(Gap.Y) > 865.) continue;
        const bool Across = Gap.X > 720. && FMath::Abs(Gap.Y) < 630. && Unit->GetSpeedKmh() < 9.f
            && FMath::Abs(Unit->GetActorForwardVector() | Car->GetActorForwardVector()) < .80;
        if (Metres > (Across ? 98.f : 32.f)) continue;
        if (Gap.X > 1250. && !Across) continue;
        const float Rank = Metres - (Across ? 105.f : 0.f);
        if (Rank >= Best) continue;
        Best = Rank;
        Closest = Unit;
        Local = Gap;
        Checkpoint = Across;
    }
    if (!Closest) return;
    const float Metres = float(Local.Size2D() * .01);
    const bool Left = Local.Y < 0.;
    const bool Beside = FMath::Abs(Local.X) < 525. && FMath::Abs(Local.Y) > 140.;
    const TCHAR* Type = nullptr;
    if (Checkpoint) Type = Zh ? TEXT("前方设卡") : TEXT("BLOCKADE");
    else if (Beside) Type = Zh ? (Left ? TEXT("左侧夹击") : TEXT("右侧夹击")) : (Left ? TEXT("LEFT FLANK") : TEXT("RIGHT FLANK"));
    else if (Local.X > 0.) Type = Zh ? TEXT("前方拦截") : TEXT("AHEAD");
    else Type = Zh ? TEXT("后方追兵") : TEXT("TAIL");
    const uint32 Tint = Checkpoint || Metres < 9.f ? 0xff7468 : 0x82daff;
    const float Y = 197.f;
    Rect(3300, Y - 16, 478, 80, 0x090f1d, .72f * Clear);
    Rect(3300, Y - 16, 7, 80, Tint, Clear);
    const FVector2D Dir = FVector2D(Local.Y, -Local.X).GetSafeNormal();
    const FVector2D Mid(3356., Y + 24.), Out(-Dir.Y, Dir.X);
    Tri(Mid + Dir*26., Mid - Dir*14. + Out*17., Mid - Dir*14. - Out*17., Tint, Clear);
    Text(Type, 3404, Y, 39, 0xf4f7ff, Clear);
    Text(FString::Printf(TEXT("%d m"), FMath::Max(1, FMath::RoundToInt(Metres))), 3756, Y, 39, Tint, Clear, 2);
}
