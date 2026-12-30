#include "Lamps.h"
#include "SimGameMode.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
    UInstancedStaticMeshComponent* Dress(UInstancedStaticMeshComponent* Made,USceneComponent* Parent,const TCHAR* Look,int32 Floats)
    {
        Made->SetupAttachment(Parent);
        Made->SetMobility(EComponentMobility::Movable);
        Made->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane")));
        Made->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Made->SetCastShadow(false);
        Made->bAffectDistanceFieldLighting = false;
        Made->bAffectDynamicIndirectLighting = false;
        Made->SetNumCustomDataFloats(Floats);
        Made->CreateDynamicMaterialInstance(0,LoadObject<UMaterialInterface>(nullptr,Look));
        return Made;
    }
}

UGlowCards* UGlowCards::Make(USceneComponent* Parent,bool Night)
{
    auto* Made = NewObject<UGlowCards>(Parent->GetOwner());
    Dress(Made,Parent,TEXT("/Game/Environment/M_Glow.M_Glow"),5);
    if (auto* Look = Cast<UMaterialInstanceDynamic>(Made->GetMaterial(0))) Look->SetScalarParameterValue(TEXT("Night"),Night ? 1.f : 0.f);
    // Far away the cards outgrow the mesh they are made from.
    Made->SetBoundsScale(4);
    Made->RegisterComponent();
    return Made;
}

int32 UGlowCards::Put(FVector At,FLinearColor Colour,float Size,FVector Way,float Facing)
{
    const int32 I = AddInstance(FTransform(Way.Rotation(),At));
    const float Data[] = {Colour.R,Colour.G,Colour.B,Size,Facing};
    SetCustomData(I,Data,true);
    Shown.Add(Colour);
    return I;
}

void UGlowCards::Move(int32 I,FVector At)
{
    FTransform Place;
    if (!GetInstanceTransform(I,Place) || Place.GetLocation().Equals(At,.05)) return;
    Place.SetLocation(At);
    UpdateInstanceTransform(I,Place,false,true,true);
}

void UGlowCards::Shine(int32 I,FLinearColor Colour)
{
    if (!Shown.IsValidIndex(I) || Shown[I].Equals(Colour,.002f)) return;
    Shown[I] = Colour;
    SetCustomDataValue(I,0,Colour.R,false);
    SetCustomDataValue(I,1,Colour.G,false);
    SetCustomDataValue(I,2,Colour.B,true);
}

void FLamplight::Build(USceneComponent* Root)
{
    Glow = UGlowCards::Make(Root,true);
    auto Ground = [Root](float Near)
    {
        auto* Made = NewObject<UInstancedStaticMeshComponent>(Root->GetOwner());
        Dress(Made,Root,TEXT("/Game/Environment/M_Pool.M_Pool"),3);
        if (auto* Look = Cast<UMaterialInstanceDynamic>(Made->GetMaterial(0))) Look->SetScalarParameterValue(TEXT("Near"),Near);
        return Made;
    };
    Pools = Ground(9000);
    SmallPools = Ground(0);
}

void FLamplight::Patch(FVector At,float Radius,FLinearColor Colour,bool Small)
{
    auto* Group = (Small ? SmallPools : Pools).Get();
    if (!Group) return;
    const int32 I = Group->AddInstance(FTransform(FQuat::Identity,At,FVector(Radius/50,Radius/50,1)));
    const float Data[] = {Colour.R,Colour.G,Colour.B};
    Group->SetCustomData(I,Data,false);
}

void FLamplight::Add(const FPost& Post,float Pool,float Size)
{
    Posts.Add(Post);
    if (!Glow) return;
    Glow->Put(Post.At+Post.Way*8,Post.Colour*3.2f,Size,Post.Way,0);
    if (Pool<=0 || Post.Way.Z>-.1) return;
    const FVector Foot = Post.At-Post.Way*((Post.At.Z-Post.Floor)/Post.Way.Z);
    const double D2 = FMath::Square((Foot-Post.At).Size()/100);
    // Asphalt sends back about a twentieth of what falls on it.
    Patch(FVector(Foot.X,Foot.Y,Post.Floor+5),Pool,Post.Colour*(Post.Candela/D2*.05f/UE_PI),false);
}

void FLamplight::Finish()
{
    if (!Glow) return;
    for (UInstancedStaticMeshComponent* Group : {Pools.Get(),SmallPools.Get()}) Group->RegisterComponent();
    for (int32 I=0; I<44; ++I)
    {
        auto* Light = NewObject<USpotLightComponent>(Glow->GetOwner());
        Light->SetupAttachment(Glow->GetAttachParent());
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetIntensityUnits(ELightUnits::Candelas);
        Light->SetCastShadows(false);
        Light->SetSourceRadius(12);
        Light->SetVisibility(false);
        Light->SetVolumetricScatteringIntensity(.6f);
        Light->RegisterComponent();
        Lights.Add(Light);
    }
    Holds.Init(-1,Lights.Num());
}

