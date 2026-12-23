#include "Airliner.h"
#include "VehicleArt.h"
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
    constexpr double ScreenX = 1489.56;
    constexpr double GlassSize = 20.3;
    const FVector McpCenter(1482.0,0.0,133.7);
    const FVector McpUp(0.173648,0.0,0.984808);
    const FVector McpNormal(-0.984808,0.0,0.173648);
    constexpr double McpWidth = 78.0, McpHeight = 13.0;

    FVector ScreenPoint(double CenterY,double CenterZ,double U,double V)
    {
        return {ScreenX,CenterY+(U-.5)*GlassSize,CenterZ+(.5-V)*GlassSize};
    }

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
    BodyMesh = Art.Mount(TEXT("Body"),Hull,FVector::ZeroVector,FRotator::ZeroRotator,&Mats);
    Windshield = Art.Mount(TEXT("Windshield"),Hull);
    Art.Mount(TEXT("Gear"),Wheels);
    GearHandle = Art.Mount(TEXT("GearHandle"),Hull,{1491,19,77});
    BatterySwitch = Art.Mount(TEXT("DeckSwitch"),Hull,{1428,-56,185});
    LightSwitch = Art.Mount(TEXT("DeckSwitch"),Hull,{1428,-65,185});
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
            Lamp->SetLightColor(FLinearColor(1.f,.72f,.45f));
            Lamp->SetAttenuationRadius(72.f);
            Lamp->SetSourceRadius(5.f);
            Lamp->SetCastShadows(false);
            Lamp->RegisterComponent();
            DeckLights.Add(Lamp);
        }
        PfdImage = UCanvasRenderTarget2D::CreateCanvasRenderTarget2D(this,UCanvasRenderTarget2D::StaticClass(),768,768);
        PfdBaseTexture = LoadObject<UTexture2D>(nullptr,TEXT("/Game/Vehicles/Textures/T_PFD.T_PFD"));
        WhiteTexture = LoadObject<UTexture2D>(nullptr,TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
        if (PfdImage && PfdBaseTexture && WhiteTexture)
        {
            PfdImage->ClearColor = FLinearColor::Black;
            PfdImage->OnCanvasRenderTargetUpdate.AddDynamic(this,&AAirliner::RenderPfd);
            for (const auto& Pair : Mats)
                if (Pair.Key==FName(TEXT("scr:PFD")) && Pair.Value)
                    PfdMaterials.AddUnique(Pair.Value);
            for (auto& Material : PfdMaterials) Material->SetTextureParameterValue(TEXT("Surface"),PfdImage);
            PfdImage->UpdateResource();
        }
        StbyImage = UCanvasRenderTarget2D::CreateCanvasRenderTarget2D(this,UCanvasRenderTarget2D::StaticClass(),256,256);
        StbyBaseTexture = LoadObject<UTexture2D>(nullptr,TEXT("/Game/Vehicles/Textures/T_STBY_ADI.T_STBY_ADI"));
        if (StbyImage && StbyBaseTexture && WhiteTexture)
        {
            StbyImage->ClearColor = FLinearColor::Black;
            StbyImage->OnCanvasRenderTargetUpdate.AddDynamic(this,&AAirliner::RenderStbyAdi);
            for (const auto& Pair : Mats)
                if (Pair.Key==FName(TEXT("scr:STBY_ADI")) && Pair.Value)
                    StbyMaterials.AddUnique(Pair.Value);
            for (auto& Material : StbyMaterials) Material->SetTextureParameterValue(TEXT("Surface"),StbyImage);
            StbyImage->UpdateResource();
        }
    }
    for (double S : {-1.,1.})
    {
        Fans.Add(Art.Mount(TEXT("Fan"),Hull,{230,S*575,-151}));
        Yokes.Add(Art.Mount(TEXT("Yoke"),Hull,{1458,S*53,89}));
    }
    YokeClip = Art.Mount(TEXT("YokeClip"),Hull,{1458,-53,89});
    // N1 needles on the upper centre display and N2 needles on the lower DU.
    for (double Z : {102.165,75.965})
        for (double Y : {-5.075,5.075})
            CentreNeedles.Add(Art.Mount(TEXT("Needle"),Hull,{1489.55,Y,Z}));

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
    const FColor White(235,242,245), DisplayGreen(112,255,153);

    // Electronic flight instruments: 768x768 screen artwork, live values on top.
    for (double S : {-1.,1.})
    {
        const double PY=-65.5*S, NY=-37.5*S, Z=98.2;
        PfdSpeed.Add(AddText(ScreenPoint(PY,Z,.129,.458),1.55f,White));
        PfdAlt.Add(AddText(ScreenPoint(PY,Z,.874,.458),1.10f,White));
        PfdVs.Add(AddText(ScreenPoint(PY,Z,.893,.714),1.05f,White));
        PfdHdg.Add(AddText(ScreenPoint(PY,Z,.500,.911),1.65f,White));
        NdTrk.Add(AddText(ScreenPoint(NY,Z,.500,.058),1.85f,White));
    }
    EicasN1.Add(AddText(ScreenPoint(0,98.2,.250,.305),2.15f,DisplayGreen));
    EicasN1.Add(AddText(ScreenPoint(0,98.2,.750,.305),2.15f,DisplayGreen));
    AuxN2.Add(AddText(ScreenPoint(0,72.0,.250,.305),2.15f,DisplayGreen));
    AuxN2.Add(AddText(ScreenPoint(0,72.0,.750,.305),2.15f,DisplayGreen));

    // Mode control panel LED windows, top row of the sloped MCP.
    for (const auto& Led : {TPair<double,double>(.080,.275),TPair<double,double>(.920,.275),
                            TPair<double,double>(.293,.275),TPair<double,double>(.432,.275),
                            TPair<double,double>(.557,.275),TPair<double,double>(.676,.275)})
    {
        const int Index = McpDisplays.Num();
        const float Size = Index==4 ? 1.92f : Index==5 ? 1.65f : 2.15f;
        McpDisplays.Add(AddText(McpPoint(Led.Key,Led.Value),Size,White));
    }
}

