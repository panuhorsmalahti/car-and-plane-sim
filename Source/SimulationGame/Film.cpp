#include "Film.h"
#include "Airliner.h"
#include "AirframeSound.h"
#include "CarDamage.h"
#include "SynthSound.h"
#include "Helsinki.h"
#include "HelsinkiTraffic.h"
#include "Race.h"
#include "SimGameMode.h"
#include "SimSettings.h"
#include "Skyline.h"
#include "SkylineSound.h"
#include "TireScreechSound.h"
#include "TurbofanSound.h"
#include "Camera/CameraComponent.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Modules/ModuleManager.h"
#include "Scalability.h"
#include "Tasks/Task.h"
#include "UnrealClient.h"
#include "UObject/UObjectIterator.h"

namespace
{
    constexpr int32 FilmRate = 60;
    double Ease(double T) { T = FMath::Clamp(T,0.,1.); return T*T*(3-2*T); }
}

AFilm::AFilm(const FObjectInitializer& Init) : Super(Init)
{
    PrimaryActorTick.bCanEverTick = true;
    // After the physics and before the view is worked out: the picture never trails its subject.
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    GetCameraComponent()->bConstrainAspectRatio = false;
}

bool UFilmTile::ModifyCamera(float Seconds,FMinimalViewInfo& View)
{
    if (Part>=1) return false;
    View.FOV = FMath::RadiansToDegrees(2*FMath::Atan(FMath::Tan(FMath::DegreesToRadians(View.FOV)/2)*Part));
    View.OffCenterProjectionOffset = Centre/Part;
    return false;
}

void AFilm::BeginPlay()
{
    Super::BeginPlay();
    PC = GetWorld()->GetFirstPlayerController();
    Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    Car = PC ? Cast<ASkyline>(PC->GetPawn()) : nullptr;
    Jet = PC ? Cast<AAirliner>(PC->GetPawn()) : nullptr;
    if (!Game || !(Car || Jet)) { UE_LOG(LogTemp,Error,TEXT("Film needs a car or an aircraft to start in")); return; }
    FString Scene;
    FParse::Value(FCommandLine::Get(),TEXT("Film="),Scene);
    int32 End;
    if (Scene.FindChar(TEXT('?'),End)) Scene.LeftInline(End);
    Folder = FPaths::ProjectSavedDir()/TEXT("Film")/Scene;
    Stills = FParse::Param(FCommandLine::Get(),TEXT("FilmStills"));
    Game->Weather.Mode = FSimWeather::Clear;
    if (Scene==TEXT("studio")) Studio();
    else if (Scene==TEXT("city")) City();
    else if (Scene==TEXT("weather")) Weather();
    else if (Scene==TEXT("race")) Race();
    else if (Scene==TEXT("crash")) Crash();
    else if (Scene==TEXT("fly")) Fly();
    else if (Scene==TEXT("inspect")) Inspect();
    else if (Scene==TEXT("jet")) InspectJet();
    else if (Scene==TEXT("car")) InspectCar();
    else if (Scene==TEXT("world")) InspectWorld();
    else if (Scene==TEXT("pirkkala")) Pirkkala();
    else if (Scene==TEXT("portrait")) Portrait();
    else if (Scene==TEXT("people")) People();
    FString Only;
    if (FParse::Value(FCommandLine::Get(),TEXT("FilmShots="),Only,false))
    {
        TArray<FString> Names;
        Only.ParseIntoArray(Names,TEXT(","));
        Shots.RemoveAll([&](const FShot& Shot) { return !Names.Contains(Shot.Name); });
    }
    // The best the engine has, for this run only: the player's levels go back before the engine saves them.
    Levels = Scalability::GetQualityLevels();
    // Except for the inspections, which show what the player gets.
    const bool Checking = Scene==TEXT("inspect") || Scene==TEXT("jet") || Scene==TEXT("car") || Scene==TEXT("world") || Scene==TEXT("pirkkala") || Scene==TEXT("people");
    if (!Checking || FParse::Param(FCommandLine::Get(),TEXT("FilmBest")))
    {
        Scalability::FQualityLevels Best;
        Best.SetFromSingleQualityLevel(4);
        Best.ResolutionQuality = 100;
        // The highest level always has Lumen: one below it where a shot asks for none.
        float Bounce = 1;
        if (FParse::Value(FCommandLine::Get(),TEXT("FilmLight="),Bounce) && Bounce<.5f) Best.GlobalIlluminationQuality = Best.ReflectionQuality = 3;
        Scalability::SetQualityLevels(Best);
    }
    // How light bounces, for this run only.
    FParse::Value(FCommandLine::Get(),TEXT("FilmLight="),FSimSettings::Get().Light);
    Pending = MakeShared<TAtomic<int32>>(0);
    FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
    UGameViewportClient::OnScreenshotCaptured().AddUObject(this,&AFilm::Picture);
    FApp::SetUseFixedTimeStep(true);
    Fixed = true;
}

