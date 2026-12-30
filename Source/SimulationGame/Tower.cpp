#include "Tower.h"
#include "Airfields.h"
#include "Airliner.h"
#include "Helsinki.h"
#include "HelsinkiTraffic.h"
#include "SimGameMode.h"
#include "Async/Async.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <sapi.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace
{
    // Figures are read out one by one.
    FString Aloud(const FString& Text)
    {
        static const TCHAR* Names[] = {TEXT("zero"),TEXT("one"),TEXT("two"),TEXT("three"),TEXT("four"),TEXT("five"),TEXT("six"),TEXT("seven"),TEXT("eight"),TEXT("niner")};
        FString Out;
        for (const TCHAR C : Text)
            if (FChar::IsDigit(C)) { Out += TEXT(" "); Out += Names[C-TEXT('0')]; Out += TEXT(" "); }
            else if (C!=TEXT('<') && C!=TEXT('&')) Out += C;
        return Out;
    }

#if PLATFORM_WINDOWS
    TArray<int16> Synthesize(const FString& Text,int32 Speaker)
    {
        TArray<int16> Samples;
        const bool Own = SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
        ISpVoice* Voice = nullptr;
        ISpStream* Stream = nullptr;
        IStream* Memory = nullptr;
        ISpObjectTokenCategory* Shelf = nullptr;
        IEnumSpObjectTokens* List = nullptr;
        ISpObjectToken* Token = nullptr;
        ULONG Found = 0;
        if (SUCCEEDED(CoCreateInstance(CLSID_SpVoice,nullptr,CLSCTX_ALL,IID_ISpVoice,(void**)&Voice)) &&
            SUCCEEDED(CoCreateInstance(CLSID_SpObjectTokenCategory,nullptr,CLSCTX_ALL,IID_ISpObjectTokenCategory,(void**)&Shelf)) &&
            SUCCEEDED(Shelf->SetId(SPCAT_VOICES,0)))
            for (const wchar_t* Tongue : {L"Language=409",L"Language=809"})
                if (!Token && SUCCEEDED(Shelf->EnumTokens(Tongue,nullptr,&List)) && List)
                {
                    List->GetCount(&Found);
                    if (Found) List->Item(ULONG(Speaker)%Found,&Token);
                    List->Release();
                    List = nullptr;
                }
        WAVEFORMATEX Format = {WAVE_FORMAT_PCM,1,48000,96000,2,16,0};
        if (Token && SUCCEEDED(CreateStreamOnHGlobal(nullptr,1,&Memory)) &&
            SUCCEEDED(CoCreateInstance(CLSID_SpStream,nullptr,CLSCTX_ALL,IID_ISpStream,(void**)&Stream)) &&
            SUCCEEDED(Stream->SetBaseStream(Memory,SPDFID_WaveFormatEx,&Format)))
        {
            Voice->SetVoice(Token);
            Voice->SetOutput(Stream,0);
            Voice->SetRate(2+Speaker%2);
            const FString Line = FString::Printf(TEXT("<pitch absmiddle=\"%d\">%s</pitch>"),Speaker*3%7-3,*Aloud(Text));
            Voice->Speak(*Line,SPF_IS_XML,nullptr);
            STATSTG Size = {};
            HGLOBAL Block = nullptr;
            if (SUCCEEDED(Memory->Stat(&Size,STATFLAG_NONAME)) && SUCCEEDED(GetHGlobalFromStream(Memory,&Block)))
                if (const void* Bytes = GlobalLock(Block))
                {
                    Samples.Append(static_cast<const int16*>(Bytes),int32(Size.cbSize.QuadPart/2));
                    GlobalUnlock(Block);
                }
        }
        if (Stream) Stream->Release();
        if (Memory) Memory->Release();
        if (Token) Token->Release();
        if (Shelf) Shelf->Release();
        if (Voice) Voice->Release();
        if (Own) CoUninitialize();
        return Samples;
    }
#else
    TArray<int16> Synthesize(const FString&,int32) { return {}; }
#endif
}