void AAirliner::UpdateDeck(double Seconds)
{
    if (Fans.Num()!=2) return;
    const bool Power = BusPowered();
    for (auto& Lamp : DeckLights) Lamp->SetVisibility(Power && PanelLights && Inside() && IsPlayerControlled());
    BatterySwitch->SetRelativeRotation(FRotator(Battery ? -9 : -65,0,0));
    LightSwitch->SetRelativeRotation(FRotator(PanelLights ? -9 : -65,0,0));
    GearHandle->SetRelativeLocation({1491,19,Controls.gear>.5 ? 77. : 99.});
    DownLocks->SetVisibility(Power && State.gear>.99);
    ThrustLevers->SetRelativeRotation(FRotator(-Controls.throttle*38.,0,0));
    if (BodyMesh) BodyMesh->SetScalarParameterValueOnMaterials(TEXT("Power"),Power ? 1.f : 0.f);
    for (auto& Display : InstrumentsText) Display->SetVisibility(Power);
    for (int I=0; I<2; ++I)
    {
        const double S = I ? 1. : -1.;
        const double N1 = I==0 ? State.n1Left : State.n1Right;
        Fans[I]->AddLocalRotation(FRotator(0,0,N1*Seconds*18));
        const FRotator YokeRotation(0,0,Controls.roll*85);
        const FVector YokePosition(1458.-Controls.pitch*7.,S*53.,89.);
        Yokes[I]->SetRelativeRotation(YokeRotation);
        Yokes[I]->SetRelativeLocation(YokePosition);
        if (I==0 && YokeClip)
        {
            YokeClip->SetRelativeRotation(YokeRotation);
            YokeClip->SetRelativeLocation(YokePosition);
        }
    }
    // N1 (0..100%) and N2 (0..110%) needles across a 270-degree sweep.
    for (int I=0; I<2; ++I)
    {
        const double N1 = I==0 ? State.n1Left : State.n1Right;
        CentreNeedles[I]->SetRelativeRotation(FRotator(0,0,-135+270*FMath::Clamp(N1/100.,0.,1.)));
        CentreNeedles[2+I]->SetRelativeRotation(FRotator(0,0,-135+270*FMath::Clamp(State.n2[I]/110.,0.,1.)));
    }
    if (GetWorld()->GetTimeSeconds()<NextDisplay) return;
    NextDisplay = GetWorld()->GetTimeSeconds()+.08;
    if (PfdImage) PfdImage->UpdateResource();
    if (StbyImage) StbyImage->UpdateResource();
    const int32 Speed = FMath::Max(0,FMath::RoundToInt(State.knots));
    const int32 Feet = FMath::Max(0,FMath::RoundToInt((State.height-3.3)/.3048));
    const int32 Heading = ((FMath::RoundToInt(State.heading)%360)+360)%360;
    const int32 Vs = FMath::RoundToInt(State.climbFpm/10.)*10;
    for (int I=0; I<2; ++I)
    {
        PfdSpeed[I]->SetText(FText::FromString(FString::Printf(TEXT("%03d"),Speed)));
        PfdAlt[I]->SetText(FText::FromString(FString::Printf(TEXT("%05d"),Feet)));
        PfdVs[I]->SetText(FText::FromString(FString::Printf(TEXT("%+04d"),Vs)));
        PfdHdg[I]->SetText(FText::FromString(FString::Printf(TEXT("%03d"),Heading)));
        NdTrk[I]->SetText(FText::FromString(FString::Printf(TEXT("%03d"),Heading)));
    }
    EicasN1[0]->SetText(FText::FromString(FString::Printf(TEXT("%5.1f"),State.n1Left)));
    EicasN1[1]->SetText(FText::FromString(FString::Printf(TEXT("%5.1f"),State.n1Right)));
    AuxN2[0]->SetText(FText::FromString(FString::Printf(TEXT("%5.1f"),State.n2[0])));
    AuxN2[1]->SetText(FText::FromString(FString::Printf(TEXT("%5.1f"),State.n2[1])));
    // MCP windows: captain and F/O course, IAS, heading, altitude and vertical speed.
    McpDisplays[0]->SetText(FText::FromString(FString::Printf(TEXT("%03d"),Heading)));
    McpDisplays[1]->SetText(FText::FromString(FString::Printf(TEXT("%03d"),Heading)));
    McpDisplays[2]->SetText(FText::FromString(FString::Printf(TEXT("%03d"),Speed)));
    McpDisplays[3]->SetText(FText::FromString(FString::Printf(TEXT("%03d"),Heading)));
    McpDisplays[4]->SetText(FText::FromString(FString::Printf(TEXT("%05d"),Feet)));
    McpDisplays[5]->SetText(FText::FromString(FString::Printf(TEXT("%+04d"),Vs)));
}

void AAirliner::RenderPfd(UCanvas* Canvas,int32 Width,int32 Height)
{
    if (!Canvas || !PfdBaseTexture) return;
    const float S=Width/768.f;
    auto P=[S](float X,float Y) { return FVector2D(X*S,Y*S); };
    Canvas->K2_DrawTexture(PfdBaseTexture,FVector2D::ZeroVector,FVector2D(Width,Height),
        FVector2D::ZeroVector,FVector2D::UnitVector,FLinearColor::White,BLEND_Opaque);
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
    // ADI bezel.
    Canvas->K2_DrawBox(FVector2D(X0,Y0),FVector2D(X1-X0,Y1-Y0),3.f*S,FLinearColor(0.22f,0.25f,0.29f,1));
}

void AAirliner::RenderStbyAdi(UCanvas* Canvas,int32 Width,int32 Height)
{
    if (!Canvas || !StbyBaseTexture) return;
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
