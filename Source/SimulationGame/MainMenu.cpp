#include "MainMenu.h"
#include "RaceTrack.h"
#include "SimGameMode.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "GameFramework/HUD.h"
#include "Kismet/KismetSystemLibrary.h"

void FMainMenu::Show(ASimGameMode& Game,EScreen Next)
{
    // Coming back from a submenu keeps its entry selected.
    const int32 Return = Screen==EScreen::Options ? 2 : Screen==EScreen::Career ? 1 : 0;
    Screen = Next;
    Row = Next==EScreen::Main ? Return : 0;
    Items.Reset();
    ItemAreas.Reset();
    BackArea = FBox2D(ForceInit);
    TWeakObjectPtr<ASimGameMode> Mode(&Game);
    auto Add = [&](const TCHAR* Label,const TCHAR* Note,TFunction<void(ASimGameMode&)> Action)
    {
        Items.Add({Label,Note,[Mode,Action] { if (Mode.IsValid()) Action(*Mode); }});
    };
    if (Next==EScreen::Main)
    {
        Add(TEXT("New game"),TEXT("Race the Skyline or fly the 737"),[](ASimGameMode& G) { G.Front.Show(G,EScreen::NewGame); });
        Add(TEXT("Career"),TEXT("Licences, paid work, and a car that remembers"),[](ASimGameMode& G) { G.Front.Show(G,EScreen::Career); });
        Add(TEXT("Options"),TEXT("Display, graphics, audio, controls and keys"),[](ASimGameMode& G) { G.OpenOptions(); });
        Add(TEXT("Photo mode"),TEXT("Stop time and take pictures with a free camera"),[](ASimGameMode& G) { G.TogglePhoto(); });
        Add(TEXT("Quit"),TEXT("Close the game"),[](ASimGameMode& G)
        {
            UKismetSystemLibrary::QuitGame(&G,nullptr,EQuitPreference::Quit,false);
        });
    }
    else if (Next==EScreen::Career) { Sure = false; ListCareer(Game); }
    else if (Next==EScreen::NewGame)
    {
        Add(TEXT("Race"),TEXT("Skyline R34 at Ahvenisto: a race or a time trial"),[](ASimGameMode& G) { G.OpenOptions(TEXT("Race")); });
        Add(TEXT("Fly"),TEXT("Boeing 737-800: circuits, or Helsinki to Tampere"),[](ASimGameMode& G) { G.OpenOptions(TEXT("Flight")); });
    }
}

void FMainMenu::Move(int32 Direction)
{
    if (!Items.IsEmpty()) Row = (Row+Direction+Items.Num())%Items.Num();
}

void FMainMenu::Activate()
{
    // The action replaces the items, so copy it before running it.
    if (!Items.IsValidIndex(Row)) return;
    if (const auto Action = Items[Row].Action) Action();
}

void FMainMenu::Hover(FVector2D At)
{
    for (int32 I=0; I<ItemAreas.Num(); ++I) if (ItemAreas[I].IsInside(At)) Row = I;
}

void FMainMenu::Click(ASimGameMode& Game,FVector2D At)
{
    if (BackArea.bIsValid && BackArea.IsInside(At)) { Game.ToggleMenu(); return; }
    if (Screen==EScreen::Career)
        for (int32 I=0; I<Pages; ++I) if (PageAreas[I].bIsValid && PageAreas[I].IsInside(At)) { Turn(Game,I-Page); return; }
    for (int32 I=0; I<ItemAreas.Num(); ++I)
        if (ItemAreas[I].IsInside(At))
        {
            Row = I;
            Activate();
            return;
        }
}

void FMainMenu::Wait(AHUD& Hud,UCanvas& Canvas,float Width,float Height,float Share)
{
    const float U = FMath::Min(Width/1920.f,Height/1080.f);
    const FLinearColor Accent = FLinearColor::FromSRGBColor(FColor(232,163,61));
    FLinearColor Well = FLinearColor::White;
    Well.A = .12f;
    Hud.DrawRect(FLinearColor::FromSRGBColor(FColor(9,11,15)),0,0,Width,Height);
    FCanvasTextItem Item(FVector2D(Width/2,Height/2),FText::FromString(TEXT("LOADING")),
        FSlateFontInfo(LoadObject<UFont>(nullptr,TEXT("/Engine/EngineFonts/Roboto.Roboto")),FMath::Max(7,FMath::RoundToInt(30*U)),TEXT("Bold")),
        FLinearColor::FromSRGBColor(FColor(236,239,243)));
    Item.bCentreX = Item.bCentreY = true;
    Canvas.DrawItem(Item);
    Hud.DrawRect(Well,Width/2-160*U,Height/2+44*U,320*U,4*U);
    Hud.DrawRect(Accent,Width/2-160*U,Height/2+44*U,320*U*FMath::Max(.04f,Share),4*U);
}