void URadioVoice::Speak(const FString& Text,int32 Speaker)
{
    ++Busy;
    TWeakObjectPtr<URadioVoice> Self = this;
    Async(EAsyncExecution::Thread,[Self,Text,Speaker]
    {
        TArray<int16> Samples = Synthesize(Text,Speaker);
        AsyncTask(ENamedThreads::GameThread,[Self,Samples=MoveTemp(Samples)]
        {
            auto* Voice = Self.Get();
            if (!Voice) return;
            FScopeLock Hold(&Voice->Lock);
            // The squelch opens before the words and closes after them.
            if (Samples.Num())
            {
                Voice->Line.AddZeroed(4800);
                for (int16 S : Samples) Voice->Line.Add(S/32768.f);
                Voice->Line.AddZeroed(4800);
            }
            --Voice->Busy;
        });
    });
}

void URadioVoice::Hush()
{
    FScopeLock Hold(&Lock);
    Line.Reset();
    At = 0;
}

void URadioVoice::Fill(float* Out,int32 Count)
{
    const float Loud = Gain.Load()*UCockpitSound::Volume.Load();
    FScopeLock Hold(&Lock);
    for (int32 I=0; I<Count; ++I)
    {
        if (At>=Line.Num())
        {
            if (At) { Line.Reset(); At = 0; }
            Low = High = 0;
            Out[I] = 0;
            continue;
        }
        // 350 to 2,800 Hz, driven into its limiter.
        const float In = Line[At++];
        High = .955f*(High+In-Last);
        Last = In;
        Low += .31f*(High-Low);
        Dice = Dice*1664525u+1013904223u;
        const float Hiss = float(int32(Dice))*(1.f/2147483648.f);
        Out[I] = (FMath::Tanh(Low*5.5f)*.30f+Hiss*.012f)*Loud;
    }
}

FString FTower::Winds(const UWorld* World)
{
    const auto* Game = World ? World->GetAuthGameMode<ASimGameMode>() : nullptr;
    if (!Game) return FString();
    const FVector Wind = Game->Weather.Wind(10);
    const double Knots = Wind.Size2D()*1.944;
    if (Knots<1.5) return TEXT("wind calm");
    const int32 From = (FMath::RoundToInt32(FMath::RadiansToDegrees(FMath::Atan2(-Wind.Y,-Wind.X))/10)*10+360)%360;
    return FString::Printf(TEXT("wind %03d degrees %.0f knots"),From ? From : 360,Knots);
}

void FTower::Say(int32 Frequency,const FString& Text,int32 Speaker)
{
    FCall& Call = Log.AddDefaulted_GetRef();
    Call.Frequency = Frequency;
    Call.Text = Text;
    Call.Speaker = Speaker;
    Call.From = FMath::Max(Clock+.4,Free);
    Call.Until = Call.From+1.6+Text.Len()*.072;
    Free = Call.Until+.5;
    if (Log.Num()>60) { Log.RemoveAt(0,20); Spoken = FMath::Max(0,Spoken-20); }
}

FString FTower::Heard(int32 Frequency) const
{
    for (int32 I=Log.Num()-1; I>=0; --I)
        if (Log[I].Frequency==Frequency && Clock>=Log[I].From && Clock<Log[I].Until+2.5) return Log[I].Text;
    return FString();
}

