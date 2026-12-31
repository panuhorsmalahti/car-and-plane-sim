#include "SettingsMenu.h"
#include "Airfields.h"
#include "Controllers.h"
#include "RaceTrack.h"
#include "TireModel.h"
#include "SimGameMode.h"
#include "SimSettings.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/HUD.h"
#include "Kismet/KismetSystemLibrary.h"

namespace
{
    using FItem = FSettingsMenu::FItem;

    FString OnOff(bool Value) { return Value ? TEXT("On") : TEXT("Off"); }

    UGameUserSettings* User() { return GEngine->GetGameUserSettings(); }

    void Keep()
    {
        FSimSettings::Get().Apply();
        FSimSettings::Get().Save();
    }

    void Commit()
    {
        FSimSettings::Get().ApplyResolution();
        User()->ApplyNonResolutionSettings();
        if (!GIsAutomationTesting) User()->SaveSettings();
    }

    FItem Switch(const TCHAR* Label,TFunction<bool()> Read,TFunction<void()> Flip)
    {
        FItem Item;
        Item.Label = Label;
        Item.Value = [Read] { return OnOff(Read()); };
        Item.Change = [Flip](int32) { Flip(); };
        Item.Switch = Read;
        return Item;
    }

    FItem Toggle(const TCHAR* Label,bool FSimSettings::* Member)
    {
        return Switch(Label,[Member] { return FSimSettings::Get().*Member; },
            [Member] { auto& S = FSimSettings::Get(); S.*Member = !(S.*Member); Keep(); });
    }

    FItem Slider(const TCHAR* Label,float FSimSettings::* Member,float Low,float High,float Step,
        TFunction<FString(float)> Format)
    {
        auto Set = [Member,Low,High,Step](float Value)
        {
            FSimSettings::Get().*Member = FMath::Clamp(FMath::RoundToFloat(Value/Step)*Step,Low,High);
            Keep();
        };
        FItem Item;
        Item.Label = Label;
        Item.Value = [Member,Format] { return Format(FSimSettings::Get().*Member); };
        Item.Change = [Member,Step,Set](int32 Direction) { Set(FSimSettings::Get().*Member+Direction*Step); };
        Item.Fraction = [Member,Low,High] { return (FSimSettings::Get().*Member-Low)/(High-Low); };
        Item.SetFraction = [Low,High,Set](float Along) { Set(Low+Along*(High-Low)); };
        return Item;
    }

    FItem Volume(const TCHAR* Label,float FSimSettings::* Member)
    {
        return Slider(Label,Member,0,1,.1f,[](float V) { return FString::Printf(TEXT("%.0f %%"),V*100); });
    }

    FItem Degrees(const TCHAR* Label,float FSimSettings::* Member)
    {
        return Slider(Label,Member,60,115,2,[](float V) { return FString::Printf(TEXT("%.0f\u00B0"),V); });
    }

    FItem Quality(const TCHAR* Label,int32 (UGameUserSettings::*Read)() const,void (UGameUserSettings::*Write)(int32))
    {
        static const TCHAR* Names[] = { TEXT("Low"),TEXT("Medium"),TEXT("High"),TEXT("Epic"),TEXT("Cinematic") };
        return {Label,
            [Read] { return FString(Names[FMath::Clamp((User()->*Read)(),0,4)]); },
            [Read,Write](int32 Direction)
            {
                (User()->*Write)(FMath::Clamp((User()->*Read)()+Direction,0,4));
                Commit();
            }};
    }

    // Zero means the engine's default, which renders at full size here.
    float RenderScale()
    {
        float Current,Value,Low,High;
        User()->GetResolutionScaleInformationEx(Current,Value,Low,High);
        return Value>0 ? Value : 100.f;
    }

    // The level shared by every quality group, whatever the render scale.
    int32 PresetLevel()
    {
        const int32 Level = User()->GetViewDistanceQuality();
        for (int32 Other : {User()->GetAntiAliasingQuality(),User()->GetShadowQuality(),
            User()->GetGlobalIlluminationQuality(),User()->GetReflectionQuality(),User()->GetTextureQuality(),
            User()->GetVisualEffectQuality(),User()->GetPostProcessingQuality(),User()->GetFoliageQuality(),
            User()->GetShadingQuality()})
            if (Other!=Level) return -1;
        return Level;
    }

    void ApplyResolution()
    {
        // Automated runs keep the window they were launched with.
        if (GIsAutomationTesting) return;
        User()->ApplyResolutionSettings(false);
        User()->ConfirmVideoMode();
        User()->SaveSettings();
    }

    FItem Info(const TCHAR* Label,const TCHAR* Value)
    {
        return {Label,[Value] { return FString(Value); }};
    }
}

namespace
{
    // Enter or the right arrow asks for the control, the left arrow forgets it.
    FItem Assign(EControl Control)
    {
        return {FControllers::Info(Control).Label,[Control] { return FControllers::Get().Describe(Control); },
            [Control](int32 Direction)
            {
                auto& Desk = FControllers::Get();
                if (Desk.Asking()) return;
                if (Direction<0) { Desk.Forget(Control); return; }
                TArray<EControl> Wanted = {Control};
                if (Control==EControl::Gate1) for (int32 I=int32(EControl::Gate2); I<=int32(EControl::GateR); ++I) Wanted.Add(EControl(I));
                Desk.Ask(Wanted);
            }};
    }
}

