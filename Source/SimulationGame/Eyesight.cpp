#include "Eyesight.h"
#include "Airliner.h"
#include "SimGameMode.h"
#include "Skyline.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/RectLightComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

float FEyesight::OpenGround(float Height,float Cover)
{
    // Clear sky by the height of the sun, twilight by the usual tables, and at the bottom a high moon.
    static const FVector2f Table[] = {{-18,.2f},{-12,.21f},{-9,.35f},{-6,3.6f},{-4,25},{-2,130},{0,450},{2,1300},{5,4500},{10,12000},{20,31000},{30,52000},{40,72000},{50,90000},{60,103000}};
    float Clear = Table[0].Y;
    if (Height>=Table[UE_ARRAY_COUNT(Table)-1].X) Clear = Table[UE_ARRAY_COUNT(Table)-1].Y;
    else
        for (int32 I=1; I<UE_ARRAY_COUNT(Table); ++I)
            if (Height>Table[I-1].X && Height<=Table[I].X)
                Clear = FMath::Exp(FMath::Lerp(FMath::Loge(Table[I-1].Y),FMath::Loge(Table[I].Y),(Height-Table[I-1].X)/(Table[I].X-Table[I-1].X)));
    // A closed grey sky lets a sixth through.
    return Clear*FMath::Lerp(1.f,.17f,Cover);
}

bool FEyesight::FRoom::On() const
{
    return Lights.Num() && Lights[0].IsValid() && Lights[0]->IsVisible();
}

float FEyesight::FRoom::Lux() const
{
    // Six tenths of the light reach the floor, the rest is lost on walls and in the fittings.
    const FVector Size = Box.GetSize()/100;
    return On() ? float(Lumens*.6/FMath::Max(1.,Size.X*Size.Y)) : 0.f;
}

void FEyesight::Outside(float Height,float Cover,float Sun,float Sky)
{
    SunOn = Sun;
    SkyOn = FMath::Max(Sky,.01f);
    Unit = (SunOn+SkyOn)/OpenGround(Height,Cover);
    Lamp = FMath::Clamp(FMath::Sqrt(Unit/.5f),.01f,1.f);
    Night = FMath::Clamp((-Height)/8,0.f,1.f);
    // A low sun or a closed sky: the eye opens for the hour itself, by a quarter of what is missing.
    Hour = FMath::Clamp(FMath::Log2(9.6f/(SunOn+SkyOn))*.27f,0.f,1.f)*(1-Night);
}

float FEyesight::At(ASimGameMode& Game,FVector Point,const AActor* Own,float& Real) const
{
    auto* World = Game.GetWorld();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(LightMeter),false,Own);
    FCollisionObjectQueryParams Solid(ECC_WorldStatic);
    Solid.AddObjectTypesToQuery(ECC_WorldDynamic);
    auto Open = [&](FVector Way,double Far) { return !World->LineTraceTestByObjectType(Point,Point+Way*Far,Solid,Params); };
    // Thirteen looks at the sky, spread so that each brings the same light to level ground.
    int32 Seen = 0;
    constexpr int32 Looks = 13;
    for (int32 I=0; I<Looks; ++I)
    {
        const double R = FMath::Sqrt((I+.5)/Looks), Turn = I*2.39996;
        Seen += Open(FVector(R*FMath::Cos(Turn),R*FMath::Sin(Turn),FMath::Sqrt(1-R*R)),6000);
    }
    const FVector Way = Game.Clock.Sun();
    const float Direct = SunOn>.001f && (Way.Z<=0 || Open(Way,30000)) ? SunOn : 0.f;
    // Some light finds its way round every corner.
    const float Day = Direct+SkyOn*FMath::Max(float(Seen)/Looks,.12f);
    const FRoom* Within = Room(Point);
    const float Lamps = Within ? Within->Lux() : 0.f;
    Real = Day/Unit+Lamps;
    return Day+Lamps*Lamp;
}

void FEyesight::Meter(ASimGameMode& Game)
{
    const auto* PC = Game.GetWorld()->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager) return;
    const FVector Eye = PC->PlayerCameraManager->GetCameraLocation(), Look = PC->PlayerCameraManager->GetCameraRotation().Vector();
    const APawn* Own = PC->GetPawn();
    // Half of what counts is where the eye is, half is what it looks at.
    FHitResult Hit;
    FCollisionObjectQueryParams Solid(ECC_WorldStatic);
    Solid.AddObjectTypesToQuery(ECC_WorldDynamic);
    float RealHere = 0, RealThere = 0, Beyond = 0;
    float Here = At(Game,Eye,Own,RealHere);
    // Straight ahead, to both sides and a little down.
    const FRotator Spots[] = {{0,0,0},{0,-24,0},{0,24,0},{-12,0,0}};
    for (const FRotator& Spot : Spots)
    {
        const FVector Way = (Look.Rotation()+Spot).Vector();
        const bool Met = Game.GetWorld()->LineTraceSingleByObjectType(Hit,Eye,Eye+Way*9000,Solid,FCollisionQueryParams(SCENE_QUERY_STAT(LightMeter),false,Own));
        float Real = 0;
        Beyond += At(Game,Met ? Hit.ImpactPoint+Hit.ImpactNormal*40 : Eye+Way*9000,Own,Real)/UE_ARRAY_COUNT(Spots);
        RealThere += Real/UE_ARRAY_COUNT(Spots);
    }
    const FRoom* Within = Room(Eye);
    InLit = Within && Within->On();
    bool Seated = false;
    // Under the roof of a car or a flight deck an eighth of the light is left.
    if (Own)
    {
        const FVector In = Own->GetActorTransform().InverseTransformPosition(Eye);
        Seated = Own->IsA<ASkyline>() ? FMath::Abs(In.X)<140 && FMath::Abs(In.Y)<76 && In.Z<110 && In.Z>-40
            : Own->IsA<AAirliner>() && In.X>1200 && In.X<1640 && FMath::Abs(In.Y)<175 && In.Z>-40 && In.Z<230;
        if (Seated) { Here *= .08f; RealHere *= .08f; }
    }
    Lux = FMath::Sqrt(RealHere*RealThere);
    const float Dimmer = FMath::Log2((SunOn+SkyOn)/FMath::Max(1e-5f,FMath::Sqrt(Here*Beyond)));
    // Glare counts by its amount: a lit hangar across a dark apron closes the eye.
    const float Glare = FMath::Log2((Here+Beyond)*.5f/(SunOn+SkyOn));
    // Shade within a stop or so is left as it looks. Beyond that the eye makes up for about half. At night it is open already,
    // and only closes for a room full of light.
    Want = Dimmer>1 ? FMath::Min(3.f,(Dimmer-1)*.55f)*(1-Night) : Glare>3 ? FMath::Max(-7.f,(3-Glare)*.9f) : 0.f;
    // The driver and the pilots keep their instruments readable.
    if (Seated) { Want = FMath::Max(Want,-1.5f); InLit = false; }
    Want += Hour;
    Jump |= FVector::Dist(Eye,Was)>3000;
    Was = Eye;
}

void FEyesight::Advance(float Seconds,APostProcessVolume& Lens)
{
    Indoors = Jump ? float(InLit) : FMath::FInterpTo(Indoors,float(InLit),Seconds,.8f);
    if (Jump) Stops = Want;
    // Closing takes half a second, opening rather longer.
    else Stops = FMath::FInterpTo(Stops,Want,Seconds,Want<Stops ? 2.2f : .9f);
    Jump = false;
    Lens.Settings.AutoExposureBias = Base+Stops+Extra;
}