void AFilm::EndPlay(const EEndPlayReason::Type Reason)
{
    UGameViewportClient::OnScreenshotCaptured().RemoveAll(this);
    while (Pending && Pending->Load()>0) FPlatformProcess::Sleep(.01f);
    if (Fixed)
    {
        FApp::SetUseFixedTimeStep(false);
        Scalability::SetQualityLevels(Levels);
    }
    Super::EndPlay(Reason);
}

AFilm::FShot& AFilm::Add(const TCHAR* Name,double Length,TFunction<void(double)> Frame)
{
    FShot& Shot = Shots.AddDefaulted_GetRef();
    Shot.Name = Name;
    Shot.Length = Length;
    Shot.Frame = MoveTemp(Frame);
    return Shot;
}

void AFilm::NextShot()
{
    if (!Shots.IsValidIndex(++Current))
    {
        while (Pending->Load()>0) FPlatformProcess::Sleep(.01f);
        Scalability::SetQualityLevels(Levels);
        UE_LOG(LogTemp,Display,TEXT("Film finished"));
        FPlatformMisc::RequestExit(false);
        return;
    }
    FShot& Shot = Shots[Current];
    const FString Place = Folder/Shot.Name;
    IFileManager::Get().DeleteDirectory(*Place,false,true);
    IFileManager::Get().MakeDirectory(*Place,true);
    Recorded = 0;
    Mixed.Reset();
    FSimSettings::Get().Hud = Shot.Hud;
    FSimSettings::Get().ControlHints = false;
    FSimSettings::Get().Mirrors = true;
    // Rain and the race lights are drawn with the instruments, the tower's messages too.
    PC->MyHUD->bShowHUD = Shot.Hud || Car;
    Adapt(0);
    if (Shot.Begin) Shot.Begin();
    Waiting = true;
    Waited = 0;
}

void AFilm::FinishShot()
{
    const FShot& Shot = Shots[Current];
    UE_LOG(LogTemp,Display,TEXT("Film shot %s: %d frames"),*Shot.Name,Recorded);
    if (Stills) return;
    TArray<uint8> Wave;
    auto Put = [&](auto Number) { Wave.Append(reinterpret_cast<const uint8*>(&Number),sizeof(Number)); };
    const uint32 Bytes = Mixed.Num()*2;
    Wave.Append(reinterpret_cast<const uint8*>("RIFF"),4); Put(uint32(36+Bytes));
    Wave.Append(reinterpret_cast<const uint8*>("WAVEfmt "),8);
    Put(uint32(16)); Put(uint16(1)); Put(uint16(1)); Put(uint32(48000)); Put(uint32(96000)); Put(uint16(2)); Put(uint16(16));
    Wave.Append(reinterpret_cast<const uint8*>("data"),4); Put(Bytes);
    for (float S : Mixed) Put(int16(FMath::Clamp(S,-32000.f,32000.f)));
    FFileHelper::SaveArrayToFile(Wave,*(Folder/Shot.Name/TEXT("sound.wav")));
}

void AFilm::Draw(bool World)
{
    GetWorld()->GetGameViewport()->bDisableWorldRendering = !World;
    // Nothing is drawn while waiting for the right moment, and time may go in longer steps.
    FApp::SetFixedDeltaTime(World ? 1./FilmRate : 1./30);
}

void AFilm::Tick(float Seconds)
{
    Super::Tick(Seconds);
    if (!Game || !(Car || Jet)) return;
    if (GetWorld()->GetTimeSeconds()<2) { Draw(false); return; }
    if (Current<0) NextShot();
    if (!Shots.IsValidIndex(Current)) return;
    if (Driving) Drive(Seconds);
    FShot& Shot = Shots[Current];
    if (Waiting)
    {
        Waited += Seconds;
        const bool Go = !Shot.Ready || Shot.Ready();
        Draw(Go);
        if (Go || Waited>400)
        {
            if (!Go) UE_LOG(LogTemp,Error,TEXT("Film shot %s never came"),*Shot.Name);
            Waiting = false;
            Clock = -Shot.Settle;
            GetWorldSettings()->SetTimeDilation(Shot.Slow);
        }
        else return;
    }
    if (Shot.Frame) Shot.Frame(Clock);
    const bool Roll = Clock>=-1e-6;
    Sound(Roll);
    if (Roll)
    {
        if (!Recorded) UE_LOG(LogTemp,Display,TEXT("Film light %s: %.1f lux, EV %.1f, unit %.6f, lamp %.3f, eye %+.2f"),*Shot.Name,Game->Sight.Lux,FEyesight::Exposure(Game->Sight.Lux),Game->Sight.Unit,Game->Sight.Lamp,Game->Sight.Stops);
        if (!Stills || Recorded%30==0) FScreenshotRequest::RequestScreenshot(false);
        ++Recorded;
    }
    Clock += 1./FilmRate;
    if (Clock>=Shot.Length-1e-6)
    {
        FinishShot();
        GetWorldSettings()->SetTimeDilation(1);
        NextShot();
    }
}

