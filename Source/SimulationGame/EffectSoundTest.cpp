#if WITH_DEV_AUTOMATION_TESTS
#include "CrashSynth.h"
#include "DeckSynth.h"
#include "OutdoorSynth.h"
#include "PasserSynth.h"
#include "RideSynth.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEffectSoundTest,"Simulation.Sound.Effects",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

namespace
{
struct FHeard { float Loud = 0, Peak = 0, Edge = 0; bool Sane = true; };

// Loudness of the last part of a run, and how much of it is high: Edge is the level of the slope against the level.
template<typename SynthType,typename SetType> FHeard Listen(float Seconds,float Last,SetType Set,int32 Channels=1)
{
    auto Model = MakeUnique<SynthType>();
    typename SynthType::FInput In;
    float Block[960], Before = 0;
    double Sum = 0, Slope = 0;
    FHeard Heard;
    const int32 Blocks = FMath::RoundToInt(Seconds*100), From = FMath::RoundToInt((Seconds-Last)*100);
    int64 Count = 0;
    for (int32 B=0; B<Blocks; ++B)
    {
        Set(In,B);
        Model->Render(In,Block,480);
        for (int32 I=0; I<480*Channels; I+=Channels)
        {
            Heard.Sane &= FMath::IsFinite(Block[I]) && FMath::Abs(Block[I])<=1;
            if (B>=From) { Sum += FMath::Square(Block[I]); Slope += FMath::Square(Block[I]-Before); Heard.Peak = FMath::Max(Heard.Peak,FMath::Abs(Block[I])); ++Count; }
            Before = Block[I];
        }
    }
    Heard.Loud = float(FMath::Sqrt(Sum/Count));
    Heard.Edge = float(FMath::Sqrt(Slope/FMath::Max(Sum,1e-12)));
    return Heard;
}
}