void FLamplight::Follow(FVector Eye,FVector Look,float Dark,float Real)
{
    Shining = 0;
    if (Lights.IsEmpty()) return;
    if (Dark<=.01f)
    {
        for (int32 I=0; I<Lights.Num(); ++I) if (Holds[I]>=0) { Lights[I]->SetVisibility(false); Holds[I] = -1; }
        return;
    }
    struct FNear { double Score; int32 Post; };
    TArray<FNear> Near;
    for (int32 I=0; I<Posts.Num(); ++I)
    {
        const FVector To = Posts[I].At-Eye;
        const double Far = To.Size();
        if (Far>30000*Posts[I].Weight) continue;
        // One behind the camera still lights what is next to it.
        const double Ahead = FVector::DotProduct(To,Look)/FMath::Max(1.,Far);
        const double Score = FMath::Max(0.,Far-Posts[I].Radius)*(1.45-.45*Ahead)/Posts[I].Weight;
        Near.Add({Score,I});
    }
    Near.Sort([](const FNear& A,const FNear& B) { return A.Score<B.Score; });
    const double Last = Near.Num()>Lights.Num() ? Near[Lights.Num()].Score : 30000;
    // The nearest cast shadows: under trees and parked cars, and to keep them out of the cabin.
    TSet<int32> Solid;
    for (int32 I=0; I<FMath::Min(Near.Num(),6); ++I) Solid.Add(Near[I].Post);
    TMap<int32,float> Wanted;
    for (int32 I=0; I<FMath::Min(Near.Num(),Lights.Num()); ++I)
        Wanted.Add(Near[I].Post,FMath::Clamp(float((Last-Near[I].Score)/(Last*.22+1)),0.f,1.f));
    auto Shine = [&](int32 I,float Share)
    {
        const FPost& Post = Posts[Holds[I]];
        Lights[I]->SetIntensity(Post.Candela*Share*Dark*Real);
        Lights[I]->SetCastShadows(Solid.Contains(Holds[I]));
        ++Shining;
    };
    // Those already lit keep their light, so that nothing jumps.
    TArray<int32> Free;
    for (int32 I=0; I<Lights.Num(); ++I)
    {
        const float* Share = Holds[I]>=0 ? Wanted.Find(Holds[I]) : nullptr;
        if (!Share) { Free.Add(I); continue; }
        Shine(I,*Share);
        Wanted.Remove(Holds[I]);
    }
    for (const auto& Pair : Wanted)
    {
        const int32 I = Free.Pop();
        const FPost& Post = Posts[Pair.Key];
        auto* Light = Lights[I].Get();
        Holds[I] = Pair.Key;
        Light->SetWorldLocationAndRotation(Post.At,Post.Way.Rotation());
        Light->SetLightColor(Post.Colour);
        Light->SetAttenuationRadius(Post.Radius);
        Light->SetOuterConeAngle(Post.Cone);
        Light->SetInnerConeAngle(Post.Cone*.35f);
        Light->SetVisibility(true);
        Shine(I,Pair.Value);
    }
    for (int32 I : Free) if (Holds[I]>=0) { Lights[I]->SetVisibility(false); Holds[I] = -1; }
}

UCarLamps::UCarLamps()
{
    PrimaryComponentTick.bCanEverTick = false;
}

namespace
{
    // How each kind looks when lit: its colour, how bright, and seconds to warm up.
    struct FKind { const TCHAR* Name; FLinearColor Lit; float Bright, Warm; };
    const FKind LampKinds[UCarLamps::Kinds] = {
        {TEXT("dip"),{1.f,.95f,.86f},9,.10f},{TEXT("main"),{1.f,.90f,.74f},9,.09f},{TEXT("side"),{1.f,.80f,.55f},1.8f,.06f},
        {TEXT("tail"),{1.f,.012f,.010f},.75f,.07f},{TEXT("brake"),{1.f,.008f,.006f},4.2f,.07f},{TEXT("stop"),{1.f,.008f,.006f},3.4f,.05f},
        {TEXT("turn"),{1.f,.34f,.015f},4.6f,.06f},{TEXT("fog"),{1.f,.03f,.02f},4.4f,.07f},{TEXT("back"),{1.f,.93f,.82f},3.6f,.07f}};
}

