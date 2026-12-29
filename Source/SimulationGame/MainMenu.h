#pragma once
#include "CoreMinimal.h"

class AHUD;
class UCanvas;
class ASimGameMode;

// The first thing Esc opens: new game, options and quit, drawn over the paused game.
struct FMainMenu
{
    enum class EScreen { Closed, Main, NewGame, Options, Loading };
    struct FItem
    {
        FString Label, Note;
        TFunction<void()> Action;
    };
    EScreen Screen = EScreen::Closed;
    TArray<FItem> Items;
    int32 Row = 0;
    // Where the items were last drawn, in viewport pixels.
    const TArray<FBox2D>& Areas() const { return ItemAreas; }

    bool Open() const { return Screen!=EScreen::Closed; }
    // True while this menu, rather than the settings, takes the keys.
    bool Active() const { return Screen==EScreen::Main || Screen==EScreen::NewGame; }
    void Show(ASimGameMode& Game,EScreen Next);
    void Move(int32 Direction);
    void Activate();
    void Hover(FVector2D At);
    void Click(ASimGameMode& Game,FVector2D At);
    // The loading screen. Share is how far it has come, 0 to 1.
    static void Wait(class AHUD& Hud,class UCanvas& Canvas,float Width,float Height,float Share);
    void Draw(AHUD& Hud,UCanvas& Canvas,const struct FRaceTrack& Track,float Width,float Height);

private:
    TArray<FBox2D> ItemAreas;
    FBox2D BackArea = FBox2D(ForceInit);
};
