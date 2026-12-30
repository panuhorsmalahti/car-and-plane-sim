#include "Airliner.h"
#include "Navaids.h"
#include "RoadSurface.h"
#include "SimGameMode.h"
#include "Engine/Canvas.h"
#include "Engine/CanvasRenderTarget2D.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
    const FLinearColor InkWhite(.38f,.4f,.42f), InkGreen(.025f,.38f,.105f), InkCyan(.025f,.29f,.42f);
    const FLinearColor InkMagenta(.41f,.028f,.32f), InkAmber(.42f,.18f,.008f), InkGrey(.103f,.125f,.15f);
    const FLinearColor InkRed(.42f,.015f,.008f), InkBlack(.001f,.002f,.004f), InkTape(.006f,.009f,.013f);

    struct FDisplay
    {
        UCanvas* Canvas;
        UFont* Font = GEngine->GetSmallFont();
        void Line(FVector2D A,FVector2D B,FLinearColor Color=InkWhite,float Width=3) const
        {
            Canvas->K2_DrawLine(A,B,Width,Color);
        }
        void Text(double X,double Y,const FString& Value,float Height,FLinearColor Color=InkWhite) const
        {
            const float Scale = Height/FMath::Max(1.f,Font->GetMaxCharHeight());
            Canvas->K2_DrawText(Font,Value,{X,Y},{Scale,Scale},Color,0,FLinearColor::Transparent,
                FVector2D::ZeroVector,true,true);
        }
        void Box(double X,double Y,double W,double H,FLinearColor Color=InkGrey) const
        {
            Canvas->K2_DrawBox({X,Y},{W,H},2,Color);
        }
        void Fill(double X,double Y,double W,double H,FLinearColor Color=InkBlack) const
        {
            Canvas->K2_DrawTexture(nullptr,{X,Y},{W,H},FVector2D::ZeroVector,FVector2D::UnitVector,Color,BLEND_Opaque);
        }
        static FVector2D Polar(double Angle,double Radius)
        {
            const double A = FMath::DegreesToRadians(Angle);
            return {Radius*FMath::Sin(A),-Radius*FMath::Cos(A)};
        }
        void Arc(FVector2D Center,double Radius,double From,double To,FLinearColor Color,float Width) const
        {
            const int32 Count = FMath::Max(1,FMath::CeilToInt(FMath::Abs(To-From)/4.));
            FVector2D Last = Center+Polar(From,Radius);
            for (int32 I=1;I<=Count;++I)
            {
                const auto Next = Center+Polar(FMath::Lerp(From,To,double(I)/Count),Radius);
                Line(Last,Next,Color,Width);
                Last = Next;
            }
        }
        void Dial(FVector2D Center,double Radius,double Value,double Maximum,const FString& Label,
                  FLinearColor Color=InkGreen) const
        {
            const double Angle = -135+270*FMath::Clamp(Value/Maximum,0.,1.);
            Arc(Center,Radius,-135,135,InkGrey,4);
            Arc(Center,Radius,-135,Angle,Color,6);
            for (int I=0;I<=10;++I)
                Line(Center+Polar(-135+I*27,Radius-13),Center+Polar(-135+I*27,Radius+5),InkWhite,3);
            Line(Center+Polar(Angle,Radius*.56),Center+Polar(Angle,Radius+8),InkWhite,5);
            Text(Center.X,Center.Y-26,Label,24,InkWhite);
            Text(Center.X,Center.Y+14,FString::Printf(TEXT("%.1f"),Value),40,Color);
        }
    };

    int32 HeadingDegrees(double Angle)
    {
        return (FMath::RoundToInt32(Angle)+360)%360;
    }
}

void AAirliner::BindDisplay(const TArray<TPair<FName,UMaterialInstanceDynamic*>>& Materials,
    FName Finish,FName Callback,int32 Size)
{
    auto* Image = UCanvasRenderTarget2D::CreateCanvasRenderTarget2D(this,UCanvasRenderTarget2D::StaticClass(),Size,Size);
    if (!Image) return;
    Image->ClearColor = FLinearColor::Black;
    FScriptDelegate Render;
    Render.BindUFunction(this,Callback);
    Image->OnCanvasRenderTargetUpdate.Add(Render);
    for (const auto& Pair : Materials)
        if (Pair.Key==Finish) Pair.Value->SetTextureParameterValue(TEXT("Surface"),Image);
    Displays.Add(Image);
}

