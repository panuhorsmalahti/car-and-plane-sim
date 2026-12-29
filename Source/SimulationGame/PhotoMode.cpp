#include "PhotoMode.h"
#include "SimGameMode.h"
#include "SimSettings.h"
#include "Camera/CameraComponent.h"
#include "CanvasItem.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/Engine.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"
#include "TextureResource.h"
#include "UnrealClient.h"

namespace
{
    IConsoleVariable* BlurQuality() { return IConsoleManager::Get().FindConsoleVariable(TEXT("r.DepthOfFieldQuality")); }
}

APhotoMode::APhotoMode(const FObjectInitializer& Init) : Super(Init)
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bTickEvenWhenPaused = true;
    GetCameraComponent()->bConstrainAspectRatio = false;
    const float Fresh[Dials] = {35,4,0,0,0,.3f,.06f,.38f,0};
    for (int32 I=0; I<Dials; ++I) Values[I] = Fresh[I];
}

bool APhotoMode::Begin(ASimGameMode& Game)
{
    auto* PC = Game.GetWorld()->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager || !PC->GetPawn()) return false;
    auto* Photo = Game.GetWorld()->SpawnActor<APhotoMode>();
    if (!Photo) return false;
    Photo->Game = &Game;
    Photo->PC = PC;
    // It starts as the view that was there.
    const auto& Eyes = *PC->PlayerCameraManager;
    Photo->Home = Eyes.GetCameraLocation();
    Photo->Aim = Eyes.GetCameraRotation();
    Photo->Values[Tilt] = Photo->Aim.Roll;
    Photo->Values[Focal] = FMath::Clamp(Sensor/2/FMath::Tan(FMath::DegreesToRadians(Eyes.GetFOVAngle()/2)),14.f,300.f);
    Photo->SetActorLocationAndRotation(Photo->Home,Photo->Aim);
    if (const auto* Own = PC->GetPawn()->FindComponentByClass<UCameraComponent>())
        Photo->GetCameraComponent()->PostProcessSettings = Own->PostProcessSettings;
    if (auto* Quality = BlurQuality())
    {
        Photo->Blur = Quality->GetInt();
        if (Photo->Blur<2) Quality->Set(2,ECVF_SetByScalability);
    }
    if (FApp::CanEverRender())
    {
        // A few pixels in the middle of the view tell how far away the subject is.
        Photo->Depth = NewObject<UTextureRenderTarget2D>(Photo);
        Photo->Depth->InitCustomFormat(4,4,PF_A32B32G32R32F,true);
        Photo->Finder = NewObject<USceneCaptureComponent2D>(Photo);
        Photo->Finder->SetupAttachment(Photo->GetRootComponent());
        Photo->Finder->CaptureSource = SCS_SceneDepth;
        Photo->Finder->TextureTarget = Photo->Depth;
        Photo->Finder->bCaptureEveryFrame = Photo->Finder->bCaptureOnMovement = false;
        Photo->Finder->FOVAngle = .3f;
        Photo->Finder->ShowFlags.SetLighting(false);
        Photo->Finder->ShowFlags.SetAtmosphere(false);
        Photo->Finder->RegisterComponent();
    }
    // Pictures get the full render scale: nothing moves, so there is no frame rate to hold.
    if (GEngine) GEngine->PauseDynamicResolution();
    UGameplayStatics::SetGamePaused(&Game,true);
    PC->SetViewTarget(Photo);
    Photo->Apply();
    Game.Photo = Photo;
    return true;
}

void APhotoMode::End()
{
    if (PC)
    {
        if (PC->GetPawn()) PC->SetViewTarget(PC->GetPawn());
        PC->PlayerCameraManager->SetGameCameraCutThisFrame();
    }
    if (auto* Quality = BlurQuality(); Quality && Blur<2) Quality->Set(Blur,ECVF_SetByScalability);
    if (GEngine) GEngine->ResumeDynamicResolution();
    if (Game)
    {
        Game->Sight.Extra = 0;
        Game->Photo = nullptr;
        UGameplayStatics::SetGamePaused(Game,false);
    }
    Destroy();
}

