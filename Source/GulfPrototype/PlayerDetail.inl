    static FString PlayerMoney(int32 Amount)
    {
        FString Digits = FString::FromInt(Amount);
        for (int32 Pos = Digits.Len() - 3; Pos > 0; Pos -= 3)
            Digits.InsertAt(Pos, TEXT(','));
        return Digits;
    }

    void PlayerBar(float X, float Y, float Height, float Value, uint32 Color)
    {
        const float Slant = Height * 0.24f;
        auto Fill = [&](float Top, float Bottom, float Width, uint32 ColorRGB, float Opacity)
        {
            const FVector2D A(X + Slant * (1.f - Top), Y + Height * Top);
            const FVector2D B(X + Slant * (1.f - Bottom), Y + Height * Bottom);
            const FVector2D D(Width, 0.f);
            Tri(A, A + D, B + D, ColorRGB, Opacity);
            Tri(A, B + D, B, ColorRGB, Opacity);
        };
        const float Width = 532.f * FMath::Clamp(Value, 0.f, 1.f);
        Fill(0.f, 1.f, 532.f, 0x101320, 0.65f);
        if (Width > 0.f) Fill(0.f, 1.f, Width, Color, 1.f);
        if (Width > 6.f) Fill(0.07f, 0.37f, Width - 6.f, 0xFFFFFF, 0.22f);
    }

    void DrawPlayer()
    {
        if (!Hero) return;
        auto Fade = [](float Value) { return FMath::Clamp(Value, 0.f, 1.f); };
        const float Age = float(FMath::Max(0., Now - StartAt));
        const FVector Position = Car ? Car->GetActorLocation() : Hero->GetActorLocation();
        if (bScenario)
        {
            const bool InLobby = Position.X >= 1750. && Position.X <= 3950. && Position.Y >= 11200. && Position.Y <= 12700.;
            const int32 Minute = (18 * 60 + 42 + int32(Age / 9.f)) % 1440;
            Sprite(TEXT("hud_weather"), 80, 56, 240, 105);
            Text(FString::Printf(TEXT("%02d:%02d"), Minute / 60, Minute % 60), 182, 149, 24, 0xFFFFFF, 0.78f);
            Sprite(TEXT("hud_points"), 340, 56, 300, 105);
            Sprite(InLobby ? TEXT("hud_hotel") : Position.Y > 12700. ? TEXT("hud_lane") : TEXT("hud_avenue"), 70, 178, 644, 178);
        }
        else if (PalmMapBeachMM::On(Hud)) Text(PalmMapBeachMM::PlaceNameHere(Hud->GetWorld(), Position), 102, 196, 48, 0xFFFFFF);
        const float WalletX = bScenario ? 660.f : 80.f;
        Sprite(TEXT("hud_wallet"), WalletX, 56, 98, 105);

        const double Events[] = {HitAt, LobbyAt, DefeatAt};
        const int32 Rewards[] = {150, 220, 500};
        const TCHAR* Banners[] = {TEXT("hud_bonus1"), TEXT("hud_bonus2"), TEXT("hud_bonus3")};
        const float BannerWidths[] = {583.f, 884.f, 906.f};
        float XP = 0.f;
        int32 Event = -1;
        float BonusAge = 999.f;
        for (int32 I = 0; bScenario && I < 3; ++I)
        {
            const float Elapsed = float(Now - Events[I]) - 0.45f;
            if (Events[I] < 0. || Elapsed < 0.f) continue;
            const float Left = 1.f - Fade(Elapsed / 0.76f);
            XP += Rewards[I] * (1.f - Left * Left);
            if (Elapsed < BonusAge)
            {
                Event = I;
                BonusAge = Elapsed;
            }
        }
        const bool ShowDemoCash = bScenario && PalmClipLook();
        const int32 Amount = Hero->GetCash() + (ShowDemoCash ? 25590660 + FMath::RoundToInt(10.f * XP) : 0);
        Text(PlayerMoney(Amount), WalletX + 96.f, 92, 38, BonusAge < 0.76f ? 0x70F4DE : 0xFFFFFF);
        if (Event >= 0 && BonusAge < 2.4f)
        {
            const float Alpha = Fade(BonusAge / 0.20f) * Fade((2.4f - BonusAge) / 0.30f);
            const float Width = BannerWidths[Event];
            Sprite(Banners[Event], 3786.f - Width + 75.f * (1.f - Alpha), 158, Width, 162, Alpha);
            if (ShowDemoCash)
                Text(FString(TEXT("+")) + PlayerMoney(Rewards[Event] * 10), 1100, 97, 32, 0x59EFD3, Alpha * Fade((1.7f - BonusAge) / 0.28f));
        }
        const int32 StarCount = bScenario ? 6 : 5;      // there are five levels; the film shows six
        const float Escape = bScenario ? -1.f : Hero->GetEscapeLeft();
        const float Glow = Escape < 0.f ? 1.f : 0.45f + 0.55f * FMath::Abs(FMath::Sin(Now * 4.));
        for (int32 I = 0; I < StarCount; ++I)
        {
            const bool Lit = I < Stars;
            const float Pulse = I == Stars - 1 ? Fade(1.f - FMath::Abs(BonusAge - 0.42f) / 0.32f) : 0.f;
            const float Size = 116.f + Pulse * 29.f;
            Sprite(Lit ? TEXT("hud_lit") : TEXT("hud_dim"),
                3724.f - (StarCount - 1 - I) * 74.f - Size * 0.5f, 110.f - Size * 0.5f, Size, Size, Lit ? Glow : 1.f);
        }
        if (Escape >= 0.f) Text(FString::Format(*PalmText::T(TEXT("Hiding  ·  {0} s")), {FMath::CeilToInt(Escape)}), 3776, 196, 34, 0xFFFFFF, 1.f, 2);

        int32 Message = -1;
        float SpeechAge = 999.f;
        const double Messages[] = {StartAt, HitAt, BoardAt, LobbyAt, DefeatAt};
        const float Delays[] = {0.30f, 1.f, 1.3f, 0.6f, 0.80f};
        for (int32 I = 0; bScenario && I < 5; ++I)
        {
            const float Elapsed = float(Now - Messages[I]) - Delays[I];
            if (Messages[I] < 0. || Elapsed < 0.f || Elapsed >= SpeechAge) continue;
            SpeechAge = Elapsed;
            Message = I;
        }
        if (Message >= 0 && SpeechAge < 3.4f)
        {
            const float Widths[] = {721.f, 870.f, 718.f, 827.f, 672.f};
            const float Alpha = Fade(SpeechAge / 0.2f) * Fade((3.4f - SpeechAge) / 0.32f);
            const float X = 70.f - 70.f * (1.f - Alpha);
            const float Width = Widths[Message];
            Sprite(*FString::Printf(TEXT("hud_note%d"), Message), X, 1406, Width, 176, Alpha);
            Sprite(*FString::Printf(TEXT("hud_say%d"), Message), X + 145, 1492, Width - 195, 44, Alpha, 0, Fade(SpeechAge / 1.05f));
        }

        if (bScenario)
        {
            Sprite(SpeechAge < 1.9f ? TEXT("hud_speaking") : TEXT("hud_actions"), 1360, 1902, 552, 144);
            Sprite(TEXT("hud_progress"), 1360, 2020, 700, 72);
            const float EndX = 1396.f + 480.f * (0.52f + XP / 2900.f);
            Rect(1396, 2048, EndX - 1396.f, 12, 0xFFFFFF);
            Sprite(TEXT("hud_dot"), 1390, 2048, 12, 12);
            Sprite(TEXT("hud_dot"), EndX - 6.f, 2048, 12, 12);
        }
        const float Health = Fade(Hero->GetHealth() / 100.f);
        const float Armor = Fade(Hero->GetArmor() / 100.f);
        if (bScenario)
        {
            PlayerBar(1916, 1932, 50, Health, 0xFFE235);
            PlayerBar(1916, 1996, 22, Car ? CarIntegrity() : Health, 0xFF617D);
            Sprite(Health >= 0.12f ? TEXT("hud_shield") : TEXT("hud_shield_light"), 1945, 1942, 26, 30);
            Text(FString::FromInt(FMath::RoundToInt(100.f * Health)), 1991, 1946, 26, Health >= 0.25f ? 0x453200 : 0xFFFFFF);
            return;
        }
        const bool bLow = Health < 0.3f && FMath::Sin(Now * 8.) > 0.;
        if (bEVCabin)
        {
            // Stay out of the instrument cluster when there is no warning.
            if (Health>=1.f && Armor<=0.f && Stars==0) return;
            PlayerBar(3217,1840,44,Health,bLow ? 0xFF2238 : 0xFF617D);
            Text(FString::FromInt(FMath::CeilToInt(100.f*Health)),3241,1843,32,0xffffff);
            if (Armor>0.f)
            {
                PlayerBar(3217,1901,24,Armor,0xffe235);
                Sprite(TEXT("hud_shield_light"),3227,1896,28,32);
                Text(FString::FromInt(FMath::CeilToInt(100.f*Armor)),3269,1896,28,0xffffff);
            }
            return;
        }
        PlayerBar(1648, 1932, 50, Health, bLow ? 0xFF2238 : 0xFF617D);
        Text(FString::FromInt(FMath::CeilToInt(100.f * Health)), 1680, 1941, 32, 0xFFFFFF);
        if (Armor > 0.f)
        {
            PlayerBar(1648, 1996, 22, Armor, 0xFFE235);
            Sprite(TEXT("hud_shield_light"), 2204, 1992, 26, 30);
            Text(FString::FromInt(FMath::CeilToInt(100.f * Armor)), 2240, 1994, 26, 0xFFE235);
        }
    }