void AAirliner::DrawFlightScales(UCanvas* Canvas,int32 Side)
{
    FDisplay D{Canvas};
    D.Fill(0,0,768,768);
    D.Box(5,5,758,70);
    if (SpeedReference>0) D.Text(100,735,FString::Printf(TEXT("REF %.0f"),SpeedReference),28,InkGreen);
    D.Text(100,39,Controls.throttle>.95 ? TEXT("N1") : TEXT("THR"),28,InkGreen);
    D.Text(284,39,Guided ? TEXT("CIRCUIT") : Guidance.Engaged() || Guidance.Director[Side] ?
        Guidance.LateralLabel() : TEXT("MANUAL"),28,InkGreen);
    D.Text(466,39,Guided ? TEXT("CMD") : Guidance.Engaged() || Guidance.Director[Side] ?
        Guidance.VerticalLabel() : TEXT(""),28,InkWhite);
    D.Text(653,39,Guidance.Engaged() ? (Guidance.Cws ? TEXT("CWS") : TEXT("CMD")) :
        Guidance.Director[Side] ? TEXT("FD") : State.onGround ? TEXT("GROUND") : TEXT("AIR"),26,InkCyan);
    if (Guidance.ArmedLateral) D.Text(284,62,TEXT("LOC"),18,InkWhite);
    if (Guidance.ArmedVertical) D.Text(466,62,TEXT("G/S"),18,InkWhite);
    for (int X : {190,376,558}) D.Line({double(X),6},{double(X),74},InkGrey);
    const double Speed = FMath::Max(0.,State.knots);
    const double Alt = (State.height-3.3)/.3048+(Barometer[Side]-Controls.seaLevelHpa)*27.;
    D.Fill(15,96,152,498,InkTape);
    D.Fill(600,96,125,498,InkTape);
    for (int Tick=FMath::FloorToInt(Speed/10)-7;Tick<=Speed/10+7;++Tick)
    {
        const double Y = 338-(Tick*10-Speed)*3.25;
        if (Tick<0 || Y<110 || Y>580) continue;
        D.Line({Tick%2 ? 150. : 133.,Y},{167,Y});
        if (!(Tick%2)) D.Text(94,Y,FString::FromInt(Tick*10),30);
    }
    for (int Tick=FMath::FloorToInt(Alt/100)-12;Tick<=Alt/100+12;++Tick)
    {
        const double Y = 338-(Tick*100-Alt)*.19;
        if (Y<110 || Y>580) continue;
        D.Line({600,Y},{Tick%5 ? 616. : 630.,Y});
        if (!(Tick%5)) D.Text(678,Y,FString::FromInt(Tick*100),27);
    }
    if (!State.onGround)
    {
        // Amber below a safe margin, red where the stick shaker starts.
        const double Shake = 1.06*Handling::Stall(State.flaps,State.massKg)*FMath::Sqrt(FMath::Max(State.load,.5)), Safe = 1.2*Shake;
        const auto Tape = [Speed](double Knots) { return FMath::Clamp(338-(Knots-Speed)*3.25,96.,594.); };
        if (Tape(Safe)<594) D.Fill(158,Tape(Safe),5,Tape(Shake)-Tape(Safe),InkAmber);
        if (Tape(Shake)<594) D.Fill(158,Tape(Shake),9,594-Tape(Shake),FLinearColor(.9f,.03f,.02f));
    }
    D.Fill(31,313,132,50);
    D.Box(31,313,132,50,InkWhite);
    D.Text(96,339,FString::Printf(TEXT("%03d"),FMath::RoundToInt32(Speed)),44);
    D.Fill(603,313,123,50);
    D.Box(603,313,123,50,InkWhite);
    D.Text(664,339,FString::Printf(TEXT("%05d"),FMath::RoundToInt32(Alt)),37);
    D.Text(88,625,FString::Printf(TEXT("GS %.0f"),State.groundKnots),27,InkCyan);
    D.Text(665,625,FString::Printf(TEXT("%d HPA"),Barometer[Side]),26,InkGreen);
    D.Text(92,88,FString::Printf(TEXT("%d"),Guidance.Speed),28,InkMagenta);
    D.Text(662,88,FString::Printf(TEXT("%d"),Guidance.Altitude),28,InkMagenta);
    D.Text(94,669,FString::Printf(TEXT("MIN %d"),Minimum[Side]),25,Alt<Minimum[Side] && !State.onGround ? InkAmber : InkGreen);
    if (Meters[Side]) D.Text(667,719,FString::Printf(TEXT("%.0f M"),Alt*.3048),25,InkCyan);
    const double SpeedBug = FMath::Clamp(338-(Guidance.Speed-Speed)*3.25,101.,589.);
    D.Line({155,SpeedBug-9},{166,SpeedBug},InkMagenta,4);
    D.Line({155,SpeedBug+9},{166,SpeedBug},InkMagenta,4);
    const double AltBug = FMath::Clamp(338-(Guidance.Altitude-Alt)*.19,101.,589.);
    D.Line({600,AltBug},{621,AltBug},InkMagenta,4);
    D.Line({755,124},{755,552},InkGrey);
    for (int Tick=-3;Tick<=3;++Tick)
        D.Line({Tick%2 ? 743. : 732.,338.-Tick*70},{755,338.-Tick*70});
    const double VsY = 338-210*FMath::Clamp(State.climbFpm/3000.,-1.,1.);
    D.Line({729,VsY},{755,338},InkWhite,4);
    D.Text(683,674,FString::Printf(TEXT("%+.0f"),State.climbFpm),30);
    const FVector2D Center(384,905);
    D.Arc(Center,250,-46,46,InkWhite,3);
    for (int Tick=FMath::FloorToInt(State.heading/5)-9;Tick<=State.heading/5+9;++Tick)
    {
        const double Offset = Tick*5-State.heading;
        D.Line(Center+D.Polar(Offset,250),Center+D.Polar(Offset,Tick%2 ? 237 : 226));
        if (!(Tick%2))
        {
            const auto P = Center+D.Polar(Offset,207);
            D.Text(P.X,P.Y,FString::Printf(TEXT("%02d"),HeadingDegrees(Tick*5)/10),23);
        }
    }
    D.Line({384,638},{384,673},InkWhite,4);
    D.Fill(330,681,108,49);
    D.Box(330,681,108,49,InkWhite);
    D.Text(384,706,FString::Printf(TEXT("%03d"),HeadingDegrees(State.heading)),38);
    D.Text(384,749,TEXT("HDG"),22,InkGreen);
}

