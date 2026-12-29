#include "Airliner.h"
#include "SynthSound.h"
#include "CduLayout.h"
#include "McpLayout.h"
#include "OverheadLayout.h"
#include "Camera/CameraComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"

void AAirliner::ToggleCursor()
{
    auto* PC = Cast<APlayerController>(GetController());
    if (!Inside() || !PC) return;
    CursorMode = !CursorMode;
    if (!CursorMode) LeaveFocus();
    int32 W,H;
    PC->GetViewportSize(W,H);
    Cursor = FVector2D(W*.5,H*.5);
    FeedbackUntil = 0;
}

// Project the same airframe-local points for drawing and picking. The cockpit
// mesh has no collision, and the aircraft can move between input and rendering.
AAirliner::FDeckHit AAirliner::PickControl(AHUD* Hud) const
{
    auto* PC = Cast<APlayerController>(GetController());
    if (!PC || !UsingCursor()) return {};
    int32 W,H;
    PC->GetViewportSize(W,H);
    const double Radius = FMath::Max(12.,H*.022);
    double Best = Radius*Radius;
    FDeckHit Selected;
    FVector2D Marked = FVector2D::ZeroVector;
    auto Mark = [&](EDeckControl Id,FVector Local,const FString& Name,int32 Side=0,const FString& Key=FString())
    {
        FVector2D P;
        if (!PC->ProjectWorldLocationToScreen(GetActorTransform().TransformPosition(Local),P,true) ||
            P.X<0 || P.Y<0 || P.X>=W || P.Y>=H) return;
        const double D = (P-Cursor).SizeSquared();
        if (D<Best)
        {
            Best = D;
            Selected = {Id,Name,Key,Side};
        }
        if (D<Radius*Radius && D<=Best) Marked = P;
    };
    for (int32 Side=0;Side<2;++Side)
    {
        if (FocusedCdu!=INDEX_NONE && FocusedCdu!=Side) continue;
        if (FocusedCdu==INDEX_NONE)
            Mark(EDeckControl::CduFocus,CduPoint(Side,0,8.75),Side ? TEXT("First officer CDU   Click to zoom") : TEXT("Captain CDU   Click to zoom"),Side);
        for (const auto& Key : CduKeys)
            Mark(EDeckControl::Cdu,CduPoint(Side,Key.Y,Key.Z),FString::Printf(TEXT("CDU %d   %s"),Side+1,Key.Name),Side,Key.Name);
    }
    if (FocusedCdu!=INDEX_NONE) return Selected;
    for (const auto& Control : OverheadControls)
        Mark(EDeckControl::Overhead,Control.Position,
            FString::Printf(TEXT("%s   %s"),Control.Name,*OverheadState(Control.Name)),0,Control.Name);
    for (double Side : {-1.,1.})
    {
        Mark(EDeckControl::Lights,{1476,Side*53-18,75},PanelLights ? TEXT("Panel lights   ON") : TEXT("Panel lights   OFF"));
    }
    for (const auto& Control : McpControls)
    {
        const FString Name = Control.Name;
        const FString Hint = Control.Rotary ? Name+TEXT("   Wheel to adjust") : Name;
        Mark(EDeckControl::Mcp,Control.Position,Hint,0,Name);
    }
    for (int32 I=0;I<2;++I)
    {
        const FVector C(1482,I ? 50.8 : -50.8,133.7);
        const FVector Up(.173648,0,.984808);
        const auto Efis = [&](const TCHAR* Name,double Y,double Z)
        {
            Mark(EDeckControl::Efis,C+FVector(-1.5,Y,0)+Up*Z,Name,I,Name);
        };
        Efis(TEXT("MINS"),-7,3);
        Efis(TEXT("BARO"),7,3);
        Efis(TEXT("MODE"),-3.5,-.8);
        Efis(TEXT("RANGE"),3.5,-.8);
        Efis(TEXT("FPV"),-2,3.4);
        Efis(TEXT("MTRS"),2,3.4);
        Efis(TEXT("WPT"),-2.8,-4.5);
        Efis(TEXT("ARPT"),0,-4.5);
        Efis(TEXT("DATA"),2.8,-4.5);
        Efis(TEXT("WXR"),-8.4,-4.5);
        Efis(TEXT("STA"),-5.6,-4.5);
        Efis(TEXT("POS"),5.6,-4.5);
        Efis(TEXT("TERR"),8.4,-4.5);
        Efis(TEXT("VOR1"),-8.4,-.75);
        Efis(TEXT("VOR2"),8.4,-.75);
    }
    for (int32 Side=0;Side<Yokes.Num();++Side)
    {
        const double S = Side ? 1 : -1;
        const FTransform Wheel = Yokes[Side]->GetRelativeTransform();
        const auto Button = [&](const TCHAR* Key,const TCHAR* Name,double Pod,double Z)
        {
            Mark(EDeckControl::Extra,Wheel.TransformPosition(FVector(-3.45,Pod*22.6+Pod*.25,7.2+Z)),Name,Side,Key);
        };
        // Trim thumb switches sit on the outboard horn, the microphone on the inboard one.
        Button(TEXT("AP"),TEXT("Autopilot disconnect"),S,.6);
        Button(TEXT("AP"),TEXT("Autopilot disconnect"),-S,.6);
        Button(TEXT("TRIM UP"),TEXT("Stabiliser trim nose up"),S,-.5);
        Button(TEXT("TRIM DN"),TEXT("Stabiliser trim nose down"),S,-1.6);
        Button(TEXT("PTT"),TEXT("Push to talk"),-S,-.5);
        Button(TEXT("PTT"),TEXT("Push to talk"),-S,-1.6);
    }
    for (const FVector& Clock : {FVector(1489.6,18.75,116.5),FVector(1487.9,-83,101),FVector(1487.9,83,101)})
        Mark(EDeckControl::Extra,Clock,TEXT("Chronometer   Start / stop / reset"),0,TEXT("CHRONO"));
    Mark(EDeckControl::Extra,{1489.4,-18.75,80.5},
        FString::Printf(TEXT("Standby altimeter %d hPa   Wheel to set"),StandbyBaro),0,TEXT("STBY BARO"));
    Mark(EDeckControl::Gear,{1483,19,Controls.gear>.5 ? 77. : 99.},Controls.gear>.5 ? TEXT("Gear   DOWN") : TEXT("Gear   UP"));
    Mark(EDeckControl::Flaps,FlapHandle->GetRelativeTransform().TransformPosition({-2,0,12}),FString::Printf(TEXT("Flaps   %d   Click to cycle"),Handling::FlapDegrees(Controls.flaps)));
    Mark(EDeckControl::Spoiler,SpoilerHandle->GetRelativeTransform().TransformPosition({-2,0,12}),SpoilerLatched ? TEXT("Speed brake   Extended") : TEXT("Speed brake   Retracted"));
    Mark(EDeckControl::Thrust,ThrustLevers->GetRelativeTransform().TransformPosition(FVector(-6,0,23)),
        FString::Printf(TEXT("Thrust   %.0f%%   Wheel +/-   Click for idle"),Controls.throttle*100));
    for (int I=0; I<2; ++I)
    {
        Mark(EDeckControl::Trim,TrimWheels[I]->GetRelativeLocation()+FVector(0,0,13.6),FString::Printf(TEXT("Trim %.1f   Wheel +/-"),Controls.trim*10));
        Mark(EDeckControl::Fire,{1384,I ? 10. : -10.,68},I ? TEXT("Engine 2 fire cutoff") : TEXT("Engine 1 fire cutoff"),I);
        const TCHAR* Mode = Fault[I] ? TEXT("FAILED") : !Requested[I] ? TEXT("OFF") :
            State.running[I] ? TEXT("RUN") : TEXT("START");
        Mark(I ? EDeckControl::RightEngine : EDeckControl::LeftEngine,{1409.5,I ? 2.8 : -2.8,73.4},
            FString::Printf(TEXT("Engine %d   %s   Click to start or cut"),I+1,Mode));
    }
    Mark(EDeckControl::Fire,{1384,0,68},TEXT("APU fire cutoff"),2);
    // Outline only the control that a click would operate.
    if (Hud && Selected.Id!=EDeckControl::None && Selected.Id!=EDeckControl::Cdu)
    {
        const FLinearColor Ink(.03f,.85f,1.f,.95f);
        const float Half = Radius*.8, X = Marked.X, Y = Marked.Y;
        for (float D : {-1.f,1.f})
        {
            Hud->DrawLine(X-Half,Y+Half*D,X+Half,Y+Half*D,Ink,2);
            Hud->DrawLine(X+Half*D,Y-Half,X+Half*D,Y+Half,Ink,2);
        }
    }
    return Selected;
}

