#include "Trodden.h"
#include "SimGameMode.h"
#include "HelsinkiTraffic.h"
#include "Walker.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "RHI.h"

void FTrodden::Stamp(const FTrack& T,bool Aside,const FIntPoint* Before)
{
    if (Map.IsEmpty()) return;
    const FVector2D From(T.From), To(T.To), Along = To-From;
    const double Half = T.Width/2, Soft = Aside ? 14 : 5, Long = Along.SizeSquared();
    const FIntPoint Low = CellAt(FVector2D::Min(From,To)-(Half+Soft)), High = CellAt(FVector2D::Max(From,To)+(Half+Soft));
    if (High.X<Middle.X-Side/2 || Low.X>Middle.X+Side/2 || High.Y<Middle.Y-Side/2 || Low.Y>Middle.Y+Side/2) return;
    const FVector2D Forward = Long>1 ? Along/FMath::Sqrt(Long) : FVector2D(1,0);
    for (int32 Y=FMath::Max(Low.Y,Middle.Y-Side/2+1); Y<=FMath::Min(High.Y,Middle.Y+Side/2-1); ++Y)
    {
        const int32 Row = Wrap(Y);
        for (int32 X=FMath::Max(Low.X,Middle.X-Side/2+1); X<=FMath::Min(High.X,Middle.X+Side/2-1); ++X)
        {
            if (Before && Holds({X,Y},*Before)) continue;
            const FVector2D P((X+.5)*Cell,(Y+.5)*Cell);
            const FVector2D Off = P-From-Along*(Long>1 ? FMath::Clamp((P-From).Dot(Along)/Long,0.,1.) : 0.);
            const double Away = Off.Size();
            const float Down = float(FMath::Clamp((Half+Soft-Away)/Soft,0.,1.));
            if (Down<=0) continue;
            const int32 I = Row*Side+Wrap(X);
            FColor& C = Map[I];
            const uint8 Much = uint8(255*T.Hard*Down);
            // Blades lie the way the wheel went, and a little outwards.
            const FVector2D Lie = (Forward+Off/FMath::Max(Half,1.)*(Aside ? 1.1 : .5)).GetSafeNormal();
            if (Aside)
            {
                if (C.B<40) { C.R = uint8(127.5+127*Lie.X); C.G = uint8(127.5+127*Lie.Y); }
                C.A = FMath::Max(C.A,Much);
            }
            else if (Much>=C.B)
            {
                C.R = uint8(127.5+127*Lie.X); C.G = uint8(127.5+127*Lie.Y);
                C.B = Much;
                Hold[I] = FMath::Max(Hold[I],uint8(Much*T.Kept));
            }
            Full[Row] = Fresh[Row] = true;
        }
    }
}

void FTrodden::Press(FVector2D From,FVector2D To,double Width,float Hard,float Kept)
{
    Stamp({FVector2f(From),FVector2f(To),float(Width),FMath::Clamp(Hard,0.f,1.f),FMath::Clamp(Kept,0.f,1.f)},false);
}

void FTrodden::Brush(FVector2D From,FVector2D To,double Width)
{
    Stamp({FVector2f(From),FVector2f(To),float(Width),1,0},true);
}

void FTrodden::Track(FVector2D From,FVector2D To,double Width,float Hard,float Kept)
{
    constexpr int32 Most = 6000;
    const FTrack T{FVector2f(From),FVector2f(To),float(Width),FMath::Clamp(Hard,0.f,1.f),FMath::Clamp(Kept,0.f,1.f)};
    Stamp(T,false);
    if (Tracks.Num()<Most) Tracks.Add(T);
    else { Tracks[NextTrack] = T; NextTrack = (NextTrack+1)%Most; }
}