void AAirliner::RenderInboard(UCanvas* Canvas,int32 Width,int32 Height,int32 Side)
{
    const int32 Selected = Setting(Side ? TEXT("FO INBD DU") : TEXT("CAPT INBD DU"));
    if (Selected==1) { RenderPfd(Canvas,Width,Height,Side); DrawRadioAids(Canvas,Side,true); }
    else if (Selected==2) DrawEnginePage(Canvas,false);
    else { DrawNavigation(Canvas,Side); DrawRadioAids(Canvas,Side,false); }
}
void AAirliner::RenderNdLeft(UCanvas* Canvas,int32 Width,int32 Height) { RenderInboard(Canvas,Width,Height,0); }
void AAirliner::RenderNdRight(UCanvas* Canvas,int32 Width,int32 Height) { RenderInboard(Canvas,Width,Height,1); }

void AAirliner::DrawNavigation(UCanvas* Canvas,int32 Side)
{
    if (!Canvas) return;
    FDisplay D{Canvas};
    D.Fill(0,0,768,768);
    const FVector2D Center(384,Centered[Side] ? 389 : 632);
    const double Range = MapRange[Side], Track = State.track;
    const double Radius = Centered[Side] ? 262 : 505;
    const double Scale = Radius/(Range*1852.);
    const double Rad = FMath::DegreesToRadians(Track);
    const auto Map = [&](double North,double East)
    {
        const double N = North-State.north, E = East-State.east;
        return Center+FVector2D(E*FMath::Cos(Rad)-N*FMath::Sin(Rad),-N*FMath::Cos(Rad)-E*FMath::Sin(Rad))*Scale;
    };
    D.Text(113,28,FString::Printf(TEXT("GS %.0f  TAS %.0f"),State.groundKnots,State.trueKnots),26);
    D.Text(288,40,TEXT("TRK"),26,InkGreen);
    D.Text(384,38,FString::Printf(TEXT("%03d"),HeadingDegrees(Track)),45);
    D.Text(481,40,TEXT("TRUE"),24,InkGreen);
    D.Box(329,10,110,56,InkWhite);
    const double WindSpeed = FMath::Sqrt(FMath::Square(Controls.northWindMps)+FMath::Square(Controls.eastWindMps))*1.94384;
    const double WindFrom = FMath::RadiansToDegrees(FMath::Atan2(-Controls.eastWindMps,-Controls.northWindMps));
    D.Text(95,65,FString::Printf(TEXT("%03d / %.0f"),HeadingDegrees(WindFrom),WindSpeed),26);
    if (WindSpeed>1)
    {
        const auto Arrow = D.Polar(WindFrom+180-Track,27);
        D.Line(FVector2D(63,115)-Arrow,FVector2D(63,115)+Arrow);
        for (double Angle : {-25.,25.})
            D.Line(FVector2D(63,115)+Arrow,FVector2D(63,115)+Arrow+D.Polar(WindFrom-Track+Angle,14));
    }
    D.Arc(Center,Radius,Centered[Side] ? -180 : -47,Centered[Side] ? 180 : 47,InkWhite,4);
    D.Arc(Center,Radius*.5,Centered[Side] ? -180 : -90,Centered[Side] ? 180 : 90,InkGrey,2);
    D.Text(353,Center.Y-Radius*.5,FString::Printf(TEXT("%g"),Range/2),26);
    const int32 Ticks = Centered[Side] ? 35 : 9;
    for (int Tick=FMath::FloorToInt(Track/5)-Ticks;Tick<=Track/5+Ticks;++Tick)
    {
        const double Offset = Tick*5-Track;
        D.Line(Center+D.Polar(Offset,Radius),Center+D.Polar(Offset,Radius-(Tick%2 ? 14 : 28)));
        if (!(Tick%6))
        {
            const auto P = Center+D.Polar(Offset,Radius-55);
            D.Text(P.X,P.Y,FString::Printf(TEXT("%02d"),HeadingDegrees(Tick*5)/10),31);
        }
    }
    const auto Visible = [&](const FVector2D& P)
    {
        return P.X>20 && P.X<748 && P.Y>110 && P.Y<705;
    };
    // Radar returns only when there is rain to reflect; the field itself is flat.
    if (WeatherRadar[Side])
    {
        // It looks ahead of the wings and sees water and ice in the air, heaviest in the middle of a front.
        const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
        const FVector2D Here(GetActorLocation());
        const double Reach = Range*1852, Cell = Reach/26, Nose = FMath::DegreesToRadians(Track);
        int32 Echoes = 0;
        for (int32 I=0; Game && I<=26; ++I) for (int32 J=-26; J<=26; ++J)
        {
            if (I*I+J*J>26*26) continue;
            // Squares that stay with the ground, so the echoes do not swim.
            const double N = FMath::GridSnap(State.north+Cell*(I*FMath::Cos(Nose)-J*FMath::Sin(Nose)),Cell), E = FMath::GridSnap(State.east+Cell*(I*FMath::Sin(Nose)+J*FMath::Cos(Nose)),Cell);
            const float Rain = Game->Weather.At(Here+FVector2D(N-State.north,E-State.east)*100).Rain
                *(.62f+.38f*RoadSurface::Noise(N/2300+7,E/2300)+.22f*RoadSurface::Noise(N/700,E/700));
            if (Rain<.18f) continue;
            const auto P = Map(N,E);
            if (!Visible(P)) continue;
            ++Echoes;
            const double Dot = Radius/26;
            D.Fill(P.X-Dot*.55,P.Y-Dot*.55,Dot*1.1,Dot*1.1,Rain>.80f ? InkRed*.8f : Rain>.5f ? InkAmber*.75f : InkGreen*.5f);
        }
        D.Text(100,600,Echoes ? TEXT("WXR") : TEXT("WXR  CLEAR"),26,InkCyan);
    }
    if (Terrain[Side])
    {
        // Ground within two thousand feet below shows green, close below amber, and above the aircraft red.
        const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
        const double Cell = Range*1852/20;
        for (int32 X=-20; Game && X<=20; ++X) for (int32 Y=-20; Y<=20; ++Y)
        {
            const double N = (FMath::FloorToDouble(State.north/Cell)+X)*Cell, E = (FMath::FloorToDouble(State.east/Cell)+Y)*Cell;
            const auto P = Map(N,E);
            if (!Visible(P) || FVector2D::Distance(P,Center)>Radius) continue;
            const double Below = (State.height-Game->Land.Top(FVector2D(N*100,Start.Y+E*100))/100)/.3048;
            if (Below>(State.onGround ? -60 : 2000)) continue;
            const double Dot = Radius/20;
            const FLinearColor Ink = Below<-300 ? InkRed*.7f : Below<(State.gear>.5 ? 250 : 500) ? InkAmber*.6f : InkGreen*(Below<1000 ? .4f : .2f);
            for (int32 K=0;K<4;++K) D.Fill(P.X+(K%2 ? .22 : -.28)*Dot,P.Y+(K/2 ? .22 : -.28)*Dot,Dot*.24,Dot*.24,Ink);
        }
        D.Text(100,600,TEXT("TERR"),26,InkCyan);
    }
    for (const auto& Station : Navaids)
    {
        const auto P = Map(Station.North,Station.East);
        if (ShowStations[Side] && Visible(P))
        {
            D.Arc(P,9,0,360,InkCyan,3);
            D.Text(P.X-20,P.Y+18,Station.Ident,20,InkCyan);
        }
        if (ShowPosition[Side]) D.Line(Center,P,InkGreen*.5f,2);
    }
    if (ShowPosition[Side])
        D.Text(100,570,FString::Printf(TEXT("GPS N%.4f E%.4f"),60.3172+State.north/111430+State.east*2.794e-7,
            24.9633+State.east/55100-State.north*3.36e-7),22,InkWhite);
    for (int32 I=0; I<2 && Airports[Side]; ++I)
    {
        const auto& End = RunwayEnds[I];
        const auto Near = Map(End.North,End.East), Far = Map(End.North+End.Way().X*End.Long,End.East+End.Way().Y*End.Long);
        if (Visible(Near) && Visible(Far)) D.Line(Near,Far,InkCyan,6);
        if (Visible(Far)) D.Text(Far.X+36,Far.Y,End.Field,23,InkCyan);
        // The centreline of the approach, ten miles of it.
        for (int32 K=0; K<20 && Visible(Near); K+=2)
        {
            const auto A = Map(End.North-End.Way().X*K*926,End.East-End.Way().Y*K*926), B = Map(End.North-End.Way().X*(K+1)*926,End.East-End.Way().Y*(K+1)*926);
            if (Visible(A) && Visible(B)) D.Line(A,B,InkGrey,2);
        }
    }
    const auto Stand = Map(0,-160);
    if (Airports[Side] && Visible(Stand)) D.Box(Stand.X-4,Stand.Y-4,8,8,InkCyan);
    const auto Ahead = Center+D.Polar(0,Radius);
    D.Line(Center,Ahead,InkWhite,2);
    const auto Bug = Center+D.Polar(FRotator::NormalizeAxis(Guidance.Heading-Track),Radius);
    if (Visible(Bug)) D.Box(Bug.X-11,Bug.Y-8,22,16,InkMagenta);
    if (!Computer.Active.Legs.IsEmpty())
    {
        FVector2D Last = Center;
        for (int32 I=Computer.Leg;I<Computer.Active.Legs.Num();++I)
        {
            const auto& Fix = FDeckComputer::Fixes[Computer.Active.Legs[I]];
            const auto P = Map(Fix.North,Fix.East);
            if (Visible(P))
            {
                if (Visible(Last)) D.Line(Last,P,InkMagenta,4);
                D.Box(P.X-6,P.Y-6,12,12,InkMagenta);
                if (Waypoints[Side]) D.Text(P.X+40,P.Y-16,Fix.Name,23,InkMagenta);
                if (MapData[Side]) D.Text(P.X+40,P.Y+10,FString::Printf(TEXT("%.1f NM"),
                    Computer.Distance(State,Computer.Active.Legs[I])),20,InkCyan);
            }
            Last = P;
        }
    }
    if (Guided)
    {
        const auto Target = Center+D.Polar(Guide.desired-Track,Radius*.81);
        if (Visible(Target)) D.Line(Center,Target,InkMagenta,4);
        D.Text(668,34,TEXT("CIRCUIT"),26,InkMagenta);
    }
    D.Line(Center+FVector2D(-18,20),Center+FVector2D(0,-21),InkWhite,4);
    D.Line(Center+FVector2D(18,20),Center+FVector2D(0,-21),InkWhite,4);
    D.Line(Center+FVector2D(-18,20),Center+FVector2D(18,20),InkWhite,4);
    if (Airports[Side]) D.Text(100,733,TEXT("ARPT"),26,InkCyan);
    D.Text(660,732,FString::Printf(TEXT("%.0f NM"),Range),30);
}

