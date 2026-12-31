#include "Airliner.h"
#include "AirframeHinges.h"
#include "Components/PointLightComponent.h"
#include "Lamps.h"
#include "AirframeSound.h"
#include "SimSettings.h"
#include "SimGameMode.h"
#include "Walker.h"
#include "Helsinki.h"
#include "SynthSound.h"
#include "TurbofanSound.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/InputComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"

const FVector AAirliner::Start(0,Helsinki::Runway,265);

AAirliner::AAirliner()
{
    PrimaryActorTick.bCanEverTick = true;
    AutoPossessAI = EAutoPossessAI::Disabled;
    auto* Hull = CreateDefaultSubobject<UBoxComponent>(TEXT("Fuselage"));
    SetRootComponent(Hull);
    Hull->InitBoxExtent({1550,175,125});
    Hull->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Wheels = CreateDefaultSubobject<USceneComponent>(TEXT("Undercarriage"));
    Wheels->SetupAttachment(Hull);
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("FlightCamera"));
    Camera->SetupAttachment(Hull);
}

void AAirliner::BeginPlay()
{
    Super::BeginPlay();
    const bool InHangar = GetActorLocation().Y < Helsinki::Runway-8000;
    BuildJet();
    Trace = NewObject<UTyreTrace>(this);
    Trace->RegisterComponent();
    EngineSound = NewObject<UTurbofanSound>(this);
    USynthSound::Place(EngineSound,GetRootComponent(),2200);
    AirframeSound = NewObject<UAirframeSound>(this);
    USynthSound::Place(AirframeSound,GetRootComponent(),2200);
    DeckAudio = NewObject<UCockpitSound>(this);
    USynthSound::Place(DeckAudio,GetRootComponent(),2200);
    RestartJet();
    if (InHangar)
    {
        EastOffset = -160;
        State.east += EastOffset;
        SetActorLocation({0,Helsinki::Stand,265});
    }
}

void AAirliner::EndPlay(const EEndPlayReason::Type Reason)
{
    FlightStop(Model);
    Model = nullptr;
    Super::EndPlay(Reason);
}

void AAirliner::RestartJet()
{
    FlightStop(Model);
    const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()/TEXT("Binaries/Win64/FlightData"));
    const bool Cold = GetWorld()->GetAuthGameMode<ASimGameMode>()->ColdStart;
    // Two hundred metres into the runway.
    const FRunwayEnd& Line = Base();
    const FVector2D Spot = FVector2D(Line.North,Line.East)+Line.Way()*200;
    const double Ground = Line.Beam && &Line==&RunwayEnds[0] ? 0 : GetWorld()->GetAuthGameMode<ASimGameMode>()->GroundTop({Spot.X*100,Start.Y+Spot.Y*100})/100;
    Model = FlightStart(TCHAR_TO_UTF8(*Root),Cold,Spot.X,Spot.Y,Line.Track,Ground);
    PanelOpen = Cold;
    PanelLights = true;
    SpoilerLatched = false;
    Battery = Requested[0] = Requested[1] = !Cold;
    Fault[0] = Fault[1] = false;
    ResetOverhead();
    Guided = Accelerated = Crewed = CrewAloft = false;
    Guide = {};
    EastOffset = 0;
    Controls = {};
    Controls.engineOn[0] = Controls.engineOn[1] = !Cold;
    State = {};
    Controls.groundM = Ground;
    Failed = !FlightStep(Model,&Controls,&State);
    // Now that the engines are known to turn.
    ResetPower();
    if (Failed) UE_LOG(LogTemp,Error,TEXT("Cannot initialize JSBSim from %s"),*Root);
    Parked = true;
    Pending = PitchTarget = BankTarget = FlightSeconds = 0;
    MapRange[0] = MapRange[1] = 10;
    Computer = {};
    Guidance = {};
    for (int32 I=0;I<2;++I)
    {
        Barometer[I] = 1013;
        Minimum[I] = 200;
        Airports[I] = Waypoints[I] = true;
        MapData[I] = FlightPath[I] = Meters[I] = Centered[I] = false;
    }
    SetActorLocationAndRotation({Spot.X*100,Start.Y+Spot.Y*100,Start.Z+Ground*100},FRotator(0,Line.Track,0));
    Bogies = {};
    Rig.Pose(1);
    Surfaces.Pose({State.flaps},0);
    BendWings(0);
    HeardFlaps = State.flaps;
    HeardGear = 1;
    const bool Depart = !Cold && GetWorld()->GetAuthGameMode<ASimGameMode>()->Depart;
    if (Depart)
    {
        // Before-take-off flow: flaps, dampers, heat, both hydraulic pumps, lights, signs and rejected take-off braking.
        Controls.flaps = Handling::Lever(5);
        for (const TCHAR* Switch : {TEXT("YAW DAMPER"),TEXT("PROBE A"),TEXT("PROBE B"),TEXT("WINDOW L"),TEXT("WINDOW R"),
            TEXT("ELEC HYD A"),TEXT("ELEC HYD B"),TEXT("SEAT BELTS"),TEXT("STROBE"),TEXT("LAND L"),TEXT("LAND R"),TEXT("TAXI")})
            SetSetting(Switch,1);
        SetSetting(TEXT("AUTOBRAKE"),0);
    }
    Brief();
    View = Depart ? 0 : 2;
    ChangeView();
}