bool FEffectSoundTest::RunTest(const FString&)
{
    auto Check = [this](const TCHAR* Name,const FHeard& H) { TestTrue(FString::Printf(TEXT("%s stays within range"),Name),H.Sane); return H; };
    // On the road
    using R = FRideSynth;
    auto Drive = [&](float Speed,float Cabin,float Wet,float Rain,float Grass)
    { return Check(TEXT("Ride"),Listen<R>(2,1,[=](R::FInput& I,int32) { I.Speed = I.Air = Speed; I.Cabin = Cabin; I.Wet = Wet; I.Rain = Rain; I.Grass = Grass; })); };
    const FHeard Slow = Drive(14,1,0,0,0), Fast = Drive(50,1,0,0,0), Out = Drive(28,0,0,0,0), OutWet = Drive(28,0,1,0,0);
    TestTrue(TEXT("Speed is loud"),Fast.Loud>5*Slow.Loud);
    TestTrue(TEXT("A parked car in dry weather is silent"),Drive(0,1,0,0,0).Loud<1e-4f);
    TestTrue(TEXT("The cabin keeps the high notes out"),Drive(28,1,0,0,0).Edge<.5f*Out.Edge);
    TestTrue(TEXT("Wet asphalt hisses"),OutWet.Loud>Out.Loud && OutWet.Edge>1.3f*Out.Edge);
    TestTrue(TEXT("Rain drums on a parked car"),Drive(0,1,0,1,0).Loud>.005f);
    TestTrue(TEXT("No tread noise on grass"),Drive(10,0,0,0,1).Loud<.4f*Drive(10,0,0,0,0).Loud);
    auto Once = [&](auto Act) { return Check(TEXT("Handle"),Listen<R>(.6f,.5f,[=](R::FInput& I,int32 B) { I.Cabin = 1; if (B==12) Act(I); })); };
    const float Tick = Once([](R::FInput& I) { ++I.Ticks; }).Peak, Tock = Once([](R::FInput& I) { ++I.Tocks; }).Peak;
    TestTrue(TEXT("The flasher ticks louder than it tocks"),Tick>Tock && Tock>.01f);
    TestTrue(TEXT("The lever, brake and door are heard"),Once([](R::FInput& I) { ++I.Shifts; }).Peak>.05f
        && Once([](R::FInput& I) { ++I.Tugs; }).Peak>.05f && Once([](R::FInput& I) { ++I.Slams; }).Peak>.3f);
    TestTrue(TEXT("Counts already reached are not heard"),Listen<R>(.5f,.5f,[](R::FInput& I,int32) { I.Cabin = 1; I.Slams = 5; }).Peak<1e-4f);
    // Traffic
    using P = FPasserSynth;
    const FHeard Stood = Check(TEXT("Passer"),Listen<P>(2,1,[](P::FInput& I,int32) { I.Gain = 1; I.Distance = 5; }));
    const FHeard Moves = Check(TEXT("Passer"),Listen<P>(2,1,[](P::FInput& I,int32) { I.Gain = 1; I.Distance = 5; I.Speed = 20; }));
    TestTrue(TEXT("A waiting car idles, a moving one is heard over its tyres"),Stood.Loud>.005f && Moves.Loud>2*Stood.Loud && Moves.Edge>2*Stood.Edge);
    // Crashes
    using C = FCrashSynth;
    auto Hit = [&](float Force) { return Check(TEXT("Crash"),Listen<C>(.5f,.5f,[=](C::FInput& I,int32 B) { I.Hit = B==2 ? Force : 0.f; })); };
    TestTrue(TEXT("Harder is louder"),Hit(1.2f).Loud>2*Hit(.15f).Loud);
    TestTrue(TEXT("A crash is soon over"),Listen<C>(4,1,[](C::FInput& I,int32 B) { I.Hit = B==2 ? 1.3f : 0.f; I.Glass = I.Hit; }).Peak<.01f);
    TestTrue(TEXT("Scraping lasts while it scrapes"),Check(TEXT("Scrape"),Listen<C>(2,1,[](C::FInput& I,int32) { I.Scrape = .6f; })).Loud>.01f);
    // Flight deck
    using D = FDeckSynth;
    TestTrue(TEXT("A dead flight deck is silent"),Listen<D>(1,1,[](D::FInput&,int32) {}).Peak<1e-4f);
    TestTrue(TEXT("The fans run on power"),Check(TEXT("Fans"),Listen<D>(8,1,[](D::FInput& I,int32) { I.Power = true; })).Loud>.002f);
    TestTrue(TEXT("Bell and horn carry"),Check(TEXT("Bell"),Listen<D>(1,.5f,[](D::FInput& I,int32) { I.Bell = true; })).Loud>.02f
        && Check(TEXT("Horn"),Listen<D>(1,.5f,[](D::FInput& I,int32) { I.Horn = true; })).Loud>.04f
        && Check(TEXT("Shaker"),Listen<D>(1,.5f,[](D::FInput& I,int32) { I.Shaker = true; })).Loud>.03f);
    TestTrue(TEXT("A switch clicks"),Check(TEXT("Switch"),Listen<D>(.4f,.35f,[](D::FInput& I,int32 B) { I.Clicks = B>10; })).Peak>.03f);
    // Outdoors, in stereo
    using O = FOutdoorSynth;
    const FHeard Wet = Check(TEXT("Rain"),Listen<O>(4,1,[](O::FInput& I,int32) { I.Rain = 1; },2));
    const FHeard Under = Check(TEXT("Roof"),Listen<O>(4,1,[](O::FInput& I,int32) { I.Rain = 1; I.Roof = 1; },2));
    TestTrue(TEXT("Rain hisses outside and drums on a roof"),Wet.Loud>.01f && Under.Edge<.6f*Wet.Edge);
    TestTrue(TEXT("Steps are heard, but not behind glass"),
        Listen<O>(.5f,.4f,[](O::FInput& I,int32 B) { I.Steps = B>15; },2).Peak>.02f
        && Listen<O>(.5f,.4f,[](O::FInput& I,int32 B) { I.Shut = 1; I.Steps = B>15; },2).Peak<.006f);
    return true;
}
#endif