void AAirliner::RenderUpper(UCanvas* Canvas,int32,int32) { DrawEnginePage(Canvas,false); }
void AAirliner::RenderLower(UCanvas* Canvas,int32,int32)
{
    // Either pilot's lower selector can call up a page; otherwise the unit is blank.
    int32 Selected = Setting(TEXT("CAPT LOWER DU"));
    if (!Selected) Selected = Setting(TEXT("FO LOWER DU"));
    if (Selected==1) DrawEnginePage(Canvas,true);
    else if (Selected==2) DrawNavigation(Canvas,0);
}

void AAirliner::DrawEnginePage(UCanvas* Canvas,bool Lower)
{
    if (!Canvas) return;
    FDisplay D{Canvas};
    D.Fill(0,0,768,768);
    D.Text(384,28,Lower ? TEXT("ENGINE") : FString::Printf(TEXT("TAT %+.0f C"),State.totalAirC),28,InkCyan);
    D.Line({20,53},{748,53},InkGrey);
    for (int I=0; I<2; ++I)
    {
        const double X = I ? 579 : 189;
        const double N1 = I ? State.n1Right : State.n1Left;
        const auto Color = State.running[I] ? InkGreen : InkAmber;
        D.Dial({X,199},119,Lower ? State.n2[I] : N1,110,Lower ? TEXT("N2") : TEXT("N1"),Color);
        D.Text(X,351,Fault[I] ? TEXT("FAIL") : State.running[I] ? TEXT("RUN") : FuelCut[I] ? TEXT("START ABORT") :
            Cranking[I] && !Requested[I] ? TEXT("START VALVE OPEN") : Requested[I] ? (Setting(TEXT("IGNITION"))==0 ? TEXT("START  IGN L") :
            Setting(TEXT("IGNITION"))==2 ? TEXT("START  IGN R") : TEXT("START  IGN L+R")) : TEXT("OFF"),28,Color);
        if (!Lower)
        {
            // While starting the limit is 725 degrees.
            const double Gas = State.exhaustC[I]+StartHeat[I];
            D.Dial({X,504},108,Gas,1000,TEXT("EGT"),Gas>950 || (!State.running[I] && Gas>725) ? InkRed : Gas>920 ? InkAmber : InkWhite);
            D.Text(X,652,Setting(TEXT("FUEL FLOW"))==2 ?
                FString::Printf(TEXT("%.0f KG USED"),FMath::Max(0.,FuelAtReset-State.fuelKg)*.5) :
                FString::Printf(TEXT("%.0f KG/H"),State.flowKgHour[I]),29);
        }
        else
        {
            D.Text(X,416,FString::Printf(TEXT("%.0f"),State.oilPsi[I]),36,State.oilPsi[I]<12 ? InkAmber : InkWhite);
            D.Text(X,484,FString::Printf(TEXT("%.0f"),State.oilC[I]),36);
            D.Text(X,552,FString::Printf(TEXT("%.0f"),State.flowKgHour[I]),36);
            D.Text(X,620,FString::Printf(TEXT("%.0f"),State.thrustLbs[I]),36);
        }
    }
    if (Lower)
    {
        D.Text(384,416,TEXT("OIL PSI"),26,InkCyan);
        D.Text(384,484,TEXT("OIL C"),26,InkCyan);
        D.Text(384,552,TEXT("KG/H"),26,InkCyan);
        D.Text(384,620,TEXT("THR LB"),26,InkCyan);
        D.Text(384,718,FString::Printf(TEXT("FUEL %.0f KG"),State.fuelKg),38,InkGreen);
    }
    else
    {
        D.Text(384,154,TEXT("THR"),24,InkCyan);
        if (N1Reference>0) D.Text(384,92,FString::Printf(TEXT("N1 REF %.1f"),N1Reference),26,InkGreen);
        D.Text(384,195,FString::Printf(TEXT("%.0f%%"),Controls.throttle*100),33);
        D.Text(384,471,TEXT("FUEL"),24,InkCyan);
        D.Text(384,507,FString::Printf(TEXT("%.1f T"),State.fuelKg/1000),32);
        D.Text(143,725,State.gear>.99 ? TEXT("GEAR DN") : State.gear<.01 ? TEXT("GEAR UP") : TEXT("TRANSIT"),28,InkGreen);
        D.Text(384,725,FString::Printf(TEXT("FLAPS %d"),Handling::FlapDegrees(State.flaps)),28,InkGreen);
        D.Text(625,725,Controls.spoilers ? TEXT("SPD BRK") : Controls.reverse ? TEXT("REV") :
            Controls.brake ? TEXT("BRAKE") : TEXT(""),28,InkAmber);
    }
}

