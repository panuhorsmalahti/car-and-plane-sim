#if WITH_DEV_AUTOMATION_TESTS
#include "Airliner.h"
#include "CduLayout.h"
#include "OverheadLayout.h"
#include "McpLayout.h"
#include "Walker.h"
#include "Components/SceneComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"
#include "Camera/CameraComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FB738Test, "Simulation.Flight.B738",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

class FB738Sequence final : public IAutomationLatentCommand
{
public:
    explicit FB738Sequence(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        UWorld* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        if (!PC) return false;
        double Now = World->GetTimeSeconds();
        if (Now<Next) return false;
        auto Key = [PC](FKey Button,bool Pressed)
        {
            PC->InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),
                Button,Pressed ? IE_Pressed : IE_Released,Pressed ? 1.f : 0.f,false,FPlatformTime::Cycles64()));
        };
        auto Mouse = [PC](FKey Axis,float Delta)
        {
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(Axis,IE_Axis,Delta,1));
        };
        Next = Now+0.5;
        if (Stage==2 || Stage==3)
        {
            auto* Walker = Cast<AWalker>(PC->GetPawn());
            if (!Test.TestNotNull(TEXT("Walk beside forward door"),Walker)) return true;
            Test.TestTrue(TEXT("Reboard same plane"),Walker->NearbyJet()==Original.Get());
            Key(EKeys::Tab,Stage==3);
            ++Stage;
            return false;
        }
        auto* Jet = Cast<AAirliner>(PC->GetPawn());
        if (!Test.TestNotNull(TEXT("Launch Entry?Fly"),Jet)) return true;
        const FlightState& State = Jet->Readings();
        Test.AddInfo(FString::Printf(TEXT("Flight stage %d, %.1f kt, %.1f m, %.1f bank, gear %.2f"),
            Stage,State.knots,State.height,State.bank,State.gear));
        if (Stage==4 && !CapturedDeck)
        {
            CapturedDeck = true;
            Test.TestTrue(TEXT("Captain view defaults to instruments only"),Jet->CleanCockpit());
            if (FApp::CanEverRender())
            {
                Test.TestEqual(TEXT("Live display targets including both navigation displays"),Jet->Displays.Num(),12);
                FScreenshotRequest::RequestScreenshot(TEXT("FlightDeck.png"),false,false);
            }
            return false;
        }
        if (Stage==4 && FApp::CanEverRender() && PedestalStage<13)
        {
            if (PedestalStage++==0) Jet->ApplyLookInput(145.f,-135.f);
            else if (PedestalStage==2) FScreenshotRequest::RequestScreenshot(TEXT("FlightDeckPedestal.png"),false,false);
            else if (PedestalStage==3) Jet->ApplyLookInput(390.f,-40.f);
            else if (PedestalStage==4) FScreenshotRequest::RequestScreenshot(TEXT("FlightDeckAft.png"),false,false);
            // Put the head back where the cursor checks expect it.
            else if (PedestalStage==6) Jet->ApplyLookInput(-390.f,40.f);
            // The viewpoint of the reference photographs: between the seats, looking forward.
            else if (PedestalStage==7)
            {
                SeatEye = Jet->Camera->GetRelativeLocation();
                Jet->Posed = true;
                Jet->Camera->SetRelativeLocation({1352,0,158});
                Jet->RecenterLook();
                Jet->ApplyLookInput(0.f,-40.f);
            }
            else if (PedestalStage==8) FScreenshotRequest::RequestScreenshot(TEXT("FlightDeckCentre.png"),false,false);
            else if (PedestalStage==9)
            {
                // Close on the captain's primary flight and navigation displays.
                Jet->Camera->SetRelativeLocation({1430,-51,122});
                Jet->RecenterLook();
                Jet->ApplyLookInput(0.f,-36.f);
                Jet->Camera->SetFieldOfView(56);
            }
            else if (PedestalStage==10) FScreenshotRequest::RequestScreenshot(TEXT("FlightDisplays.png"),false,false);
            else if (PedestalStage==11)
            {
                // Look up at the roof lining.
                Jet->Camera->SetRelativeLocation({1345,0,150});
                Jet->RecenterLook();
                Jet->ApplyLookInput(0.f,230.f);
                Jet->Camera->SetFieldOfView(104);
            }
            else if (PedestalStage==12) FScreenshotRequest::RequestScreenshot(TEXT("FlightRoof.png"),false,false);
            else if (PedestalStage==13)
            {
                Jet->Camera->SetFieldOfView(56);
                Jet->Posed = false;
                Jet->Camera->SetRelativeLocation(SeatEye);
                Jet->RecenterLook();
                Jet->ApplyLookInput(145.f,-135.f);
            }
            return false;
        }
        if (Stage==4 && FApp::CanEverRender() && CursorStage<9)
        {
            switch (CursorStage++)
            {
            case 0:
                Key(EKeys::RightMouseButton,true);
                break;
            case 1:
                Key(EKeys::RightMouseButton,false);
                Test.TestTrue(TEXT("Cockpit cursor active"),Jet->UsingCursor());
                InitialCursor = Jet->Cursor;
                Mouse(EKeys::MouseX,30.f);
                Mouse(EKeys::MouseY,20.f);
                break;
            case 2:
                Test.TestTrue(TEXT("Mouse up moves cursor up"),Jet->Cursor.X>InitialCursor.X && Jet->Cursor.Y<InitialCursor.Y);
                Test.TestTrue(TEXT("Cursor freezes head"),FMath::IsNearlyEqual(Jet->GetLookYaw(),36.25f) &&
                    FMath::IsNearlyEqual(Jet->GetLookPitch(),-33.75f));
                Test.TestTrue(TEXT("Project speed brake"),PC->ProjectWorldLocationToScreen(
                    Jet->GetActorTransform().TransformPosition(Jet->SpoilerHandle->GetRelativeTransform().TransformPosition({-2,0,12})),Jet->Cursor,true));
                Key(EKeys::LeftMouseButton,true);
                break;
            case 3:
                Test.TestTrue(TEXT("Click extends speed brake"),Jet->SpoilerLatched && Jet->Controls.spoilers>0);
                Key(EKeys::LeftMouseButton,false);
                FScreenshotRequest::RequestScreenshot(TEXT("DeckCursor.png"),false,false);
                break;
            case 4:
                PC->ProjectWorldLocationToScreen(Jet->GetActorTransform().TransformPosition(
                    Jet->SpoilerHandle->GetRelativeTransform().TransformPosition({-2,0,12})),Jet->Cursor,true);
                Key(EKeys::LeftMouseButton,true);
                Key(EKeys::LeftMouseButton,false);
                break;
            case 5:
                Test.TestTrue(TEXT("Project CDU"),PC->ProjectWorldLocationToScreen(
                    Jet->GetActorTransform().TransformPosition(Jet->CduPoint(0,0,8.75)),Jet->Cursor,true));
                Key(EKeys::LeftMouseButton,true);
                Key(EKeys::LeftMouseButton,false);
                break;
            case 6:
                Test.TestEqual(TEXT("Captain CDU focus"),Jet->FocusedCdu,0);
                for (const auto& Btn : CduKeys)
                {
                    if (FString(Btn.Name)!=TEXT("LEGS")) continue;
                    PC->ProjectWorldLocationToScreen(Jet->GetActorTransform().TransformPosition(
                        Jet->CduPoint(0,Btn.Y,Btn.Z)),Jet->Cursor,true);
                    Key(EKeys::LeftMouseButton,true);
                    Key(EKeys::LeftMouseButton,false);
                }
                break;
            case 7:
                Test.TestEqual(TEXT("Click opens captain LEGS page"),Jet->Computer.Cdu[0].Page,FString(TEXT("LEGS")));
                Test.TestEqual(TEXT("Independent first officer page"),Jet->Computer.Cdu[1].Page,FString(TEXT("INIT REF")));
                FScreenshotRequest::RequestScreenshot(TEXT("FlightCdu.png"),false,false);
                break;
            case 8:
                Key(EKeys::RightMouseButton,true);
                Key(EKeys::RightMouseButton,false);
                break;
            }
            return false;
        }
        if (Stage==4 && FApp::CanEverRender() && OverheadStage<7)
        {
            switch (OverheadStage++)
            {
            case 0:
                Jet->RecenterLook();
                Jet->ApplyLookInput(115.f,230.f);
                break;
            case 1:
                FScreenshotRequest::RequestScreenshot(TEXT("FlightOverhead.png"),false,false);
                Key(EKeys::RightMouseButton,true);
                Key(EKeys::RightMouseButton,false);
                break;
            case 2:
            case 3:
                if (OverheadStage==4) Test.TestTrue(TEXT("Dome light switches on"),Jet->SwitchOn(TEXT("DOME LT")));
                for (const auto& Control : OverheadControls)
                {
                    if (FString(Control.Name)!=TEXT("DOME LT")) continue;
                    PC->ProjectWorldLocationToScreen(Jet->GetActorTransform().TransformPosition(Control.Position),Jet->Cursor,true);
                    Key(EKeys::LeftMouseButton,true);
                    Key(EKeys::LeftMouseButton,false);
                }
                break;
            case 4:
                Test.TestFalse(TEXT("Dome light switches off"),Jet->SwitchOn(TEXT("DOME LT")));
                Key(EKeys::RightMouseButton,true);
                Key(EKeys::RightMouseButton,false);
                Jet->RecenterLook();
                break;
            case 5:
                Key(EKeys::RightMouseButton,true);
                Key(EKeys::RightMouseButton,false);
                break;
            case 6:
                for (const auto& Control : McpControls)
                {
                    if (FString(Control.Name)!=TEXT("HDG")) continue;
                    PC->ProjectWorldLocationToScreen(Jet->GetActorTransform().TransformPosition(Control.Position),Jet->Cursor,true);
                    Key(EKeys::MouseScrollUp,true);
                    Key(EKeys::MouseScrollUp,false);
                }
                break;
            }
            return false;
        }
        switch (Stage++)
        {
        case 0:
            Original = Jet;
            Test.TestTrue(TEXT("Parked with running engines"),State.onGround && State.n1Left>10 && State.n1Right>10);
            Key(EKeys::C,true);
            break;
        case 1:
            Key(EKeys::C,false);
            Key(EKeys::Tab,true);
            break;
        case 4:
            if (FApp::CanEverRender())
            {
                Test.TestEqual(TEXT("Mouse wheel changes selected heading"),Jet->Guidance.Heading,1);
                Test.TestEqual(TEXT("All overhead switches mounted"),Jet->OverheadHandles.Num(),int32(UE_ARRAY_COUNT(OverheadControls)));
                Key(EKeys::RightMouseButton,true);
                Key(EKeys::RightMouseButton,false);
                Jet->Guidance.Heading = 0;
            }
            if (Jet->Inside())
            {
                const float Wide = Jet->Camera->FieldOfView;
                Jet->ZoomView(3);
                Test.TestTrue(TEXT("Wheel zoom narrows the flight deck view"),Jet->Camera->FieldOfView<Wide*.7f);
                Jet->RecenterLook();
                Test.TestEqual(TEXT("Recentre resets the zoom"),Jet->GetZoom(),1.f);
            }
            Test.TestTrue(TEXT("Speed brake released"),!Jet->SpoilerLatched);
            {
                // Every overhead control must report a state and survive being operated.
                const auto Saved = Jet->Settings;
                const bool SavedBattery = Jet->Battery, SavedLights = Jet->PanelLights;
                for (const auto& Control : OverheadControls)
                {
                    const FName Id(Control.Name);
                    const FString Before = Jet->OverheadState(Id)+FString::Printf(TEXT(" %f"),Jet->OutflowValve);
                    Jet->OperateOverhead(Id);
                    Jet->OperateOverhead(Id);
                    Jet->OperateOverhead(Id,-1);
                    Test.TestTrue(FString::Printf(TEXT("%s reports a state"),Control.Name),!Before.IsEmpty());
                }
                Jet->Settings = Saved;
                Jet->Battery = SavedBattery;
                Jet->PanelLights = SavedLights;
                Jet->OpenGuards.Reset();
                Jet->ApuStarted = false;
                Test.TestTrue(TEXT("Guard blocks the first click"),
                    (Jet->OperateOverhead(TEXT("BATTERY")),Jet->Battery==SavedBattery));
                Jet->OperateOverhead(TEXT("BATTERY"));
                Test.TestTrue(TEXT("Second click throws the guarded switch"),Jet->Battery!=SavedBattery);
                Jet->OperateOverhead(TEXT("BATTERY"));
                Jet->ResetPower();
                Jet->OperateOverhead(TEXT("GEN 1"),-1);
                Test.TestTrue(TEXT("Generator off lights its lamp"),Jet->LampOn(TEXT("GEN 1 OFF BUS")));
                Jet->OperateOverhead(TEXT("GEN 1"),1);
                Test.TestFalse(TEXT("Generator on clears its lamp"),Jet->LampOn(TEXT("GEN 1 OFF BUS")));
                // Every breaker cuts what it names, and pushing it in again restores it.
                for (const auto& Breaker : DeckBreakers)
                {
                    Jet->OperateOverhead(Breaker.Name);
                    bool Dead = Breaker.Feeds[0]!=nullptr;
                    for (const TCHAR* Load : Breaker.Feeds) if (Load) Dead &= !Jet->Fed(Load) && !Jet->SwitchOn(Load);
                    Test.TestTrue(FString::Printf(TEXT("%s cuts its circuit"),Breaker.Name),Dead);
                    Jet->OperateOverhead(Breaker.Name);
                    Test.TestTrue(FString::Printf(TEXT("%s restores its circuit"),Breaker.Name),Jet->Fed(Breaker.Feeds[0]));
                    // A generator that lost its breaker has to be put back on its bus.
                    Jet->ResetPower();
                }
                Jet->OperateOverhead(TEXT("CB TANK 1 AFT"));
                Test.TestTrue(TEXT("A pump without power lights low pressure"),Jet->LampOn(TEXT("FUEL L AFT LOW")));
                Jet->OperateOverhead(TEXT("CB TANK 1 AFT"));
                Jet->OperateOverhead(TEXT("CB COM 1"));
                Test.TestTrue(TEXT("A radio without power is dark and silent"),Jet->WindowText(TEXT("COM1 ACT")).IsEmpty() && Jet->RadioMessage(0).IsEmpty());
                Jet->OperateOverhead(TEXT("CB COM 1"));
                {
                    // At altitude without pressure the mask is what keeps the pilot awake.
                    const double Cabin = Jet->CabinAltitude, Bottle = Jet->OxygenPsi;
                    Jet->CabinAltitude = 35000;
                    Jet->UpdateOxygen(30);
                    Test.TestTrue(TEXT("Thin air dulls the pilot"),Jet->Hypoxia>.5 && Jet->Hypoxia<1);
                    Jet->OperateOverhead(TEXT("OXY MASK L"));
                    Jet->UpdateOxygen(20);
                    Test.TestTrue(TEXT("Oxygen restores the pilot and leaves the bottle"),Jet->Hypoxia<.01 && Jet->OxygenPsi<Bottle);
                    Jet->OperateOverhead(TEXT("OXY MASK L"));
                    Jet->CabinAltitude = Cabin;
                    Jet->OxygenPsi = Bottle;
                    Jet->Hypoxia = 0;
                    Jet->OperateOverhead(TEXT("OXY TEST R"));
                    Test.TestTrue(TEXT("Oxygen test shows flow on that side only"),Jet->LampOn(TEXT("OXY FLOWS R")) && !Jet->LampOn(TEXT("OXY FLOWS L")));
                    Jet->OxygenTest = 0;
                }
                Jet->SetSetting(TEXT("PACK L"),0);
                Jet->SetSetting(TEXT("PACK R"),0);
                Test.TestTrue(TEXT("Packs off opens isolation and lights pack lamps"),
                    Jet->IsolationOpen() && Jet->LampOn(TEXT("PACK L OFF")));
                Jet->SetSetting(TEXT("PACK L"),1);
                Jet->SetSetting(TEXT("PACK R"),1);
                Test.TestTrue(TEXT("Running engines pressurise both ducts"),
                    Jet->DuctPressure(0) && Jet->DuctPressure(1) && Jet->GaugeValue(TEXT("DUCT PRESS"))>20);
                Jet->Acknowledged.Reset();
                Jet->SetSetting(TEXT("YAW DAMPER"),0);
                Test.TestTrue(TEXT("A caution lights master caution and its system light"),
                    Jet->LampOn(TEXT("CAUTION L")) && Jet->LampOn(TEXT("SA FLT CONT")));
                Jet->OperateOverhead(TEXT("MASTER CAUT L"));
                Test.TestFalse(TEXT("Master caution resets"),Jet->LampOn(TEXT("CAUTION L")));
                Jet->OperateOverhead(TEXT("RECALL FLT CONT"));
                Test.TestTrue(TEXT("Recall brings the caution back"),Jet->LampOn(TEXT("SA FLT CONT")));
                Jet->Acknowledged.Reset();
                const int32 Standby = Jet->Frequencies[1];
                Jet->OperateOverhead(TEXT("COM1 TUNE"),1);
                Jet->OperateOverhead(TEXT("COM1 SWAP"));
                Test.TestEqual(TEXT("Tuned standby frequency transfers to active"),Jet->Frequencies[0],Standby+25);
                Jet->Silenced = false;
                Jet->SetSetting(TEXT("FIRE TEST"),2);
                Test.TestTrue(TEXT("Fire test sounds the warning"),Jet->LampOn(TEXT("FIRE L")));
                Jet->OperateOverhead(TEXT("FIRE WARN L"));
                Test.TestFalse(TEXT("Fire warning switch silences it"),Jet->LampOn(TEXT("FIRE L")));
                Jet->SetSetting(TEXT("FIRE TEST"),1);
                Jet->SetSetting(TEXT("PARK BRAKE"),1);
                FlightInput Sent;
                Sent.brake = 0;
                Jet->ApplyPanelControls(Sent);
                Test.TestEqual(TEXT("Parking brake holds the wheels"),Sent.brake,1.);
                // Navigation, radio and alignment respond to their selectors.
                Jet->Frequencies[0] = 118600;
                Jet->SquawkHigh = 020;
                Jet->SquawkLow = 0;
                Jet->SetSetting(TEXT("XPDR MODE"),0);
                Test.TestTrue(TEXT("Tower asks for the transponder"),Jet->RadioMessage(0).Contains(TEXT("squawk mode charlie")));
                Jet->SetSetting(TEXT("XPDR MODE"),2);
                Test.TestTrue(TEXT("Tower reads back the code"),Jet->RadioMessage(0).Contains(TEXT("2000")));
                Test.TestTrue(TEXT("Audio selector listens"),Jet->Listening(TEXT("VHF1")));
                Jet->OperateOverhead(TEXT("CAPT MIC VHF1"));
                Test.TestFalse(TEXT("Audio selector mutes"),Jet->Listening(TEXT("VHF1")));
                Jet->SetSetting(TEXT("IRS L"),0);
                Jet->UpdateAvionics(.1f);
                Test.TestFalse(TEXT("IRS off flags the attitude"),Jet->AttitudeValid(0));
                Jet->SetSetting(TEXT("IRS L"),2);
                Jet->UpdateAvionics(.1f);
                Test.TestTrue(TEXT("IRS realigning lights ALIGN"),Jet->LampOn(TEXT("IRS ALIGN L")) && !Jet->NavigationValid(0));
                Jet->UpdateAvionics(30.f);
                Test.TestTrue(TEXT("IRS aligned restores the map"),Jet->NavigationValid(0));
                for (const TCHAR* Channel : {TEXT("FLT"),TEXT("CAB"),TEXT("PA"),TEXT("SVC")})
                {
                    const FName Selector(*FString::Printf(TEXT("CAPT MIC %s"),Channel));
                    Jet->OperateOverhead(Selector);
                    Test.TestFalse(FString::Printf(TEXT("%s interphone answers"),Channel),Jet->Interphone().IsEmpty());
                    Jet->OperateOverhead(Selector);
                }
                Jet->SetSetting(TEXT("WINDOW L"),1);
                Jet->SetSetting(TEXT("WINDOW R"),1);
                Jet->WindowFog[0] = 1;
                Jet->UpdateAvionics(10.f);
                Test.TestTrue(TEXT("Window heat clears the fog"),Jet->WindowFog[0]<.01);
                // Every EFIS button and selector flips what it controls.
                for (const TCHAR* Button : {TEXT("WXR"),TEXT("TERR"),TEXT("STA"),TEXT("POS"),TEXT("VOR1"),TEXT("VOR2"),TEXT("FPV")})
                {
                    const auto Snapshot = [&]{ return int32(Jet->WeatherRadar[0])|Jet->Terrain[0]<<1|Jet->ShowStations[0]<<2|
                        Jet->ShowPosition[0]<<3|Jet->VorPointer[0][0]<<4|Jet->VorPointer[0][1]<<5|Jet->FlightPath[0]<<6; };
                    AAirliner::FDeckHit Hit;
                    Hit.Side = 0;
                    Hit.Key = Button;
                    const int32 Before = Snapshot();
                    Jet->OperateEfis(Hit,0);
                    Test.TestTrue(FString::Printf(TEXT("EFIS %s changes the display"),Button),Snapshot()!=Before);
                    Jet->OperateEfis(Hit,0);
                }
                const auto Press = [&](const TCHAR* Button,int32 Direction)
                {
                    AAirliner::FDeckHit Hit;
                    Hit.Key = Button;
                    Jet->OperateExtra(Hit,Direction);
                };
                const double SavedTrim = Jet->Controls.trim;
                Jet->SetSetting(TEXT("TRIM ELEC"),1);
                Press(TEXT("TRIM UP"),0);
                Test.TestTrue(TEXT("Yoke switch trims"),Jet->Controls.trim>SavedTrim || SavedTrim>=1);
                Press(TEXT("TRIM DN"),0);
                Press(TEXT("CHRONO"),0);
                Test.TestEqual(TEXT("Clock starts the chronometer"),Jet->ChronoState,1);
                Press(TEXT("CHRONO"),0);
                Press(TEXT("CHRONO"),0);
                Press(TEXT("STBY BARO"),1);
                Test.TestEqual(TEXT("Standby altimeter sets"),Jet->StandbyBaro,1014);
                Press(TEXT("PTT"),0);
                Test.TestFalse(TEXT("Push to talk gets a reply"),Jet->LastMessage.IsEmpty());
                Jet->ResetOverhead();
                Jet->Battery = SavedBattery;
                Jet->PanelLights = SavedLights;
                Test.TestEqual(TEXT("All annunciators mounted"),
                    Jet->OverheadLamps.Num(),int32(UE_ARRAY_COUNT(OverheadLampNames)));
            }
            Test.TestTrue(TEXT("Aircraft persisted"),Jet==Original.Get());
            Key(EKeys::Tab,false);
            Key(EKeys::C,true);
            break;
        case 5:
            // The right click that closes the cursor is handled a frame after it is sent.
            Test.TestFalse(TEXT("Cursor released"),Jet->UsingCursor());
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("United.png"),false,false);
            Key(EKeys::C,false);
            Key(EKeys::W,true);
            Next = Now+3;
            break;
        case 6:
            Key(EKeys::W,false);
            Key(EKeys::C,true);
            Next = Now+26;
            break;
        case 7:
            Key(EKeys::C,false);
            Test.TestTrue(TEXT("Takeoff roll"),State.knots>130 && State.onGround);
            Test.AddInfo(FString::Printf(TEXT("Rolling: lift %.2f, load %.2f, wings %.0f and %.0f cm"),State.lift,State.load,Jet->Surfaces.Wings().Bend[0],Jet->Surfaces.Wings().Bend[1]));
            Key(EKeys::Down,true);
            Next = Now+2;
            break;
        case 8:
            Key(EKeys::Down,false);
            Next = Now+10;
            break;
        case 9:
            Test.TestTrue(TEXT("Positive climb"),!State.onGround && State.height>20 && State.climbFpm>0);
            Test.AddInfo(FString::Printf(TEXT("Climbing: lift %.2f, load %.2f, wings %.0f and %.0f cm"),State.lift,State.load,Jet->Surfaces.Wings().Bend[0],Jet->Surfaces.Wings().Bend[1]));
            Test.TestTrue(TEXT("Lift bends the wings"),Jet->Surfaces.Wings().Bend[0]>60 && Jet->Surfaces.Wings().Bend[1]>60);
            Key(EKeys::Tab,true);
            Key(EKeys::G,true);
            Key(EKeys::D,true);
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("Flight.png"),false,false);
            Next = Now+1;
            break;
        case 10:
            Key(EKeys::Tab,false);
            Key(EKeys::G,false);
            Key(EKeys::D,false);
            Key(EKeys::C,true);
            Next = Now+5;
            break;
        case 11:
            Test.TestTrue(TEXT("Right turn, gear retracting"),State.bank>4 && State.gear<1);
            Test.TestTrue(TEXT("Live flight and engine data"),State.trueKnots>100 && State.exhaustC[0]>100 &&
                State.flowKgHour[0]>0 && State.oilPsi[1]>0 && Jet->FlightSeconds>30);
            Key(EKeys::C,false);
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("FlightDeckClimb.png"),false,false);
            break;
        case 12:
            Key(EKeys::M,true);
            break;
        case 13:
            Key(EKeys::M,false);
            Key(EKeys::Seven,true);
            Next = Now+2;
            break;
        case 14:
            Key(EKeys::Seven,false);
            Test.TestTrue(TEXT("Left engine lost in climb"),!State.running[0] && State.running[1] &&
                State.thrustLbs[0]<10 && State.thrustLbs[1]>1000);
            if (FApp::CanEverRender()) FScreenshotRequest::RequestScreenshot(TEXT("EngineFailure.png"),false,false);
            break;
        case 15:
            Key(EKeys::R,true);
            break;
        case 16:
            Key(EKeys::R,false);
            Test.TestTrue(TEXT("The wings are at rest again"),FMath::Abs(Jet->Surfaces.Wings().Bend[0])<25);
            Test.TestTrue(TEXT("Reset to runway"),State.onGround && State.knots<1 && State.gear==1);
            Key(EKeys::C,true);
            Next = Now+0.4;
            break;
        case 17:
            Key(EKeys::C,false);
            Test.TestTrue(TEXT("Captain view for mouse look"),Jet->Inside());
            Key(EKeys::J,true);
            Mouse(EKeys::MouseX,120.f);
            Mouse(EKeys::MouseY,60.f);
            Next = Now+0.25;
            break;
        case 18:
            Test.AddInfo(FString::Printf(TEXT("Cockpit mouse look yaw %.2f, pitch %.2f"),Jet->GetLookYaw(),Jet->GetLookPitch()));
            Test.TestTrue(TEXT("Mouse looks around the 737 flight deck"),Jet->GetLookYaw()>1.f && Jet->GetLookPitch()>0.5f);
            Test.TestFalse(TEXT("Cockpit HUD enabled"),Jet->CleanCockpit());
            Key(EKeys::J,false);
            Key(EKeys::H,true);
            break;
        case 19:
            Key(EKeys::H,false);
            Test.TestTrue(TEXT("H recenters cockpit view"),FMath::Abs(Jet->GetLookYaw())<.01f && FMath::Abs(Jet->GetLookPitch())<.01f);
            return true;
        default:
            return true;
        }
        return false;
    }
