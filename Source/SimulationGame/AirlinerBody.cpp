#include "Airliner.h"
#include "AirframeHinges.h"
#include "Camera/CameraComponent.h"
#include "McpLayout.h"
#include "VehicleArt.h"
#include "SimGameMode.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "Engine/CanvasRenderTarget2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "CanvasItem.h"
#include "CanvasTypes.h"
#include "GlobalRenderResources.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/TextRenderComponent.h"
#include "Components/PointLightComponent.h"
#include "ProceduralMeshComponent.h"

namespace
{
    const FVector McpCenter(1482.0,0.0,133.7);
    const FVector McpUp(0.173648,0.0,0.984808);
    const FVector McpNormal(-0.984808,0.0,0.173648);
    constexpr double McpWidth = 78.0, McpHeight = 13.0;

    FVector McpPoint(double U,double V)
    {
        return McpCenter+FVector(0,1,0)*((U-.5)*McpWidth)+McpUp*((.5-V)*McpHeight)+McpNormal*.18;
    }

    // ---- Primary flight display overlay helpers (768 x 768 artwork coordinates).
    TArray<FVector2D> ClipHalfPlane(const TArray<FVector2D>& Poly,FVector2D Origin,FVector2D Normal)
    {
        TArray<FVector2D> Out;
        if (Poly.Num()<3) return Out;
        for (int I=0; I<Poly.Num(); ++I)
        {
            const FVector2D A=Poly[I], B=Poly[(I+1)%Poly.Num()];
            const float DA=FVector2D::DotProduct(A-Origin,Normal), DB=FVector2D::DotProduct(B-Origin,Normal);
            if (DA>=0) Out.Add(A);
            if ((DA>=0)!=(DB>=0))
            {
                const float T=DA/(DA-DB);
                Out.Add(A+(B-A)*T);
            }
        }
        return Out;
    }

    bool ClipSegment(FVector2D& A,FVector2D& B,float X0,float Y0,float X1,float Y1)
    {
        auto OutCode=[&](const FVector2D& P)
        {
            return (P.X<X0?1:0)|(P.X>X1?2:0)|(P.Y<Y0?4:0)|(P.Y>Y1?8:0);
        };
        int CA=OutCode(A), CB=OutCode(B);
        while (CA|CB)
        {
            if (CA&CB) return false;
            const int C=CA?CA:CB;
            const float DX=B.X-A.X, DY=B.Y-A.Y;
            FVector2D P;
            if (C&8) P={A.X+DX*(Y1-A.Y)/DY,Y1};
            else if (C&4) P={A.X+DX*(Y0-A.Y)/DY,Y0};
            else if (C&2) P={X1,A.Y+DY*(X1-A.X)/DX};
            else P={X0,A.Y+DY*(X0-A.X)/DX};
            if (C==CA) { A=P; CA=OutCode(A); } else { B=P; CB=OutCode(B); }
        }
        return true;
    }

    constexpr float FillLight = 2.9f;   // cd, by day

    void FillPolygon(UCanvas* Canvas,UTexture2D* White,const TArray<FVector2D>& Poly,const FLinearColor& Color)
    {
        if (!Canvas || !White || Poly.Num()<3) return;
        TArray<FCanvasUVTri> Tris;
        for (int I=1; I+1<Poly.Num(); ++I)
        {
            FCanvasUVTri& T=Tris.AddDefaulted_GetRef();
            T.V0_Pos=Poly[0]; T.V1_Pos=Poly[I]; T.V2_Pos=Poly[I+1];
            T.V0_UV=T.V1_UV=T.V2_UV=FVector2D::ZeroVector;
            T.V0_Color=T.V1_Color=T.V2_Color=Color;
        }
        Canvas->K2_DrawTriangle(White,Tris);
    }
}

