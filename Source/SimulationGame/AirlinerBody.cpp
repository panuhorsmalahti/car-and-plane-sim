#include "Airliner.h"
#include "VehicleArt.h"
#include "Components/TextRenderComponent.h"
#include "ProceduralMeshComponent.h"

void AAirliner::BuildJet()
{
    FVehicleArt Art;
    if (!ensureMsgf(Art.Read(TEXT("Airliner")),TEXT("Failed to load Airliner.vmesh"))) return;
    auto* Hull = GetRootComponent();
    Art.Mount(TEXT("Body"),Hull);
    Art.Mount(TEXT("Gear"),Wheels);
    for (double S : {-1.,1.})
    {
        Fans.Add(Art.Mount(TEXT("Fan"),Hull,{230,S*575,-151}));
        Yokes.Add(Art.Mount(TEXT("Yoke"),Hull,{1456,S*61,102}));
        Horizons.Add(Art.Mount(TEXT("Horizon"),Hull,{1477.5,S*66,101}));
        for (double Side : {-1.,1.})
        {
            auto* Digits = NewObject<UTextRenderComponent>(this);
            Digits->SetupAttachment(Hull);
            Digits->SetHorizontalAlignment(EHTA_Center);
            Digits->SetVerticalAlignment(EVRTA_TextCenter);
            Digits->SetWorldSize(Side<0 ? 2.2f : 1.75f);
            Digits->SetTextRenderColor(FColor(107,255,140));
            Digits->SetRelativeLocationAndRotation({1476,S*66+Side*10.2,101},FRotator(0,180,0));
            Digits->RegisterComponent();
            InstrumentsText.Add(Digits);
        }
    }
}

void AAirliner::UpdateDeck(double Seconds)
{
    if (Fans.Num()!=2) return;
    const int32 Speed = FMath::RoundToInt(State.knots);
    const int32 Feet = FMath::Max(0,FMath::RoundToInt((State.height-3.3)/.3048));
    for (int I=0; I<2; ++I)
    {
        const double N1 = I==0 ? State.n1Left : State.n1Right;
        Fans[I]->AddLocalRotation(FRotator(0,0,N1*Seconds*18));
        Yokes[I]->SetRelativeRotation(FRotator(0,0,Controls.roll*85));
        Yokes[I]->SetRelativeLocation({1456-Controls.pitch*7,I ? 61. : -61.,102});
        Horizons[I]->SetRelativeRotation(FRotator(0,0,-State.bank));
        Horizons[I]->SetRelativeLocation({1477.5,I ? 66. : -66.,101-FMath::Clamp(State.pitch*.18,-3.,3.)});
        if (Speed!=LastSpeed) InstrumentsText[2*I]->SetText(FText::AsNumber(Speed));
        if (Feet!=LastFeet) InstrumentsText[2*I+1]->SetText(FText::FromString(FString::FromInt(Feet)));
    }
    LastSpeed = Speed;
    LastFeet = Feet;
}