void FTrodden::Shift(FIntPoint To)
{
    const FIntPoint Old = Middle;
    Middle = To;
    // What comes into view stands up, but for the tracks remembered there.
    const bool Far = FMath::Abs(To.X-Old.X)>=Side || FMath::Abs(To.Y-Old.Y)>=Side;
    if (Far)
    {
        FMemory::Memzero(Map.GetData(),Map.Num()*sizeof(FColor));
        FMemory::Memzero(Hold.GetData(),Hold.Num());
        Full.Init(false,Side);
        Fresh.Init(true,Side);
    }
    else
    {
        for (int32 Y=To.Y-Side/2; Y<To.Y+Side/2; ++Y)
        {
            const int32 Row = Wrap(Y);
            if (!Full[Row]) continue;
            const bool Whole = FMath::Abs(Y-Old.Y)>=Side/2;
            for (int32 X=To.X-Side/2; X<To.X+Side/2; ++X)
                if (Whole || FMath::Abs(X-Old.X)>=Side/2) { const int32 I = Row*Side+Wrap(X); Map[I] = FColor(0,0,0,0); Hold[I] = 0; }
            Fresh[Row] = true;
        }
    }
    for (FTrack T : Tracks)
    {
        // By now the blades have come up as far as they will.
        T.Hard *= FMath::Max(T.Kept,.05f);
        T.Kept = 1;
        Stamp(T,false,Far ? nullptr : &Old);
    }
}

void FTrodden::Recover()
{
    // A quarter of a second's worth: footprints are gone within half a minute.
    ++Passes;
    for (int32 Row=0; Row<Side; ++Row)
    {
        if (!Full[Row]) continue;
        bool Any = false, Changed = false;
        for (int32 I=Row*Side; I<(Row+1)*Side; ++I)
        {
            FColor& C = Map[I];
            if (!(C.B|C.A)) continue;
            Any = true;
            if (C.B>Hold[I]) { C.B = uint8(FMath::Max(int32(Hold[I]),C.B-2)); Changed = true; }
            // Stems spring back half way at once, and take a minute over the rest.
            if (C.A) { C.A = uint8(FMath::Max(0,C.A-(C.A>130 ? 24 : Passes%2))); Changed = true; }
        }
        Full[Row] = Any;
        Fresh[Row] |= Changed;
    }
}

void FTrodden::Send()
{
    if (!Picture || !Picture->GetResource()) return;
    for (int32 Row=0; Row<Side; ++Row)
    {
        if (!Fresh[Row]) continue;
        int32 End = Row;
        while (End<Side && Fresh[End]) Fresh[End++] = false;
        const int32 Rows = End-Row, Bytes = Rows*Side*sizeof(FColor);
        auto* Copy = static_cast<uint8*>(FMemory::Malloc(Bytes));
        FMemory::Memcpy(Copy,&Map[Row*Side],Bytes);
        auto* Region = new FUpdateTextureRegion2D(0,Row,0,0,Side,Rows);
        Picture->UpdateTextureRegions(0,1,Region,Side*sizeof(FColor),sizeof(FColor),Copy,
            [](uint8* Data,const FUpdateTextureRegion2D* Regions) { FMemory::Free(Data); delete Regions; });
        Row = End;
    }
}

void FTrodden::Blow(const FVector& From,const FVector& Along,float Far,float Hard)
{
    if (Hard<=Strength) return;
    Mouth = From; Way = Along; Length = Far; Strength = Hard;
}

