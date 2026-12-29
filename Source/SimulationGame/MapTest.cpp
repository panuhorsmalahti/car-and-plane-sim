#if WITH_DEV_AUTOMATION_TESTS
#include "Airliner.h"
#include "Helsinki.h"
#include "SimGameMode.h"
#include "Skyline.h"
#include "TyreTrace.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMapTest,"Simulation.Map.World",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

class FMapSequence final : public IAutomationLatentCommand
{
public:
    explicit FMapSequence(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        auto* World = GEngine->GetCurrentPlayWorld();
        auto* PC = World ? World->GetFirstPlayerController() : nullptr;
        auto* Game = World ? World->GetAuthGameMode<ASimGameMode>() : nullptr;
        if (!Test.TestNotNull(TEXT("Start on the track"),PC) || !Game) return true;
        const double Now = World->GetRealTimeSeconds();
        if (Now<Next) return false;
        Next = Now+1;
        auto& Map = Game->Map;
        auto* Car = Cast<ASkyline>(PC->GetPawn());
        const bool Drawn = FApp::CanEverRender();
        auto Tap = [PC](FKey Key)
        {
            for (EInputEvent Event : {IE_Pressed,IE_Released})
                PC->InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),Key,Event,
                    Event==IE_Pressed ? 1.f : 0.f,false,FPlatformTime::Cycles64()));
        };
        auto Picture = [Drawn](const TCHAR* Name) { if (Drawn) FScreenshotRequest::RequestScreenshot(Name,true,false); };
        switch (Stage++)
        {
        case 0:
        {
            using namespace Helsinki;
            for (int32 L=0; L<FWorldMap::Layers; ++L)
                Test.AddInfo(FString::Printf(TEXT("Map layer %d: %d triangles"),L,Map.Count(FWorldMap::ELayer(L))));
            // The map is made of the world itself, so spot checks of well-known places will do.
            for (int32 L=0; L<FWorldMap::Layers; ++L)
                if (L!=FWorldMap::Forest) Test.TestTrue(FString::Printf(TEXT("Map layer %d has shapes"),L),Map.Count(FWorldMap::ELayer(L))>0);
            Test.TestTrue(TEXT("Runway"),Map.Covers(FWorldMap::Asphalt,{150000,Runway+400}));
            Test.TestFalse(TEXT("Beside the runway"),Map.Covers(FWorldMap::Asphalt,{250000,Runway+8000}));
            Test.TestTrue(TEXT("Main road"),Map.Covers(FWorldMap::Asphalt,{RoadX(300500),300500}));
            Test.TestTrue(TEXT("Sea"),Map.Covers(FWorldMap::Water,{-2000000,500000}));
            Test.TestTrue(TEXT("City centre"),Game->Land.Beyond({-1527200,530300}) && Game->Land.Buildings()>200000);
            Test.TestTrue(TEXT("Lake"),Map.Covers(FWorldMap::Water,{FLakeRoad::X,FLakeRoad::Y}));
            Test.TestTrue(TEXT("Terminal"),Map.Covers(FWorldMap::Building,{77700,Stand-2700}));
            bool Round = true;
            for (int32 I=0; I<Game->Track.Path.Num(); I+=25) Round &= Map.Covers(FWorldMap::Asphalt,FVector2D(Game->Track.Path[I]));
            Test.TestTrue(TEXT("The whole circuit"),Round);
            // Tyre marks ask the same map what is hard ground.
            Test.TestTrue(TEXT("Handling course and garage yard are paved"),Map.Paved({HomeX,HomeY+20000}) && Map.Paved({HomeX,HomeY}));
            for (const FVector2D& P : {FVector2D(250000,Runway+3200),FVector2D(250000,Runway-3200),FVector2D(36000+1500,Runway-3900)})
                Test.TestTrue(TEXT("Soil beside runway and taxiway is soft"),Map.Covers(FWorldMap::Soil,P) && !Map.Firm(P));
            Test.TestTrue(TEXT("Runway, taxiway and apron are firm"),Map.Firm({250000,Runway}) && Map.Firm({36000,Runway-7000}) && Map.Firm({0,Stand}));
            // An aircraft's wheels ploughing over grass, then touching down on the runway.
            if (auto* Trace = Car ? Car->FindComponentByClass<UTyreTrace>() : nullptr)
                for (bool Hard : {false,true})
                {
                    UTyreTrace::FLandingGear Gear;
                    Trace->Roll(Gear,FTransform(FVector(200000,Runway,900)),0,false,0,.02f);
                    const int32 Furrows = Trace->FurrowCount(), Smoke = Trace->PuffsMade();
                    for (int32 I=0; I<20; ++I) Trace->Roll(Gear,FTransform(FVector(200000+I*140,Runway+(Hard ? 0 : 9000),265)),70,true,0,.02f);
                    Test.TestEqual(Hard ? TEXT("No furrows in the runway") : TEXT("Aircraft wheels plough the grass"),Trace->FurrowCount()>Furrows+20,!Hard);
                    Test.TestEqual(Hard ? TEXT("Tyres smoke on touchdown") : TEXT("No tyre smoke from grass"),Trace->PuffsMade()>Smoke,Hard);
                }
            // Smoke keeps out of the car: seats, boot and engine are inside, the road under a wheel is not.
            Test.TestTrue(TEXT("The body is closed to smoke"),UTyreTrace::Outside({-20,36,95})<0 && UTyreTrace::Outside({-190,0,70})<0
                && UTyreTrace::Outside({150,0,60})<0 && UTyreTrace::Outside({-133,74,2})>0 && UTyreTrace::Outside({0,140,60})>0);
            Test.TestFalse(TEXT("The lawn is not paved"),Map.Paved({HomeX+2000,HomeY+2000}));
            int32 Kerbs = 0, Verges = 0, Sides = 0;
            for (int32 I=0; I<Game->Track.Path.Num(); I+=5)
                for (double Side : {-1.,1.})
                {
                    const FVector Along = (Game->Track.Path[(I+1)%Game->Track.Path.Num()]-Game->Track.Path[I]).GetSafeNormal2D();
                    const FVector2D Out = FVector2D(-Along.Y,Along.X)*Side;
                    const FVector2D Edge = FVector2D(Game->Track.Path[I])+Out*Game->Track.Half[I];
                    ++Sides;
                    Kerbs += Map.Paved(Edge+Out*50);
                    Verges += !Map.Paved(Edge+Out*250);
                }
            Test.AddInfo(FString::Printf(TEXT("Circuit: of %d edge points %d have a kerb or paving, %d have grass 2.5 m out"),Sides,Kerbs,Verges));
            Test.TestTrue(TEXT("Kerbs are paved and verges are not"),Kerbs>Sides*.15 && Verges>Sides*.7);
            FWorldMap::FView View;
            View.Centre = {5000,-3000}; View.Scale = 40; View.Yaw = 37;
            View.Screen = FBox2D(FVector2D(100,50),FVector2D(900,650));
            const FVector2D At(431,222);
            Test.TestTrue(TEXT("Screen and ground agree"),View.Project(View.Ground(At)).Equals(At,1e-6));
            View.Yaw = 0;
            Test.TestTrue(TEXT("North is up and east is right"),View.Project({6000,-3000}).Y<350 && View.Project({5000,-2000}).X>500);
            Next = Now+3;
            break;
        }
        case 1:
            Picture(TEXT("MapRadar.png"));
            if (Drawn) Test.AddInfo(FString::Printf(TEXT("Map cost: radar ground %.2f ms, drawn %d times so far"),Map.Cost,Map.Drawings));
            if (Drawn) Test.TestTrue(TEXT("The radar reuses its picture"),Map.Drawings<=2);
            break;
        case 2:
            Tap(EKeys::N);
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Pressed,1));
            Next = Now+2;
            break;
        case 3:
            Test.TestTrue(TEXT("N opens the map with the mouse"),Map.Open && PC->bShowMouseCursor);
            Test.TestTrue(TEXT("The car still drives"),!World->IsPaused() && Car && Car->GetVelocity().Size()>300);
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Released,0));
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::SpaceBar,IE_Pressed,1));
            if (Drawn) Test.TestTrue(TEXT("The map fills most of the screen"),Map.Big.Screen.GetArea()>.65*FMath::Square(Map.Big.Screen.GetCenter().X*2)*9/16);
            Picture(TEXT("MapOpen.png"));
            Scale = Map.Big.Scale;
            Drawings = Map.Drawings;
            break;
        case 4:
            Test.TestTrue(TEXT("The open map reuses its picture"),Map.Drawings<=Drawings+1);
            Tap(EKeys::MouseScrollUp);
            Tap(EKeys::MouseScrollUp);
            break;
        case 5:
            Test.TestTrue(TEXT("The wheel zooms in"),Map.Big.Scale<Scale*.7);
            for (int32 I=0; I<5; ++I) Tap(EKeys::MouseScrollUp);
            break;
        case 6: Picture(TEXT("MapClose.png")); break;
        case 7: for (int32 I=0; I<30; ++I) Tap(EKeys::MouseScrollDown); break;
        case 8:
        {
            const FVector2D Before = Map.Big.Centre;
            Map.Pan({0,-100});
            Test.TestTrue(TEXT("Dragging up shows the south"),!Map.Follow && Map.Big.Centre.X<Before.X);
            Map.Big.Centre = {0,380000};
            break;
        }
        case 9:
            Picture(TEXT("MapWhole.png"));
            if (Drawn) Test.AddInfo(FString::Printf(TEXT("Map cost: the whole world %.2f ms when the view changes"),Map.Cost));
            break;
        case 10: Tap(EKeys::RightMouseButton); break;
        case 11:
            Test.TestTrue(TEXT("Right click follows again"),Map.Follow);
            Tap(EKeys::Escape);
            break;
        case 12:
            Test.TestTrue(TEXT("Esc closes the map only"),!Map.Open && !Game->Front.Open() && !World->IsPaused() && !PC->bShowMouseCursor);
            Tap(EKeys::Escape);
            break;
        case 13:
            Test.TestTrue(TEXT("The next Esc opens the menu"),Game->Front.Open());
            Tap(EKeys::N);
            Test.TestFalse(TEXT("The map stays shut behind the menu"),Map.Open);
            Tap(EKeys::Escape);
            break;
        case 14: Tap(EKeys::F8); break;
        case 15: Picture(TEXT("MapFoot.png")); break;
        default: return true;
        }
        return false;
    }
private:
    FAutomationTestBase& Test;
    int32 Stage = 0, Drawings = 0;
    double Next = 0, Scale = 0;
};

bool FMapTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FMapSequence(*this));
    return true;
}
#endif