void FMainMenu::Draw(AHUD& Hud,UCanvas& Canvas,const FRaceTrack& Track,float Width,float Height)
{
    // Same 1920 x 1080 sheet, colours and typeface as the settings.
    const float U = FMath::Min(Width/1920.f,Height/1080.f);
    auto Colour = [](uint8 R,uint8 G,uint8 B,uint8 A=255)
    {
        FLinearColor Result = FLinearColor::FromSRGBColor(FColor(R,G,B));
        Result.A = A/255.f;
        return Result;
    };
    const FLinearColor White = Colour(236,239,243), Grey = Colour(141,149,160), Accent = Colour(232,163,61);
    const FLinearColor Well = Colour(255,255,255,30);
    auto Rect = [&Hud](float X,float Y,float W,float H,FLinearColor Ink) { Hud.DrawRect(Ink,X,Y,W,H); };
    const UFont* Face = LoadObject<UFont>(nullptr,TEXT("/Engine/EngineFonts/Roboto.Roboto"));
    auto Text = [&Canvas,U,Face](const FString& Value,float X,float Y,float Size,FLinearColor Ink,bool Bold=false,bool Centre=false)
    {
        FCanvasTextItem Item(FVector2D(X,Y),FText::FromString(Value),
            FSlateFontInfo(Face,FMath::Max(7,FMath::RoundToInt(Size*U)),Bold ? TEXT("Bold") : TEXT("Regular")),Ink);
        Item.bCentreX = Centre;
        Item.bCentreY = true;
        Canvas.DrawItem(Item);
    };
    ItemAreas.Reset();
    if (Screen==EScreen::Loading) { Wait(Hud,Canvas,Width,Height,0); return; }
    if (Screen==EScreen::Career) { DrawCareer(Hud,Canvas,Width,Height); return; }

    Rect(0,0,Width,Height,Colour(9,11,15,Screen==EScreen::Main ? 110 : 205));
    const float Left = 130*U;
    if (Screen==EScreen::Main)
    {
        // A dark side panel that fades into the paused scene.
        // Whole pixels, or neighbouring strips would overlap in darker lines.
        const float Solid = FMath::RoundToFloat(660*U), Strip = FMath::Max(1.f,FMath::RoundToFloat(6*U));
        Rect(0,0,Solid,Height,Colour(9,11,15,190));
        for (int32 I=0; I<48; ++I) Rect(Solid+I*Strip,0,Strip,Height,Colour(9,11,15,uint8(190-I*190/48)));
    }
    Rect(Left,150*U,56*U,5*U,Accent);
    Text(Screen==EScreen::Main ? TEXT("HELSINKI") : TEXT("NEW GAME"),Left,205*U,46,White,true);
    Text(Screen==EScreen::Main ? TEXT("DRIVE AND FLIGHT") : TEXT("CHOOSE HOW TO START"),Left,262*U,17,Grey,true);

    if (Screen==EScreen::Main)
        for (int32 I=0; I<Items.Num(); ++I)
        {
            const float Top = (400+I*112)*U, Tall = 100*U, Wide = 520*U, X = Left-30*U;
            const bool Chosen = I==Row;
            ItemAreas.Emplace(FVector2D(X,Top),FVector2D(X+Wide,Top+Tall));
            if (Chosen)
            {
                Rect(X,Top,Wide,Tall,Colour(255,255,255,26));
                Rect(X,Top,5*U,Tall,Accent);
            }
            Text(Items[I].Label.ToUpper(),Left,Top+38*U,27,Chosen ? White : Colour(190,196,204),true);
            Text(Items[I].Note,Left,Top+73*U,13,Chosen ? Accent : Grey);
        }
    else
        for (int32 I=0; I<Items.Num(); ++I)
        {
            const float Wide = 800*U, Tall = 560*U, X = Width/2+(I ? 15*U : -Wide-15*U), Top = 330*U, Art = 410*U;
            const bool Chosen = I==Row;
            ItemAreas.Emplace(FVector2D(X,Top),FVector2D(X+Wide,Top+Tall));
            Rect(X,Top,Wide,Tall,Chosen ? Colour(48,54,64,245) : Colour(26,30,37,235));
            const FLinearColor Ink = Chosen ? White : Colour(120,128,140);
            const FVector2D Middle(X+Wide/2,Top+Art/2+10*U);
            if (I==0 && Track.Ready())
            {
                // The lap itself, north up, with the start line marked.
                FBox2D Bounds(ForceInit);
                for (const FVector& P : Track.Path) Bounds += FVector2D(P);
                const double Scale = FMath::Min(620*U/Bounds.GetSize().Y,320*U/Bounds.GetSize().X);
                auto Spot = [&](int32 K)
                {
                    const FVector2D P = FVector2D(Track.Path[K<Track.Path.Num() ? K : 0])-Bounds.GetCenter();
                    return Middle+FVector2D(P.Y,-P.X)*Scale;
                };
                for (int32 K=0; K<Track.Path.Num(); K+=8)
                {
                    const FVector2D A = Spot(K), B = Spot(K+8);
                    Hud.DrawLine(A.X,A.Y,B.X,B.Y,Ink,6*U);
                }
                const FVector2D Line = Spot(0);
                Rect(Line.X-14*U,Line.Y-3*U,28*U,6*U,Accent);
            }
            else if (I==1)
            {
                // A runway running away from the captain.
                auto Quad = [&](float X0,float W0,float Y0,float X1,float W1,float Y1,FLinearColor Fill)
                {
                    const FVector2D P[] = {Middle+FVector2D(X0-W0,Y0)*U,Middle+FVector2D(X0+W0,Y0)*U,
                        Middle+FVector2D(X1+W1,Y1)*U,Middle+FVector2D(X1-W1,Y1)*U};
                    for (int32 T : {0,1})
                    {
                        FCanvasTriangleItem Item(P[0],P[1+T],P[2+T],GWhiteTexture);
                        Item.SetColor(Fill);
                        Item.BlendMode = SE_BLEND_Translucent;
                        Canvas.DrawItem(Item);
                    }
                };
                Quad(0,330,165,0,22,-150,Colour(255,255,255,Chosen ? 38 : 20));
                auto Half = [](float Y) { return 22+308*(Y+150)/315; };
                for (int32 S : {-1,1})
                    Quad(S*.94f*Half(165),6,165,S*.94f*Half(-150),1,-150,Ink);
                for (int32 S=-4; S<=4; ++S)
                    if (S) Quad(S*.19f*Half(150),.055f*Half(150),150,S*.19f*Half(105),.055f*Half(105),105,Ink);
                const float Dash[] = {80,40,18,-14,-32,-58,-72,-93,-104,-120,-128,-140};
                for (int32 D=0; D<12; D+=2)
                    Quad(0,.03f*Half(Dash[D]),Dash[D],0,.03f*Half(Dash[D+1]),Dash[D+1],Chosen ? Accent : Ink);
            }
            if (Chosen) Rect(X,Top+Tall-6*U,Wide,6*U,Accent);
            Text(Items[I].Label.ToUpper(),X+36*U,Top+Art+48*U,34,Chosen ? White : Colour(190,196,204),true);
            Text(Items[I].Note,X+36*U,Top+Art+101*U,15,Chosen ? Accent : Grey);
        }

    // Key hints along the bottom. The Esc one is a button for the mouse.
    Rect(0,Height-64*U,Width,64*U,Colour(0,0,0,150));
    const TCHAR* Hints[][2] = { {Screen==EScreen::Main ? TEXT("\u2191 \u2193") : TEXT("\u2190 \u2192"),TEXT("Select")},
        {TEXT("ENTER"),TEXT("Confirm")}, {TEXT("ESC"),Screen==EScreen::Main ? TEXT("Resume") : TEXT("Back")} };
    float X = Left;
    for (const auto& Hint : Hints)
    {
        Rect(X,Height-47*U,72*U,30*U,Well);
        Text(Hint[0],X+36*U,Height-32*U,11,White,true,true);
        Text(Hint[1],X+84*U,Height-32*U,12,Grey);
        BackArea = FBox2D(FVector2D(X-10*U,Height-60*U),FVector2D(X+190*U,Height-4*U));
        X += 228*U;
    }
}
