#pragma once
#include "CoreMinimal.h"

class AHUD;
class UCanvas;
class ASimGameMode;

// Canvas-drawn options menu, driven by the keyboard or the mouse.
struct FSettingsMenu
{
    struct FItem
    {
        FString Label;
        TFunction<FString()> Value;
        TFunction<void(int32)> Change;
        TFunction<void()> Action;
        // Sliders report and accept their position along the track, 0 to 1.
        TFunction<float()> Fraction;
        TFunction<void(float)> SetFraction;
        // On/off rows draw as a two-part switch.
        TFunction<bool()> Switch;
    };
    struct FPage
    {
        FString Title;
        TArray<FItem> Items;
    };
    TArray<FPage> Pages;
    int32 Page = 0, Row = 0;
    bool Open = false;
    // Where the tabs and rows were last drawn, in viewport pixels.
    const TArray<FBox2D>& Tabs() const { return TabAreas; }
    const TArray<FBox2D>& Rows() const { return RowAreas; }

    void Build(ASimGameMode& Game);
    void MoveRow(int32 Direction);
    void MovePage(int32 Direction);
    void Adjust(int32 Direction);
    void Activate();
    void Click(FVector2D At);
    void Hover(FVector2D At);
    // Follows a held slider; releasing the button ends the drag.
    void Drag(FVector2D At,bool Held);
    void Draw(AHUD& Hud,UCanvas& Canvas,float Width,float Height);

private:
    // Screen areas recorded while drawing, for picking with the mouse.
    TArray<FBox2D> TabAreas, RowAreas, LessAreas, MoreAreas, TrackAreas;
    int32 Dragging = INDEX_NONE;
};
