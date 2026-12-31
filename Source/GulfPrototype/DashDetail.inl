    void DrawAmmo()
    {
        if (Hero->IsBladeInHand())
        {
            Text(Hero->GetWeaponLabel(),3743,1845,36,0xf4d69f,.99f,2);
            Hud->DrawRackIcon(6,Origin.X+3230.f*Scale,Origin.Y+1916.f*Scale,310.f*Scale,106.f*Scale);
            Text(PalmText::Chinese()?TEXT("近战"):TEXT("MELEE"),3743,1931,54,0xffffff,1.f,2);
            Text(PalmText::Chinese()?TEXT("左键  挥刀     J  收起"):TEXT("LMB  SLASH    J  STOW"),3743,2042,30,0xffffff,.88f,2);
            return;
        }
        if (Hero->IsBeanInHand())
        {
            // This is reusable melee gear. Keep the actual gun's magazine
            // out of the picture while the player is carrying the bunch.
            Text(Hero->GetWeaponLabel(),3743,1845,36,0xd9ffac,.99f,2);
            for (int32 I=0; I<4; ++I)
            {
                const float Y=1954.f+I*12.f;
                const float End=3544.f-I*13.f;
                const uint32 Colour=I%2 ? 0xa1e369 : 0xcaf780;
                Line(3254,Y-12,3421,Y,9,Colour);
                Line(3421,Y,End,Y+I*9.f,9,Colour);
                Line(End,Y+I*9.f,End+33,Y+I*9.f+16,6,Colour);
            }
            Line(3304,1932,3299,1995,14,0xff6258);
            Line(3311,1955,3330,1930,9,0xff6258);
            Text(PalmText::Chinese() ? TEXT("近战") : TEXT("MELEE"),3743,1931,54,0xffffff,1.f,2);
            Text(PC->UsesPad() ? (PalmText::Chinese()?TEXT("R2  挥打     L2 + L1  收起"):TEXT("R2  SWING    L2 + L1  STOW"))
                : PalmText::Chinese() ? TEXT("左键  挥打     N  收起") : TEXT("LMB  SWING    N  STOW"),3743,2042,30,0xffffff,.88f,2);
            return;
        }
        const int32 Slot = Hero->GetEquippedSlot();
        if (!Slot && !Hero->IsGrenadeInHand()) return;
        Text(Hero->GetWeaponLabel().ToUpper(), 3743, 1845, 31, 0xffffff, .94f, 2);
        if (Hero->IsGrenadeInHand())
        {
            Sprite(TEXT("dashthrow"), 3498, 1951, 96, 108);
            Text(FString::FromInt(Hero->GetGrenades()), 3743, 1949, 112, 0xffffff, 1.f, 2);
            Text(PalmText::Chinese()?TEXT("右键  查看落点     左键  投掷"):TEXT("RMB  ARC    LMB  THROW"),3743,2064,29,0xffd09a,.92f,2);
            return;
        }
        const int32 Ammo = Hero->GetAmmo();
        const int32 Reserve = Hero->GetReserveAmmo();
        const FString Icon = FString::Printf(TEXT("dashgun%d"), Slot);
        const float ExtraSpace = Reserve >= 100 ? 84.f : Reserve >= 10 ? 42.f : 0.f;
        const float IconX = 3034.f - ExtraSpace - (Ammo >= 10 ? 72.f : 0.f);
        if (Slot<=PalmArmory::Classics) Sprite(*Icon, IconX, 1916, 472, 142);
        else
        {
            Hud->DrawRackIcon(Slot-PalmArmory::Classics,Origin.X+IconX*Scale,Origin.Y+1916.f*Scale,435.f*Scale,124.f*Scale);
            if (Slot==PalmArmory::Support+1 && Hero->CurrentBloom()>.06f)
            {
                Rect(IconX+26,2083,404,6,0x161622,.65f);
                Rect(IconX+26,2083,404*Hero->CurrentBloom(),6,0xff946a);
            }
        }
        Text(FString::FromInt(Ammo), 3671.f - ExtraSpace, 1949, 112, Ammo ? 0xffffff : 0xff657f, 1.f, 2);
        Text(FString::Printf(TEXT("/%d"), Reserve), 3743, 2013, 48, 0xffffff, .75f, 2);
        const double Ends = Hero->GetReloadEnds();
        if (Ends > Now)
        {
            const float Loaded = FMath::Clamp(1.f - float(Ends - Now) / Hero->CurrentReloadSpan(), 0.f, 1.f);
            Rect(IconX + 26, 2052, 412, 10, 0x161622, .72f);
            Rect(IconX + 26, 2052, 412.f * Loaded, 10, 0xffe426);
        }
    }

    void DrawDash()
    {
        if (!Hero) return;
        if (!Car)
        {
            DrawAmmo();
            return;
        }
        const float Speed = Car->GetSpeedKmh();
        const bool Reversing = Car->GetSignedSpeed() < -22.f;
        const float Fade = BoardAt < 0. ? 1.f : FMath::Clamp(float(Now - BoardAt) * 5.f, 0.f, 1.f);
        if (bEVCabin)
        {
            // Road speed is on the car's own displays. Preserve reverse
            // and damage feedback independently of the combustion dial.
            const int32 Body=FMath::RoundToInt(100.f*FMath::Clamp(CarIntegrity(),0.f,1.f));
            const int32 Power=FMath::RoundToInt(100.f*FMath::Clamp(Car->GetPowerFactor(),0.f,1.f));
            if (Body<100 || Power<100)
            {
                Rect(3354,2008,397,83,0x06131d,.81f*Fade);
                Sprite(TEXT("dashcar"),3380,2031,39,37,Fade);
                Text(FString::Printf(TEXT("%d%%"),Body),3536,2030,32,Body<100 ? 0xff8197 : 0xffffff,Fade,2);
                Sprite(TEXT("dashmotor"),3560,2031,39,37,Fade);
                Text(FString::Printf(TEXT("%d%%"),Power),3725,2030,32,Power<100 ? 0xffcc75 : 0xffffff,Fade,2);
            }
            if (Reversing)
            {
                Rect(3228,2008,104,83,0x6f321a,.91f*Fade);
                Text(TEXT("R"),3280,2023,44,0xffdfa1,Fade,1);
            }
        }
        else
        {
            constexpr float ShiftAt[] = {28.f, 55.f, 80.f, 113.f};
            constexpr float Ratios[] = {.082f, .0545f, .043f, .037f};
            int32 Gear = 1;
            float Rev = .88f + Speed * .126f;
            for (int32 I = 0; !Reversing && I < UE_ARRAY_COUNT(ShiftAt); ++I)
            {
                const float Blend = FMath::SmoothStep(ShiftAt[I] - 1.5f, ShiftAt[I] + 1.5f, Speed);
                Rev = FMath::Lerp(Rev, Speed * Ratios[I], Blend);
                if (Speed >= ShiftAt[I]) Gear = I + 2;
            }

            const float Sweep = FMath::Clamp(Rev, .88f, 8.f) * 29.f;
            Sprite(TEXT("dashface"), 3199, 1467, 600, 600, Fade);
            for (int32 I = 1; I < 8; ++I)
            {
                const float Mark = FMath::DegreesToRadians(130.f + 29.f * I);
                Text(FString::FromInt(I), 3499 + 166.f * FMath::Cos(Mark), 1756 + 166.f * FMath::Sin(Mark),
                    22, I == 7 ? 0xfc4152 : 0xffffff, .81f * Fade, 1);
            }
            const int32 Segments = FMath::Max(2, FMath::CeilToInt(Sweep / 24.f));
            for (int32 I = 0; I < Segments; ++I)
            {
                const float Angle = 130.f + (Sweep - 24.f) * I / (Segments - 1);
                Sprite(TEXT("dasharc"), 3199, 1467, 600, 600, Fade, Angle);
            }
            Sprite(TEXT("dashneedle"), 3199, 1467, 600, 600, Fade, 130.f + Sweep);
            Text(Reversing ? FString(TEXT("R")) : FString::FromInt(Gear), 3499, 1745, 45, 0xffffff, Fade, 1);

            const int32 Kmh = FMath::Clamp(FMath::RoundToInt(Speed), 0, 999);
            Text(TEXT("km/h"), 3388, 2031, 29, 0xffffff, .93f * Fade, 2);
            Text(FString::FromInt(Kmh / 100), 3468, 1943, 121, 0xffffff, Kmh < 100 ? .39f * Fade : Fade, 1);
            Text(FString::FromInt(Kmh / 10 % 10), 3578, 1943, 121, 0xffffff, Kmh < 10 ? .39f * Fade : Fade, 1);
            Text(FString::FromInt(Kmh % 10), 3688, 1943, 121, 0xffffff, Fade, 1);

            const int32 Body = FMath::RoundToInt(100.f * FMath::Clamp(CarIntegrity(), 0.f, 1.f));
            const int32 Power = FMath::RoundToInt(100.f * FMath::Clamp(Car->GetPowerFactor(), 0.f, 1.f));
            if (Body < 100)
            {
                Sprite(TEXT("dashcar"), 3593, 1828, 36, 34, Fade);
                Text(FString::Printf(TEXT("%d%%"), Body), 3743, 1829, 29, 0xff627e, Fade, 2);
            }
            Sprite(TEXT("dashmotor"), Power == 100 ? 3567 : 3592, 1884, 38, 36, Fade);
            Text(FString::Printf(TEXT("%d%%"), Power), 3743, 1886, 29, 0xffffff, Fade, 2);
        }

        const UPalmCarGrenade* Toss = UPalmCarGrenade::In(Car);
        if (Toss && Toss->GetThrower() == Car)
        {
            const int32 Left = Toss->LeftOf(Hero->GetGrenades());
            Sprite(TEXT("dashpill"), 2994, 1950, 196, 112);
            Sprite(TEXT("dashthrow"), 3022, 1969, 64, 72);
            Text(FString::FromInt(Left), 3130, 1985, 43, 0xffffff, 1.f, 1);
        }
    }