void UCarLamps::Fit(const TArray<TPair<FName,UMaterialInstanceDynamic*>>& Finishes,FVector Origin,int32 Count)
{
    for (const auto& Pair : Finishes)
    {
        FString Name = Pair.Key.ToString();
        if (!Name.RemoveFromStart(TEXT("lamp:"))) continue;
        FPart Part;
        Part.Look = Pair.Value;
        Part.Side = Name.EndsWith(TEXT("R"),ESearchCase::CaseSensitive) ? 1 : 0;
        if (Name.EndsWith(TEXT("R"),ESearchCase::CaseSensitive) || Name.EndsWith(TEXT("L"),ESearchCase::CaseSensitive)) Name.LeftChopInline(1);
        const bool Bowl = Name.RemoveFromEnd(TEXT("bowl"));
        Part.Share = Bowl ? .10f : 1.f;
        Part.Kind = INDEX_NONE;
        for (int32 K=0; K<Kinds; ++K) if (Name==LampKinds[K].Name) Part.Kind = K;
        if (!ensureMsgf(Part.Kind>=0,TEXT("Unknown lamp %s"),*Name)) continue;
        Pair.Value->GetVectorParameterValue(FName(TEXT("Tint")),Part.Cold);
        Parts.Add(Part);
    }
    if (!FApp::CanEverRender()) return;
    Glow = UGlowCards::Make(this,false);
    for (int32 Side=0; Side<2; ++Side)
    {
        const double S = Side ? 1 : -1;
        auto Halo = [&](int32 Kind,FVector At,FVector Way,FLinearColor Colour,float Size,float Facing)
        {
            Halos.Add({Glow->Put(Origin+At,FLinearColor::Black,Size,Way,Facing),Kind,Side,Colour});
        };
        const FVector Ahead(1,0,0), Behind(-1,0,0);
        Halo(Dip,{208,S*66,64},Ahead,LampKinds[Dip].Lit*2.2f,17,.92f);
        Halo(High,{213,S*52,63},Ahead,LampKinds[High].Lit*3.4f,22,.97f);
        Halo(Tail,{-234,S*66,74},Behind,LampKinds[Tail].Lit*.5f,12,.8f);
        Halo(Tail,{-235,S*47,74},Behind,LampKinds[Tail].Lit*.4f,10,.8f);
        Halo(Brake,{-234,S*66,74},Behind,LampKinds[Brake].Lit*1.6f,24,.8f);
        Halo(Turn,{-235,S*47,74},Behind,LampKinds[Turn].Lit*1.2f,18,.7f);
        Halo(Turn,{214,S*66,45},Ahead,LampKinds[Turn].Lit*1.0f,16,.7f);
        Halo(Turn,{90,S*90,66},{0,S,0},LampKinds[Turn].Lit*.6f,8,.6f);
        if (!Side) { Halo(Stop,{-222,0,89.4},Behind,LampKinds[Stop].Lit*.9f,14,.8f); Halo(Back,{-237,-60,41},Behind,LampKinds[Back].Lit*.9f,16,.7f); }
        else Halo(Fog,{-237,60,41},Behind,LampKinds[Fog].Lit*1.2f,16,.8f);
    }
    auto* Pattern = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/M_Beam.M_Beam"));
    for (int32 I=0; I<Count; ++I)
    {
        auto* Beam = NewObject<USpotLightComponent>(GetOwner());
        Beam->SetupAttachment(this);
        // Just ahead of the bumper, or the nose would stand in its own light.
        Beam->SetRelativeLocation(Origin+FVector(226,Count>1 ? (I ? 64. : -64.) : 0.,64));
        Beam->SetMobility(EComponentMobility::Movable);
        Beam->SetIntensityUnits(ELightUnits::Candelas);
        Beam->SetLightColor(LampKinds[Dip].Lit);
        Beam->SetOuterConeAngle(42);
        Beam->SetInnerConeAngle(40);
        Beam->SetAttenuationRadius(17000);
        Beam->SetSourceRadius(5);
        Beam->SetCastShadows(Count>1);
        Beam->SetVolumetricScatteringIntensity(.07f);
        Beam->SetVisibility(false);
        if (Pattern)
        {
            auto* Look = UMaterialInstanceDynamic::Create(Pattern,this);
            Beam->SetLightFunctionMaterial(Look);
            Patterns.Add(Look);
        }
        Beam->RegisterComponent();
        Beams.Add(Beam);
    }
    // One light for everything at the back.
    auto* Behind = NewObject<USpotLightComponent>(GetOwner());
    Behind->SetupAttachment(this);
    Behind->SetRelativeLocation(Origin+FVector(-242,0,70));
    // Backwards and down, so that the tail does not light itself.
    Behind->SetRelativeRotation(FRotator(-28,180,0));
    Behind->SetOuterConeAngle(68);
    Behind->SetInnerConeAngle(20);
    Behind->SetMobility(EComponentMobility::Movable);
    Behind->SetIntensityUnits(ELightUnits::Candelas);
    Behind->SetAttenuationRadius(900);
    Behind->SetSourceRadius(4);
    Behind->SetCastShadows(false);
    Behind->SetSpecularScale(.05f);
    Behind->SetVisibility(false);
    Behind->RegisterComponent();
    Rear.Add(Behind);
}