void APhotoMode::Turn(EDial Dial,float Steps)
{
    float& V = Values[Dial];
    switch (Dial)
    {
    // A lens zooms by shares of its length, and so does focus.
    case Focal: V = FMath::Clamp(V*FMath::Pow(1.08f,Steps),14.f,300.f); break;
    case Aperture: V = FMath::Clamp(V*FMath::Pow(2.f,Steps/6),1.2f,22.f); break;
    case Focus:
        AutoFocus = false;
        Distance = FMath::Clamp(Distance*FMath::Pow(1.04f,Steps),20.f,200000.f);
        break;
    case Exposure: V = FMath::Clamp(V+Steps/6,-3.f,3.f); break;
    case Tilt: V = FMath::Clamp(V+Steps,-90.f,90.f); break;
    case Guides: if (Steps!=0) V = V>.5f ? 0 : 1; break;
    default: V = FMath::Clamp(V+Steps*.05f,0.f,1.f);
    }
}

void APhotoMode::Measure()
{
    const double Now = FPlatformTime::Seconds();
    if (!AutoFocus || !Finder || Now-Measured<.12) return;
    Measured = Now;
    Finder->CaptureScene();
    TArray<FLinearColor> Pixels;
    if (auto* From = Depth->GameThread_GetRenderTargetResource(); From && From->ReadLinearColorPixels(Pixels) && Pixels.Num())
    {
        float Near = 200000;
        for (const FLinearColor& P : Pixels) if (P.R>5) Near = FMath::Min(Near,P.R);
        Distance = Near;
    }
}

void APhotoMode::Apply()
{
    auto* Lens = GetCameraComponent();
    Aim.Roll = Values[Tilt];
    SetActorRotation(Aim);
    Lens->SetFieldOfView(Angle(Values[Focal]));
    auto& Look = Lens->PostProcessSettings;
#define SET(Name,Value) Look.bOverride_##Name = true; Look.Name = Value
    SET(DepthOfFieldSensorWidth,Sensor);
    SET(DepthOfFieldFstop,Values[Aperture]);
    SET(DepthOfFieldMinFstop,1.2f);
    SET(DepthOfFieldBladeCount,7);
    SET(DepthOfFieldFocalDistance,Distance);
    SET(VignetteIntensity,Values[Vignette]);
    SET(FilmGrainIntensity,Values[Grain]);
    SET(BloomIntensity,Values[Glow]);
    SET(MotionBlurAmount,0.f);
#undef SET
}