void AAirliner::BuildJet()
{
    FVehicleArt Art;
    if (!ensureMsgf(Art.Read(TEXT("Airliner")),TEXT("Failed to load Airliner.vmesh"))) return;
    auto* Hull = GetRootComponent();
    TArray<TPair<FName,UMaterialInstanceDynamic*>> Mats;
    auto* Skin = Art.Mount(TEXT("Body"),Hull);
    BodyMesh = Art.Mount(TEXT("FlightDeck"),Hull,FVector::ZeroVector,FRotator::ZeroRotator,&Mats);
    Windshield = Art.Mount(TEXT("Windshield"),Hull);
    {
        TArray<TPair<FName,UMaterialInstanceDynamic*>> Panes;
        Art.Mount(TEXT("DeckGlass"),Hull,FVector::ZeroVector,FRotator::ZeroRotator,&Panes);
        DeckGlass.Fit(Panes,{TEXT("deck:glass")},{1535,140.5},{-.618,.786},1400);
        const FVector4f Reach[2] = {FVector4f(-69,1,6,60),FVector4f(69,1,6,60)};
        DeckGlass.SetWipers(Reach,{1.f,-1.f},0,52);
    }
    Rig.Build(Art,Wheels);
    Surfaces.Build(Art,Hull);
    BeaconLens = Art.Mount(TEXT("BeaconLit"),Hull);
    BeaconLens->SetVisibility(false);
    GearHandle = Art.Mount(TEXT("GearHandle"),Hull,{1491,19,77});
    BuildOverhead(Art);
    DeckMaterials = Mats.FilterByPredicate([](const auto& Pair)
    {
        const FString Finish = Pair.Key.ToString();
        return Finish.StartsWith(TEXT("scr:")) || Finish==TEXT("tex:OVERHEAD") || Finish==TEXT("tex:IRS") || Finish==TEXT("tex:GLAREL") ||
            Finish==TEXT("tex:GLARER") || Finish==TEXT("tex:QUAD") || Finish==TEXT("tex:AFT") || Finish==TEXT("tex:SIDEL") || Finish==TEXT("tex:SIDER");
    });
    FlapHandle = Art.Mount(TEXT("FlapHandle"),Hull,{1436,11.4,64.9});
    SpoilerHandle = Art.Mount(TEXT("SpoilerHandle"),Hull,{1437,-11.4,64.95});
    for (double Side : {-1.,1.})
    {
        FuelHandles.Add(Art.Mount(Side<0 ? TEXT("FuelHandleL") : TEXT("FuelHandleR"),Hull,{1408,Side*2.8,66.6}));
        TrimWheels.Add(Art.Mount(Side<0 ? TEXT("TrimWheelL") : TEXT("TrimWheelR"),Hull,{1421,Side*16.95,58}));
    }
    Tiller = Art.Mount(TEXT("Tiller"),Hull,{1470,-83.4,91});
    DownLocks = Art.Mount(TEXT("DownLocks"),Hull,{1491,19,106});
    ThrustLevers = Art.Mount(TEXT("ThrustLevers"),Hull,{1421,0,66});
    if (FApp::CanEverRender())
    {
        // Warm wash below the glare shield, confined to the instrument panel.
        for (double Y : {-55.,0.,55.})
        {
            auto* Lamp = NewObject<UPointLightComponent>(this);
            Lamp->SetupAttachment(Hull);
            Lamp->SetRelativeLocation({1453,Y,122});
            Lamp->SetMobility(EComponentMobility::Movable);
            Lamp->SetIntensityUnits(ELightUnits::Candelas);
            Lamp->SetIntensity(.38f);
            Lamp->SetLightColor(FLinearColor(1.f,.86f,.70f));
            Lamp->SetAttenuationRadius(72.f);
            Lamp->SetSourceRadius(5.f);
            Lamp->SetCastShadows(false);
            Lamp->RegisterComponent();
            DeckLights.Add(Lamp);
        }
        // Daylight bounced around the flight deck from the windows, which the
        // fixed cockpit exposure would otherwise leave far darker than the eye sees.
        for (double Y : {-48.,48.})
        {
            auto* Fill = NewObject<UPointLightComponent>(this);
            Fill->SetupAttachment(Hull);
            Fill->SetRelativeLocation({1370,Y,146});
            Fill->SetMobility(EComponentMobility::Movable);
            Fill->SetIntensityUnits(ELightUnits::Candelas);
            Fill->SetIntensity(FillLight);
            Fill->SetLightColor(FLinearColor(.86f,.91f,1.f));
            Fill->SetAttenuationRadius(230.f);
            Fill->SetSourceRadius(30.f);
            Fill->SetCastShadows(false);
            Fill->RegisterComponent();
            DaylightFill.Add(Fill);
        }
        WhiteTexture = LoadObject<UTexture2D>(nullptr,TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
        BindDisplay(Mats,TEXT("scr:PFD_L"),GET_FUNCTION_NAME_CHECKED(AAirliner,RenderPfdLeft),768);
        BindDisplay(Mats,TEXT("scr:PFD_R"),GET_FUNCTION_NAME_CHECKED(AAirliner,RenderPfdRight),768);
        BindDisplay(Mats,TEXT("scr:ND_L"),GET_FUNCTION_NAME_CHECKED(AAirliner,RenderNdLeft),768);
        BindDisplay(Mats,TEXT("scr:ND_R"),GET_FUNCTION_NAME_CHECKED(AAirliner,RenderNdRight),768);
        BindDisplay(Mats,TEXT("scr:EICAS"),GET_FUNCTION_NAME_CHECKED(AAirliner,RenderUpper),768);
        BindDisplay(Mats,TEXT("scr:AUX"),GET_FUNCTION_NAME_CHECKED(AAirliner,RenderLower),768);
        BindDisplay(Mats,TEXT("scr:STBY_ADI"),GET_FUNCTION_NAME_CHECKED(AAirliner,RenderStbyAdi),256);
        BindDisplay(Mats,TEXT("scr:STBY_ASI"),GET_FUNCTION_NAME_CHECKED(AAirliner,RenderAirspeed),256);
        BindDisplay(Mats,TEXT("scr:STBY_ALT"),GET_FUNCTION_NAME_CHECKED(AAirliner,RenderAltimeter),256);
        BindDisplay(Mats,TEXT("scr:CDUL"),GET_FUNCTION_NAME_CHECKED(AAirliner,RenderCduLeft),768);
        BindDisplay(Mats,TEXT("scr:CDUR"),GET_FUNCTION_NAME_CHECKED(AAirliner,RenderCduRight),768);
        BindDisplay(Mats,TEXT("scr:CLOCK"),GET_FUNCTION_NAME_CHECKED(AAirliner,RenderClock),256);
    }
    for (double S : {-1.,1.})
    {
        Fans.Add(Art.Mount(TEXT("Fan"),Hull,AirframeHinge::Fan*FVector(1,S,1)));
        Yokes.Add(Art.Mount(TEXT("Yoke"),Hull,{1458,S*53,89}));
    }
    YokeClip = Art.Mount(TEXT("YokeClip"),Hull,{1458,-53,89});
    auto AddText = [&](FVector Position,float Size,FColor Color)
    {
        auto* Text = NewObject<UTextRenderComponent>(this);
        Text->SetupAttachment(Hull);
        Text->SetHorizontalAlignment(EHTA_Center);
        Text->SetVerticalAlignment(EVRTA_TextCenter);
        Text->SetWorldSize(Size);
        Text->SetTextRenderColor(Color);
        Text->SetRelativeLocationAndRotation(Position,FRotator(0,180,0));
        Text->RegisterComponent();
        InstrumentsText.Add(Text);
        return Text;
    };
    const FColor White(235,242,245);
    Compass = AddText({1504.15,0,169.5},1.8f,FColor(247,175,63));
    for (const auto& Control : McpControls)
    {
        if (Control.Rotary)
            McpPointers.Add(Art.Mount(TEXT("McpPointer"),Hull,Control.Position));
        else
            McpLamps.Add(Art.Mount(TEXT("McpLamp"),Hull,Control.Position+McpUp*.63));
    }
    // Mode control panel LED windows, top row of the sloped MCP.
    for (const auto& Led : {TPair<double,double>(.080,.275),TPair<double,double>(.920,.275),
                            TPair<double,double>(.293,.275),TPair<double,double>(.432,.275),
                            TPair<double,double>(.557,.275),TPair<double,double>(.676,.275)})
    {
        const int Index = McpDisplays.Num();
        const float Size = Index==4 ? 1.92f : Index==5 ? 1.65f : 2.15f;
        McpDisplays.Add(AddText(McpPoint(Led.Key,Led.Value),Size,White));
    }
    TArray<USceneComponent*> Outside = {Skin,Windshield,BeaconLens}, All;
    Rig.Parts(Outside);
    Surfaces.Parts(Outside);
    for (const auto& Fan : Fans) Outside.Add(Fan);
    // An aircraft in service: oil, soot and dried rain in lines along the airflow (wet_vehicles.py).
    for (USceneComponent* Part : Outside)
    {
        if (auto* Mesh = Cast<UMeshComponent>(Part)) Mesh->SetCustomPrimitiveDataFloat(4,.55f);
        for (USceneComponent* Child : Part->GetAttachChildren()) if (auto* Mesh = Cast<UMeshComponent>(Child)) Mesh->SetCustomPrimitiveDataFloat(4,.55f);
    }
    Hull->GetChildrenComponents(true,All);
    // The camera's own prop, a blue box the editor draws, is not part of the deck.
    for (USceneComponent* Part : All)
        if (!(Part->GetAttachParent() && Part->GetAttachParent()->IsA<UCameraComponent>()) && (Part->IsA<UMeshComponent>() || Part->IsA<UTextRenderComponent>()) && !Outside.Contains(Part)) DeckParts.Add(Part);
}

bool AAirliner::Shows(const UPointLightComponent& Lamp) const
{
    // Every lamp is paid for in each pixel it reaches. By day a panel lamp drowns: under half a percent of what comes in.
    return Lamp.Intensity>.012f*(DaylightFill.Num() ? DaylightFill[0]->Intensity/FillLight : 0.f);
}

void AAirliner::UpdateDeck(double Seconds)
{
    if (Fans.Num()!=2) return;
    const bool Powered = BusPowered();
    for (auto& Lamp : DeckLights) Lamp->SetVisibility(Shows(*Lamp) && Powered && PanelLights && Fed(TEXT("PANEL LT")) && Inside() && IsPlayerControlled());
    const auto* World_ = GetWorld()->GetAuthGameMode<ASimGameMode>();
    const float Daylight = World_ ? FMath::Min(1.f,World_->Clock.Look().Shade.GetMax()/.47f) : 1.f;
    for (auto& Fill : DaylightFill)
    {
        Fill->SetVisibility(Inside() && IsPlayerControlled());
        Fill->SetIntensity(FillLight*Daylight);
    }
    UpdateAvionics(Seconds);
    UpdateOverhead();
    UpdatePedestal();
    GearHandle->SetRelativeLocation({1491,19,Controls.gear>.5 ? 77. : 99.});
    DownLocks->SetVisibility(Powered && State.gear>.99 && Fed(TEXT("GEAR LIGHTS")));
    if (Tiller) Tiller->SetRelativeRotation(FRotator(State.onGround ? -Controls.yaw*95. : 0.,0,0));
    ThrustLevers->SetRelativeRotation(FRotator(-Controls.throttle*38.,0,0));
    if (BodyMesh) BodyMesh->SetScalarParameterValueOnMaterials(TEXT("Power"),Powered ? 1.f : 0.f);
    for (const auto& Pair : DeckMaterials)
        if (Pair.Value && !Fed(Pair.Key)) Pair.Value->SetScalarParameterValue(TEXT("Power"),0.f);
    for (auto& Display : InstrumentsText) Display->SetVisibility(Powered && Fed(Display==Compass ? TEXT("COMPASS") : TEXT("MCP")));
    for (int I=0; I<2; ++I)
    {
        const double S = I ? 1. : -1.;
        const double N1 = I==0 ? State.n1Left : State.n1Right;
        Fans[I]->AddLocalRotation(FRotator(0,0,N1*Seconds*18));
        const FRotator YokeRotation(0,0,Controls.roll*85);
        // The shaker buzzes the column.
        const double Buzz = StickShaker() ? .35*FMath::Sin(GetWorld()->GetTimeSeconds()*146) : 0;
        const FVector YokePosition(1458.-Controls.pitch*7.+Buzz,S*53.,89.);
        Yokes[I]->SetRelativeRotation(YokeRotation);
        Yokes[I]->SetRelativeLocation(YokePosition);
        if (I==0 && YokeClip)
        {
            YokeClip->SetRelativeRotation(YokeRotation);
            YokeClip->SetRelativeLocation(YokePosition);
        }
    }
    if (GetWorld()->GetTimeSeconds()<NextDisplay) return;
    NextDisplay = GetWorld()->GetTimeSeconds()+.08;
    if (Powered && Inside() && IsPlayerControlled())
        for (auto& Display : Displays) Display->FastUpdateResource();
    const int32 Heading = ((FMath::RoundToInt(State.heading)%360)+360)%360;
    Compass->SetText(FText::FromString(FString::Printf(TEXT("%03d"),Heading)));
    UpdateMcp();
}

void AAirliner::UpdateMcp()
{
    const int32 Values[] = {Guidance.Course[0],Guidance.Course[1],Guidance.Speed,Guidance.Heading,
        Guidance.Altitude,Guidance.VerticalSpeed};
    const int32 Angles[] = {Values[0],Values[1],Guidance.N1*4,Values[2]*3,Values[3],Values[4]/10,Values[5]/10};
    for (int32 I=0;I<McpDisplays.Num();++I)
    {
        const FString Text = I==4 ? FString::Printf(TEXT("%05d"),Values[I]) :
            I==5 ? FString::Printf(TEXT("%+05d"),Values[I]) : FString::Printf(TEXT("%03d"),Values[I]);
        McpDisplays[I]->SetText(FText::FromString(Text));
    }
    int32 Rotary=0,Button=0;
    for (const auto& Control : McpControls)
    {
        if (Control.Rotary)
        {
            McpPointers[Rotary]->SetRelativeRotation(FQuat(McpNormal,FMath::DegreesToRadians(double(Angles[Rotary]))));
            ++Rotary;
        }
        else McpLamps[Button++]->SetVisibility(Fed(TEXT("MCP")) && Guidance.Lit(Control.Name));
    }
}

void AAirliner::RenderOutboard(UCanvas* Canvas,int32 Width,int32 Height,int32 Side)
{
    const int32 Selected = Setting(Side ? TEXT("FO OUTBD DU") : TEXT("CAPT OUTBD DU"));
    if (Selected==0) { RenderPfd(Canvas,Width,Height,Side); DrawRadioAids(Canvas,Side,true); }
    else if (Selected==1) { DrawNavigation(Canvas,Side); DrawRadioAids(Canvas,Side,false); }
}
void AAirliner::RenderPfdLeft(UCanvas* Canvas,int32 Width,int32 Height) { RenderOutboard(Canvas,Width,Height,0); }
void AAirliner::RenderPfdRight(UCanvas* Canvas,int32 Width,int32 Height) { RenderOutboard(Canvas,Width,Height,1); }

void AAirliner::RenderPfd(UCanvas* Canvas,int32 Width,int32 Height,int32 Side)
{
    if (!Canvas || !WhiteTexture) return;
    const float S=Width/768.f;
    auto P=[S](float X,float Y) { return FVector2D(X*S,Y*S); };
    DrawFlightScales(Canvas,Side);
    // Repaint the attitude director indicator with live pitch and roll.
    const float X0=178*S, Y0=96*S, X1=590*S, Y1=594*S;
    const float CX=384*S, CY=338*S, PPD=11.5f*S;
    // Drawn into an emissive display target (M_Screen applies a 2.8x gain).
    const FLinearColor Sky(0.0064f,0.104f,0.279f,1), Ground(0.121f,0.048f,0.0154f,1);
    const FLinearColor White(0.33f,0.34f,0.35f,1), Amber(0.36f,0.168f,0.016f,1);
    const float Roll=-FMath::DegreesToRadians(State.bank);
    const FVector2D Dir(FMath::Cos(Roll),FMath::Sin(Roll));
    const FVector2D Down(-Dir.Y,Dir.X); // image-space normal pointing below the horizon
    const float Pitch=FMath::Clamp((float)State.pitch,-28.f,28.f);
    const FVector2D H0(CX,CY+Pitch*PPD);
    FillPolygon(Canvas,WhiteTexture,{{X0,Y0},{X1,Y0},{X1,Y1},{X0,Y1}},Sky);
    // Ground half-plane clipped to the ADI rectangle.
    TArray<FVector2D> GroundPoly={{X0,Y0},{X1,Y0},{X1,Y1},{X0,Y1}};
    GroundPoly=ClipHalfPlane(GroundPoly,H0,Down);
    FillPolygon(Canvas,WhiteTexture,GroundPoly,Ground);
    // Pitch ladder and its small numerals.
    const float IX0=X0+2*S, IY0=Y0+2*S, IX1=X1-2*S, IY1=Y1-2*S;
    for (int Deg : {-20,-15,-10,-5,5,10,15,20})
    {
        const FVector2D C=H0-Down*(Deg*PPD);
        const float Half=(Deg>0?116.f:92.f)*S;
        auto DrawSeg=[&](FVector2D A,FVector2D B)
        {
            if (ClipSegment(A,B,IX0,IY0,IX1,IY1))
                Canvas->K2_DrawLine(A,B,4.6f*S,White);
        };
        if (Deg>0)
        {
            DrawSeg(C-Dir*Half,C-Dir*26*S);
            DrawSeg(C+Dir*26*S,C+Dir*Half);
        }
        else
        {
            const float HalfArt=92.f;
            for (float K=-HalfArt; K<HalfArt; K+=18.f)
            {
                const float A=K*S, B=FMath::Min(HalfArt,K+9.f)*S;
                DrawSeg(C+Dir*A,C+Dir*B);
            }
        }
    }
    // Horizon line.
    {
        FVector2D A=H0-Dir*900*S, B=H0+Dir*900*S;
        if (ClipSegment(A,B,IX0,IY0,IX1,IY1)) Canvas->K2_DrawLine(A,B,6.5f*S,White);
    }
    // Bank scale around the attitude ball.
    for (int Deg=-45; Deg<=45; Deg+=15)
    {
        const float A=FMath::DegreesToRadians(270+Deg);
        const FVector2D U(FMath::Cos(A),FMath::Sin(A));
        FVector2D P0=FVector2D(384*S,700*S)+U*(360*S), P1=P0-U*((Deg%30==0?16.f:10.f)*S);
        if (ClipSegment(P0,P1,IX0,IY0,IX1,IY1)) Canvas->K2_DrawLine(P0,P1,4.4f*S,White);
    }
    {
        const float A=FMath::DegreesToRadians(270-State.bank);
        const FVector2D U(FMath::Cos(A),FMath::Sin(A));
        const FVector2D Tip=FVector2D(384*S,700*S)+U*(336*S);
        const FVector2D Base=FVector2D(384*S,700*S)+U*(370*S);
        const FVector2D T(-U.Y,U.X);
        FillPolygon(Canvas,WhiteTexture,{Tip,Base+T*11*S,Base-T*11*S},White);
    }
    // Fixed aircraft symbol.
    auto Line=[&](float AX,float AY,float BX,float BY,const FLinearColor& C,float Thick)
    {
        Canvas->K2_DrawLine(P(AX,AY),P(BX,BY),Thick*S,C);
    };
    Line(286,338,332,338,Amber,7.5f); Line(436,338,482,338,Amber,7.5f);
    Line(332,338,352,358,Amber,7.5f); Line(352,358,384,358,Amber,7.5f);
    Line(384,358,416,358,Amber,7.5f); Line(416,358,436,338,Amber,7.5f);
    Line(332,338,332,350,Amber,7.5f); Line(436,338,436,350,Amber,7.5f);
    Line(377,348,391,348,Amber,9.f); Line(377,352,391,352,Amber,9.f);
    if (Guidance.Director[Side])
    {
        const float BarX = 384+FMath::Clamp((Guidance.TargetBank-State.bank)*4.,-140.,140.);
        const float BarY = 338-FMath::Clamp((Guidance.TargetPitch-State.pitch)*11.,-165.,165.);
        const FLinearColor Magenta(.45f,.01f,.32f);
        Line(270,BarY,498,BarY,Magenta,4.5f);
        Line(BarX,235,BarX,441,Magenta,4.5f);
    }
    if (FlightPath[Side])
    {
        const float Y = 338-FMath::Clamp(State.climbFpm*.05,-150.,150.);
        Line(337,Y,373,Y,White,3);
        Line(395,Y,431,Y,White,3);
        Canvas->K2_DrawBox(P(374,Y-10),P(20,20),3,White);
    }
    // ADI bezel.
    Canvas->K2_DrawBox(FVector2D(X0,Y0),FVector2D(X1-X0,Y1-Y0),3.f*S,FLinearColor(0.22f,0.25f,0.29f,1));
}

void AAirliner::RenderStbyAdi(UCanvas* Canvas,int32 Width,int32 Height)
{
    if (!Canvas || !WhiteTexture) return;
    const float S=Width/256.f;
    auto P=[S](float X,float Y) { return FVector2D(X*S,Y*S); };
    const FLinearColor Sky(0.0064f,0.104f,0.279f,1), Ground(0.121f,0.048f,0.0154f,1);
    const FLinearColor White(0.33f,0.34f,0.35f,1), Amber(0.36f,0.168f,0.016f,1);
    const FLinearColor Bezel(0.012f,0.014f,0.017f,1), Rim(0.065f,0.072f,0.08f,1);
    const float CX=128*S, CY=128*S, PPD=4.2f*S;
    const float Roll=-FMath::DegreesToRadians(State.bank);
    const FVector2D Dir(FMath::Cos(Roll),FMath::Sin(Roll));
    const FVector2D Down(-Dir.Y,Dir.X);
    const FVector2D H0(CX,CY+FMath::Clamp((float)State.pitch,-24.f,24.f)*PPD);
    const float FW=(float)Width, FH=(float)Height;
    FillPolygon(Canvas,WhiteTexture,{{0.f,0.f},{FW,0.f},{FW,FH},{0.f,FH}},Sky);
    TArray<FVector2D> Clip={H0-Dir*400*S,H0+Dir*400*S,H0+Dir*400*S+Down*400*S,H0-Dir*400*S+Down*400*S};
    FillPolygon(Canvas,WhiteTexture,ClipHalfPlane(Clip,H0,Down),Ground);
    for (int Deg : {-15,-10,-5,5,10,15})
    {
        const FVector2D C=H0-Down*(Deg*PPD);
        const float Half=(Deg>0?34.f:25.f)*S;
        if (Deg>0)
        {
            Canvas->K2_DrawLine(C-Dir*Half,C-Dir*8*S,3.2f*S,White);
            Canvas->K2_DrawLine(C+Dir*8*S,C+Dir*Half,3.2f*S,White);
        }
        else
        {
            for (float K=-2; K<=0; K+=1.f)
            {
                Canvas->K2_DrawLine(C+Dir*K*Half,C+Dir*(K+.45f)*Half,3.2f*S,White);
            }
        }
    }
    Canvas->K2_DrawLine(H0-Dir*90*S,H0+Dir*90*S,4.6f*S,White);
    // Bank scale ticks and pointer.
    for (int Deg=-45; Deg<=45; Deg+=15)
    {
        const float A=FMath::DegreesToRadians(270+Deg);
        const FVector2D U(FMath::Cos(A),FMath::Sin(A));
        Canvas->K2_DrawLine(FVector2D(CX,CY)+U*94*S,FVector2D(CX,CY)+U*((Deg%30==0?78.f:86.f)*S),3.f*S,White);
    }
    {
        const float A=FMath::DegreesToRadians(270-State.bank);
        const FVector2D U(FMath::Cos(A),FMath::Sin(A)), T(-U.Y,U.X);
        const FVector2D Tip=FVector2D(CX,CY)+U*72*S;
        FillPolygon(Canvas,WhiteTexture,{Tip,Tip+U*14*S+T*7*S,Tip+U*14*S-T*7*S},White);
    }
    // Fixed aircraft reference.
    auto Line=[&](float AX,float AY,float BX,float BY,float Thick)
    {
        Canvas->K2_DrawLine(P(AX,AY),P(BX,BY),Thick*S,Amber);
    };
    Line(54,128,86,128,6.f); Line(170,128,202,128,6.f);
    Line(86,128,98,140,6.f); Line(98,140,128,140,6.f);
    Line(128,140,158,140,6.f); Line(158,140,170,128,6.f);
    Line(126,124,130,124,8.f); Line(126,132,130,132,8.f);
    // Circular instrument bezel and scale ring masks the square render target.
    const int N=64;
    for (int I=0; I<N; ++I)
    {
        const float A0=I*2*UE_PI/N, A1=(I+1)*2*UE_PI/N;
        const FVector2D U0(FMath::Cos(A0),FMath::Sin(A0)), U1(FMath::Cos(A1),FMath::Sin(A1));
        const FVector2D C(CX,CY);
        FillPolygon(Canvas,WhiteTexture,{C+U0*108*S,C+U0*128*S,C+U1*128*S,C+U1*108*S},Bezel);
        FillPolygon(Canvas,WhiteTexture,{C+U0*108*S,C+U0*112*S,C+U1*112*S,C+U1*108*S},Rim);
    }
}