void UCarLamps::Set(const FState& State,float Dt)
{
    // 85 flashes a minute.
    if (State.Left || State.Right) BlinkClock += Dt; else BlinkClock = 0;
    const bool Now = (State.Left || State.Right) && FMath::Fmod(BlinkClock,.70f)<.36f;
    Flash = Now;
    for (int32 Side=0; Side<2; ++Side)
    {
        bool Want[Kinds] = {};
        Want[Dip] = Want[UCarLamps::Side] = Want[Tail] = State.On;
        Want[High] = State.On && State.Main;
        Want[Brake] = Want[Stop] = State.Brake;
        Want[Turn] = Now && (Side ? State.Right : State.Left);
        Want[Fog] = State.Fog;
        Want[Back] = State.Back;
        for (int32 K=0; K<Kinds; ++K)
        {
            const bool Front = K==Dip || K==High || K==UCarLamps::Side;
            if (Dead[(Front ? 0 : 2)+Side] && K!=Stop && K!=Turn) Want[K] = false;
            // A filament glows up and dies away.
            Heat[Side][K] = FMath::FInterpConstantTo(Heat[Side][K],Want[K] ? 1.f : 0.f,Dt,1/LampKinds[K].Warm);
        }
    }
    auto Power = [this](int32 Side,int32 K) { return Heat[Side][K]*Heat[Side][K]; };
    for (FPart& Part : Parts)
    {
        const FKind& Kind = LampKinds[Part.Kind];
        float Share = Power(Part.Side,Part.Kind);
        // The brake lamp glows as a tail lamp in between.
        if (Part.Kind==Brake) Share = FMath::Max(Share,.16f*Power(Part.Side,Tail));
        if (FMath::IsNearlyEqual(Share,Part.Shown,.002f) || !Part.Look.IsValid()) continue;
        Part.Shown = Share;
        Part.Look->SetVectorParameterValue(TEXT("Tint"),FMath::Lerp(Part.Cold,Kind.Lit,FMath::Min(1.f,Share*4)*(Part.Share<1 ? .3f : 1.f)));
        Part.Look->SetScalarParameterValue(TEXT("Glow"),FMath::Max(.05f*(1-Share),Kind.Bright*Part.Share*Share));
    }
    if (!Glow) return;
    // The eye is dazzled less by day.
    const auto* Game = GetWorld()->GetAuthGameMode<ASimGameMode>();
    const float Real = Game ? Game->Sight.Lamp : 1.f;
    const float Adapted = Game ? FMath::Lerp(.35f,1.f,Game->Clock.Dark()) : 1.f;
    for (const FHalo& Halo : Halos) Glow->Shine(Halo.Card,Halo.Colour*(Power(Halo.Side,Halo.Kind)*Adapted));
    for (int32 I=0; I<Beams.Num(); ++I)
    {
        auto Of = [&](int32 K) { return Beams.Num()>1 ? Power(I,K) : (Power(0,K)+Power(1,K))*.5f; };
        const float Low = Of(Dip), Main = Of(High), Both = FMath::Max(Low,Main);
        Beams[I]->SetVisibility(Both>.01f);
        Beams[I]->SetIntensity((Beams.Num()>1 ? 4200.f : 7000.f)*Both*(1+1.6f*Main)*Real);
        if (Patterns.IsValidIndex(I)) Patterns[I]->SetScalarParameterValue(TEXT("High"),Main);
    }
    for (auto& Light : Rear)
    {
        FLinearColor Sum(0,0,0);
        for (int32 S=0; S<2; ++S)
            Sum += LampKinds[Tail].Lit*(.8f*Power(S,Tail)+6.f*Power(S,Brake)+1.6f*Power(S,Fog))+LampKinds[Back].Lit*(S ? 0 : 5.f*Power(S,Back))+LampKinds[Turn].Lit*1.4f*Power(S,Turn);
        const float Peak = Sum.GetMax();
        Light->SetVisibility(Peak>.02f);
        if (Peak<=.02f) continue;
        Light->SetIntensity(Peak*Real);
        Light->SetLightColor(Sum/Peak);
    }
}