void FSettingsMenu::Build(ASimGameMode& Game)
{
    Pages.Reset();
    TWeakObjectPtr<ASimGameMode> Mode(&Game);

    FPage& Display = Pages.Add_GetRef({TEXT("Display")});
    Display.Items.Add({TEXT("Window mode"),
        []
        {
            const auto Window = User()->GetFullscreenMode();
            return FString(Window==EWindowMode::Fullscreen ? TEXT("Fullscreen") :
                Window==EWindowMode::WindowedFullscreen ? TEXT("Borderless") : TEXT("Windowed"));
        },
        [](int32 Direction)
        {
            User()->SetFullscreenMode(EWindowMode::ConvertIntToWindowMode(
                (static_cast<int32>(User()->GetFullscreenMode())+Direction+3)%3));
            ApplyResolution();
        }});
    Display.Items.Add({TEXT("Resolution"),
        []
        {
            const FIntPoint Size = User()->GetScreenResolution();
            return FString::Printf(TEXT("%d x %d"),Size.X,Size.Y);
        },
        [](int32 Direction)
        {
            TArray<FIntPoint> Sizes;
            if (!UKismetSystemLibrary::GetSupportedFullscreenResolutions(Sizes) || Sizes.IsEmpty())
                Sizes = {{1280,720},{1600,900},{1920,1080},{2560,1440}};
            int32 Index = Sizes.IndexOfByKey(User()->GetScreenResolution());
            if (Index==INDEX_NONE) Index = 0;
            User()->SetScreenResolution(Sizes[(Index+Direction+Sizes.Num())%Sizes.Num()]);
            ApplyResolution();
        }});
    Display.Items.Add(Switch(TEXT("Vertical sync"),
        [] { return User()->IsVSyncEnabled(); },
        [] { User()->SetVSyncEnabled(!User()->IsVSyncEnabled()); Commit(); }));
    Display.Items.Add({TEXT("Frame rate limit"),
        []
        {
            const float Limit = User()->GetFrameRateLimit();
            return Limit>0 ? FString::Printf(TEXT("%.0f FPS"),Limit) : FString(TEXT("Unlimited"));
        },
        [](int32 Direction)
        {
            const TArray<float> Limits = {0,30,45,60,90,120,144};
            const int32 Index = FMath::Max(0,Limits.IndexOfByKey(User()->GetFrameRateLimit()));
            User()->SetFrameRateLimit(Limits[(Index+Direction+Limits.Num())%Limits.Num()]);
            Commit();
        }});
    Display.Items.Add(Slider(TEXT("Gamma (brightness)"),&FSimSettings::Gamma,1.6f,2.8f,.1f,
        [](float V) { return FString::Printf(TEXT("%.1f"),V); }));

    FPage& Graphics = Pages.Add_GetRef({TEXT("Graphics")});
    Graphics.Items.Add({TEXT("Quality preset"),
        []
        {
            static const TCHAR* Names[] = { TEXT("Low"),TEXT("Medium"),TEXT("High"),TEXT("Epic"),TEXT("Cinematic") };
            const int32 Level = PresetLevel();
            return FString(Level>=0 && Level<=4 ? Names[Level] : TEXT("Custom"));
        },
        [](int32 Direction)
        {
            const int32 Level = PresetLevel();
            const float Scale = RenderScale();
            User()->SetOverallScalabilityLevel(Level<0 ? 2 : FMath::Clamp(Level+Direction,0,4));
            // The preset leaves the separately chosen render scale alone.
            User()->SetResolutionScaleValueEx(Scale);
            Commit();
        }});
    Graphics.Items.Add({TEXT("Bounced light"),
        []
        {
            const int32 Kind = FMath::RoundToInt(FSimSettings::Get().Light);
            if (Kind==2 && FSimSettings::CanTraceRays()) return FString(FSimSettings::TracesRays() ? TEXT("Ray tracing") : TEXT("Ray tracing (restart)"));
            return FString(Kind>=1 || User()->GetGlobalIlluminationQuality()>=4 ? TEXT("Lumen") : TEXT("Sky light"));
        },
        [](int32 Direction)
        {
            // Ray tracing is only offered to cards that have it. The launcher switches it on at the next start.
            auto& Wanted = FSimSettings::Get();
            Wanted.Light = float(FMath::Clamp(FMath::RoundToInt(Wanted.Light)+Direction,0,FSimSettings::CanTraceRays() ? 2 : 1));
            Wanted.Save();
        }});
    Graphics.Items.Add({TEXT("Render scale"),
        [] { return FString::Printf(TEXT("%.0f %%"),RenderScale()); },
        [](int32 Direction)
        {
            User()->SetResolutionScaleValueEx(FMath::Clamp(RenderScale()+Direction*10,50.f,100.f));
            Commit();
        }});
    Graphics.Items.Add({TEXT("Upscaler"),
        []
        {
            if (!FSimSettings::HasXeSS()) return FString(TEXT("Unreal TSR"));
            return FString(FSimSettings::Get().Upscaler>.5f ? TEXT("Intel XeSS") : TEXT("Unreal TSR"));
        },
        [](int32)
        {
            if (!FSimSettings::HasXeSS()) return;
            auto& Wanted = FSimSettings::Get();
            Wanted.Upscaler = Wanted.Upscaler>.5f ? 0 : 1;
            Keep();
        }});
    if (FSimSettings::CanGenerateFrames())
        Graphics.Items.Add({TEXT("Frame generation"),
            []
            {
                const bool On = FSimSettings::Get().FrameGeneration;
                return FString(!On ? TEXT("Off") : FSimSettings::GeneratesFrames() ? TEXT("XeSS") : TEXT("XeSS (restart)"));
            },
            [](int32) { auto& Wanted = FSimSettings::Get(); Wanted.FrameGeneration = !Wanted.FrameGeneration; Keep(); }});
    Graphics.Items.Add({TEXT("Dynamic resolution"),
        []
        {
            const float Rate = FSimSettings::Get().HoldRate;
            return Rate>0 ? FString::Printf(TEXT("Hold %.0f FPS"),Rate) : FString(TEXT("Off"));
        },
        [](int32 Direction)
        {
            const TArray<float> Rates = {0,30,45,60,90,120,144};
            const int32 Index = FMath::Max(0,Rates.IndexOfByKey(FSimSettings::Get().HoldRate));
            FSimSettings::Get().HoldRate = Rates[(Index+Direction+Rates.Num())%Rates.Num()];
            Keep();
            Commit();
        }});
#define QUALITY(Label,Name) Graphics.Items.Add(Quality(TEXT(Label), \
    &UGameUserSettings::Get##Name,&UGameUserSettings::Set##Name))
    QUALITY("View distance",ViewDistanceQuality);
    QUALITY("Anti-aliasing",AntiAliasingQuality);
    QUALITY("Shadows",ShadowQuality);
    QUALITY("Global illumination",GlobalIlluminationQuality);
    QUALITY("Reflections",ReflectionQuality);
    QUALITY("Textures",TextureQuality);
    QUALITY("Effects",VisualEffectQuality);
    QUALITY("Post-processing",PostProcessingQuality);
    QUALITY("Foliage",FoliageQuality);
    QUALITY("Shading",ShadingQuality);
#undef QUALITY
    Graphics.Items.Add(Slider(TEXT("Motion blur"),&FSimSettings::MotionBlur,0,1,.25f,
        [](float V) { return V<.01f ? FString(TEXT("Off")) : FString::Printf(TEXT("%.0f %%"),V*100); }));
    Graphics.Items.Add(Toggle(TEXT("Live car mirrors"),&FSimSettings::Mirrors));

    FPage& Audio = Pages.Add_GetRef({TEXT("Audio")});
    Audio.Items.Add(Volume(TEXT("Master volume"),&FSimSettings::Master));
    Audio.Items.Add(Volume(TEXT("Car engine"),&FSimSettings::Engine));
    Audio.Items.Add(Volume(TEXT("Tyre squeal"),&FSimSettings::Tires));
    Audio.Items.Add(Volume(TEXT("Road, wind and rain in the car"),&FSimSettings::Road));
    Audio.Items.Add(Volume(TEXT("Traffic, weather and birds"),&FSimSettings::World));
    Audio.Items.Add(Volume(TEXT("Jet engines and wind"),&FSimSettings::Jet));
    Audio.Items.Add(Toggle(TEXT("3D sound for headphones"),&FSimSettings::Headphones));

    FPage& Controls = Pages.Add_GetRef({TEXT("Controls")});
    Controls.Items.Add(Slider(TEXT("Mouse sensitivity"),&FSimSettings::Sensitivity,.2f,3,.1f,
        [](float V) { return FString::Printf(TEXT("%.1f x"),V); }));
    Controls.Items.Add(Toggle(TEXT("Invert mouse Y"),&FSimSettings::InvertY));
    Controls.Items.Add(Degrees(TEXT("Field of view: driver seat"),&FSimSettings::DriverFov));
    Controls.Items.Add(Degrees(TEXT("Field of view: chase camera"),&FSimSettings::ChaseFov));
    Controls.Items.Add(Degrees(TEXT("Field of view: on foot"),&FSimSettings::WalkFov));
    Controls.Items.Add(Degrees(TEXT("Field of view: flight deck"),&FSimSettings::CockpitFov));

    Controls.Items.Add(Volume(TEXT("Wider view at speed"),&FSimSettings::ViewSpeed));
    Controls.Items.Add(Volume(TEXT("Look into corners"),&FSimSettings::ViewTurn));
    Controls.Items.Add(Volume(TEXT("Camera shake and sway"),&FSimSettings::ViewShake));
    Controls.Items.Add(Volume(TEXT("Controller vibration"),&FSimSettings::Rumble));

    auto Percent = [](float V) { return FString::Printf(TEXT("%.0f %%"),V*100); };
    FPage& Wheel = Pages.Add_GetRef({TEXT("Wheel")});
    Wheel.Items.Add({TEXT("Connected"),[] { return FControllers::Get().Names(); }});
    Wheel.Items.Add({TEXT("Set up the wheel and pedals step by step"),nullptr,nullptr,[]
    {
        FControllers::Get().Ask({EControl::Steer,EControl::Throttle,EControl::Brake,EControl::Clutch,EControl::GearUp,EControl::GearDown});
    }});
    for (const EControl C : {EControl::Steer,EControl::Throttle,EControl::Brake,EControl::Clutch,EControl::Handbrake,EControl::GearUp,EControl::GearDown,EControl::Gate1,EControl::CarView,EControl::Ignition})
        Wheel.Items.Add(Assign(C));
    Wheel.Items.Add(Slider(TEXT("The wheel turns, end to end"),&FSimSettings::WheelTurn,180,1080,30,[](float V) { return FString::Printf(TEXT("%.0f\u00B0"),V); }));
    Wheel.Items.Add(Slider(TEXT("Brake pedal: firmer at the end"),&FSimSettings::BrakeCurve,1,3,.2f,[](float V) { return FString::Printf(TEXT("%.1f"),V); }));
    Wheel.Items.Add(Slider(TEXT("Steering force"),&FSimSettings::Force,0,1.5f,.05f,Percent));
    Wheel.Items.Add(Slider(TEXT("Bumps of the road"),&FSimSettings::RoadForce,0,1,.1f,Percent));
    Wheel.Items.Add(Slider(TEXT("Damping"),&FSimSettings::WheelDamping,0,1,.1f,Percent));
    Wheel.Items.Add(Slider(TEXT("Least force the motor can show"),&FSimSettings::LeastForce,0,.3f,.01f,Percent));
    Wheel.Items.Add({TEXT("Direction of the force"),
        [] { const FString& Said = FControllers::Get().Checked; return !Said.IsEmpty() ? Said : FString(FSimSettings::Get().ForceFlip ? TEXT("Turned round") : TEXT("Normal")); },
        [](int32 Direction) { if (Direction>0) FControllers::Get().Check(); else { FSimSettings::Get().ForceFlip = !FSimSettings::Get().ForceFlip; FControllers::Get().Checked.Reset(); Keep(); } }});

    FPage& Column = Pages.Add_GetRef({TEXT("Yoke")});
    Column.Items.Add({TEXT("Connected"),[] { return FControllers::Get().Names(); }});
    Column.Items.Add({TEXT("Set up the yoke, pedals and levers step by step"),nullptr,nullptr,[]
    {
        FControllers::Get().Ask({EControl::Roll,EControl::Pitch,EControl::Rudder,EControl::Thrust,EControl::JetBrake,EControl::TrimUp,EControl::TrimDown,EControl::Release});
    }});
    for (int32 I=int32(EControl::Roll); I<int32(EControl::Count); ++I) Column.Items.Add(Assign(EControl(I)));
    Column.Items.Add(Toggle(TEXT("Trims itself when you let go"),&FSimSettings::AutoTrim));
    Column.Items.Add(Slider(TEXT("Force on the yoke"),&FSimSettings::YokeForce,0,1,.1f,Percent));

    FPage& Play = Pages.Add_GetRef({TEXT("Game")});
    Play.Items.Add(Slider(TEXT("Crash damage"),&FSimSettings::Damage,0,2,1,
        [](float V) { return FString(V<.5f ? TEXT("Off") : V<1.5f ? TEXT("Bodywork only") : TEXT("Full")); }));
    Play.Items.Add(Toggle(TEXT("On-screen HUD"),&FSimSettings::Hud));
    Play.Items.Add(Toggle(TEXT("Tyre and damage panels"),&FSimSettings::CarPanels));
    Play.Items.Add(Toggle(TEXT("Radar"),&FSimSettings::Radar));
    Play.Items.Add(Toggle(TEXT("Control hints"),&FSimSettings::ControlHints));
    Play.Items.Add({TEXT("Car speed units"),
        [] { return FString(FSimSettings::Get().Mph ? TEXT("mph") : TEXT("km/h")); },
        [](int32) { FSimSettings::Get().Mph = !FSimSettings::Get().Mph; Keep(); }});
    Play.Items.Add({TEXT("Weather (F6)"),
        [Mode] { return FString(Mode.IsValid() ? Mode->Weather.Name() : TEXT("")); },
        [Mode](int32 Direction)
        {
            if (Mode.IsValid()) Mode->Weather.Mode = FSimWeather::EMode((Mode->Weather.Mode+Direction+4)%4);
        }});
    Play.Items.Add({TEXT("Season"),
        [Mode] { return FString(Mode.IsValid() ? Mode->Weather.SeasonName() : TEXT("")); },
        [Mode](int32 Direction)
        {
            if (!Mode.IsValid()) return;
            Mode->SeasonAsked = -1;
            FSimSettings::Get().Season = float((int32(Mode->Weather.Season)+Direction+4)%4);
            Mode->Weather.SetSeason(FSimWeather::ESeason(int32(FSimSettings::Get().Season)));
            Keep();
        }});
    FItem Time{TEXT("Time of day (F5 steps)"),
        [Mode] { return Mode.IsValid() ? Mode->Clock.Text() : FString(); },
        [Mode](int32 Direction)
        {
            if (Mode.IsValid()) Mode->Clock.Set(FMath::RoundToFloat(Mode->Clock.Goal()*2)/2+Direction*.5f);
        }};
    Time.Fraction = [Mode] { return Mode.IsValid() ? FMath::Fmod(Mode->Clock.Hour,24.f)/24 : 0.f; };
    Time.SetFraction = [Mode](float Along) { if (Mode.IsValid()) Mode->Clock.Set(FMath::Min(Along*24,23.99f)); };
    Play.Items.Add(Time);
    Play.Items.Add({TEXT("Clock speed"),
        [] { const float R = FSimSettings::Get().TimeRate; return R<=0 ? FString(TEXT("Stopped")) : FString::Printf(TEXT("%.0f x"),R); },
        [](int32 Direction)
        {
            const TArray<float> Rates = {0,1,10,30,60,120};
            const int32 Index = FMath::Max(0,Rates.IndexOfByKey(FSimSettings::Get().TimeRate));
            FSimSettings::Get().TimeRate = Rates[FMath::Clamp(Index+Direction,0,Rates.Num()-1)];
            Keep();
        }});
    Play.Items.Add(Switch(TEXT("Frame rate display (F7)"),
        [Mode] { return Mode.IsValid() && Mode->ShowStats; },
        [Mode] { if (Mode.IsValid()) Mode->ShowStats = !Mode->ShowStats; }));

    FPage& Racing = Pages.Add_GetRef({TEXT("Race")});
    Racing.Items.Add({TEXT("Start the race"),nullptr,nullptr,[Mode] { if (Mode.IsValid()) Mode->StartGame(TEXT("Track?Race")); }});
    Racing.Items.Add({TEXT("Start a time trial"),nullptr,nullptr,[Mode] { if (Mode.IsValid()) Mode->StartGame(TEXT("Track")); }});
    Racing.Items.Add(Slider(TEXT("Race length"),&FSimSettings::RaceLaps,1,30,1,
        [](float V) { return V==1 ? FString(TEXT("1 lap")) : FString::Printf(TEXT("%.0f laps"),V); }));
    Racing.Items.Add(Slider(TEXT("Qualifying"),&FSimSettings::Qualifying,0,3,1,
        [](float V) { return V<.5f ? FString(TEXT("Off")) : V==1 ? FString(TEXT("1 lap")) : FString::Printf(TEXT("%.0f laps"),V); }));
    Racing.Items.Add(Slider(TEXT("Rivals"),&FSimSettings::Rivals,0,3,1,
        [](float V) { return FString(V<.5f ? TEXT("Relaxed") : V<1.5f ? TEXT("Normal") : V<2.5f ? TEXT("Quick") : TEXT("Expert")); }));
    Racing.Items.Add(Toggle(TEXT("One pit stop required"),&FSimSettings::PitStop));
    Racing.Items.Add(Slider(TEXT("Tyre wear and fuel use"),&FSimSettings::RaceUse,1,10,1,
        [](float V) { return FString::Printf(TEXT("%.0f x"),V); }));
    Racing.Items.Add(Toggle(TEXT("Ghost of the quickest lap in time trials"),&FSimSettings::Ghost));

    FPage& Garage = Pages.Add_GetRef({TEXT("Car setup")});
    auto Share = [](float V) { return FString::Printf(TEXT("%.0f %%"),V*100); };
    auto Bar = [](float V) { return FString::Printf(TEXT("%.1f bar"),V); };
    Garage.Items.Add({TEXT("Tyres"),
        [] { return FString(Tire::Kind(FMath::RoundToInt32(FSimSettings::Get().Tyres)).Name); },
        [](int32 Direction)
        {
            auto& S = FSimSettings::Get();
            S.Tyres = float((FMath::RoundToInt32(S.Tyres)+Direction+Tire::Compounds)%Tire::Compounds);
            Keep();
        }});
    Garage.Items.Add(Slider(TEXT("Tyre pressure, front (cold)"),&FSimSettings::PressureF,1.6f,3.f,.1f,Bar));
    Garage.Items.Add(Slider(TEXT("Tyre pressure, rear (cold)"),&FSimSettings::PressureR,1.6f,3.f,.1f,Bar));
    Garage.Items.Add(Slider(TEXT("Springs, front"),&FSimSettings::SpringF,.8f,2.5f,.1f,Share));
    Garage.Items.Add(Slider(TEXT("Springs, rear"),&FSimSettings::SpringR,.8f,2.5f,.1f,Share));
    Garage.Items.Add(Slider(TEXT("Dampers, front"),&FSimSettings::DamperF,.6f,2.f,.1f,Share));
    Garage.Items.Add(Slider(TEXT("Dampers, rear"),&FSimSettings::DamperR,.6f,2.f,.1f,Share));
    Garage.Items.Add(Slider(TEXT("Anti-roll bar, front"),&FSimSettings::BarF,0,2.5f,.1f,Share));
    Garage.Items.Add(Slider(TEXT("Anti-roll bar, rear"),&FSimSettings::BarR,0,2.5f,.1f,Share));
    Garage.Items.Add(Slider(TEXT("Braking at the front"),&FSimSettings::BrakeF,.5f,.8f,.01f,Share));
    Garage.Items.Add(Slider(TEXT("Rear wing angle"),&FSimSettings::RearWing,0,3,1,
        [](float V) { return FString::Printf(TEXT("%.0f of 3"),V); }));
    Garage.Items.Add({TEXT("Back to the standard car"),nullptr,nullptr,[] { FSimSettings::Get().ResetCar(); Keep(); }});

    FPage& Times = Pages.Add_GetRef({TEXT("Lap times")});
    for (int32 I=0; Mode.IsValid() && I<Mode->Track.Quickest.Num(); ++I)
    {
        const auto& Lap = Mode->Track.Quickest[I];
        const FString Line = FString::Printf(TEXT("%s    %s"),*Lap.Note,*Lap.Day);
        Times.Items.Add({FString::Printf(TEXT("%d.   %s"),I+1,*FRaceTrack::Clock(Lap.Seconds)),[Line] { return Line; }});
    }
    if (Times.Items.IsEmpty()) Times.Items.Add(Info(TEXT("No laps yet"),TEXT("Drive a clean lap of Ahvenisto")));

    FPage& Flight = Pages.Add_GetRef({TEXT("Flight")});
    Flight.Items.Add({TEXT("Start the flight"),nullptr,nullptr,[Mode]
    {
        const auto& S = FSimSettings::Get();
        const auto& A = RunwayEnds[FMath::Clamp(FMath::RoundToInt32(S.FlyFrom),0,1)];
        const auto& B = RunwayEnds[FMath::Clamp(FMath::RoundToInt32(S.FlyTo),0,1)];
        if (Mode.IsValid()) Mode->StartGame(FString::Printf(TEXT("Fly?%s?From=%s?To=%s"),S.FlyCold ? TEXT("Cold") : TEXT("Depart"),A.Field,B.Field));
    }});
    auto Town = [](const TCHAR* Label,float FSimSettings::* Member)
    {
        return FItem{Label,[Member] { const auto& E = RunwayEnds[FMath::Clamp(FMath::RoundToInt32(FSimSettings::Get().*Member),0,1)]; return FString::Printf(TEXT("%s, %s"),E.Town,E.Spoken); },
            [Member](int32) { auto& V = FSimSettings::Get().*Member; V = V<.5f ? 1 : 0; Keep(); }};
    };
    Flight.Items.Add(Town(TEXT("From"),&FSimSettings::FlyFrom));
    Flight.Items.Add(Town(TEXT("To"),&FSimSettings::FlyTo));
    Flight.Items.Add(Toggle(TEXT("Cold and dark"),&FSimSettings::FlyCold));
    Flight.Items.Add(Info(TEXT("Between the two"),TEXT("77 NM, about 25 minutes")));
    Flight.Items.Add(Info(TEXT("To the same place"),TEXT("Circuits and approaches")));

    FPage& Keys = Pages.Add_GetRef({TEXT("Keys")});
    Keys.Items.Add(Info(TEXT("Car: drive and steer"),TEXT("W / S,  A / D,  Space handbrake")));
    Keys.Items.Add(Info(TEXT("Car: gears"),TEXT("Q / E,  Shift clutch")));
    Keys.Items.Add(Info(TEXT("Car: ignition, service, panel"),TEXT("I,  P,  M")));
    Keys.Items.Add(Info(TEXT("Camera"),TEXT("C view,  H centre,  J cabin HUD")));
    Keys.Items.Add(Info(TEXT("World map"),TEXT("N,  wheel zooms,  drag moves")));
    Keys.Items.Add(Info(TEXT("Photo mode"),TEXT("F10")));
    Keys.Items.Add(Info(TEXT("On foot"),TEXT("WASD,  Shift walk,  Ctrl crouch,  E use")));
    Keys.Items.Add(Info(TEXT("Get in or out"),TEXT("Tab")));
    Keys.Items.Add(Info(TEXT("737: flaps, gear, circuit"),TEXT("F,  G,  T")));
    Keys.Items.Add(Info(TEXT("737: cockpit cursor"),TEXT("Right click,  left click,  wheel zooms")));
    Keys.Items.Add(Info(TEXT("Restart,  weather"),TEXT("R,  F6")));

    Keys.Items.Add(Info(TEXT("Go to the 737,  the race track"),TEXT("F8,  F9")));

    FPage& System = Pages.Add_GetRef({TEXT("System")});
    System.Items.Add({TEXT("Back to main menu"),nullptr,nullptr,
        [Mode] { if (Mode.IsValid()) Mode->ToggleMenu(); }});
    System.Items.Add({TEXT("Restore default settings"),nullptr,nullptr,
        []
        {
            FSimSettings::Get() = FSimSettings();
            Keep();
            FSimSettings::UsePerformanceGraphics(*User());
            User()->SetVSyncEnabled(false);
            User()->SetFrameRateLimit(0);
            Commit();
        }});
}