void AAirliner::OperateControl(int Direction)
{
    // The wheel turns knobs under the cursor and zooms everywhere else.
    if (Direction)
    {
        const auto Picked = UsingCursor() && !Failed ? PickControl(nullptr) : FDeckHit();
        const auto Under = Picked.Id;
        if (!(Under==EDeckControl::Overhead && OverheadTurns(FName(*Picked.Key))) &&
            Under!=EDeckControl::Thrust && Under!=EDeckControl::Mcp && Under!=EDeckControl::Efis &&
            Under!=EDeckControl::Flaps && Under!=EDeckControl::Trim &&
            !(Under==EDeckControl::Extra && Picked.Key==TEXT("STBY BARO")))
        {
            ZoomView(Direction);
            return;
        }
    }
    if (!UsingCursor() || Failed || Hypoxia>=1) return;
    const auto Hit = PickControl(nullptr);
    const auto Id = Hit.Id;
    if (Id==EDeckControl::None) return;
    ClickFeedback = TEXT("Updated");
    if (DeckAudio) ++DeckAudio->Clicks;
    FeedbackUntil = GetWorld()->GetTimeSeconds()+1.3;
    if (Id==EDeckControl::Overhead)
    {
        OperateOverhead(FName(*Hit.Key),Direction);
        return;
    }
    if (Id==EDeckControl::Mcp || Id==EDeckControl::Efis)
    {
        if (!BusPowered()) ClickFeedback = TEXT("Bus off");
        else if (Id==EDeckControl::Mcp) OperateMcp(Hit,Direction);
        else OperateEfis(Hit,Direction);
        return;
    }
    if (Id==EDeckControl::Extra)
    {
        OperateExtra(Hit,Direction);
        return;
    }
    if (Id==EDeckControl::CduFocus)
    {
        FocusCdu(Hit.Side);
        return;
    }
    if (Id==EDeckControl::Cdu)
    {
        if (BusPowered())
        {
            Computer.Press(Hit.Side,Hit.Key);
            ClickFeedback = Computer.Cdu[Hit.Side].Message;
            if (ClickFeedback.IsEmpty()) ClickFeedback = Hit.Key;
        }
        else ClickFeedback = TEXT("Bus off");
        return;
    }
    if (Guided && Id!=EDeckControl::Circuit && Id!=EDeckControl::Lights && Id!=EDeckControl::Battery)
    {
        ClickFeedback = TEXT("Disengage CMD first");
        return;
    }
    switch (Id)
    {
    case EDeckControl::Battery:
        Battery = !Battery;
        ClickFeedback = Battery ? TEXT("Battery on") : TEXT("Battery off");
        break;
    case EDeckControl::Lights:
        PanelLights = !PanelLights;
        ClickFeedback = !BusPowered() ? TEXT("Bus off") : PanelLights ? TEXT("Lights on") : TEXT("Lights off");
        break;
    case EDeckControl::LeftEngine:
    case EDeckControl::RightEngine:
    {
        const int I = Id==EDeckControl::LeftEngine ? 0 : 1;
        const bool Open = PanelOpen;
        const bool Before = Requested[I];
        ToggleEngine(I);
        PanelOpen = Open;
        ClickFeedback = Before==Requested[I] ? TEXT("Check power, idle, fuel and faults") :
            Requested[I] ? TEXT("Starting") : TEXT("Fuel cutoff");
        break;
    }
    case EDeckControl::Circuit:
    {
        const bool Before = Guided;
        ToggleCircuit();
        ClickFeedback = Guided ? TEXT("Circuit active") : Before ? TEXT("Manual flight") : TEXT("Requires runway start and running engines");
        break;
    }
    case EDeckControl::Level:
        PitchTarget = BankTarget = 0;
        ClickFeedback = TEXT("Level commanded");
        break;
    case EDeckControl::Gear:
    {
        const double Before = Controls.gear;
        ToggleGear();
        ClickFeedback = Before==Controls.gear ? TEXT("Gear locked or unpowered") : TEXT("Gear selected");
        break;
    }
    case EDeckControl::Trim:
        // With the electric trim cut out the wheel is hand cranked, a little at a time.
        Controls.trim = Direction ? FMath::Clamp(Controls.trim+Direction*(SwitchOn(TEXT("TRIM ELEC")) ? .025 : .005),-1.,1.) : 0.;
        ClickFeedback = FString::Printf(TEXT("Trim %.1f"),Controls.trim*10);
        break;
    case EDeckControl::Fire:
        if (Hit.Side==2)
        {
            ApuStarted = false;
            SetSetting(TEXT("APU START"),0);
        }
        else
        {
            Fault[Hit.Side] = true;
            // The extinguisher goes with the handle.
            Burning[Hit.Side] = false;
            Requested[Hit.Side] = false;
            Guidance.Disengage();
        }
        ClickFeedback = TEXT("Fuel cutoff");
        break;
    case EDeckControl::Flaps:
        if (Direction<0 && BusPowered() && (HydraulicPower(1) || SwitchOn(TEXT("ALT FLAPS"))))
            Controls.flaps = FMath::Max(0,Handling::Detent(Controls.flaps)-1)/double(Handling::Detents-1);
        else if (Direction>0 && BusPowered() && (HydraulicPower(1) || SwitchOn(TEXT("ALT FLAPS"))))
            Controls.flaps = FMath::Min(Handling::Detents-1,Handling::Detent(Controls.flaps)+1)/double(Handling::Detents-1);
        else if (Direction==0) CycleFlaps();
        ClickFeedback = BusPowered() ? FString::Printf(TEXT("Flaps %d"),Handling::FlapDegrees(Controls.flaps)) : TEXT("Bus off");
        break;
    case EDeckControl::Spoiler:
        SpoilerLatched = !SpoilerLatched;
        ClickFeedback = SpoilerLatched ? TEXT("Speed brake extended") : TEXT("Speed brake released");
        break;
    case EDeckControl::Thrust:
        Controls.throttle = Direction ? FMath::Clamp(Controls.throttle+Direction*.05,0.,1.) : 0.;
        ClickFeedback = FString::Printf(TEXT("Thrust %.0f%%"),Controls.throttle*100);
        break;
    default: break;
    }
}

