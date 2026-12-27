// Surveyed rooms above the shops. Each outline uses the existing wall as
// backing, with the room shader at the depth of its actual glazing. The
// larger openings step back with the blue hotel's horizontal ledges.
void GuestFloors(int32 Lease,FMade& Made)
{
    using I=EPalmInk;
    using K=EPalmSkin;
    const FMason Frame{Made.Far}, Detail{Made.Near};
    const auto& Foot=PalmBoardwalk::Row[Lease];
    for (int32 J=0; J<PalmBoardwalk::RoomCount; ++J)
    {
        const auto& Bay=PalmBoardwalk::Rooms[J];
        if (Bay.Tenant!=Lease) continue;
        const double X=Foot.Y-Bay.Y, Y=Bay.Z-Foot.Z, O=Bay.X-Foot.X;
        const double L=X-.5*Bay.Width, R=X+.5*Bay.Width;
        const double Low=Y-.5*Bay.Height, High=Y+.5*Bay.Height;
        const bool Suite=Bay.Width>300;
        const bool Standard=Lease>=8 && !Suite;
        FRandomStream Curtain(1093+J*1311);
        const int32 Room=2+(J*7+J/2)%4;
        const I TrimInk=Suite?I::Bone:(Standard?I::Ash:I::Cream);
        const I Rim=Suite?I::Slate:(Standard?I::Steel:I::Walnut);
        const bool Lit=Room!=5 && Curtain.FRand()>(Standard?.63f:.23f);
        const bool Slats=Standard ? (J%3)!=2 : ((J%5)==1 || (J%7)==3);
        const double Shade=Slats ? (Standard ? Curtain.FRandRange(.12f,.86f) : Curtain.FRandRange(.18f,.46f)) : 0.;
        const float Veil=Slats?0.f:float(1+(J*5)%6)+Curtain.FRandRange(.038f,.31f);
        Made.Panes.Add({X,Y,double(Bay.Width),double(Bay.Height),Room,Lit,0.f,Veil,Suite?68.f:101.f,O});
        ++Made.Windows;
        // No floating handles or catch-all high collision volume across
        // the entire elevation; the return stops at this room's sill.
        Made.Bodies.Emplace(FVector(O-8.,-R-4.,Low-7.),FVector(O+5.,-L+4.,High+3.));
        Frame.Slab(L-6.,R+6.,Low-8.,Low+.91,O-16.,O+13.,K::ShellStone,1.43);
        Frame.Bar(L-5.,R+5.,High-.5,High+5.,O-7.,O+4.25,TrimInk);
        Frame.Bar(L-5.,R+5.,Low-.5,Low+3.75,O,O+4.,Rim);
        Frame.Bar(L,R,High-30.2,High-26.,O+.2,O+4.5,Rim);
        const int32 Bays=Suite?4:(Standard && Bay.Width>250?3:2);
        for (int32 M=0; M<=Bays; ++M)
        {
            const double P=L+(R-L)*M/Bays;
            const bool End=M==0 || M==Bays;
            const double Half=End?3.9:2.;
            Frame.Bar(P-Half,P+Half,Low,High,O-5.,O+6.53,End?TrimInk:Rim);
            Detail.Bar(P-.51,P+.51,Low+3.,High-1.,O+6.52,O+7.,I::Steel,.17);
            if (End || M%2==0)
                Spill(Made.Dirt,P,Low-.74,O+13.3,4.9,6.8,EPalmStain::Rust,J*3+M);
        }
        if (Slats)
        {
            const double H=Shade*Bay.Height;
            Frame.Face({L+2.,High-1.,O+1.25},Right,Down,Bay.Width-4.,H,K::Blind,23.*J,18.);
            Frame.Bar(L+2.,R-2.,High-H-3.,High-H,O+1.26,O+3.23,I::Bone,.51);
        }
        if (Standard)
        {
            // Recessed sash with a low safety bar rather than another balcony.
            // The handle and its shadow stay in front of the pane and behind
            // the outer return. Leave the top row free of projecting rails.
            if (J%4!=1)
            {
                const double Stop=Low+18.+(J%3)*6.;
                Frame.Bar(L+2.,R-2.,Stop,Stop+2.4,O+6.7,O+9.6,I::Steel,.62);
                for (const double P : {L+5.,R-5.})
                    Detail.Bar(P-1.8,P+1.8,Stop-1.2,Stop+3.4,O+3.,O+9.7,I::Slate);
            }
            if (J%5==2 && Bay.Z<1200)
            {
                Frame.Bar(L+3.,R-3.,High-6.,High-3.,O+3.4,O+16.4,I::Cream,.91);
                Frame.Bar(L+3.,R-3.,High-8.,High-5.9,O+14.8,O+16.4,I::Teal,.68);
            }
            continue;
        }
        if (Suite)
        {
            if (J%3==2) continue;
            // A shallow guard just outside some rooms, with turned
            // ends fixed to the jambs. It does not extend the balcony.
            const double Rail=Low+51., Front=O+19.;
            Frame.Bar(L-2.,R+2.,Rail-2.,Rail+2.,Front-1.8,Front+1.8,I::Coal,1.);
            Frame.Bar(L-2.,R+2.,Low+8.,Low+11.,Front-1.,Front+1.,Rim,.45);
            for (int32 B=0; B<=12; ++B)
            {
                const double A=L+(R-L)*B/12.;
                const double Width=(B%3==0)?1.5:.84;
                Made.Far.Box({A,Low+28.5,Front},{Width,20.56,Width},Rim,.81f);
                if (B%3==0)
                {
                    Detail.Bar(A-1.3,A+1.3,Low+8.,Low+10.6,O+4.,Front,Rim,.42);
                    Detail.Bar(A-1.3,A+1.3,Rail-1.5,Rail+1.5,O+4.,Front,Rim,.52);
                }
            }
        }
        else if (J==1 || J==4 || J==7)
        {
            // Wall sleeves at the narrow windows. Each grille has a
            // return, a weather hood and its own short drainage trail.
            const double C=X+(J&1?1.:-1.)*47.;
            Frame.Slab(C-36.,C+36.,Low+4.,Low+43.,O+.1,O+33.,K::Grey,2.15);
            Frame.Bar(C-33.,C+33.,Low+7.,Low+37.,O+32.7,O+34.,I::Coal,.55);
            Frame.Bar(C-37.,C+37.,Low+41.,Low+44.,O+6.,O+35.5,I::Bone,.73);
            for (int32 K0=0; K0<7; ++K0)
                Detail.Bar(C-31.,C+10.,Low+9.+K0*4.,Low+10.7+K0*4.,O+34.,O+35.1,I::Ash,.38);
            for (int32 K0=0; K0<6; ++K0)
                Made.Near.Box({C+14.+K0*3.,Low+22.,O+34.6},{.5,13.,.45},I::Slate);
            Frame.Bar(C+16.,C+25.,Low+40.,Low+42.,O+35.6,O+36.4,I::Teal,.35);
            Spill(Made.Dirt,C-21.,Low+.32,O+13.34,7.,8.1,EPalmStain::Damp,J+4);
            Made.Bodies.Emplace(FVector(O,-C-36.,Low+4.),FVector(O+35.,-C+36.,Low+43.));
        }
    }
}