void FSettingsMenu::MoveRow(int32 Direction)
{
    const int32 Count = Pages[Page].Items.Num();
    Row = (Row+Direction+Count)%Count;
}

void FSettingsMenu::MovePage(int32 Direction)
{
    Page = (Page+Direction+Pages.Num())%Pages.Num();
    Row = 0;
}

void FSettingsMenu::Adjust(int32 Direction)
{
    if (!Pages[Page].Items.IsValidIndex(Row)) return;
    if (const auto& Item = Pages[Page].Items[Row]; Item.Change) Item.Change(Direction);
}

void FSettingsMenu::Activate()
{
    // Going back closes this menu, so copy the action before running it.
    if (!Pages[Page].Items.IsValidIndex(Row)) return;
    const FItem Item = Pages[Page].Items[Row];
    if (Item.Action) Item.Action();
    else if (Item.Change) Item.Change(1);
}

void FSettingsMenu::Hover(FVector2D At)
{
    for (int32 I=0; I<RowAreas.Num() && I<Pages[Page].Items.Num(); ++I)
        if (RowAreas[I].IsInside(At)) Row = I;
}

void FSettingsMenu::Click(FVector2D At)
{
    for (int32 I=0; I<TabAreas.Num(); ++I)
        if (TabAreas[I].IsInside(At))
        {
            Page = I;
            Row = 0;
            return;
        }
    for (int32 I=0; I<RowAreas.Num(); ++I)
    {
        if (!RowAreas[I].IsInside(At)) continue;
        Row = I;
        const FItem& Item = Pages[Page].Items[I];
        if (TrackAreas[I].bIsValid && TrackAreas[I].IsInside(At))
        {
            Dragging = I;
            Drag(At,true);
        }
        else if (LessAreas[I].bIsValid && LessAreas[I].IsInside(At)) Adjust(-1);
        else if (MoreAreas[I].bIsValid && MoreAreas[I].IsInside(At)) Adjust(1);
        else if (Item.Action || Item.Switch) Activate();
        return;
    }
}