private:
    FAutomationTestBase& Test;
    TWeakObjectPtr<AAirliner> Original;
    FVector2D InitialCursor = FVector2D::ZeroVector;
    int CursorStage = 0;
    int OverheadStage = 0;
    int PedestalStage = 0;
    FVector SeatEye = FVector::ZeroVector;
    bool CapturedDeck = false;
    int Stage = 0;
    double Next = 0;
};

bool FB738Test::RunTest(const FString& Parameters)
{
    FDeckComputer Fmc;
    for (const TCHAR* Key : {TEXT("LEGS"),TEXT("R"),TEXT("W"),TEXT("E"),TEXT("N"),TEXT("D"),TEXT("L1")})
        Fmc.Press(0,Key);
    TestTrue(TEXT("Route change waits for EXEC"),Fmc.Editing && Fmc.Active.Legs.IsEmpty());
    Fmc.Press(1,TEXT("EXEC"));
    TestTrue(TEXT("Both CDUs share the executed route"),!Fmc.Editing && Fmc.Active.Legs.Num()==1);
    Fmc.Press(1,TEXT("LEGS"));
    Fmc.Press(1,TEXT("DEL"));
    Fmc.Press(1,TEXT("L1"));
    Fmc.Press(1,TEXT("L6"));
    TestTrue(TEXT("Erase cancels changes"),!Fmc.Editing && Fmc.Active.Legs.Num()==1);
    Fmc.Press(0,TEXT("X"));
    Fmc.Press(0,TEXT("L2"));
    TestEqual(TEXT("Invalid fix rejected"),Fmc.Cdu[0].Message,FString(TEXT("NOT IN DATABASE")));
    FlightState Position;
    Position.onGround = false;
    Position.north = 3150;
    Fmc.Update(Position);
    TestEqual(TEXT("Flight plan sequences at the active fix"),Fmc.Leg,1);
    FDeckGuidance Mcp;
    Position.height = Position.aboveGround = 180;
    Position.running[0] = Position.running[1] = 1;
    Position.heading = Position.track = 350;
    Position.knots = 180;
    FlightInput Input;
    Mcp.Select(TEXT("HDG"),-1,Position,Fmc);
    TestEqual(TEXT("Heading wraps through north"),Mcp.Heading,359);
    Mcp.Select(TEXT("HDG SEL"),0,Position,Fmc);
    Mcp.Select(TEXT("CMD A"),0,Position,Fmc);
    Mcp.Select(TEXT("ALT HLD"),0,Position,Fmc);
    Mcp.Select(TEXT("A/T"),0,Position,Fmc);
    Mcp.Select(TEXT("SPEED"),0,Position,Fmc);
    Mcp.Update(Position,Fmc,Input);
    TestTrue(TEXT("Heading and speed guidance"),Mcp.Engaged() && Mcp.TargetBank>0 && Input.throttle>.4);
    Position.running[0] = 0;
    Mcp.Update(Position,Fmc,Input);
    TestFalse(TEXT("Engine failure releases CMD"),Mcp.Engaged());
    ADD_LATENT_AUTOMATION_COMMAND(FB738Sequence(*this));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FColdStartTest,"Simulation.Flight.ColdStart",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

class FColdStartSequence final : public IAutomationLatentCommand
{
public:
    explicit FColdStartSequence(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        auto* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        auto* Jet = PC ? Cast<AAirliner>(PC->GetPawn()) : nullptr;
        if (!Test.TestNotNull(TEXT("Launch Entry?Fly?Cold"),Jet)) return true;
        const double Now = World->GetTimeSeconds();
        if (Now<Next) return false;
        const auto& S = Jet->Readings();
        auto Tap = [PC](FKey Key)
        {
            for (bool Pressed : {true,false})
                PC->InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),
                    Key,Pressed ? IE_Pressed : IE_Released,Pressed ? 1.f : 0.f,false,FPlatformTime::Cycles64()));
        };
        Next = Now+.6;
        switch (Stage++)
        {
        case 0:
            Test.TestTrue(TEXT("Cold and stationary"),!S.running[0] && !S.running[1] && S.groundKnots<.5);
            Tap(EKeys::One);
            Next = Now+2;
            break;
        case 1:
            Test.TestTrue(TEXT("No starter without bus power"),S.n2[0]<1);
            Tap(EKeys::I);
            break;
        case 2:
            Tap(EKeys::One);
            Tap(EKeys::Two);
            Deadline = Now+60;
            Next = Now+3;
            break;
        case 3:
            Test.TestTrue(TEXT("Both starters spin"),S.n2[0]>1 && S.n2[1]>1);
            break;
        case 4:
            if ((!S.running[0] || !S.running[1]) && Now<Deadline) { --Stage; break; }
            Test.TestTrue(TEXT("Both engines started"),S.running[0] && S.running[1]);
            Tap(EKeys::I);
            Tap(EKeys::Seven);
            break;
        case 5:
            Test.TestTrue(TEXT("Right engine alone powers jet"),!S.running[0] && S.running[1]);
            Tap(EKeys::P);
            Tap(EKeys::One);
            Next = Now+2;
            break;
        case 6:
            Test.TestTrue(TEXT("Failed engine remains off"),!S.running[0] && S.n2[0]<55);
            Tap(EKeys::Two);
            break;
        case 7:
            Tap(EKeys::P);
            Tap(EKeys::I);
            break;
        case 8:
            Tap(EKeys::One);
            Deadline = Now+60;
            break;
        default:
            if (!S.running[0] && Now<Deadline) return false;
            Test.TestTrue(TEXT("Service unlocks left starter"),S.running[0] && !S.running[1]);
            return true;
        }
        return false;
    }
private:
    FAutomationTestBase& Test;
    double Next = 0, Deadline = 0;
    int Stage = 0;
};

bool FColdStartTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FColdStartSequence(*this));
    return true;
}
#endif
