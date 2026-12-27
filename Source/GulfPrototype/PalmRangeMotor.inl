// A single attenuation source rides the central bogie. No looping world sound
// survives a stop, a fresh return, or removal of the building.
#include "PalmRangeDrive.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundWaveProcedural.h"

void FPalmArmory::HaltPaper()
{
    if (auto* Motor=FeedMotor.Get())
    {
        Motor->Stop();
        Motor->DestroyComponent();
        FeedMotor.Reset();
    }
    if (auto* Active=RangeLamps[0].Get()) Active->SetVisibility(Feed.Live());
    if (auto* Hold=RangeLamps[1].Get()) Hold->SetVisibility(!Feed.Live());
}

void FPalmArmory::DrivePaper(bool bReturning)
{
    HaltPaper();
    auto* Bogie=Trucks[1].Get();
    if (!Bogie || !Bogie->GetOwner()) return;
    auto* Motor=NewObject<UAudioComponent>(Bogie->GetOwner(),NAME_None,RF_Transient);
    Motor->bAutoActivate=false;
    Motor->bStopWhenOwnerDestroyed=true;
    Motor->SetupAttachment(Bogie);
    FSoundAttenuationSettings Fall;
    Fall.bAttenuate=true;
    Fall.bSpatialize=true;
    Fall.AttenuationShape=EAttenuationShape::Sphere;
    Fall.AttenuationShapeExtents=FVector(342.,0.,0.);
    Fall.FalloffDistance=1100.f;
    Motor->AdjustAttenuation(Fall);

    using namespace PalmRangeDrive;
    auto* Wave=NewObject<USoundWaveProcedural>(Motor,NAME_None,RF_Transient);
    Wave->SetSampleRate(Rate);
    Wave->NumChannels=1;
    Wave->SoundClassObject=UPalmSound::Outside();
    Wave->Duration=float(FPalmRangeFeed::Travel);
    Wave->bLooping=false;
    TArray<int16> Data;
    Data.SetNumUninitialized(Samples);
    Render(Data.GetData(),bReturning);
    Wave->QueueAudio(reinterpret_cast<const uint8*>(Data.GetData()),Data.Num()*sizeof(int16));
    Motor->SetSound(Wave);
    Motor->SetVolumeMultiplier(.61f);
    Motor->RegisterComponent();
    Motor->Play();
    FeedMotor=Motor;
    UE_LOG(LogTemp,Display,TEXT("PALM_BAYS haul back=%d samples=%d interlock=%d"),
        int32(bReturning),Samples,int32(!Feed.Live()));
}
