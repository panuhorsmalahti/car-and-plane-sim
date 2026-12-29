#include "Airliner.h"
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJetStartTest,"Simulation.Flight.StartUp",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// From a dark aircraft to both generators on their buses with the real switches, then what happens when things fail.
class FJetStartSequence final : public IAutomationLatentCommand
{
public:
    explicit FJetStartSequence(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        using E = FJetElectrics;
        auto* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        auto* Jet = PC ? Cast<AAirliner>(PC->GetPawn()) : nullptr;
        if (!Test.TestNotNull(TEXT("Launch Entry?Fly?Cold"),Jet)) return true;
        const double Now = World->GetTimeSeconds();
        if (Now<Next) return false;
        const auto& S = Jet->Readings();
        auto& P = Jet->Power;
        auto True = [this](const TCHAR* What,bool Value) { Test.TestTrue(What,Value); };
        // Repeats a stage until it holds or has taken too long.
        auto Until = [&](const TCHAR* What,bool Value,double Limit)
        {
            if (!Since) Since = Now;
            if (!Value && Now-Since<Limit) return false;
            True(What,Value);
            Since = 0;
            return true;
        };
        const int32 Now_ = Stage++;
        auto Wait = [&] { Stage = Now_; return false; };
        Next = Now+.5;
        switch (Now_)
        {
        case 0:
            True(TEXT("Everything is dark"),!P.Any() && !Jet->Fed(TEXT("scr:PFD_L")) && !Jet->LampOn(TEXT("SOURCE OFF 1")));
            Jet->OperateOverhead(TEXT("BATTERY"));
            Jet->OperateOverhead(TEXT("BATTERY"));
            break;
        case 1:
            True(TEXT("The battery feeds the standby buses"),P.Live[E::BatteryBus] && P.Live[E::StandbyDc] && P.Live[E::StandbyAc] && P.Inverting());
            True(TEXT("The transfer buses are dead"),!P.Ac() && Jet->LampOn(TEXT("TRANSFER BUS 1")) && Jet->LampOn(TEXT("SOURCE OFF 2")));
            True(TEXT("Only the captain has screens"),Jet->Fed(TEXT("scr:PFD_L")) && !Jet->Fed(TEXT("scr:PFD_R")) && !Jet->Fed(TEXT("scr:AUX")));
            Test.AddInfo(FString::Printf(TEXT("On the battery: %.0f A, %.1f V, %.0f minutes"),-P.BatteryAmps,P.BatteryVolts(),E::Capacity/-P.BatteryAmps*60));
            True(TEXT("The battery lasts about half an hour"),P.BatteryAmps<-35 && P.BatteryAmps>-95);
            Jet->OperateOverhead(TEXT("GEN 1"),1);
            True(TEXT("A generator that stands still cannot be selected"),P.Chosen[0]==E::None);
            Jet->OperateOverhead(TEXT("START 2"),-1);
            True(TEXT("No start without air"),Jet->Setting(TEXT("START 2"))==1);
            Jet->OperateOverhead(TEXT("APU START"),1);
            Jet->OperateOverhead(TEXT("APU START"),1);
            break;
        case 2:
            if (Jet->ApuSpool>.05 && Jet->ApuSpool<.4 && !Heavy) { Heavy = true; True(TEXT("Starting the APU loads the battery"),P.BatteryAmps<-300); }
            if (!Until(TEXT("The APU comes to speed"),Jet->ApuReady(),50)) return Wait();
            True(TEXT("Its generator waits to be selected"),Jet->LampOn(TEXT("APU GEN OFF BUS")) && !P.Ac());
            Jet->OperateOverhead(TEXT("APU GEN 1"),1);
            True(TEXT("One switch feeds both buses through the tie"),P.Feed[0]==E::Apu && P.Feed[1]==E::Apu && !Jet->LampOn(TEXT("SOURCE OFF 1")) && Jet->LampOn(TEXT("SOURCE OFF 2")));
            Jet->OperateOverhead(TEXT("APU GEN 2"),1);
            for (const TCHAR* Key : {TEXT("FUEL L AFT"),TEXT("FUEL L FWD"),TEXT("FUEL R FWD"),TEXT("FUEL R AFT"),TEXT("APU BLEED")}) Jet->OperateOverhead(Key);
            Jet->SetSetting(TEXT("IRS L"),2);
            Jet->SetSetting(TEXT("IRS R"),2);
            break;
        case 3:
            True(TEXT("The battery charges"),P.BatteryAmps>0);
            Jet->OperateOverhead(TEXT("START 2"),-1);
            True(TEXT("The packs take the air"),Jet->Setting(TEXT("START 2"))==1);
            Jet->OperateOverhead(TEXT("PACK L"),-1);
            Jet->OperateOverhead(TEXT("PACK R"),-1);
            Jet->OperateOverhead(TEXT("START 2"),-1);
            break;
        case 4:
            True(TEXT("The start valve opens"),Jet->LampOn(TEXT("START VALVE 2")) && !S.running[1]);
            break;
        case 5:
            if (!Until(TEXT("The starter motors the engine"),S.n2[1]>=22,40)) return Wait();
            True(TEXT("Without fuel it stays cold"),S.exhaustC[1]<60 && S.flowKgHour[1]<1);
            Jet->MoveStartLever(1);
            break;
        case 6:
            if (!Until(TEXT("Engine 2 runs"),S.running[1]!=0,60)) return Wait();
            True(TEXT("The start switch lets go"),Jet->Setting(TEXT("START 2"))==1 && !Jet->LampOn(TEXT("START VALVE 2")));
            Jet->OperateOverhead(TEXT("GEN 2"),1);
            True(TEXT("Each bus has its own source"),P.Feed[0]==E::Apu && P.Feed[1]==E::Idg2);
            Jet->OperateOverhead(TEXT("START 1"),-1);
            Next = Now+.2;
            break;
        case 7:
            // Fuel far too early.
            Jet->MoveStartLever(0);
            True(TEXT("Early fuel is noticed"),Jet->Early[0]);
            break;
        case 8:
            if (!Until(TEXT("The engine control stops a hot start"),Jet->FuelCut[0],60)) return Wait();
            True(TEXT("The hot engine does not run"),!S.running[0]);
            Jet->MoveStartLever(0);
            Next = Now+12;
            break;
        case 9:
            if (Jet->Setting(TEXT("START 1"))!=0) Jet->OperateOverhead(TEXT("START 1"),-1);
            if (!Until(TEXT("Motoring cools it"),Jet->StartHeat[0]<1 && S.n2[0]>=22,60)) return Wait();
            Jet->MoveStartLever(0);
            break;
        case 10:
            if (!Until(TEXT("Engine 1 runs"),S.running[0]!=0,60)) return Wait();
            Jet->OperateOverhead(TEXT("GEN 1"),1);
            Jet->OperateOverhead(TEXT("APU BLEED"));
            Jet->OperateOverhead(TEXT("PACK L"),1);
            Jet->OperateOverhead(TEXT("PACK R"),1);
            Jet->OperateOverhead(TEXT("APU START"));
            Jet->SetSetting(TEXT("PROBE A"),1);
            Jet->SetSetting(TEXT("PROBE B"),1);
            True(TEXT("Both generators are on their buses"),Jet->GeneratorOnline(0) && Jet->GeneratorOnline(1) && P.Live[E::Galley]);
            break;
        case 11:
            True(TEXT("The electrical panel is quiet"),!Jet->LampOn(TEXT("SA ELEC")));
            Test.AddInfo(FString::Printf(TEXT("Loads: generators %.0f and %.0f A, rectifiers %.0f, %.0f and %.0f A"),P.Load[E::Idg1],P.Load[E::Idg2],P.RectifierAmps[0],P.RectifierAmps[1],P.RectifierAmps[2]));
            Jet->OperateOverhead(TEXT("DRIVE 1"));
            Jet->OperateOverhead(TEXT("DRIVE 1"));
            True(TEXT("The other generator takes over, without the galleys"),P.Feed[0]==E::Idg2 && Jet->LampOn(TEXT("DRIVE 1")) && !P.Live[E::Galley]);
            Jet->OperateOverhead(TEXT("DRIVE 1"));
            True(TEXT("A disconnected drive stays so"),Jet->DriveGone[0]);
            Jet->OperateOverhead(TEXT("BUS TIE"));
            Jet->OperateOverhead(TEXT("BUS TIE"));
            True(TEXT("With the tie open bus 1 is dead and the inverter works"),!P.Live[E::Transfer1] && P.Inverting() && !Jet->Fed(TEXT("WINDOW L")) && Jet->Fed(TEXT("WINDOW R")));
            Jet->OperateOverhead(TEXT("BUS TIE"));
            True(TEXT("Closed, it is fed again"),P.Live[E::Transfer1] && !P.Inverting());
            Jet->OperateFire(2,0);
            Next = Now+3;
            break;
        case 12:
            True(TEXT("The fire switch stops engine 2 and its generator"),!S.running[1] && P.Feed[1]!=E::Idg2 && !P.Ac());
            Jet->OperateFire(2,-1);
            True(TEXT("A bottle goes with it"),Jet->LampOn(TEXT("BOTTLE L")) && !Jet->LampOn(TEXT("BOTTLE R")));
            Jet->OperateOverhead(TEXT("GRD PWR"),1);
            True(TEXT("Ground power brings both buses back"),P.Feed[0]==E::Ground && P.Feed[1]==E::Ground && P.Live[E::Galley]);
            Jet->OperateOverhead(TEXT("STALL TEST 1"));
            Jet->OperateOverhead(TEXT("LE TEST"));
            True(TEXT("The warning tests answer"),Jet->StickShaker() && Jet->LampOn(TEXT("LE TRANSIT")) && Jet->LampOn(TEXT("LE FULL")));
            break;
        default:
            return true;
        }
        return false;
    }
private:
    FAutomationTestBase& Test;
    double Next = 0, Since = 0;
    int32 Stage = 0;
    bool Heavy = false;
};

bool FJetStartTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FJetStartSequence(*this));
    return true;
}
#endif
