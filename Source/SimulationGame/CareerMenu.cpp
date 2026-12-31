#include "MainMenu.h"
#include "Career.h"
#include "CareerJob.h"
#include "SimGameMode.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/HUD.h"

namespace
{
    const TCHAR* PageNames[] = {TEXT("DRIVING"),TEXT("FLYING"),TEXT("WORKSHOP"),TEXT("LOGBOOK")};

    FString Euros(int32 Sum) { return FString(Sum<0 ? TEXT("-") : TEXT(""))+TEXT("\u20AC")+FText::AsNumber(FMath::Abs(Sum)).ToString(); }

    FString Best(const FJob& Job,double Value)
    {
        switch (Job.Kind)
        {
        case FJob::Stop: return FString::Printf(TEXT("%.1f m"),Value);
        case FJob::Lap: return FRaceTrack::Clock(Value);
        case FJob::Race: return FString::Printf(TEXT("place %.0f"),Value);
        case FJob::Land: return FString::Printf(TEXT("%.0f fpm"),Value);
        default: return FString::Printf(TEXT("%d:%02d"),int32(Value)/60,int32(Value)%60);
        }
    }
}

void FMainMenu::Turn(ASimGameMode& Game,int32 Direction)
{
    Page = (Page+Direction+Pages)%Pages;
    Row = 0;
    Sure = false;
    ListCareer(Game);
}

void FMainMenu::ListCareer(ASimGameMode& Game)
{
    Items.Reset();
    ItemAreas.Reset();
    FCareer& Career = FCareer::Get();
    if (Game.Job) Game.Job->Keep();
    TWeakObjectPtr<ASimGameMode> Mode(&Game);
    if (Page==Driving || Page==Flying)
    {
        for (const FJob& Job : FCareer::Jobs())
        {
            if (Job.Air!=(Page==Flying)) continue;
            FItem& Item = Items.AddDefaulted_GetRef();
            Item.Label = Job.Title;
            Item.Note = Job.Brief;
            Item.Side = Job.Pay ? Euros(Job.Pay) : Job.Grants ? FString(TEXT("Exam")) : FString();
            const FString Why = Career.Barred(Job);
            const FCareer::FDone* Done = Career.Done.Find(Job.Id);
            Item.Shut = !Why.IsEmpty();
            Item.State = Item.Shut ? Why : !Done ? FString() : Done->Best>0 ? TEXT("Done, best ")+Best(Job,Done->Best) : FString(TEXT("Done"));
            if (!Item.Shut) Item.Action = [Mode,Go=FString::Printf(TEXT("%s?Job=%s"),Job.Options,Job.Id)] { if (Mode.IsValid()) Mode->StartGame(Go); };
        }
    }
    else if (Page==Workshop)
    {
        const bool Closed = Game.Job && !Game.Job->ShopOpen();
        int32 Index = 0;
        for (const FCareer::FWork& Work : Career.Workshop())
        {
            if (Index==1)
            {
                Items.Add({TEXT("Choose tyres"),TEXT("Road tyres last. Soft, medium and hard ones are for the circuit, wet ones for rain."),[Mode]
                {
                    if (!Mode.IsValid()) return;
                    auto& C = FCareer::Get();
                    C.Rubber = (C.Rubber+1)%Tire::Compounds;
                    Mode->Front.ListCareer(*Mode);
                },FString(),Tire::Kind(Career.Rubber).Name});
            }
            FItem& Item = Items.AddDefaulted_GetRef();
            Item.Label = Work.Title;
            Item.State = Work.State;
            Item.Side = Work.Price>0 ? Euros(Work.Price) : FString();
            const bool Dear = Career.Money-Work.Price<-FCareer::Credit;
            Item.Shut = Work.Price<=0 || Closed || Dear;
            Item.Note = Closed ? TEXT("Finish the job first. The workshop needs the car.") : Work.Price<=0 ? TEXT("Nothing to do here.") : Dear ? TEXT("The bank does not lend any more.") : TEXT("Enter has it done.");
            if (!Item.Shut) Item.Action = [Mode,Index]
            {
                if (!Mode.IsValid()) return;
                auto& C = FCareer::Get();
                const auto Offers = C.Workshop();
                if (Offers.IsValidIndex(Index) && C.Buy(Offers[Index]) && Mode->Job) Mode->Job->Collect();
                Mode->Front.ListCareer(*Mode);
            };
            ++Index;
        }
    }
    else
        Items.Add({Sure ? TEXT("Really start over?") : TEXT("Start over"),TEXT("Forgets the licences, the money and the car."),[Mode]
        {
            if (!Mode.IsValid()) return;
            FMainMenu& Menu = Mode->Front;
            if (Menu.Sure)
            {
                FCareer::Get().Reset();
                FCareer::Get().Save();
                if (Mode->Job) Mode->Job->Collect();
            }
            Menu.Sure = !Menu.Sure;
            Menu.ListCareer(*Mode);
        }});
    Row = FMath::Clamp(Row,0,FMath::Max(0,Items.Num()-1));
}