void AFilm::Picture(int32 Width,int32 Height,const TArray<FColor>& Colours)
{
    // The picture belongs to the frame counted last; after the final one the next shot is already up.
    static FString Place;
    static int32 Number = 0;
    const bool Turned = Recorded==0 && Current>0;
    // The film's very last picture arrives when there is no next shot.
    Place = Folder/Shots[Turned ? Current-1 : FMath::Min(Current,Shots.Num()-1)].Name;
    Number = Turned ? Number+(Stills ? 30 : 1) : Recorded;
    while (Pending->Load()>24) FPlatformProcess::Sleep(.002f);
    ++*Pending;
    UE::Tasks::Launch(TEXT("FilmFrame"),[Counter=Pending,Colours,Width,Height,File=FString::Printf(TEXT("%s/%05d.jpg"),*Place,Number)]
    {
        auto Image = FModuleManager::GetModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper")).CreateImageWrapper(EImageFormat::JPEG);
        if (Image->SetRaw(Colours.GetData(),Colours.Num()*sizeof(FColor),Width,Height,ERGBFormat::BGRA,8))
        {
            const TArray64<uint8> Data = Image->GetCompressed(97);
            FFileHelper::SaveArrayToFile(Data,*File);
        }
        --*Counter;
    });
}

// Asks every generator in the world for exactly one frame of sound, with the values the game just set.
// Run with -nosound, so that the audio thread is not asking as well.
void AFilm::Sound(bool Keep)
{
    if (Stills) return;
    constexpr int32 Count = 48000/FilmRate;
    float Mix[Count] = {};
    TArray<uint8> Raw;
    const bool Watching = PC->GetViewTarget()==this;
    const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
    auto Ask = [&](USoundWaveProcedural& Source,const AActor* Holder,double Near)
    {
        // The player's own machine is always at full volume in the game; a camera away from it hears less.
        double Gain = 1;
        if (Watching && Holder==PC->GetPawn()) Gain = 1/(1+FMath::Square(FMath::Max(0.,FVector::Dist(Eye,Holder->GetActorLocation())/100-Near)/(Near*2.2)));
        Gain *= FSoundStage::Level(&Source);
        Raw.Reset();
        Source.OnGeneratePCMAudio(Raw,Count*Source.NumChannels);
        const int16* Samples = reinterpret_cast<const int16*>(Raw.GetData());
        const int32 Wide = Source.NumChannels;
        for (int32 I=0; I<FMath::Min(Count,Raw.Num()/2/Wide); ++I) Mix[I] += (Wide==2 ? .5f*(Samples[2*I]+Samples[2*I+1]) : Samples[I])*Gain;
    };
    for (TObjectIterator<USoundWaveProcedural> It; It; ++It)
    {
        USoundWaveProcedural& Source = **It;
        if (Source.IsTemplate() || Source.GetWorld()!=GetWorld()) continue;
        const AActor* Holder = Source.GetTypedOuter<AActor>();
        if (!Holder) continue;
        if (Source.IsA<UTurbofanSound>() || Source.IsA<UAirframeSound>()) Ask(Source,Holder,70);
        else if (Source.IsA<UCockpitSound>()) { if (!Watching && Holder==PC->GetPawn()) Ask(Source,Holder,70); }
        else if (Source.IsA<USkylineSound>() || Source.IsA<UTireScreechSound>() || Source.IsA<UCrashSound>() || Source.IsA<URideSound>()) Ask(Source,Holder,9);
        else if (Source.IsA<UPasserSound>() || Source.IsA<UOutdoorSound>()) Ask(Source,nullptr,9);
    }
    if (Keep) Mixed.Append(Mix,Count);
}

void AFilm::Look(FVector From,FVector To,double Fov)
{
    SetActorLocationAndRotation(From,(To-From).Rotation());
    GetCameraComponent()->SetFieldOfView(Fov);
}

void AFilm::Mine()
{
    if (auto* Eyes = PC->GetPawn()->FindComponentByClass<UCameraComponent>())
        GetCameraComponent()->PostProcessSettings = Eyes->PostProcessSettings;
    PC->SetViewTargetWithBlend(this);
    PC->PlayerCameraManager->SetGameCameraCutThisFrame();
}

void AFilm::Adapt(float Stops)
{
    // The game opens the eye by about half a stop in a cabin; pictures ask for a little more.
    Game->Sight.Extra = FMath::Max(0.f,Stops-.45f);
}