void FTrodden::Follow(ASimGameMode& Game,const FVector& Eye,float Dt)
{
    if (Map.IsEmpty())
    {
        Map.Init(FColor(0,0,0,0),Side*Side);
        Hold.Init(0,Side*Side);
        Full.Init(false,Side);
        Fresh.Init(false,Side);
    }
    const FIntPoint At = CellAt(FVector2D(Eye));
    // In steps of three metres; the shader stops short of the edge by more than that.
    if (FMath::Abs(int64(At.X)-Middle.X)>48 || FMath::Abs(int64(At.Y)-Middle.Y)>48) Shift(At);

    // The player's own feet: one after the other, 70 cm apart.
    auto* PC = Game.GetWorld()->GetFirstPlayerController();
    if (const auto* Person = PC ? Cast<AWalker>(PC->GetPawn()) : nullptr; Person && Person->GetCharacterMovement()->IsMovingOnGround())
    {
        const FVector Here = Person->GetActorLocation();
        const double Went = FVector::Dist2D(Here,StepAt);
        if (Went>70)
        {
            const FVector2D Ahead = FVector2D(Here-StepAt).GetSafeNormal(), Aside(-Ahead.Y,Ahead.X);
            const FVector2D Foot = FVector2D(Here)+Aside*(++Feet%2 ? 10 : -10);
            if (Went<400) Press(Foot-Ahead*9,Foot+Ahead*9,12,.85f,0);
            // A footprint in snow, unless there is a roof.
            const FHitResult& Floor = Person->GetCharacterMovement()->CurrentFloor.HitResult;
            const bool Firm = Game.Map.Firm(Foot);
            if (Went<400 && Game.Traffic && Game.Traffic->Tracks() && (Firm ? Game.Weather.Road>.7f : Game.Weather.Snow>.4f) &&
                !Game.GetWorld()->LineTraceTestByChannel(Here,Here+FVector(0,0,900),ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(Step),false,Person)))
            {
                const FVector Print(Foot,Floor.ImpactPoint.Z+1.7), Along(Ahead*15,0);
                Game.Traffic->Tracks()->Furrow(Print-Along,Print+Along,8,Feet%2 ? .3f : .7f,UTyreTrace::Foot);
            }
            StepAt = Here;
        }
        Brush(FVector2D(Here),FVector2D(Here)+FVector2D(Person->GetVelocity())*.05,42);
    }

    Clock += FMath::Min(Dt,60.f);
    for (; Clock>=.25; Clock -= .25) Recover();
    Send();

    if (Game.WorldState && (Strength>0 || Shown!=0))
    {
        auto* State = Game.GetWorld()->GetParameterCollectionInstance(Game.WorldState);
        State->SetVectorParameterValue(TEXT("BlastAt"),FLinearColor(FVector3f(Mouth).X,FVector3f(Mouth).Y,FVector3f(Mouth).Z,Strength));
        State->SetVectorParameterValue(TEXT("BlastWay"),FLinearColor(FVector3f(Way).X,FVector3f(Way).Y,FVector3f(Way).Z,FMath::Max(Length,100.f)));
        Shown = Strength;
    }
    Strength = 0;
}

void FTrodden::Dress(UMaterialInstanceDynamic& Look)
{
    if (!Picture)
    {
        Picture = TStrongObjectPtr<UTexture2D>(UTexture2D::CreateTransient(Side,Side,PF_B8G8R8A8,TEXT("Trodden")));
        if (!Picture) return;
        Picture->SRGB = false;
        Picture->CompressionSettings = TC_VectorDisplacementmap;
        Picture->Filter = TF_Bilinear;
        Picture->AddressX = Picture->AddressY = TA_Wrap;
        Picture->NeverStream = true;
        auto& Mip = Picture->GetPlatformData()->Mips[0];
        FMemory::Memzero(Mip.BulkData.Lock(LOCK_READ_WRITE),Side*Side*sizeof(FColor));
        Mip.BulkData.Unlock();
        Picture->UpdateResource();
        if (Fresh.Num()) Fresh.Init(true,Side);
    }
    Look.SetTextureParameterValue(TEXT("Trod"),Picture.Get());
    Look.SetScalarParameterValue(TEXT("Trodden"),1);
}

float FTrodden::Pressed(FVector2D At) const
{
    const FIntPoint C = CellAt(At);
    return Map.Num() && Holds(C,Middle) ? Map[Wrap(C.Y)*Side+Wrap(C.X)].B/255.f : 0;
}

float FTrodden::Brushed(FVector2D At) const
{
    const FIntPoint C = CellAt(At);
    return Map.Num() && Holds(C,Middle) ? Map[Wrap(C.Y)*Side+Wrap(C.X)].A/255.f : 0;
}