void AAirliner::ChangeView()
{
    LeaveFocus();
    Zoom = 1;
    CursorMode = false;
    View = (View+1)%3;
    LookYaw = LookPitch = 0;
    const FVector Offset[] = {{-5550,-420,1480},{1370,-49,157},{2300,-4750,950}};
    Camera->SetRelativeLocation(Offset[View]);
    Camera->SetRelativeRotation(View==1 ? FRotator(CockpitBasePitch,0,0) : (FVector(0,0,105)-Offset[View]).Rotation());
    Camera->PostProcessSettings.bOverride_MotionBlurAmount = Inside();
    Camera->PostProcessSettings.MotionBlurAmount = 0;
    ApplyFieldOfView();
}

void AAirliner::ApplyFieldOfView()
{
    // A zoomed instrument keeps its own view until the player leaves it.
    if (FocusedCdu!=INDEX_NONE) return;
    Camera->SetFieldOfView(View==1 ? FSimSettings::Get().CockpitFov/Zoom : 59);
}

void AAirliner::ZoomView(int32 Steps)
{
    if (View!=1 || FocusedCdu!=INDEX_NONE) return;
    Zoom = FMath::Clamp(Zoom*FMath::Pow(1.2f,float(Steps)),1.f,4.f);
    ApplyFieldOfView();
}

void AAirliner::ApplyLookInput(float DeltaX,float DeltaY)
{
    LookYaw = FMath::Clamp(LookYaw+DeltaX*LookSensitivity*FSimSettings::Get().Sensitivity/Zoom,-165.,165.);
    LookPitch = FMath::Clamp(LookPitch+DeltaY*LookSensitivity*FSimSettings::Get().Sensitivity/Zoom*(FSimSettings::Get().InvertY ? -1 : 1),-65.,102.);
}

void AAirliner::RecenterLook()
{
    LeaveFocus();
    Zoom = 1;
    ApplyFieldOfView();
    LookYaw = LookPitch = 0;
    if (View==1) Camera->SetRelativeRotation(FRotator(CockpitBasePitch,0,0));
}

void AAirliner::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    Input->BindKey(EKeys::RightMouseButton,IE_Pressed,this,&AAirliner::ToggleCursor);
    Input->BindKey(EKeys::LeftMouseButton,IE_Pressed,this,&AAirliner::ClickControl);
    Input->BindKey(EKeys::MouseScrollUp,IE_Pressed,this,&AAirliner::WheelUp);
    Input->BindKey(EKeys::MouseScrollDown,IE_Pressed,this,&AAirliner::WheelDown);
    Input->BindKey(EKeys::J,IE_Pressed,this,&AAirliner::ToggleCockpitHud);
    Input->BindKey(EKeys::M,IE_Pressed,this,&AAirliner::TogglePanel);
    Input->BindKey(EKeys::I,IE_Pressed,this,&AAirliner::ToggleBattery);
    Input->BindKey(EKeys::P,IE_Pressed,this,&AAirliner::Service);
    Input->BindKey(EKeys::One,IE_Pressed,this,&AAirliner::LeftSwitch);
    Input->BindKey(EKeys::Two,IE_Pressed,this,&AAirliner::RightSwitch);
    Input->BindKey(EKeys::Seven,IE_Pressed,this,&AAirliner::FailLeft);
    Input->BindKey(EKeys::Eight,IE_Pressed,this,&AAirliner::FailRight);
    Input->BindKey(EKeys::T,IE_Pressed,this,&AAirliner::ToggleCircuit);
    Input->BindKey(EKeys::X,IE_Pressed,this,&AAirliner::ToggleSpeed);
    Input->BindKey(EKeys::Y,IE_Pressed,this,&AAirliner::Call);
    Input->BindKey(EKeys::R,IE_Pressed,this,&AAirliner::RestartJet);
    Input->BindKey(EKeys::Tab,IE_Pressed,this,&AAirliner::Walk);
    Input->BindKey(EKeys::C,IE_Pressed,this,&AAirliner::ChangeView);
    Input->BindKey(EKeys::F,IE_Pressed,this,&AAirliner::CycleFlaps);
    Input->BindKey(EKeys::G,IE_Pressed,this,&AAirliner::ToggleGear);
    Input->BindKey(EKeys::H,IE_Pressed,this,&AAirliner::RecenterLook);
}

