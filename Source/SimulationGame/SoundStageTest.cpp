#if WITH_DEV_AUTOMATION_TESTS
#include "HeadSynth.h"
#include "Helsinki.h"
#include "OutdoorSynth.h"
#include "PlaceSynth.h"
#include "RoomSynth.h"
#include "SimGameMode.h"
#include "SkylineSound.h"
#include "SynthSound.h"
#include "LakeRoad.h"
#include "UObject/UObjectIterator.h"
#include "TireScreechSound.h"
#include "TurbofanSound.h"
#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "ISubmixBufferListener.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStageModelTest,"Simulation.Sound.Stage",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStageLiveTest,"Simulation.Sound.Rooms",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

namespace StageTest
{
struct FPair { float Loud[2] = {}, Edge[2] = {}; int32 Lag = 0; float Peak = 0; bool Sane = true; };

FPair Weigh(const TArray<float>& Pairs)
{
    FPair P;
    double Sum[2] = {}, Slope[2] = {};
    const int32 N = Pairs.Num()/2;
    for (int32 I=0; I<N; ++I) for (int32 E=0; E<2; ++E)
    {
        const float X = Pairs[2*I+E];
        P.Sane &= FMath::IsFinite(X); P.Peak = FMath::Max(P.Peak,FMath::Abs(X));
        Sum[E] += X*X; if (I) Slope[E] += FMath::Square(X-Pairs[2*I-2+E]);
    }
    for (int32 E=0; E<2; ++E) { P.Loud[E] = float(FMath::Sqrt(Sum[E]/FMath::Max(1,N))); P.Edge[E] = float(FMath::Sqrt(Slope[E]/FMath::Max(Sum[E],1e-18))); }
    // How many samples the right ear leads by.
    double Best = -1e30;
    for (int32 L=-50; L<=50; ++L)
    {
        double S = 0;
        for (int32 I=60; I<N-60; ++I) S += double(Pairs[2*(I+L)])*Pairs[2*I+1];
        if (S>Best) { Best = S; P.Lag = L; }
    }
    return P;
}

FPair Ears(float Ahead,float Right,float Up=0,float Focus=1)
{
    FHeadSynth Head;
    Synth::FNoise Dice{12345u};
    TArray<float> X, Y;
    for (int32 I=0; I<24000; ++I) X.Add(.2f*Dice.Next());
    Y.SetNumZeroed(48000);
    for (int32 I=0; I<50; ++I) Head.Render({Ahead,Right,Up,Focus},X.GetData()+I*480,Y.GetData()+I*960,480);
    return Weigh(Y);
}

// Seconds until the echo of a clap has fallen by 60 dB, from the first 30, and how strong it was.
FVector2f Ring(FRoomSynth::FInput In)
{
    auto Room = MakeUnique<FRoomSynth>();
    TArray<float> X, Y;
    X.SetNumZeroed(960); Y.SetNumZeroed(960);
    for (int32 B=0; B<100; ++B) Room->Render(In,X.GetData(),Y.GetData(),480);
    TArray<float> Tail;
    for (int32 B=0; B<500; ++B)
    {
        FMemory::Memzero(X.GetData(),960*4);
        if (B==0) for (int32 I=0; I<20; ++I) X[I] = 1;
        Room->Render(In,X.GetData(),Y.GetData(),480);
        double S = 0; for (float V : Y) S += V*V;
        Tail.Add(float(S));
    }
    double Left = 0;
    TArray<double> Falls; Falls.SetNum(Tail.Num());
    for (int32 B=Tail.Num(); B--;) { Left += Tail[B]; Falls[B] = Left; }
    int32 From = 0, To = 0;
    while (To<Falls.Num()-1 && Falls[To]>Falls[0]*1e-3) { ++To; if (Falls[To]>Falls[0]*.316) From = To; }
    return {(To-From)*.01f*60/25,float(FMath::Sqrt(Falls[0]))};
}
}