void AFilm::Cut(AActor* Subject)
{
    PC->SetViewTargetWithBlend(Subject);
    PC->PlayerCameraManager->SetGameCameraCutThisFrame();
}

double AFilm::Floor(FVector Where) const
{
    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(FilmFloor),false,PC->GetPawn());
    return GetWorld()->LineTraceSingleByChannel(Hit,Where+FVector(0,0,3000),Where-FVector(0,0,8000),ECC_Visibility,Query) ? Hit.ImpactPoint.Z : 0;
}

FVector AFilm::Side(const AActor& Of,FVector Offset) const
{
    return Of.GetActorLocation()+FRotator(0,Of.GetActorRotation().Yaw,0).RotateVector(Offset);
}

void AFilm::Key(FKey Button)
{
    for (EInputEvent Event : {IE_Pressed,IE_Released})
        PC->InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),Button,Event,
            Event==IE_Pressed ? 1.f : 0.f,false,FPlatformTime::Cycles64()));
}

void AFilm::SetOff(int32 From,double Speed)
{
    Along = From;
    const FVector Way = (Road[From+1]-Road[From]).GetSafeNormal();
    Car->PlaceAt(FTransform(Way.Rotation(),Road[From]+FVector(0,0,62)));
    CastChecked<UBoxComponent>(Car->GetRootComponent())->SetPhysicsLinearVelocity(Way*Speed*100);
    Car->Drive->SetTargetGear(Speed>20 ? 4 : Speed>11 ? 3 : 2,true);
    Driving = true;
}

void AFilm::Drive(double Seconds)
{
    if (Road.Num()<2) return;
    const FVector Here = Car->GetActorLocation();
    const double V = Car->Drive->GetForwardSpeed()*.01;
    while (Along+1<Road.Num() && FVector::DistSquared2D(Road[Along+1],Here)<FVector::DistSquared2D(Road[Along],Here)) ++Along;
    auto Ahead = [&](double Metres)
    {
        int32 I = Along;
        for (; I+1<Road.Num() && Metres>0; ++I) Metres -= FVector::Dist2D(Road[I],Road[I+1])/100;
        return I;
    };
    const FVector Aim = Car->GetActorTransform().InverseTransformPosition(Road[Ahead(3.5+.42*V)]);
    const double Angle = FMath::RadiansToDegrees(FMath::Atan2(2*266.5*Aim.Y,Aim.SizeSquared2D()))*(1+.0009*V*V);
    const double Lock = 33*Car->Drive->SteeringSetup.SteeringCurve.GetRichCurveConst()->Eval(V*2.23694f);
    // Slow down for the bends in the next fifty metres.
    double Limit = Pace;
    for (int32 I=Along; I<Ahead(50) && I+4<Road.Num(); ++I)
    {
        const double Turn = FMath::Abs(FMath::FindDeltaAngleRadians((Road[I+2]-Road[I]).HeadingAngle(),(Road[I+4]-Road[I+2]).HeadingAngle()));
        const double Radius = FVector::Dist2D(Road[I],Road[I+2])/100/FMath::Max(Turn,1e-4);
        Limit = FMath::Min(Limit,FMath::Sqrt(4.2*Radius+2*3.2*FVector::Dist2D(Road[I],Here)/100));
    }
    if (Ahead(V*V/7+4)>=Road.Num()-1) Limit = 0;
    auto& Pilot = Car->Pilot;
    Pilot.On = true;
    Pilot.Steer = FMath::FInterpTo(Pilot.Steer,float(FMath::Sign(Angle)*FMath::Sqrt(FMath::Min(1.,FMath::Abs(Angle)/FMath::Max(Lock,1.)))),Seconds,14.f);
    Pilot.Throttle = FMath::FInterpTo(Pilot.Throttle,float(FMath::Clamp((Limit-V)*.35+.12,0.,.85)),Seconds,6.f);
    Pilot.Brake = FMath::FInterpTo(Pilot.Brake,float(FMath::Clamp((V-Limit-.6)*.16,0.,.7)),Seconds,8.f);
    if (Pilot.Brake>.03f) Pilot.Throttle = 0;
    const int32 Gear = Car->Drive->GetTargetGear();
    if (Gear!=Car->Drive->GetCurrentGear()) return;
    auto Revs = [&](int32 In) { return FMath::Abs(V)*Car->Drive->TransmissionSetup.GetGearRatio(In)*60/(2*PI*.3266); };
    const double Top = 3300+3600*Pilot.Throttle;
    if (Gear<1) Car->Drive->SetTargetGear(1,true);
    else if (Gear<6 && Revs(Gear)>Top) Car->Drive->SetTargetGear(Gear+1,false);
    else if (Gear>1 && Revs(Gear-1)<Top*.72) Car->Drive->SetTargetGear(Gear-1,false);
}