void AAirliner::ToggleCircuit()
{
    if (Crewed || (!Guided && Computer.Active.Legs.IsValidIndex(Computer.Leg) && Ready() && !Failed))
    {
        // Taking over leaves the autopilot as it is.
        Crewed = !Crewed;
        CrewAloft = !State.onGround;
        Accelerated = false;
        return;
    }
    if (Guided)
    {
        Guided = Accelerated = false;
        Controls.reverse = Controls.spoilers = 0;
        return;
    }
    if (!Ready() || !Parked || Failed || FMath::Abs(State.north)>6 || FMath::Abs(FRotator::NormalizeAxis(State.heading))>2 ||
        FMath::Abs(State.east-EastOffset)>3) return;
    SpoilerLatched = false;
    Guidance.Disengage();
    Guide.Begin(EastOffset!=0);
    Guided = true;
    Parked = false;
}

const FRunwayEnd& AAirliner::Base() const
{
    const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    return Game && Game->Origin ? *Game->Origin : RunwayEnds[0];
}

void AAirliner::Brief()
{
    const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    const FRunwayEnd& Here = Base();
    const FRunwayEnd& Goal = Game && Game->Goal ? *Game->Goal : Here;
    Guidance.Heading = FMath::RoundToInt32(Here.Track)%360;
    Guidance.Altitude = 3000;
    Guidance.Course[0] = Guidance.Course[1] = FMath::RoundToInt32(Goal.Track)%360;
    for (int32 I=0; I<2; ++I)
    {
        Frequencies[I*2] = Here.Tower;
        Frequencies[I*2+1] = Here.Taxi;
        Frequencies[4+I*2] = Goal.Beam;
        Frequencies[5+I*2] = &Goal==&RunwayEnds[0] ? 114200 : 116200;
    }
    if (&Goal==&Here) return;
    Computer.Plan(&Goal==&RunwayEnds[1] ? FDeckComputer::ToTampere : FDeckComputer::ToHelsinki,14000,290);
    // The pressure controller is told the same cruise and where it ends.
    FlightAltitude = 14000;
    LandAltitude = FMath::RoundToDouble((Goal.Ground+38)/.3048/50)*50;
    Guidance.Altitude = 14000;
    Guidance.Speed = 250;
    MapRange[0] = MapRange[1] = 40;
}

void AAirliner::Route(TArray<FVector2D>& Way) const
{
    if (!Computer.Active.Legs.IsValidIndex(Computer.Leg)) return;
    Way.Add(FVector2D(GetActorLocation()));
    for (int32 I=Computer.Leg; I<Computer.Active.Legs.Num(); ++I)
    {
        const auto& Fix = FDeckComputer::Fixes[Computer.Active.Legs[I]];
        Way.Add({Fix.North*100,Start.Y+Fix.East*100});
    }
}

bool AAirliner::Hurries() const
{
    return Guidance.Engaged() && !Guidance.Cws && Guidance.Lateral!=FDeckGuidance::ELateral::Roll && State.aboveGround>450 && State.load>.5;
}

void AAirliner::ToggleSpeed() { if (Guided || Accelerated || Hurries()) Accelerated = !Accelerated; }

void AAirliner::CycleFlaps()
{
    if (BusPowered() && (HydraulicPower(1) || SwitchOn(TEXT("ALT FLAPS"))))
    {
        // The key takes the settings a normal flight uses; the lever itself has all nine detents.
        const int32 Now = Handling::FlapDegrees(Controls.flaps);
        Controls.flaps = Handling::Lever(Now<1 ? 1 : Now<5 ? 5 : Now<15 ? 15 : Now<30 ? 30 : Now<40 ? 40 : 0);
    }
}
void AAirliner::ToggleGear() { if (BusPowered() && Fed(TEXT("GEAR")) && HydraulicPower(0) && !State.onGround && State.aboveGround>8) Controls.gear = 1-Controls.gear; }

FVector AAirliner::Door() const
{
    return GetActorLocation()+FRotator(0,GetActorRotation().Yaw,0).RotateVector({1192,-340,-165});
}

bool AAirliner::CanBoard(const AWalker& Person) const
{
    return !GetController() && Parked && FVector::Dist(Person.GetActorLocation(),Door())<255;
}

