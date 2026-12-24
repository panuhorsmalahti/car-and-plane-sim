#include "Airliner.h"
#include "CduLayout.h"
#include "Camera/CameraComponent.h"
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
        if (Hud && Id!=EDeckControl::Cdu)
        {
            const FLinearColor Ink(.03f,.85f,1.f,.9f);
            Hud->DrawRect(FLinearColor(0,0,0,.8f),P.X-5,P.Y-5,10,10);
            Hud->DrawRect(Ink,P.X-3,P.Y-3,6,6);
        }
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
    Mark(EDeckControl::Battery,{1428,-56,185},Battery ? TEXT("Battery   ON") : TEXT("Battery   OFF"));
    Mark(EDeckControl::Lights,{1428,-65,185},PanelLights ? TEXT("Panel lights   ON") : TEXT("Panel lights   OFF"));
    for (double Side : {-1.,1.})
    {
        Mark(EDeckControl::Lights,{1476,Side*53-18,75},PanelLights ? TEXT("Panel lights   ON") : TEXT("Panel lights   OFF"));
        const double Offset = Side<0 ? 0 : 4.212;
        Mark(EDeckControl::Circuit,{1480,16.61+Offset,129.2},Guided ? TEXT("CMD   Stop circuit") : TEXT("CMD   Start guided circuit"));
        Mark(EDeckControl::Level,{1480,25.04+Offset,129.2},TEXT("CWS   Level aircraft"));
    }
    Mark(EDeckControl::Gear,{1483,19,Controls.gear>.5 ? 77. : 99.},Controls.gear>.5 ? TEXT("Gear   DOWN") : TEXT("Gear   UP"));
    Mark(EDeckControl::Flaps,{1417,16.85,76},FString::Printf(TEXT("Flaps   %.0f%%   Click to cycle"),Controls.flaps*100));
    Mark(EDeckControl::Spoiler,{1436,-16.85,77},SpoilerLatched ? TEXT("Speed brake   Extended") : TEXT("Speed brake   Retracted"));
    Mark(EDeckControl::Thrust,ThrustLevers->GetRelativeTransform().TransformPosition(FVector(-4,0,14)),
        FString::Printf(TEXT("Thrust   %.0f%%   Wheel +/-   Click for idle"),Controls.throttle*100));
    for (int I=0; I<2; ++I)
    {
        const TCHAR* Mode = Fault[I] ? TEXT("FAILED") : !Requested[I] ? TEXT("OFF") :
            State.running[I] ? TEXT("RUN") : TEXT("START");
        Mark(I ? EDeckControl::RightEngine : EDeckControl::LeftEngine,{1437.4,I ? 4.6 : -4.6,70.5},
            FString::Printf(TEXT("Engine %d   %s   Click to start or cut"),I+1,Mode));
    }
    return Selected;
}

void AAirliner::OperateControl(int Direction)
{
    if (!UsingCursor() || Failed) return;
    const auto Hit = PickControl(nullptr);
    const auto Id = Hit.Id;
    if (Id==EDeckControl::None || (Direction && Id!=EDeckControl::Thrust)) return;
    ClickFeedback = TEXT("Updated");
    FeedbackUntil = GetWorld()->GetTimeSeconds()+1.3;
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
    case EDeckControl::Flaps:
        CycleFlaps();
        ClickFeedback = BusPowered() ? FString::Printf(TEXT("Flaps %.0f%%"),Controls.flaps*100) : TEXT("Bus off");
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
    Camera->SetFieldOfView(94);
}