void AAirliner::DrawCursor(AHUD& Hud,float Width,float Height) const
{
    const auto Hit = PickControl(&Hud);
    const bool Hot = Hit.Id!=EDeckControl::None;
    const FString Hint = Hot ? Hit.Hint : FocusedCdu==INDEX_NONE ? TEXT("Select a control or click a CDU screen") : TEXT("CDU   Select a key");
    const FLinearColor Ink = Hot ? FLinearColor::Yellow : FLinearColor::White;
    const float X = Cursor.X, Y = Cursor.Y;
    for (float D : {-1.f,1.f})
    {
        Hud.DrawLine(X+3*D,Y,X+10*D,Y,Ink,2);
        Hud.DrawLine(X,Y+3*D,X,Y+10*D,Ink,2);
    }
    const float Left = FMath::Max(0.f,Width*.5f-222);
    Hud.DrawRect(FLinearColor(.005f,.015f,.03f,.92f),Left,Height-66,444,58);
    Hud.DrawText(Hint,Ink,Left+12,Height-58);
    Hud.DrawText(GetWorld()->GetTimeSeconds()<FeedbackUntil ? ClickFeedback :
        FString(TEXT("Left click   Operate       Right click   Return to mouse look")),
        FLinearColor(.42f,.88f,1.f),Left+12,Height-34);
}