void APhotoMode::Tick(float)
{
    Super::Tick(0);
    if (!Game || !PC) return;
    const float Dt = FMath::Min(.1,FApp::GetDeltaTime());
    // The panel goes for the two frames in which the picture is taken.
    if (Shutter>0 && --Shutter==1) FScreenshotRequest::RequestScreenshot(Saved,false,false);

    float X = 0, Y = 0;
    PC->GetInputMouseDelta(X,Y);
    const auto& Set = FSimSettings::Get();
    // A long lens turns slowly.
    const float Gain = Set.Sensitivity*FMath::Clamp(Angle(Values[Focal])/80,.03f,1.2f)*2.2f;
    Aim.Yaw += X*Gain;
    Aim.Pitch = FMath::Clamp(Aim.Pitch+Y*Gain*(Set.InvertY ? -1 : 1),-89.,89.);

    auto Down = [this](FKey Key) { return PC->IsInputKeyDown(Key) ? 1. : 0.; };
    auto Struck = [this](FKey Key) { return PC->WasInputKeyJustPressed(Key); };
    const FRotator Level(Aim.Pitch,Aim.Yaw,0);
    const FVector Wish = Level.RotateVector(FVector(Down(EKeys::W)-Down(EKeys::S),Down(EKeys::D)-Down(EKeys::A),0))
        +FVector(0,0,Down(EKeys::E)-Down(EKeys::Q));
    const double Speed = 280*(Down(EKeys::LeftShift) ? 5 : Down(EKeys::LeftControl) ? .15 : 1);
    Pace = FMath::VInterpTo(Pace,Wish.GetClampedToMaxSize(1)*Speed,Dt,9);
    FVector To = GetActorLocation()+Pace*Dt;
    To = Home+(To-Home).GetClampedToMaxSize(Reach);
    // Never under the ground, nor through it.
    FHitResult Hit;
    if (GetWorld()->LineTraceSingleByObjectType(Hit,To+FVector(0,0,60),To-FVector(0,0,12),FCollisionObjectQueryParams(ECC_WorldStatic),
        FCollisionQueryParams(SCENE_QUERY_STAT(PhotoFloor),true)) && Hit.ImpactNormal.Z>.5 && !Hit.bStartPenetrating)
        To.Z = FMath::Max(To.Z,Hit.ImpactPoint.Z+12);
    SetActorLocation(To);

    if (Struck(EKeys::Up)) Row = (Row+Dials-1)%Dials;
    if (Struck(EKeys::Down)) Row = (Row+1)%Dials;
    const EDial Dial = EDial(Row);
    const float Way = Down(EKeys::Right)-Down(EKeys::Left);
    if (Struck(EKeys::Right) || Struck(EKeys::Left)) { Turn(Dial,Way); Held = 0; }
    else if (Way!=0 && Dial!=Guides && (Held += Dt)>.3) Turn(Dial,Way*Dt*14);
    if (Struck(EKeys::MouseScrollUp)) Turn(Focal,1.5f);
    if (Struck(EKeys::MouseScrollDown)) Turn(Focal,-1.5f);
    if (Struck(EKeys::F)) AutoFocus = !AutoFocus;
    if (Struck(EKeys::H)) Hidden = !Hidden;
    if (Struck(EKeys::R)) Values[Tilt] = 0;
    if (Struck(EKeys::LeftMouseButton) || Struck(EKeys::Enter) || Struck(EKeys::SpaceBar)) Shoot();

    Measure();
    Apply();
    // The game's own meter stands still while it is paused.
    Game->Sight.Extra = Values[Exposure];
    Game->Sight.Meter(*Game);
    if (Game->Grade) Game->Sight.Advance(Dt,*Game->Grade);
    // The engine leaves the view alone in a paused game.
    PC->UpdateCameraManager(Dt);
}