void FTower::Request(const AAirliner& Jet,AHelsinkiTraffic& Traffic)
{
    const FlightState& S = Jet.Readings();
    const FRunwayEnd& Field = EndAt(S.north,S.east);
    const bool Home = &Field==&RunwayEnds[0];
    const int32 Tower_ = Field.Tower, Ground_ = Field.Taxi;
    // Along the runway as the aircraft's own frame counts it, and to its right.
    const double X = Field.Along(S.north,S.east)-200, Y = Field.Across(S.north,S.east);
    const TCHAR* Me = TEXT("United 204");
    const UWorld* World = Jet.GetWorld();
    if (Clock<Free) return;             // the frequency is in use
    if (!S.onGround)
    {
        if (Stage==EStage::Landing) { Say(Tower_,FString::Printf(TEXT("%s, going around"),Me),7); Say(Tower_,FString::Printf(TEXT("%s, roger, climb straight ahead 2000 feet"),Me),0); Stage = EStage::Flying; return; }
        const int32 Ahead = Home ? Traffic.Arrivals(Jet.GetActorLocation()) : 0;
        Say(Tower_,FString::Printf(TEXT("%s Tower, %s, %.0f feet, request landing"),Field.Town,Me,FMath::RoundToDouble((S.height-3.3)/.3048/100)*100),7);
        Say(Tower_,Ahead ? FString::Printf(TEXT("%s, number %d, traffic ahead is a Boeing 737, continue approach %s"),Me,Ahead+1,Field.Spoken) :
            FString::Printf(TEXT("%s, continue approach %s, number 1"),Me,Field.Spoken),0);
        Stage = EStage::Inbound;
        return;
    }
    const bool OnRunway = FMath::Abs(Y)<33 && X>-250 && X<Field.Long-150;
    if (Stage==EStage::Vacate || Stage==EStage::Landing)
    {
        Say(Ground_,FString::Printf(TEXT("%s Ground, %s, runway vacated"),Field.Town,Me),7);
        Say(Ground_,FString::Printf(TEXT("%s, taxi to %s"),Me,Home ? TEXT("Hangar 1") : TEXT("stand Bravo 1")),1);
        Stage = EStage::Silent;
        return;
    }
    if (!OnRunway && FMath::Abs(Y)>75 && Stage!=EStage::Taxi)
    {
        Say(Ground_,FString::Printf(TEXT("%s Ground, %s, request taxi"),Field.Town,Me),7);
        Say(Ground_,FString::Printf(TEXT("%s, taxi to holding point %s"),Me,Field.Spoken),1);
        Stage = EStage::Taxi;
        return;
    }
    Say(Tower_,FString::Printf(TEXT("%s Tower, %s, ready for departure"),Field.Town,Me),7);
    if (!Home || Traffic.Free(&Jet,5200))
    {
        Say(Tower_,FString::Printf(TEXT("%s, %s, %s, cleared for take-off"),Me,*Winds(World),Field.Spoken),0);
        Stage = EStage::TakeOff;
    }
    else
    {
        Say(Tower_,OnRunway ? FString::Printf(TEXT("%s, hold position, traffic"),Me) : FString::Printf(TEXT("%s, hold short of %s, traffic on final"),Me,Field.Spoken),0);
        Stage = EStage::Wait;
    }
}