FVector AAirliner::CduPoint(int32 Side,double Y,double Z)
{
    constexpr double Angle = 57*UE_DOUBLE_PI/180;
    return FVector(1467,Side ? 20.7 : -20.7,72.8)+FVector(0,Y,0)+
        FVector(FMath::Sin(Angle),0,FMath::Cos(Angle))*Z+FVector(-FMath::Cos(Angle),0,FMath::Sin(Angle))*.65;
}

void AAirliner::FocusCdu(int32 Side)
{
    SavedLook = {LookYaw,LookPitch};
    FocusedCdu = Side;
    SavedEye = Camera->GetRelativeLocation();
    // Move the eye above the yoke and look squarely at the selected unit.
    Camera->SetRelativeLocation(CduPoint(Side,0,0)+FVector(-43.6,0,67.1));
    const auto Rotation = (CduPoint(Side,0,0)-Camera->GetRelativeLocation()).Rotation();
    LookYaw = Rotation.Yaw;
    LookPitch = Rotation.Pitch-CockpitBasePitch;
    Camera->SetFieldOfView(40);
    int32 W,H;
    CastChecked<APlayerController>(GetController())->GetViewportSize(W,H);
    Cursor = {W*.5,H*.5};
    ClickFeedback = TEXT("Right click to return");
}