void AAirliner::RenderAirspeed(UCanvas* Canvas,int32,int32) { DrawStandbyDial(Canvas,0); }
void AAirliner::RenderAltimeter(UCanvas* Canvas,int32,int32) { DrawStandbyDial(Canvas,1); }
void AAirliner::RenderClock(UCanvas* Canvas,int32,int32) { DrawStandbyDial(Canvas,2); }

void AAirliner::DrawStandbyDial(UCanvas* Canvas,int32 Dial)
{
    if (!Canvas) return;
    FDisplay D{Canvas};
    D.Fill(0,0,256,256,InkTape);
    const FVector2D C(128,128);
    const double Sweep = Dial==0 ? 270 : 360, StartAngle = Dial==0 ? -135 : 0;
    const int32 Count = Dial==0 ? 36 : 60;
    D.Arc(C,113,0,360,InkGrey,3);
    for (int I=0;I<Count+(Dial==0);++I)
    {
        const bool Major = I%(Dial==0 ? 4 : Dial==1 ? 6 : 5)==0;
        const double A = StartAngle+Sweep*I/Count;
        D.Line(C+D.Polar(A,Major ? 91 : 100),C+D.Polar(A,111),InkWhite,Major ? 3 : 1.5f);
        if (Major)
        {
            const auto P = C+D.Polar(A,73);
            D.Text(P.X,P.Y,FString::FromInt(Dial==0 ? I*10 : Dial==1 ? I/6 : I ? I/5 : 12),18);
        }
    }
    if (Dial==0)
    {
        D.Text(128,89,TEXT("KNOTS"),18);
        D.Line(C,C+D.Polar(-135+270*FMath::Clamp(State.knots/360.,0.,1.),94),InkWhite,5);
    }
    else if (Dial==1)
    {
        const double Feet = (State.height-3.3)/.3048+(StandbyBaro-Controls.seaLevelHpa)*27;
        D.Text(128,86,TEXT("ALT"),18);
        D.Text(128,166,FString::Printf(TEXT("%d"),StandbyBaro),19);
        D.Line(C,C+D.Polar(Feet*.36,95),InkWhite,4);
        D.Line(C,C+D.Polar(Feet*.036,59),InkWhite,7);
        D.Line(C,C+D.Polar(Feet*.0036,39),InkAmber,3);
    }
    else
    {
        const int32 Elapsed = FMath::FloorToInt32(ChronoSeconds());
        D.Text(128,167,ChronoState ? FString::Printf(TEXT("ET %02d:%02d"),Elapsed/60,Elapsed%60) : FString(TEXT("ET")),
            ChronoState ? 24 : 16);
        D.Line(C,C+D.Polar(FlightSeconds*.1,62),InkWhite,6);
        D.Line(C,C+D.Polar(FlightSeconds*6,97),InkAmber,3);
    }
    D.Arc(C,5,0,360,InkWhite,5);
}

void AAirliner::RenderCduLeft(UCanvas* Canvas,int32,int32) { DrawCdu(Canvas,0); }
void AAirliner::RenderCduRight(UCanvas* Canvas,int32,int32) { DrawCdu(Canvas,1); }

void AAirliner::DrawCdu(UCanvas* Canvas,int32 Side)
{
    if (!Canvas) return;
    FDisplay D{Canvas};
    D.Fill(0,0,768,768,InkBlack);
    TArray<FString> Rows;
    Computer.Page(Side,State,Rows);
    const auto& Unit = Computer.Cdu[Side];
    const float Gain = Unit.Brightness;
    D.Text(384,48,Rows[0],43,(Computer.Editing ? InkAmber : InkGreen)*Gain);
    for (int32 I=1; I<=6; ++I)
    {
        const double Y = 110+(I-1)*108;
        D.Text(384,Y,Rows[I],46,(I==6 ? InkCyan : InkWhite)*Gain);
    }
    D.Line({22,688},{746,688},InkGrey,2);
    D.Text(384,713,Rows[7],40,(Unit.Message.IsEmpty() ? InkWhite : InkAmber)*Gain);
}