void AAirliner::Board(AWalker& Person)
{
    auto* PC = Cast<APlayerController>(Person.GetController());
    if (!PC || !CanBoard(Person)) return;
    Pilot = &Person;
    Person.GetCharacterMovement()->StopMovementImmediately();
    Person.GetCharacterMovement()->DisableMovement();
    Person.SetActorEnableCollision(false);
    Person.SetActorHiddenInGame(true);
    Person.AttachToActor(this,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
    PC->Possess(this);
}

void AAirliner::Walk()
{
    auto* PC = Cast<APlayerController>(GetController());
    if (!PC || !Parked) return;
    const FRotator Facing(0,GetActorRotation().Yaw+90,0);
    if (GetWorld()->OverlapBlockingTestByChannel(Door(),FQuat::Identity,ECC_Pawn,
        FCollisionShape::MakeCapsule(42,96),FCollisionQueryParams(SCENE_QUERY_STAT(FlightExit),false,this))) return;
    if (!Pilot) Pilot = GetWorld()->SpawnActor<AWalker>(Door(),Facing);
    if (!Pilot) return;
    Pilot->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    Pilot->SetActorLocationAndRotation(Door(),Facing);
    Pilot->SetActorEnableCollision(true);
    Pilot->SetActorHiddenInGame(false);
    Pilot->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    LeaveFocus();
    CursorMode = false;
    PC->Possess(Pilot);
    PC->SetControlRotation(Facing);
}

void AAirliner::UpdateAirframeSound(const FVector& Ear,bool OnBoard,double Seconds)
{
    if (Seconds<=0) return;
    auto& Sound = *AirframeSound;
    Sound.Hear(GetActorTransform(),Ear,OnBoard);
    if (Failed) Sound.Gain.Store(0.f);
    const double Flaps = FMath::Abs(State.flaps-HeardFlaps)/Seconds, Legs = FMath::Abs(State.gear-HeardGear)/Seconds;
    Sound.Flaps.Store(Flaps>.002 ? 1.f : 0.f);
    Sound.Gear.Store(Legs>.002 ? 1.f : 0.f);
    // The wells roar while a leg is out in the wind.
    Sound.Wind.Store(float(FMath::Clamp(State.knots/230,0.,1.)*FMath::Clamp(State.knots/230,0.,1.)*(.35*State.gear+(Legs>.002 ? .55 : 0.))));
    // Locked down, legs home, and the nose doors shut behind them.
    for (double At : {.995,.16,.005}) if ((State.gear>At)!=(HeardGear>At)) ++Sound.Locks;
    HeardFlaps = State.flaps;
    HeardGear = State.gear;
    for (int32 I=0; I<3; ++I) Sound.Slip[I].Store(Bogies.Slip[I]);
    Sound.Bump.Store(Bogies.Hard);
    Sound.Roll.Store(State.onGround ? float(GetVelocity().Size2D()/100) : 0.f);
    Sound.Bumps.Store(Bogies.Touches);
}

void AAirliner::Tick(float Seconds)
{
    Super::Tick(Seconds);
    auto* PC = Cast<APlayerController>(GetController());
    const auto* Listener = UGameplayStatics::GetPlayerPawn(this,0);
    const float Distance = Listener ? GetDistanceTo(Listener) : 1.e6f;
    const auto* Viewer = GetWorld()->GetFirstPlayerController();
    // Only an eye on the flight deck looks out through the nose; from anywhere else its skin is there.
    bool Seated = PC && Inside() && PC->GetViewTarget()==this;
    if (!Seated && Viewer && Viewer->PlayerCameraManager && Viewer->GetViewTarget()!=this)
        Seated = FBox(FVector(1100,-160,20),FVector(1560,160,215)).IsInside(GetActorTransform().InverseTransformPosition(Viewer->PlayerCameraManager->GetCameraLocation()));
    if (Windshield && Windshield->GetVisibleFlag()==Seated) Windshield->SetVisibility(!Seated);
    for (auto& Part : DeckParts) if (Part && Part->bHiddenInGame==Seated) Part->SetHiddenInGame(!Seated);
    if (Viewer && Viewer->PlayerCameraManager)
    {
        const FVector Ear = Viewer->PlayerCameraManager->GetCameraLocation();
        EngineSound->Hear(GetActorTransform(),Ear,Seated);
        UpdateAirframeSound(Ear,Seated,Seconds);
    }
    if (Failed) EngineSound->Gain.Store(0.f);
    EngineSound->N1[0].Store(FMath::Clamp(State.n1Left/100.,0.,1.05));
    EngineSound->N1[1].Store(FMath::Clamp(State.n1Right/100.,0.,1.05));
    for (int32 I=0; I<2; ++I) EngineSound->N2[I].Store(FMath::Clamp(State.n2[I]/100.,0.,1.05));
    EngineSound->Airspeed.Store(FMath::Clamp(State.knots/350.,0.,1.));
    EngineSound->Reverse.Store(Controls.reverse && State.onGround ? 1.f : 0.f);
    if (!Failed && (PC || Distance<15000)) UpdateDeck(Seconds);
    if (!PC || Failed) return;
    if (View==1)
    {
        // Captain-view free look: mouse turns the head inside the flight deck.
        float DeltaX = 0.f, DeltaY = 0.f;
        if (!PC->bShowMouseCursor) PC->GetInputMouseDelta(DeltaX,DeltaY);
        if (CursorMode)
        {
            int32 W,H;
            PC->GetViewportSize(W,H);
            // Raw mouse counts keep cursor speed independent of look sensitivity.
            if (PC->PlayerInput)
            {
                DeltaX = PC->PlayerInput->GetRawKeyValue(EKeys::MouseX);
                DeltaY = PC->PlayerInput->GetRawKeyValue(EKeys::MouseY);
            }
            Cursor.X = FMath::Clamp(Cursor.X+DeltaX,0.,double(FMath::Max(0,W-1)));
            Cursor.Y = FMath::Clamp(Cursor.Y-DeltaY,0.,double(FMath::Max(0,H-1)));
        }
        else ApplyLookInput(DeltaX,DeltaY);
        Camera->SetRelativeRotation(FRotator((float)(CockpitBasePitch+LookPitch),(float)LookYaw,0));
    }
    // An unconscious pilot does nothing.
    auto Down = [this,PC](FKey Key) { return Hypoxia<1 && PC->IsInputKeyDown(Key); };
    const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    if (Accelerated && !Guided && !Hurries()) Accelerated = false;
    Guidance.Beam = Beam(Guidance.Channel==2 ? 1 : 0);
    ReadYoke(Seconds);
    Pending += FMath::Min(Seconds,0.25f)*(Accelerated ? 8 : 1);
    while (Pending>=FlightDelta)
    {
        Pending -= FlightDelta;
        FlightSeconds += FlightDelta;
        Computer.Update(State);
        if (Guided)
        {
            Guide.Update(State,Controls);
            PitchTarget = Guide.pitch;
            BankTarget = Guide.bank;
            if (Guide.leg==Circuit::Complete)
            {
                Guided = Accelerated = false;
                Parked = true;
            }
        }
        else
        {
            if (Down(EKeys::W) || Down(EKeys::S)) LeverLive = false;
            Controls.throttle = FMath::Clamp(Controls.throttle+(Down(EKeys::W)-Down(EKeys::S))*FlightDelta*0.4,0.,1.);
            if (!State.running[0] && !State.running[1]) Controls.throttle = 0;
            Controls.reverse = State.onGround && Down(EKeys::V) && State.groundKnots>20;
            if (Controls.reverse) Controls.throttle = 0;
            Parked = State.onGround && State.groundKnots<0.5 && Controls.throttle==0;
            Controls.brake = Parked || Down(EKeys::SpaceBar);
            // Armed together with the autobrake, they rise when the wheels touch.
            const bool Settled = State.onGround && Setting(TEXT("AUTOBRAKE"))>1 && State.groundKnots>50 && Controls.throttle<.02;
            Controls.spoilers = (SpoilerLatched || Settled || Down(EKeys::B)) &&
                (SwitchOn(TEXT("SPOILER A")) || SwitchOn(TEXT("SPOILER B")));
            Controls.yaw = Down(EKeys::E)-Down(EKeys::Q);
            // Keyboard attitude demand, with JSBSim still integrating all forces and moments.
            PitchTarget = FMath::Clamp(PitchTarget+(Down(EKeys::Down)-Down(EKeys::Up))*FlightDelta*6,-15.,20.);
            BankTarget = FMath::Clamp(BankTarget+(Down(EKeys::D)-Down(EKeys::A))*FlightDelta*16,-45.,45.);
            if (State.onGround) BankTarget = 0;
            if (Parked || Down(EKeys::Home)) PitchTarget = BankTarget = 0;
            if (Down(EKeys::Home)) Guidance.Disengage();
            if (Guidance.Cws)
            {
                Guidance.TargetPitch = PitchTarget;
                Guidance.TargetBank = BankTarget;
            }
            if (Crewed) FlyRoute();
            Guidance.Update(State,Computer,Controls);
            if (Guidance.Rolling && Controls.yaw==0) Controls.yaw = Guidance.Steer;
            if (Guidance.Engaged())
            {
                PitchTarget = Guidance.TargetPitch;
                BankTarget = Guidance.TargetBank;
            }
            Controls.pitch = FMath::Clamp((PitchTarget-State.pitch)*0.12,-0.65,0.8);
            Controls.roll = FMath::Clamp((BankTarget-State.bank)*0.045,-0.75,0.75);
            // The keys take the aircraft back from the yoke.
            if (Down(EKeys::Up) || Down(EKeys::Down) || Down(EKeys::A) || Down(EKeys::D)) YokeLive = false;
            else FlyYoke();
        }
        if (Game)
        {
            const FVector Wind = Game->Weather.Wind(State.aboveGround);
            Controls.groundM = Game->GroundTop({State.north*100,Start.Y+State.east*100})/100;
            Controls.northWindMps = Wind.X;
            Controls.eastWindMps = Wind.Y;
            Controls.downWindMps = -Wind.Z;
            Controls.wetness = Game->Weather.Wetness;
            // The runway is swept and sanded, but never bare for long.
            Controls.slick = Game->Weather.Frozen() ? FMath::Min(.85f,.25f+.6f*Game->Weather.Road) : 0.f;
            Controls.temperatureC = Game->Weather.TemperatureC();
            Controls.seaLevelHpa = Game->Weather.PressureHpa();
            Controls.humidityPct = Game->Weather.HumidityPct();
        }
        UpdatePower();
        if (!SwitchOn(TEXT("FLT CTRL A")) && !SwitchOn(TEXT("FLT CTRL B")))
            Controls.pitch = Controls.roll = Controls.yaw = 0;
        if (!HydraulicPower(0) && !HydraulicPower(1))
            Controls.pitch = Controls.roll = Controls.yaw = 0;
        if (SwitchOn(TEXT("YAW DAMPER")) && !State.onGround && Controls.yaw==0)
            Controls.yaw = FMath::Clamp(FRotator::NormalizeAxis(State.track-State.heading)*.015,-.15,.15);
        if (!SwitchOn(TEXT("SPOILER A")) && !SwitchOn(TEXT("SPOILER B"))) Controls.spoilers = 0;
        // Bleed air taken for anti-ice costs a little thrust.
        FlightInput Sent = Controls;
        ApplyPanelControls(Sent);
        Sent.throttle *= 1-.02*AntiIceCount();
        if (!FlightStep(Model,&Sent,&State) || State.aboveGround<1.4 || (State.aboveGround<3.4 && FMath::Abs(State.bank)>12))
        {
            Failed = true;
            Parked = false;
            return;
        }
        State.east += EastOffset;
    }
    SetActorLocationAndRotation({State.north*100,Start.Y+State.east*100,State.height*100},
        FRotator(State.pitch,State.heading,State.bank));
    Trace->Roll(Bogies,GetActorTransform(),State.groundKnots*.514444,State.onGround && State.gear>.9,0,FMath::Min(Seconds,.1f)*(Accelerated ? 8 : 1));
    Rig.Pose(State.gear);
    Surfaces.Pose({State.flaps,Controls.spoilers,Controls.pitch,Controls.roll,Controls.yaw,State.onGround!=0},Seconds);
    BendWings(FMath::Min(Seconds,.1f)*(Accelerated ? 8 : 1));
    // Keep the chase camera above the runway during rotation.
    if (!View)
    {
        const double Lift = FMath::Max(0.,State.pitch)*92;
        Camera->SetRelativeLocation({-5550,-420,1480+Lift});
        Camera->SetRelativeRotation((FVector(0,0,105)-Camera->GetRelativeLocation()).Rotation());
    }
    FeelMotion(Seconds);
    UpdateHeat(Seconds);
}

void AAirliner::BendWings(double Seconds)
{
    const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    // The runway shakes them with speed; so does the air under cumulus and in rain, less so higher up.
    const double Low = FMath::Clamp(1-State.aboveGround/3500,0.,1.), Storm = Game ? Game->Weather.Rain : 0;
    const double Rough = State.onGround ? .35*FMath::Clamp(State.groundKnots/140,0.,1.) : .10+Low*(.14+.75*Storm);
    Surfaces.Flex({State.lift,State.load,Controls.roll,State.knots,Rough},Seconds);
    HangOnWings();
}

void AAirliner::HangOnWings()
{
    const FWingFlex& Wings = Surfaces.Wings();
    for (int32 I=0; I<Fans.Num(); ++I)
        if (Fans[I]) { const FVector At = AirframeHinge::Fan*FVector(1,I ? 1 : -1,1); Fans[I]->SetRelativeLocation(At+FVector(0,0,Wings.At(At.Y))); }
    for (int32 I=0; I<LampPlaces.Num() && I<AircraftLights.Num(); ++I)
    {
        const FVector& At = LampPlaces[I];
        // The logo lamps stand on the tailplane.
        if (FMath::Abs(At.Y)<FWingFlex::Root || At.X<-1000) continue;
        const FVector Now = At+FVector(0,0,Wings.At(At.Y));
        AircraftLights[I]->SetRelativeLocation(Now);
        if (LampCards[I]>=0) LampGlow->Move(LampCards[I],Now);
    }
}

void AAirliner::UpdateHeat(float Dt)
{
    auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    if (!Game) return;
    const FTransform& Body = GetActorTransform();
    // Both engines blow on the grass as long as they are near it. Reversers turn the fan air forwards.
    if (const double N1 = FMath::Max(State.n1Left,State.n1Right); N1>8 && State.aboveGround<25)
    {
        const bool Back = Controls.reverse && State.onGround;
        const float Push = float(FMath::Pow(FMath::Clamp(N1/95,0.,1.),1.3)*FMath::Clamp((25-State.aboveGround)/12,0.,1.));
        Game->Trod.Blow(Body.TransformPosition(FVector(Back ? 100 : 20,0,-112)),Body.GetUnitAxis(EAxis::X)*(Back ? 1 : -1),float((Back ? .35 : 1)*(2500+105*N1)),Push);
    }
    if (!FApp::CanEverRender()) return;
    for (int32 I=0; I<2; ++I)
    {
        const double Side = I ? 1 : -1, N1 = I ? State.n1Right : State.n1Left;
        // Hot core gas leaves around the plug. Reverse thrust turns only the cold fan air.
        const float Hot = float(FMath::Clamp((State.exhaustC[I]-150)/450,0.,1.)*FMath::Clamp(N1/22,0.,1.));
        if (Hot>.02f) Game->Warm(Body.TransformPosition(FVector(20,Side*575,-112)),-Body.GetUnitAxis(EAxis::X),float(1500+40*N1),Hot*float(.55+.0045*N1));
        if (Burning[I]) Trace->Burn(Body.TransformPosition(FVector(120,Side*575,-30)),Body.GetUnitAxis(EAxis::X)*(State.trueKnots*51.4444),1.5f,1,FlameDue[I],FMath::Min(Dt,.1f));
    }
}

void AAirliner::FeelMotion(float Dt)
{
    auto* PC = Cast<APlayerController>(GetController());
    if (!PC) return;
    const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    FCameraFeel::FMotion Motion;
    const double Fast = State.groundKnots*.514444;
    Motion.Velocity = FVector(Fast,0,State.climbFpm*.00508);
    Motion.Inside = View==1;
    // Slab joints and the texture of the runway, then the air on a rough day.
    Motion.Rough = State.onGround ? float(FMath::Clamp(Fast/75,0.,1.))*.8f : .03f+(Game ? .45f*Game->Weather.Rain*float(FMath::Clamp(1-State.aboveGround/3500,0.,1.)) : 0.f);
    if (Controls.spoilers>.3 && !State.onGround) Motion.Rough += .18f;
    if (State.onGround && Flown) Feel.Knock(float(FMath::Clamp(-Sinking/900,.10,1.)));
    Flown = !State.onGround;
    if (Flown) Sinking = State.climbFpm;
    Feel.Advance(Motion,Dt);
    if (Posed) return;
    if (View==0) Camera->AddRelativeLocation(Feel.Offset*1.5);
    if (View==1)
    {
        // A steady hand while an instrument is zoomed in or a switch is under the cursor.
        const double Calm = (CursorMode || FocusedCdu!=INDEX_NONE ? 0. : 1.)/Zoom;
        if (FocusedCdu==INDEX_NONE)
        {
            Camera->SetRelativeLocation(FVector(1370,-49,157)+Feel.Offset*Calm);
            Camera->SetRelativeRotation(FRotator(CockpitBasePitch+LookPitch+Feel.Turn.Pitch*Calm,LookYaw,Feel.Turn.Roll*Calm));
        }
    }
    Feel.Rumble(PC,!PC->IsPaused());
}

void AAirliner::Instruments(AHUD& Hud,float ScreenHeight) const
{
    const FLinearColor Background(0.003f,0.014f,0.036f,0.92f), Cyan(0.12f,0.79f,1);
    Hud.DrawRect(Background,20,14,720,84);
    Hud.DrawText(TEXT("W/S  Throttle    Up/Down  Pitch    A/D  Bank    Q/E  Steer    Home  Level    C  View"),
        FLinearColor::White,32,20);
    Hud.DrawText(TEXT("Space  Brakes    V  Reverse    B  Speed brake    F  Flaps    G  Gear    Tab  Exit at idle"),
        FLinearColor::White,32,38);
    Hud.DrawText(TEXT("RMB Cursor    H Center    J HUD    R Reset    M Systems    Y Radio"),
        FLinearColor::White,32,56);
    const FRunwayEnd& Near = EndAt(State.north,State.east);
    FString Tip = Failed ? TEXT("Flight stopped   /   R to restart") :
        Parked ? *FString::Printf(TEXT("%s    /    Hold W for full power. At 140 kt hold Down until pitch target reaches +12."),Near.Field) :
        State.onGround ? TEXT("RUNWAY    /    Q and E to steer") : TEXT("AIRBORNE    /    Release keys to hold pitch and bank targets");
    if (!Failed && !Guided && Computer.Active.Legs.IsValidIndex(Computer.Leg) && !State.onGround)
    {
        const double Down = Computer.ToDescent(State);
        Tip = FString::Printf(TEXT("%s   %.0f NM     %s%s     T  %s"),FDeckComputer::Fixes[Computer.Active.Legs[Computer.Leg]].Name,Computer.Remaining(State),
            Down>.5 ? *FString::Printf(TEXT("descent in %.0f NM     "),Down) : TEXT(""),Hurries() ? *FString::Printf(TEXT("%dx     X  Change speed"),Accelerated ? 8 : 1) : TEXT(""),Crewed ? TEXT("Take control") : TEXT("Let the crew fly"));
    }
    if (!Failed && Guided)
    {
        const TCHAR* Legs[] = {TEXT("Taxi out"),TEXT("Takeoff"),TEXT("Departure"),TEXT("Crosswind"),
            TEXT("Downwind"),TEXT("Base"),TEXT("Final"),TEXT("Rollout"),TEXT("Taxi to hangar"),TEXT("Parked")};
        Tip = FString::Printf(TEXT("EFHK   /   %s     %dx     X  Change speed     T  Take control"),Legs[Guide.leg],Accelerated ? 8 : 1);
    }
    else if (!Failed && Parked)
    {
        Tip = Guide.leg==Circuit::Complete ? TEXT("Circuit complete    /    Tab  Exit     R  Reset on runway") :
            &Base()==&RunwayEnds[0] && !Computer.Active.Legs.Num() && FMath::Abs(State.north)<6 ? TEXT("EFHK   /   T  Guided circuit     W  Manual power     R  Start on runway") :
            Computer.Active.Legs.Num() && Computer.Leg==0 ? TEXT("Route loaded   /   W  Take off, then LNAV, VNAV, A/T and CMD     T  Let the crew fly it") :
            TEXT("Parked    /    Tab  Exit     R  Start on runway");
    }
    if (!Failed && !Ready()) Tip = TEXT("M   Systems     I   Battery     1 / 2   Engine switches     Manual control");
    Hud.DrawText(Tip,Failed ? FLinearColor::Yellow : Cyan,32,74);
    if (!BusPowered()) return;
    if (View==1)
    {
        Hud.DrawRect(Background,20,94,525,45);
        Hud.DrawText(FString::Printf(TEXT("N1  %.0f / %.0f     THR  %.0f%%     FUEL  %.0f kg     GEAR  %.0f%%     FLAPS  %d    %s %s %s"),
            State.n1Left,State.n1Right,Controls.throttle*100,State.fuelKg,State.gear*100,Handling::FlapDegrees(State.flaps),
            Controls.brake ? TEXT("BRAKE") : TEXT(""),Controls.reverse ? TEXT("REV") : TEXT(""),Controls.spoilers ? TEXT("SPD BRK") : TEXT("")),
            Cyan,32,100);
        Hud.DrawText(FString::Printf(TEXT("PITCH  %+.1f   TARGET  %+.1f       BANK  %+.1f   TARGET  %+.1f"),
            State.pitch,PitchTarget,State.bank,BankTarget),FLinearColor::White,32,117);
        return;
    }
    const float Y = ScreenHeight-124;
    Hud.DrawRect(Background,20,Y,670,104);
    Hud.DrawText(FString::Printf(TEXT("B738     %03.0f KT      %05.0f FT      %03.0f HDG      %+.0f FPM"),
        State.knots,FMath::Max(0.,State.height-2.65)/0.3048,State.heading,State.climbFpm),FLinearColor::White,34,Y+9,nullptr,1.55f);
    Hud.DrawText(FString::Printf(TEXT("N1  %.0f / %.0f     THR  %.0f%%     FUEL  %.0f kg     GEAR  %.0f%%     FLAPS  %.0f%%    %s %s %s"),
        State.n1Left,State.n1Right,Controls.throttle*100,State.fuelKg,State.gear*100,State.flaps*100,
        Controls.brake ? TEXT("BRAKE") : TEXT(""),Controls.reverse ? TEXT("REV") : TEXT(""),Controls.spoilers ? TEXT("SPD BRK") : TEXT("")),
        Cyan,34,Y+43);
    Hud.DrawText(FString::Printf(TEXT("PITCH  %+.1f   /   TARGET  %+.1f          BANK  %+.1f   /   TARGET  %+.1f"),
        State.pitch,PitchTarget,State.bank,BankTarget),FLinearColor::White,34,Y+68,nullptr,1.15f);
}