void AAirliner::LeaveFocus()
{
    if (FocusedCdu==INDEX_NONE) return;
    LookYaw = SavedLook.X;
    LookPitch = SavedLook.Y;
    FocusedCdu = INDEX_NONE;
    Camera->SetRelativeLocation(SavedEye);
    ApplyFieldOfView();
}

void AAirliner::OperateMcp(const FDeckHit& Hit,int32 Direction)
{
    const FString& Key = Hit.Key;
    if (Direction && !Hit.Hint.Contains(TEXT("Wheel"))) return;
    if (Guided && Key.StartsWith(TEXT("CMD")))
    {
        ToggleCircuit();
        ClickFeedback = TEXT("Manual flight");
        return;
    }
    if (Key==TEXT("LNAV") && !Computer.Active.Legs.IsValidIndex(Computer.Leg))
    {
        ClickFeedback = TEXT("Execute a route first");
        return;
    }
    if (!Fed(*Key) || (Key.StartsWith(TEXT("FD")) && !Fed(TEXT("FD"))) || ((Key==TEXT("N1") || Key==TEXT("SPEED")) && !Fed(TEXT("A/T"))))
    {
        ClickFeedback = TEXT("No response: its breaker is pulled");
        return;
    }
    if (Key.StartsWith(TEXT("CMD")) && !SwitchOn(TEXT("TRIM AUTO")))
    {
        ClickFeedback = TEXT("Autopilot stab trim is cut out");
        return;
    }
    if (Key.StartsWith(TEXT("CMD")) && State.onGround)
    {
        ClickFeedback = TEXT("CMD available in flight   T for guided circuit");
        return;
    }
    if ((Key==TEXT("SPEED") || Key==TEXT("N1")) && !Guidance.AutoThrottle)
    {
        ClickFeedback = TEXT("Arm A/T first");
        return;
    }
    Guidance.Select(Key,Direction,State,Computer);
    ClickFeedback = Key;
}

void AAirliner::OperateEfis(const FDeckHit& Hit,int32 Direction)
{
    const int32 I = Hit.Side;
    const int32 Step = Direction ? Direction : 1;
    const FString& Key = Hit.Key;
    if (Key==TEXT("MINS")) Minimum[I] = FMath::Clamp(Minimum[I]+Step*10,0,2500);
    else if (Key==TEXT("BARO")) Barometer[I] = Direction ? FMath::Clamp(Barometer[I]+Step,950,1050) : 1013;
    else if (Key==TEXT("RANGE"))
    {
        MapRange[I] = FMath::Clamp(Step>0 ? MapRange[I]*2 : MapRange[I]/2,5,320);
        ClickFeedback = FString::Printf(TEXT("%d NM"),MapRange[I]);
        return;
    }
    else if (Direction) return;
    else if (Key==TEXT("MODE")) Centered[I] = !Centered[I];
    else if (Key==TEXT("FPV")) FlightPath[I] = !FlightPath[I];
    else if (Key==TEXT("MTRS")) Meters[I] = !Meters[I];
    else if (Key==TEXT("ARPT")) Airports[I] = !Airports[I];
    else if (Key==TEXT("WPT")) Waypoints[I] = !Waypoints[I];
    else if (Key==TEXT("DATA")) MapData[I] = !MapData[I];
    // Weather radar and terrain share the map background.
    else if (Key==TEXT("WXR")) { WeatherRadar[I] = !WeatherRadar[I]; Terrain[I] = false; }
    else if (Key==TEXT("TERR")) { Terrain[I] = !Terrain[I]; WeatherRadar[I] = false; }
    else if (Key==TEXT("STA")) ShowStations[I] = !ShowStations[I];
    else if (Key==TEXT("POS")) ShowPosition[I] = !ShowPosition[I];
    else if (Key==TEXT("VOR1")) VorPointer[I][0] = !VorPointer[I][0];
    else if (Key==TEXT("VOR2")) VorPointer[I][1] = !VorPointer[I][1];
    ClickFeedback = Key;
}
