#if WITH_DEV_AUTOMATION_TESTS
#include "AirframeSound.h"
#include "SimGameMode.h"
#include "Skyline.h"
#include "SkylineSound.h"
#include "SynthSound.h"
#include "TireScreechSound.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/UObjectIterator.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldSoundTest,"Simulation.Sound.World",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// Drives, brakes, sits in the rain and walks away, listening to every generator as the audio device would. Run it with
// -nosound, or the device takes its share of the samples. The mix is saved for listening.
class FWorldSoundSequence final : public IAutomationLatentCommand
{
public:
    explicit FWorldSoundSequence(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        UWorld* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        if (PC && !Car) Car = Cast<ASkyline>(PC->GetPawn());
        if (!Car) { Test.AddError(TEXT("Launch Entry?Drive to run the sound test")); return true; }
        auto* Game = World->GetAuthGameMode<ASimGameMode>();
        const double Now = World->GetTimeSeconds();
        if (Start<0) { Start = Heard = Now; }
        auto Key = [PC](FKey Button,bool Down)
        {
            PC->InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),Button,
                Down ? IE_Pressed : IE_Released,Down ? 1.f : 0.f,false,FPlatformTime::Cycles64()));
        };
        if (!Car->Inside() && Now-Start<2) { Tap = !Tap; Key(EKeys::C,Tap); }
        static const TCHAR* Names[] = {TEXT("idle"),TEXT("pull"),TEXT("brake"),TEXT("rain"),TEXT("walk")};
        static constexpr double Ends[] = {4,16,24,30,38};
        const double T = Now-Start;
        const int32 Was = Part;
        while (Part<5 && T>Ends[Part]) ++Part;
        if (Part!=Was)
        {
            FString Line;
            for (const auto& L : Loud) Line += FString::Printf(TEXT("  %s %.1f"),*L.Key.ToString(),20*FMath::LogX(10.,FMath::Sqrt(L.Value/FMath::Max<int64>(1,Taken))+1e-6));
            Test.AddInfo(FString::Printf(TEXT("%s:%s dB"),Names[Was],*Line));
            auto Level = [&](const TCHAR* Name) { const double* L = Loud.Find(Name); return L ? FMath::Sqrt(*L/FMath::Max<int64>(1,Taken)) : 0.; };
            if (Was==0) Test.TestTrue(TEXT("Seen from the driver's seat"),Car->Inside());
            if (Was==0) Test.TestTrue(TEXT("The engine idles"),Level(TEXT("SkylineSound"))>.005);
            if (Was==1) Test.TestTrue(TEXT("Road and wind are heard under the engine"),Level(TEXT("RideSound"))>.008 && Level(TEXT("RideSound"))<2*Level(TEXT("SkylineSound")));
            if (Was==3) Test.TestTrue(TEXT("Rain drums on the car"),Level(TEXT("RideSound"))>.004);
            if (Was==4) Test.TestTrue(TEXT("Rain and steps are heard on foot"),PC->GetPawn()!=Car && Level(TEXT("OutdoorSound"))>.01);
            Loud.Reset(); Taken = 0;
            Key(EKeys::W,Part==1); Key(EKeys::S,Part==2);
            if (Part==3) Game->Weather.Mode = FSummerWeather::Shower;
            if (Part==4) Key(EKeys::Tab,true);
            if (Part>=5) { Key(EKeys::W,false); Save(); return true; }
        }
        if (Part==4 && T>Ends[3]+1.5 && !Walking) { Walking = true; Key(EKeys::Tab,false); Key(EKeys::W,true); }
        if (Part>=3) { Game->Weather.Rain = 1; Game->Weather.Wetness = FMath::Max(Game->Weather.Wetness,.9f); }
        const int32 Count = FMath::Min(FMath::FloorToInt32((Now-Heard)*48000),48000);
        if (Count<=0) return false;
        Heard += Count/48000.;
        Taken += Count;
        const int32 From = Mix.AddZeroed(Count);
        for (TObjectIterator<USoundWaveProcedural> It; It; ++It)
        {
            if (It->IsTemplate() || It->GetWorld()!=World) continue;
            TArray<uint8> Raw;
            const int32 Wide = It->NumChannels;
            It->OnGeneratePCMAudio(Raw,Count*Wide);
            const int16* S = reinterpret_cast<const int16*>(Raw.GetData());
            double& Sum = Loud.FindOrAdd(It->GetClass()->GetFName());
            for (int32 I=0; I<Count; ++I)
            {
                const float X = (Wide==2 ? .5f*(S[2*I]+S[2*I+1]) : S[I])/32768.f;
                Mix[From+I] += X;
                Sum += X*X;
            }
        }
        return false;
    }
private:
    void Save()
    {
        float Peak = 0;
        TArray<int16> Out;
        for (float X : Mix) { Peak = FMath::Max(Peak,FMath::Abs(X)); Out.Add(int16(FMath::Clamp(X*32767,-32767.f,32767.f))); }
        Test.AddInfo(FString::Printf(TEXT("Peak of the mix %.2f"),Peak));
        TArray<uint8> File;
        auto Put = [&File](uint32 V,int32 Bytes) { for (int32 I=0; I<Bytes; ++I) File.Add(uint8(V>>(8*I))); };
        const uint32 Size = Out.Num()*2;
        File.Append(reinterpret_cast<const uint8*>("RIFF"),4); Put(36+Size,4); File.Append(reinterpret_cast<const uint8*>("WAVEfmt "),8);
        Put(16,4); Put(1,2); Put(1,2); Put(48000,4); Put(96000,4); Put(2,2); Put(16,2);
        File.Append(reinterpret_cast<const uint8*>("data"),4); Put(Size,4); File.Append(reinterpret_cast<const uint8*>(Out.GetData()),Size);
        FFileHelper::SaveArrayToFile(File,*(FPaths::ProjectSavedDir()/TEXT("SoundTest.wav")));
    }
    FAutomationTestBase& Test;
    TObjectPtr<ASkyline> Car;
    TArray<float> Mix;
    TMap<FName,double> Loud;
    int64 Taken = 0;
    double Start = -1, Heard = 0;
    int32 Part = 0;
    bool Walking = false, Tap = false;
};

bool FWorldSoundTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FWorldSoundSequence(*this));
    return true;
}
#endif