void FMainMenu::DrawCareer(AHUD& Hud,UCanvas& Canvas,float Width,float Height)
{
    const FCareer& Career = FCareer::Get();
    const float U = FMath::Min(Width/1920.f,Height/1080.f);
    auto Colour = [](uint8 R,uint8 G,uint8 B,uint8 A=255)
    {
        FLinearColor Result = FLinearColor::FromSRGBColor(FColor(R,G,B));
        Result.A = A/255.f;
        return Result;
    };
    const FLinearColor White = Colour(236,239,243), Grey = Colour(141,149,160), Faint = Colour(92,99,109), Accent = Colour(232,163,61), Green = Colour(96,190,120);
    auto Rect = [&Hud](float X,float Y,float W,float H,FLinearColor Ink) { Hud.DrawRect(Ink,X,Y,W,H); };
    const UFont* Face = LoadObject<UFont>(nullptr,TEXT("/Engine/EngineFonts/Roboto.Roboto"));
    enum { Left_, Centre_, Right_ };
    auto Text = [&](const FString& Value,float X,float Y,float Size,FLinearColor Ink,bool Bold=false,int32 Side=Left_)
    {
        const FSlateFontInfo Font(Face,FMath::Max(7,FMath::RoundToInt(Size*U)),Bold ? TEXT("Bold") : TEXT("Regular"));
        FCanvasTextItem Item(FVector2D(X,Y),FText::FromString(Value),Font,Ink);
        if (Side==Right_)
            Item.Position.X = X-FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Value,Font,1.f).X;
        Item.bCentreX = Side==Centre_;
        Item.bCentreY = true;
        Canvas.DrawItem(Item);
    };
    auto Lines = [&](const FString& Value,float X,float Y,float Size,int32 Most,FLinearColor Ink)
    {
        TArray<FString> Words;
        Value.ParseIntoArray(Words,TEXT(" "));
        FString Line;
        for (const FString& Word : Words)
        {
            if (Line.Len()+Word.Len()>=Most) { Text(Line,X,Y,Size,Ink); Y += Size*2.1f*U; Line.Reset(); }
            Line += (Line.IsEmpty() ? TEXT("") : TEXT(" "))+Word;
        }
        Text(Line,X,Y,Size,Ink);
        return Y+Size*2.1f*U;
    };

    Rect(0,0,Width,Height,Colour(9,11,15,222));
    const float Left = 130*U, Wide = 1010*U, Panel = Left+Wide+50*U, PanelWide = Width-130*U-Panel;
    Rect(Left,82*U,56*U,5*U,Accent);
    Text(TEXT("CAREER"),Left,136*U,46,White,true);
    Text(Euros(Career.Money),Width-130*U,122*U,34,Career.Money<0 ? Colour(224,96,80) : White,true,Right_);
    Text(FString::Printf(TEXT("%s     %s"),FCareer::LicenceName(false,Career.Licence(false)),FCareer::LicenceName(true,Career.Licence(true))),Width-130*U,168*U,14,Grey,false,Right_);

    for (int32 I=0; I<Pages; ++I)
    {
        const float X = Left+I*252*U, Top = 210*U;
        PageAreas[I] = FBox2D(FVector2D(X,Top),FVector2D(X+244*U,Top+54*U));
        Rect(X,Top,244*U,54*U,I==Page ? Colour(48,54,64,245) : Colour(26,30,37,235));
        if (I==Page) Rect(X,Top+50*U,244*U,4*U,Accent);
        Text(PageNames[I],X+122*U,Top+26*U,15,I==Page ? White : Grey,true,Centre_);
    }

    ItemAreas.Reset();
    const float Top = 290*U, Tall = FMath::Min(62.f,700.f/FMath::Max(1,Items.Num()))*U;
    for (int32 I=0; I<Items.Num(); ++I)
    {
        const FItem& Item = Items[I];
        const float Y = Page==Logbook ? Top+650*U : Top+I*Tall, Middle = Y+Tall/2-1.5f*U;
        const bool Chosen = I==Row;
        ItemAreas.Emplace(FVector2D(Left,Y),FVector2D(Left+Wide,Y+Tall-3*U));
        Rect(Left,Y,Wide,Tall-3*U,Chosen ? Colour(48,54,64,245) : Colour(26,30,37,215));
        if (Chosen) Rect(Left,Y,5*U,Tall-3*U,Accent);
        Text(Item.Label,Left+26*U,Middle,17,Item.Shut ? Faint : White,Chosen);
        Text(Item.State,Left+470*U,Middle,13,Item.State.StartsWith(TEXT("Done")) ? Green : Item.Shut ? Faint : Grey);
        Text(Item.Side,Left+Wide-24*U,Middle,16,Item.Shut ? Faint : Accent,true,Right_);
    }

    if (Page==Logbook)
    {
        for (int32 I=0; I<FMath::Min(Career.Log.Num(),15); ++I)
        {
            const auto& E = Career.Log[I];
            const float Y = Top+(20+I*42)*U;
            Text(E.Day,Left+10*U,Y,13,Faint);
            Text(E.Title,Left+140*U,Y,14,White);
            Text(E.Result,Left+430*U,Y,13,Grey);
            Text(E.Money ? Euros(E.Money) : FString(),Left+Wide-24*U,Y,14,E.Money<0 ? Colour(224,96,80) : Accent,true,Right_);
        }
        if (Career.Log.IsEmpty()) Text(TEXT("Nothing yet. The first exam of either licence is a good start."),Left+10*U,Top+20*U,15,Grey);
    }

    // What the chosen line is about.
    Rect(Panel,Top,PanelWide,700*U,Colour(20,23,29,235));
    const float X = Panel+32*U;
    float Y = Top+44*U;
    auto Fact = [&](const FString& Name,const FString& Value) { Text(Name,X,Y,14,Grey); Text(Value,Panel+PanelWide-32*U,Y,14,White,true,Right_); Y += 34*U; };
    if (Items.IsValidIndex(Row))
    {
        Text(Items[Row].Label,X,Y,22,White,true);
        Y = Lines(Items[Row].Note,X,Y+50*U,15,54,Colour(200,205,212))+16*U;
    }
    if (Page==Driving || Page==Flying)
    {
        // Which exams each licence still wants.
        const bool Air = Page==Flying;
        Rect(X,Y,PanelWide-64*U,1.5f*U,Colour(255,255,255,40));
        Y += 34*U;
        for (int32 Level=1; Level<=FCareer::Licences; ++Level)
        {
            Text(FCareer::LicenceName(Air,Level),X,Y,16,Career.Licence(Air)>=Level ? Green : White,true);
            Y += 32*U;
            for (const FJob& Job : FCareer::Jobs())
                if (Job.Air==Air && Job.Grants==Level)
                {
                    const bool Passed = Career.Passed(Job);
                    Rect(X+4*U,Y-5*U,10*U,10*U,Passed ? Green : Colour(255,255,255,40));
                    Text(Job.Title,X+28*U,Y,14,Passed ? White : Grey);
                    Y += 29*U;
                }
            Y += 14*U;
        }
    }
    else if (Page==Workshop)
    {
        Rect(X,Y,PanelWide-64*U,1.5f*U,Colour(255,255,255,40));
        Y += 34*U;
        const auto& C = Career.Car;
        Text(TEXT("Skyline GT-R"),X,Y,16,White,true); Y += 36*U;
        Fact(TEXT("Driven"),FString::Printf(TEXT("%s km"),*FText::AsNumber(FMath::FloorToInt32(C.Km)).ToString()));
        Fact(TEXT("Thinnest tread"),FString::Printf(TEXT("%.1f mm"),C.Tread()));
        Fact(TEXT("Thinnest brake pad"),FString::Printf(TEXT("%.1f mm"),C.Pads()));
        Fact(TEXT("Fuel"),FString::Printf(TEXT("%.0f L"),C.Fuel));
        const FString Fault = C.Unfit(), Grounded = Career.Jet.Unfit();
        Text(Fault.IsEmpty() ? TEXT("Fit for the road") : *Fault,X,Y,14,Fault.IsEmpty() ? Green : Colour(224,96,80)); Y += 60*U;
        Text(TEXT("Boeing 737-800, on lease"),X,Y,16,White,true); Y += 36*U;
        Fact(TEXT("Flown"),FString::Printf(TEXT("%s h"),*FText::AsNumber(FMath::FloorToInt32(Career.Jet.Hours)).ToString()));
        Fact(TEXT("Landings"),FText::AsNumber(Career.Jet.Landings).ToString());
        Text(Grounded.IsEmpty() ? TEXT("Fit to fly") : *Grounded,X,Y,14,Grounded.IsEmpty() ? Green : Colour(224,96,80));
    }
    else
    {
        Rect(X,Y,PanelWide-64*U,1.5f*U,Colour(255,255,255,40));
        Y += 34*U;
        Fact(TEXT("Driven"),FString::Printf(TEXT("%.0f km"),Career.Driven));
        Fact(TEXT("Races"),FString::Printf(TEXT("%d, %d won"),Career.Races,Career.Wins));
        Fact(TEXT("Flown"),FString::Printf(TEXT("%.1f h"),Career.Flown));
        Fact(TEXT("Flights"),FString::FromInt(Career.Flights));
    }

    Rect(0,Height-64*U,Width,64*U,Colour(0,0,0,150));
    const TCHAR* Hints[][2] = {{TEXT("\u2191 \u2193"),TEXT("Select")},{TEXT("\u2190 \u2192"),TEXT("Page")},{TEXT("ENTER"),TEXT("Confirm")},{TEXT("ESC"),TEXT("Back")}};
    float At = Left;
    for (const auto& Hint : Hints)
    {
        Rect(At,Height-47*U,72*U,30*U,Colour(255,255,255,30));
        Text(Hint[0],At+36*U,Height-32*U,11,White,true,Centre_);
        Text(Hint[1],At+84*U,Height-32*U,12,Grey);
        BackArea = FBox2D(FVector2D(At-10*U,Height-60*U),FVector2D(At+190*U,Height-4*U));
        At += 228*U;
    }
}