bool FStageModelTest::RunTest(const FString&)
{
    using namespace StageTest;
    const FPair Front = Ears(1,0), Right = Ears(0,1), Left = Ears(0,-1), Back = Ears(-1,0), Above = Ears(.1f,0,1), Around = Ears(0,1,0,0);
    AddInfo(FString::Printf(TEXT("Right: %.1f dB, %d samples; back %.2f against front %.2f, above %.2f; all round %.2f"),
        20*FMath::LogX(10.f,Right.Loud[1]/Right.Loud[0]),Right.Lag,Back.Edge[0],Front.Edge[0],Above.Edge[0],Around.Loud[1]/Around.Loud[0]));
    TestTrue(TEXT("Ahead is in the middle"),FMath::IsNearlyEqual(Front.Loud[0],Front.Loud[1],.001f) && Front.Lag==0);
    TestTrue(TEXT("The near ear hears it louder, brighter and 0.6 to 0.7 ms sooner"),
        Right.Loud[1]>1.8f*Right.Loud[0] && Right.Edge[1]>Right.Edge[0]*1.3f && FMath::Abs(Right.Lag)>=28 && FMath::Abs(Right.Lag)<=34);
    TestTrue(TEXT("The sides mirror each other"),FMath::IsNearlyEqual(Left.Loud[0],Right.Loud[1],.001f) && Left.Lag==-Right.Lag);
    TestTrue(TEXT("Behind is duller than ahead"),Back.Edge[0]<.92f*Front.Edge[0]);
    TestTrue(TEXT("Above does not sound like ahead"),FMath::Abs(Above.Edge[0]-Front.Edge[0])>.02f);
    TestTrue(TEXT("A sound all around has no side"),FMath::IsNearlyEqual(Around.Loud[0],Around.Loud[1],.001f) && Around.Lag==0);

    const FVector2f Hangar = Ring({28,3.4f,4500,.4f,.5f}), Garage = Ring({5,.7f,6000,.4f,.5f}), Cabin = Ring({2,.12f,2500,.1f,.05f}), OpenAir = Ring({20,.3f,5000,0,0});
    AddInfo(FString::Printf(TEXT("Rings for %.2f s in the hangar, %.2f s in the garage, %.2f s in a cabin; strength %.2f %.2f %.2f, field %.4f"),Hangar.X,Garage.X,Cabin.X,Hangar.Y,Garage.Y,Cabin.Y,OpenAir.Y));
    TestTrue(TEXT("A hangar rings on, a garage is short"),Hangar.X>1.8f && Hangar.X<4.2f && Garage.X>.3f && Garage.X<1.1f);
    TestTrue(TEXT("Open air does not answer"),OpenAir.Y<1e-3f && Cabin.Y<.4f*Garage.Y);

    auto Hear = [](auto& Model,auto In,int32 Seconds,int32 Wide)
    {
        TArray<float> Y; Y.SetNumZeroed(Seconds*48000*2);
        TArray<float> B; B.SetNumZeroed(480*Wide);
        for (int32 K=0; K<Seconds*100; ++K)
        {
            Model.Render(In,B.GetData(),480);
            for (int32 I=0; I<480; ++I) for (int32 E=0; E<2; ++E) Y[(K*480+I)*2+E] = B[Wide==2 ? 2*I+E : I];
        }
        Y.RemoveAt(0,48000*2);
        return Weigh(Y);
    };
    FPlaceSynth::FInput Spot; Spot.Gain = 1; Spot.Distance = 3;
    auto Lake = MakeUnique<FPlaceSynth>(), Storm = MakeUnique<FPlaceSynth>(), Apron = MakeUnique<FPlaceSynth>();
    const FPair Calm = Hear(*Lake,Spot,12,1);
    Spot.Wind = 11;
    const FPair Rough = Hear(*Storm,Spot,12,1);
    Spot.Kind = FPlaceSynth::Apron;
    const FPair Works = Hear(*Apron,Spot,12,1);
    FOutdoorSynth::FInput Sky; Sky.Trees = 0;
    auto Quiet = MakeUnique<FOutdoorSynth>(), Streets = MakeUnique<FOutdoorSynth>(), Birds = MakeUnique<FOutdoorSynth>();
    const FPair Empty = Hear(*Quiet,Sky,8,2);
    Sky.City = 1;
    const FPair City = Hear(*Streets,Sky,8,2);
    Sky.City = 0; Sky.Birds = 1; Sky.Gulls = 1;
    const FPair Gulls = Hear(*Birds,Sky,20,2);
    AddInfo(FString::Printf(TEXT("Lake %.4f, in a blow %.4f, apron %.4f, city %.4f, gulls %.4f (peak %.3f), nothing %.5f"),Calm.Loud[0],Rough.Loud[0],Works.Loud[0],City.Loud[0],Gulls.Loud[0],Gulls.Peak,Empty.Loud[0]));
    TestTrue(TEXT("The lake answers the wind"),Calm.Loud[0]>.004f && Rough.Loud[0]>1.6f*Calm.Loud[0] && Rough.Peak<.9f);
    TestTrue(TEXT("Apron, city and gulls are heard and stay below speech"),Works.Loud[0]>.008f && Works.Loud[0]<.08f && City.Loud[0]>.003f && City.Loud[0]<.03f && Gulls.Peak>.01f && Gulls.Peak<.3f);
    for (const FPair& P : {Front,Right,Above,Calm,Rough,Works,City,Gulls}) TestTrue(TEXT("Stays within range"),P.Sane && P.Peak<1);
    return true;
}