void FTower::Update(AHelsinkiTraffic& Traffic,double Dt)
{
    Clock += Dt;
    UWorld* World = Traffic.GetWorld();
    const AAirliner* Jet = nullptr;
    for (TActorIterator<AAirliner> It(World); It; ++It) if (It->IsPlayerControlled()) Jet = *It;
    if (Jet)
    {
        const FlightState& S = Jet->Readings();
        const FRunwayEnd& Field = EndAt(S.north,S.east);
        const bool Home = &Field==&RunwayEnds[0];
        const int32 Tower_ = Field.Tower;
        const double X = Field.Along(S.north,S.east)-200, Y = Field.Across(S.north,S.east);
        const double Facing = FMath::Cos(FMath::DegreesToRadians(S.heading-Field.Track));
        const auto Clear = [&](double Ahead,double Behind=0) { return !Home || (Behind ? Traffic.Free(Jet,Ahead,Behind) : Traffic.Free(Jet,Ahead)); };
        const bool OnRunway = S.onGround && FMath::Abs(Y)<33 && X>-250 && X<Field.Long-150;
        const FString Me = TEXT("United 204");
        // The demonstration flight makes its own calls.
        const int32 Leg = Jet->GuidedLeg();
        if (Leg>=0 && Leg<=Circuit::Roll && Stage!=EStage::TakeOff)
        {
            Say(Tower_,FString::Printf(TEXT("%s, %s, %s, cleared for take-off"),*Me,*Winds(World),Field.Spoken),0);
            Stage = EStage::TakeOff;
        }
        if (Leg==Circuit::Downwind && Stage==EStage::Flying) Request(*Jet,Traffic);
        if (Leg==Circuit::TaxiHome && Stage==EStage::Vacate) Request(*Jet,Traffic);
        // Whoever comes in without a word is given a clearance all the same.
        if (!S.onGround && S.aboveGround>60 && (Stage==EStage::Silent || Stage==EStage::Flying) && X<-1500 && X>-9500 && FMath::Abs(Y)<450 && S.climbFpm<0 &&
            Facing>.8) Stage = EStage::Inbound;
        // A clearance nobody uses is taken back.
        Idle = Stage==EStage::TakeOff && S.onGround && S.groundKnots<3 ? Idle+Dt : 0;
        if (Idle>100)
        {
            Idle = 0;
            Stage = EStage::Silent;
            Say(Tower_,Me+TEXT(", cancel take-off clearance, call when ready"),0);
        }
        if (Stage==EStage::Wait && Clear(5200))
        {
            Say(Tower_,FString::Printf(TEXT("%s, %s, %s, cleared for take-off"),*Me,*Winds(World),Field.Spoken),0);
            Stage = EStage::TakeOff;
        }
        if (Stage==EStage::TakeOff && !S.onGround && S.aboveGround>150) { Stage = EStage::Flying; Say(Tower_,Me+(Jet->Routed() ? TEXT(", airborne, climb on course, good flight") : TEXT(", airborne, right turn not below 2000 feet, report final")),0); }
        // Cleared once the runway is theirs; sent round if it is not by the last kilometre and a half.
        const bool Final = !S.onGround && FMath::Abs(Y)<450 && X<250 && X>-9500 && Facing>.8;
        if (Stage==EStage::Inbound && Final)
        {
            if (Clear(0,-X)) { Stage = EStage::Landing; Say(Tower_,FString::Printf(TEXT("%s, %s, %s, cleared to land"),*Me,*Winds(World),Field.Spoken),0); }
            else if (X>-1500 && Clock-Warned>30) { Warned = Clock; Stage = EStage::Flying; Say(Tower_,Me+TEXT(", go around, runway occupied, climb straight ahead 2000 feet"),0); }
        }
        if (Stage==EStage::Landing && S.onGround && !OnRunway) Stage = EStage::Vacate;
        // On the runway without leave while somebody else is about to use it.
        const bool Uninvited = OnRunway && !Promised() && Stage!=EStage::Vacate && !Clear(4000);
        if (Uninvited && !Trespass && Clock-Warned>25)
        {
            Warned = Clock;
            ++Incursions;
            Say(Tower_,Me+TEXT(", you are on runway 36 without clearance, vacate immediately, traffic on final"),0);
        }
        Trespass = Uninvited;
        FString Traffic_;
        if (!S.onGround && S.aboveGround>120 && Clock-Alerted>70 && Traffic.Conflict(*Jet,Traffic_))
        {
            Alerted = Clock;
            Say(Tower_,Me+TEXT(", ")+Traffic_,0);
        }
    }
    else if (Stage!=EStage::Silent) Stage = EStage::Silent;

    const bool Audible = Jet && World->GetAudioDeviceRaw() && Jet->Inside();
    if (Audible && !Voice)
    {
        Voice = NewObject<URadioVoice>(&Traffic);
        USynthSound::Spread(Voice,&Traffic,0);
    }
    for (; Spoken<Log.Num() && Clock>=Log[Spoken].From; ++Spoken)
        if (Audible && Jet->Hears(Log[Spoken].Frequency)) Voice->Speak(Log[Spoken].Text,Log[Spoken].Speaker);
    if (Voice)
    {
        Voice->Gain.Store(Audible ? 1.f : 0.f);
        if (!Audible) Voice->Hush();
    }
}