void FSettingsMenu::Drag(FVector2D At,bool Held)
{
    if (!Held || !Pages[Page].Items.IsValidIndex(Dragging) || !TrackAreas.IsValidIndex(Dragging))
    {
        Dragging = INDEX_NONE;
        return;
    }
    const FBox2D Track = TrackAreas[Dragging];
    Pages[Page].Items[Dragging].SetFraction(FMath::Clamp((At.X-Track.Min.X)/Track.GetSize().X,0.,1.));
}

void FSettingsMenu::Draw(AHUD& Hud,UCanvas& Canvas,float Width,float Height)
{
    // Laid out on a 1920 x 1080 sheet and scaled to the window.
    const float U = FMath::Min(Width/1920.f,Height/1080.f);
    auto Colour = [](uint8 R,uint8 G,uint8 B,uint8 A=255)
    {
        FLinearColor Result = FLinearColor::FromSRGBColor(FColor(R,G,B));
        Result.A = A/255.f;
        return Result;
    };
    const FLinearColor White = Colour(236,239,243), Grey = Colour(141,149,160), Faint = Colour(255,255,255,10);
    const FLinearColor Lit = Colour(255,255,255,24), Accent = Colour(232,163,61), Well = Colour(255,255,255,30);
    auto Rect = [&Hud](float X,float Y,float W,float H,FLinearColor Ink) { Hud.DrawRect(Ink,X,Y,W,H); };
    // Sizes are cap heights on the design sheet; Slate fonts stay sharp at any scale.
    // A runtime font asset, so every size is rasterised sharply.
    const UFont* Face = LoadObject<UFont>(nullptr,TEXT("/Engine/EngineFonts/Roboto.Roboto"));
    auto Text = [&Canvas,U,Face](const FString& Value,float X,float Y,float Size,FLinearColor Ink,
        bool Bold=false,bool Centre=false)
    {
        FCanvasTextItem Item(FVector2D(X,Y),FText::FromString(Value),
            FSlateFontInfo(Face,FMath::Max(7,FMath::RoundToInt(Size*U)),Bold ? TEXT("Bold") : TEXT("Regular")),Ink);
        Item.bCentreX = Centre;
        Item.bCentreY = true;
        Canvas.DrawItem(Item);
    };

    Rect(0,0,Width,Height,Colour(9,11,15,222));
    // Navigation bar with the page names across the top.
    Rect(0,0,Width,96*U,Colour(0,0,0,150));
    Rect(0,96*U,Width,FMath::Max(1.f,U),Well);
    const float Centre = Width/2;
    const float TabWidth = FMath::Min(172.f,1880.f/Pages.Num())*U;
    TabAreas.Reset();
    for (int32 I=0; I<Pages.Num(); ++I)
    {
        const float Left = Centre+(I-Pages.Num()*.5f)*TabWidth;
        TabAreas.Emplace(FVector2D(Left,0),FVector2D(Left+TabWidth,96*U));
        if (I==Page)
        {
            Rect(Left,0,TabWidth,96*U,Faint);
            Rect(Left+18*U,91*U,TabWidth-36*U,5*U,Accent);
        }
        Text(Pages[I].Title.ToUpper(),Left+TabWidth/2,48*U,Pages.Num()>11 ? 15 : 17,I==Page ? White : Grey,true,true);
    }

    const float Column = 1120*U, Left = Centre-Column/2;
    Text(Pages[Page].Title.ToUpper()+(Pages[Page].Title.Len()>8 || Pages[Page].Title==TEXT("Race") || Pages[Page].Title==TEXT("Flight") ? TEXT("") : TEXT(" SETTINGS")),Left,142*U,14,Accent,true);
    Rect(Left,166*U,Column,FMath::Max(1.f,U),Well);

    const auto& Items = Pages[Page].Items;
    RowAreas.Reset();
    LessAreas.Init(FBox2D(ForceInit),Items.Num());
    MoreAreas.Init(FBox2D(ForceInit),Items.Num());
    TrackAreas.Init(FBox2D(ForceInit),Items.Num());
    auto Area = [](float X,float Y,float W,float H) { return FBox2D(FVector2D(X,Y),FVector2D(X+W,Y+H)); };
    // Long pages stand closer together, clear of the key hints.
    const float Pitch = FMath::Min(55.f,826.f/FMath::Max(1,Items.Num()));
    for (int32 I=0; I<Items.Num(); ++I)
    {
        const FItem& Item = Items[I];
        const float Top = (180+I*Pitch)*U, Tall = (Pitch-4)*U, Mid = Top+Tall/2;
        const bool Chosen = I==Row;
        RowAreas.Add(Area(Left,Top,Column,Tall));
        Rect(Left,Top,Column,Tall,Chosen ? Lit : Faint);
        if (Chosen) Rect(Left,Top,4*U,Tall,Accent);
        if (Item.Action)
        {
            Text(Item.Label.ToUpper(),Centre,Mid,15,Chosen ? Accent : White,true,true);
            continue;
        }
        Text(Item.Label,Left+26*U,Mid,15,Chosen ? White : Colour(205,210,217));
        if (!Item.Value) continue;
        const float Control = Left+Column-500*U, Span = 476*U;
        if (!Item.Change)
        {
            Text(Item.Value(),Control,Mid,14,Grey);
        }
        else if (Item.Switch)
        {
            const bool On = Item.Switch();
            const float Half = Span/2;
            Rect(Control,Top+9*U,Span,Tall-18*U,Colour(0,0,0,110));
            Rect(Control+(On ? Half : 0),Top+9*U,Half,Tall-18*U,On ? Accent : Colour(92,99,110));
            Text(TEXT("OFF"),Control+Half*.5f,Mid,13,On ? Grey : White,true,true);
            Text(TEXT("ON"),Control+Half*1.5f,Mid,13,On ? Colour(20,16,8) : Grey,true,true);
        }
        else if (Item.Fraction)
        {
            const float Track = 360*U, Along = FMath::Clamp(Item.Fraction(),0.f,1.f);
            TrackAreas[I] = Area(Control,Top+6*U,Track,Tall-12*U);
            Rect(Control,Mid-3*U,Track,6*U,Well);
            Rect(Control,Mid-3*U,Track*Along,6*U,Accent);
            Rect(Control+Track*Along-5*U,Mid-12*U,10*U,24*U,White);
            Text(Item.Value(),Control+Track+68*U,Mid,14,White,true,true);
        }
        else
        {
            LessAreas[I] = Area(Control,Top,56*U,Tall);
            MoreAreas[I] = Area(Control+Span-56*U,Top,56*U,Tall);
            Rect(Control,Top+7*U,Span,Tall-14*U,Colour(0,0,0,110));
            Text(TEXT("\u2039"),Control+28*U,Mid-2*U,24,Chosen ? Accent : Grey,true,true);
            Text(TEXT("\u203A"),Control+Span-28*U,Mid-2*U,24,Chosen ? Accent : Grey,true,true);
            Text(Item.Value(),Control+Span/2,Mid,14,White,true,true);
        }
    }

    if (Pages[Page].Title==TEXT("Wheel") || Pages[Page].Title==TEXT("Yoke"))
        Text(FControllers::Get().Asking() ? TEXT("Move or press the control now.   Esc skips it.") : TEXT("Enter assigns a control, the left arrow clears it."),Left+420*U,142*U,13,FControllers::Get().Asking() ? Accent : Grey);

    // Key hints along the bottom.
    Rect(0,Height-64*U,Width,64*U,Colour(0,0,0,150));
    const TCHAR* Hints[][2] = { {TEXT("\u2191 \u2193"),TEXT("Select")}, {TEXT("\u2190 \u2192"),TEXT("Change")},
        {TEXT("Q  E"),TEXT("Page")}, {TEXT("ENTER"),TEXT("Confirm")}, {TEXT("ESC"),TEXT("Back")} };
    float X = Left;
    for (const auto& Hint : Hints)
    {
        Rect(X,Height-47*U,72*U,30*U,Well);
        Text(Hint[0],X+36*U,Height-32*U,11,White,true,true);
        Text(Hint[1],X+84*U,Height-32*U,12,Grey);
        X += 228*U;
    }
}