// Stands in the hangar, the garage and a field and listens to what reaches the audio device, turned down by 30 dB. The engine ignores steps in volume below a thousandth.
class FStageListener final : public ISubmixBufferListener
{
public:
    virtual void OnNewSubmixBuffer(const USoundSubmix*,float* Data,int32 Count,int32 Wide,const int32,double) override
    {
        FScopeLock Lock(&Guard);
        if (!On || Wide<2) return;
        for (int32 I=0; I<Count/Wide; ++I) { Heard.Add(Data[I*Wide]); Heard.Add(Data[I*Wide+1]); }
    }
    void Start() { FScopeLock Lock(&Guard); Heard.Reset(); On = true; }
    TArray<float> Stop() { FScopeLock Lock(&Guard); On = false; for (float& X : Heard) X /= .03f; return MoveTemp(Heard); }
private:
    FCriticalSection Guard;
    TArray<float> Heard;
    bool On = false;
};

class FStageSequence final : public IAutomationLatentCommand
{
public:
    explicit FStageSequence(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        UWorld* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        APawn* Me = PC ? PC->GetPawn().Get() : nullptr;
        auto* Game = World ? World->GetAuthGameMode<ASimGameMode>() : nullptr;
        if (!Me || !Game) { Test.AddError(TEXT("Launch Entry?Airport to run the room test")); return true; }
        FApp::SetUnfocusedVolumeMultiplier(.03f); FApp::SetVolumeMultiplier(.03f);
        const double Now = World->GetTimeSeconds();
        if (Now<1.5) return false;
        auto* Device = World->GetAudioDeviceRaw();
        auto& Stage = Game->Ears();
        if (!Source)
        {
            Test.AddInfo(FString::Printf(TEXT("Audio device: %s, headphones %d"),Device ? TEXT("yes") : TEXT("no"),FSoundStage::TwoEars()));
            Source = NewObject<URideSound>(Game);
            Voice = USynthSound::Spread(Source,Game,60);
            Source->Speed.Store(26); Source->Air.Store(26); Source->Distance.Store(3); Source->Gain.Store(1);
            // Only the test's own sound.
            for (auto* V : {&USkylineSound::Volume,&UTireScreechSound::Volume,&UTurbofanSound::Volume,&UCockpitSound::Volume,&UPasserSound::Volume,&UOutdoorSound::Volume,&UCrashSound::Volume}) V->Store(0.f);
            if (Device) { Listener = MakeShared<FStageListener>(); Device->RegisterSubmixBufferListener(Listener.ToSharedRef(),Device->GetMainSubmixObject()); }
            Next = Now;
        }
        const FVector Hangar(0,Helsinki::Stand+1200,100), Garage(Helsinki::HomeX+600,Helsinki::HomeY+260,100), OpenAir(Helsinki::HomeX-20000,Helsinki::HomeY-14000,100);
        struct FStep { const TCHAR* Name; FVector At, From; double Long; };
        const FStep Steps[] = {
            {TEXT("right"),OpenAir,{0,700,0},1.6}, {TEXT("left"),OpenAir,{0,-700,0},1.6}, {TEXT("ahead"),OpenAir,{700,0,0},1.6}, {TEXT("behind"),OpenAir,{-700,0,0},1.6},
            {TEXT("hangar"),Hangar,{600,0,0},2.5}, {TEXT("garage"),Garage,{180,0,0},2.5}, {TEXT("wall"),Garage,{0,1400,0},1.6},
            {TEXT("lake"),{FLakeRoad::JunctionX-5900,FLakeRoad::Y-3300,150},{700,0,0},1.6}, {TEXT("apron"),{-2300,Helsinki::Stand+4300,150},{700,0,0},1.6}, {TEXT("town"),{0,20000,150},{700,0,0},1.6},
            {TEXT("crash"),OpenAir,{700,0,0},2.2}, {TEXT("later"),OpenAir,{700,0,0},5}};
        if (Step>=0 && Now>=Next)
        {
            const TArray<float> Got = Listener ? Listener->Stop() : TArray<float>();
            const auto P = StageTest::Weigh(Got);
            const FString Name = Steps[Step].Name;
            Test.AddInfo(FString::Printf(TEXT("%s: %.4f %.4f, edge %.3f %.3f, lag %d; closed %.2f, size %.1f m, %.2f s; level %.2f"),*Name,
                P.Loud[0],P.Loud[1],P.Edge[0],P.Edge[1],P.Lag,Stage.Closed,Stage.Size,Stage.Seconds,FSoundStage::Level(Source)));
            Last.Add(Name,P);
            const float Level = FSoundStage::Level(Source);
            if (Name==TEXT("ahead")) Test.TestTrue(TEXT("A field is open"),Stage.Closed<.15f && Level>.95f);
            if (Name==TEXT("hangar")) Test.TestTrue(TEXT("A hangar is large and rings"),Stage.Closed>.6f && Stage.Size>12 && Stage.Seconds>1.4f);
            if (Name==TEXT("garage")) Test.TestTrue(TEXT("A garage is small and short"),Stage.Closed>.6f && Stage.Size<12 && Stage.Seconds<1.2f && Level>.9f);
            if (Name==TEXT("wall")) Test.TestTrue(TEXT("A wall muffles"),Level<.45f);
            float Shore = 0, Works = 0, City = 0;
            for (TObjectIterator<UPlaceSound> It; It; ++It) if (It->GetWorld()==World) { float& Of = It->Kind.Load()==FPlaceSynth::Shore ? Shore : Works; Of = FMath::Max(Of,It->Gain.Load()); }
            for (TObjectIterator<UOutdoorSound> It; It; ++It) if (It->GetWorld()==World) City = It->City.Load();
            Test.AddInfo(FString::Printf(TEXT("%s: shore %.2f, apron %.2f, city %.2f"),*Name,Shore,Works,City));
            if (Name==TEXT("ahead")) Test.TestTrue(TEXT("Neither water nor city in a field"),Shore==0 && Works==0 && City==0);
            if (Name==TEXT("lake")) Test.TestTrue(TEXT("Waves at the shore"),Shore>.1f && Works==0);
            if (Name==TEXT("apron")) Test.TestTrue(TEXT("The apron is at work"),Works>.5f && Shore==0);
            if (Name==TEXT("town")) Test.TestTrue(TEXT("The city murmurs"),City>.4f);
            if (Name==TEXT("crash")) Test.TestTrue(TEXT("A crash pushes the rest back"),Level<.35f);
            if (Name==TEXT("later")) Test.TestTrue(TEXT("Hearing returns"),Level>.95f);
        }
        if (Step<0 || Now>=Next)
        {
            if (++Step>=UE_ARRAY_COUNT(Steps)) { Finish(Device); return true; }
            const auto& S = Steps[Step];
            Me->SetActorLocation(S.At,false,nullptr,ETeleportType::TeleportPhysics);
            PC->SetControlRotation(FRotator::ZeroRotator);
            Next = Now+S.Long; Begun = Now; Listening = false;
        }
        const auto& S = Steps[Step];
        // Held down: the test sound comes and goes by itself, so it takes a while to weigh.
        if (FCString::Strcmp(S.Name,TEXT("crash"))==0) FSoundStage::Strike(1);
        Voice->SetWorldLocation(Me->GetPawnViewLocation()+S.From);
        const double Settle = FMath::Min(.9,S.Long*.4);
        if (!Listening && Now-Begun>=(Step==UE_ARRAY_COUNT(Steps)-1 ? 3 : Settle)) { Listening = true; if (Listener) Listener->Start(); }
        return false;
    }
private:
    void Finish(FAudioDevice* Device)
    {
        Source->Gain.Store(0);
        FApp::SetVolumeMultiplier(1);
        if (!Device) { Test.AddWarning(TEXT("No audio device: only the measurements of the rooms were checked")); return; }
        Device->UnregisterSubmixBufferListener(Listener.ToSharedRef(),Device->GetMainSubmixObject());
        const auto &R = Last[TEXT("right")], &L = Last[TEXT("left")], &A = Last[TEXT("ahead")], &B = Last[TEXT("behind")], &W = Last[TEXT("wall")], &C = Last[TEXT("crash")], &Z = Last[TEXT("later")];
        Test.TestTrue(TEXT("Sound arrives"),A.Loud[0]>.005f && A.Sane);
        if (FSoundStage::TwoEars())
        {
            Test.TestTrue(TEXT("Right is right"),R.Loud[1]>1.5f*R.Loud[0] && R.Lag>=26);
            Test.TestTrue(TEXT("Left is left"),L.Loud[0]>1.5f*L.Loud[1] && L.Lag<=-26);
            Test.TestTrue(TEXT("Ahead is in the middle"),FMath::IsNearlyEqual(A.Loud[0],A.Loud[1],.08f*A.Loud[0]));
            Test.TestTrue(TEXT("Behind is duller"),B.Edge[0]<A.Edge[0]);
        }
        Test.TestTrue(TEXT("Behind a wall is quieter and duller"),W.Loud[0]<.6f*A.Loud[0] && W.Edge[0]<.6f*A.Edge[0]);
        Test.TestTrue(TEXT("Quieter after a crash, then back"),C.Loud[0]<.5f*A.Loud[0] && Z.Loud[0]>.7f*A.Loud[0]);
    }
    FAutomationTestBase& Test;
    TObjectPtr<URideSound> Source;
    TObjectPtr<UAudioComponent> Voice;
    TSharedPtr<FStageListener> Listener;
    TMap<FString,StageTest::FPair> Last;
    int32 Step = -1;
    double Next = 0, Begun = 0;
    bool Listening = false;
};

bool FStageLiveTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FStageSequence(*this));
    return true;
}
#endif