void APhotoMode::Shoot()
{
    if (Shutter) return;
    const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Photos"));
    IFileManager::Get().MakeDirectory(*Folder,true);
    Saved = Folder/FString::Printf(TEXT("Photo_%s.png"),*FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S_%s")));
    Shutter = 4;
    Flash = FPlatformTime::Seconds()+.1;
}

FString APhotoMode::Text(EDial Dial) const
{
    const float V = Values[Dial];
    switch (Dial)
    {
    case Focal: return FString::Printf(TEXT("%.0f mm"),V);
    case Aperture: return FString::Printf(TEXT("f/%.1f"),V);
    case Focus: return FString(AutoFocus ? TEXT("Auto  ") : TEXT("Manual  "))+(Distance<100000 ? FString::Printf(TEXT("%.1f m"),Distance/100) : FString(TEXT("far")));
    case Exposure: return FString::Printf(TEXT("%+.1f EV"),V);
    case Tilt: return FString::Printf(TEXT("%.0f\u00B0"),V);
    case Guides: return V>.5f ? TEXT("Thirds") : TEXT("Off");
    default: return FString::Printf(TEXT("%.0f %%"),V*100);
    }
}

void APhotoMode::Draw(AHUD& Hud,UCanvas& Canvas)
{
    if (Shutter) return;
    const float W = Canvas.SizeX, H = Canvas.SizeY, U = FMath::Min(W/1920,H/1080);
    auto Colour = [](uint8 R,uint8 G,uint8 B,uint8 A=255) { FLinearColor C = FLinearColor::FromSRGBColor(FColor(R,G,B)); C.A = A/255.f; return C; };
    const FLinearColor White = Colour(236,239,243), Grey = Colour(150,158,168), Accent = Colour(232,163,61);
    const UFont* Face = LoadObject<UFont>(nullptr,TEXT("/Engine/EngineFonts/Roboto.Roboto"));
    auto Write = [&](const FString& Value,float X,float Y,float Size,FLinearColor Ink,bool Bold=false,bool Centre=false)
    {
        const FSlateFontInfo Font(Face,FMath::Max(7,FMath::RoundToInt(Size*U)),Bold ? TEXT("Bold") : TEXT("Regular"));
        FCanvasTextItem Item(FVector2D(X,Y),FText::FromString(Value),Font,Ink);
        Item.bCentreY = true;
        Item.bCentreX = Centre;
        Canvas.DrawItem(Item);
    };
    if (Values[Guides]>.5f)
        for (int32 I=1; I<3; ++I)
        {
            Hud.DrawRect(Colour(255,255,255,70),W*I/3,0,1,H);
            Hud.DrawRect(Colour(255,255,255,70),0,H*I/3,W,1);
        }
    if (Hidden) return;
    // What auto focus is looking at.
    for (int32 S : {-1,1})
    {
        const FLinearColor Ink = AutoFocus ? Accent : Grey;
        Hud.DrawRect(Ink,W/2+S*24*U-(S>0 ? 0 : 2),H/2-14*U,2,28*U);
        for (int32 T : {-1,1}) Hud.DrawRect(Ink,W/2+(S>0 ? 16 : -24)*U,H/2+T*14*U-(T>0 ? 2 : 0),8*U,2);
    }
    const TCHAR* Names[] = {TEXT("Focal length"),TEXT("Aperture"),TEXT("Focus"),TEXT("Exposure"),TEXT("Tilt"),TEXT("Vignette"),TEXT("Film grain"),TEXT("Bloom"),TEXT("Guides")};
    const float Wide = 400*U, X = W-Wide-40*U, Top = 120*U, Tall = 46*U;
    Hud.DrawRect(Colour(9,11,15,205),X,Top-70*U,Wide,Tall*Dials+90*U);
    Hud.DrawRect(Accent,X+24*U,Top-52*U,40*U,4*U);
    Write(TEXT("PHOTO MODE"),X+24*U,Top-24*U,17,White,true);
    for (int32 I=0; I<Dials; ++I)
    {
        const float Y = Top+I*Tall;
        if (I==Row)
        {
            Hud.DrawRect(Colour(255,255,255,26),X,Y,Wide,Tall);
            Hud.DrawRect(Accent,X,Y,4*U,Tall);
        }
        Write(Names[I],X+24*U,Y+Tall/2,14,I==Row ? White : Colour(190,196,204));
        Write(Text(EDial(I)),X+Wide-92*U,Y+Tall/2,14,I==Row ? Accent : Grey,true,true);
    }
    Hud.DrawRect(Colour(0,0,0,150),0,H-52*U,W,52*U);
    Write(TEXT("WASD  Move     Q E  Down, up     Shift  Fast     Ctrl  Slow     Mouse  Aim     Wheel  Zoom     Arrows  Adjust     F  Auto focus     R  Level     H  Hide     Click  Take photo     Esc  Leave"),
        40*U,H-26*U,12,Colour(190,196,204));
    if (!Saved.IsEmpty() && FPlatformTime::Seconds()-Flash<4)
    {
        Hud.DrawRect(Colour(9,11,15,215),40*U,H-112*U,900*U,44*U);
        Write(TEXT("Saved  ")+Saved,58*U,H-90*U,12,White);
    }
}
