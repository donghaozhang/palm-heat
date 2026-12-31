    // Ground speed, turret relative to the hull and a reticle placed at the
    // gun's first solid contact. The optic and the chase lens share this hit.
    void DrawMantis(const APalmMantisPawn& Unit)
    {
        if (PalmClipLook()) return;
        const bool Zh = PalmText::Chinese();
        const bool Reverse = Unit.GetSignedSpeed() < -14.f;
        const float Energy = Unit.Charge();
        const uint32 Accent = Unit.CanShoot() ? 0x85f4c6 : 0xffba72;
        constexpr uint32 White = 0xfff5dd;
        Rect(3032,1760,708,306,0x07191c,.82f);
        Rect(3032,1760,5,306,Accent);
        Text(TEXT("MANTIS    /    07"),3072,1785,39,White);
        Text(Unit.Status(),3705,1784,36,Accent,1.f,2);
        Rect(3072,1855,633,3,White,.25f);
        const float X = 3174.f, Y = 1956.f;
        const float A = FMath::DegreesToRadians(Unit.Traverse());
        for (int32 I=0; I<48; ++I)
        {
            const float Span = I*UE_PI/24.f;
            const float Dx = FMath::Sin(Span), Dy = -FMath::Cos(Span);
            const float R = I%6==0 ? 69.f : 79.f;
            Line(X+Dx*R,Y+Dy*R,X+Dx*86,Y+Dy*86,3.f,I==0 ? Accent : White,I%6==0 ? .92f : .36f);
        }
        for (float Side : {-1.f,1.f}) Rect(X+Side*26-6,Y-40,12,80,White,.68f);
        Rect(X-14,Y-34,28,68,White,.32f);
        Line(X,Y,X+FMath::Sin(A)*71,Y-FMath::Cos(A)*71,8,Accent);
        Rect(X-9,Y-9,18,18,Accent);
        Text(Reverse ? TEXT("R") : TEXT("D"),3338,1915,44,Accent);
        Text(FString::FromInt(FMath::RoundToInt(Unit.GetSpeedKmh())),3584,1864,116,White,1.f,2);
        Text(TEXT("km/h"),3704,1935,35,White,.72f,2);
        for (int32 I=0; I<20; ++I)
        {
            Rect(3339+I*18.3f,2010,14,12,White,.24f);
            const float Fill = FMath::Clamp(Energy*20.f-I,0.f,1.f);
            if (Fill>0.f) Rect(3339+I*18.3f,2010,14*Fill,12,Accent);
        }
        if (Unit.BrakingToPark())
            Notice(PC->UsesPad() ? (Zh ? TEXT("安全停车中   ·   △ 取消") : TEXT("Parking   /   △ to cancel")) :
                   (Zh ? TEXT("安全停车中   ·   F 取消") : TEXT("Parking   /   F to cancel")), 302, 40, .95f);
        else if (!Unit.LookingBack() && !Unit.Zooming() &&
            (Now-BoardAt<4.5 || (Unit.GetSpeedKmh()<1.8f && Stars==0)))
        {
            if (PC->UsesPad())
                Notice(Zh ? TEXT("右摇杆  炮塔    L1  瞄准    R1  开炮    ×  刹车    □  回正    △  停车下车") :
                    TEXT("RS  Turret    L1  Aim    R1  Fire    ×  Brake    □  Centre    △  Park & exit"),282,38,.95f);
            else Notice(Zh ? TEXT("W / S  前后    A / D  转向    空格  刹车    右键  瞄准    左键  开炮    V  回正    F  停车下车") :
                TEXT("W / S  Drive    A / D  Turn    SPACE  Brake    RMB  Aim    LMB  Fire    V  Centre    F  Park & exit"),282,38,.95f);
        }
        if (Unit.LookingBack() || Unit.BrakingToPark()) return;
        FVector2D Pixel;
        const FVector AimContact = Unit.SightPoint();
        if (!PC->ProjectWorldLocationToScreen(AimContact,Pixel)) return;
        const float U = (Pixel.X-Origin.X)/Scale, V = (Pixel.Y-Origin.Y)/Scale;
        if (U<70.f || U>3770.f || V<80.f || V>2080.f) return;
        const float Radius = (Unit.Zooming() ? 32.f : 26.f)+13.f*(1.f-Energy);
        const auto Stroke = [&](float L, float T, float R, float B)
        {
            Line(U+L,V+T,U+R,V+B,11,0x071418,.84f);
            Line(U+L,V+T,U+R,V+B,5,Accent,.98f);
        };
        for (float Side : {-1.f,1.f})
        {
            Stroke(Side*Radius,0.,Side*(Radius+32.f),0.);
            Stroke(0.,Side*Radius,0.,Side*(Radius+18.f));
        }
        if (Unit.Zooming() && U>320 && U<3520 && V>268 && V<1840)
        {
            // Show the distance to the projected contact point. Keep
            // the centre clear for the flash and the reload indication.
            const int32 Metres = FMath::RoundToInt32((AimContact-Unit.GetActorLocation()).Size()*.01);
            for (float Side : {-1.f,1.f})
            {
                Stroke(Side*124,0.,Side*184,0.);
                Stroke(Side*124,-10.,Side*124,10.);
                Stroke(Side*178,-6.,Side*178,6.);
            }
            Rect(U-90,V+106,180,49,0x071418,.74f);
            Text(Metres>100 ? TEXT("100+ m") : FString::Printf(TEXT("%d m"),Metres),U,V+113,33,White,.97f,1);
            if (Energy<.999f) Rect(U-90,V+155,180*Energy,5,Accent);
        }
        Rect(U-5,V-5,10,10,0x071418,.75f);
        Rect(U-3,V-3,6,6,White);
    }
