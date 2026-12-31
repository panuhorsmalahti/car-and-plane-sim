#include "Career.h"
#include "Helsinki.h"
#include "LakeRoad.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace
{
    constexpr int32 Stamp = 0x52334337, Edition = 1;
    const FVector Nowhere(0);
    // Where jobs begin, with the way the car faces in Z, and where they end.
    const FVector Home(Helsinki::HomeX-420,Helsinki::HomeY+1500,90), Hangar(-2300,Helsinki::Parking,180), Shore(FLakeRoad::JunctionX-2780,FLakeRoad::Y,0);

    TArray<FJob> Board()
    {
        auto At = [](const FVector& P) { return FVector(P.X,P.Y,0); };
        const TCHAR* None = TEXT("");
        const TCHAR* EFHK = TEXT("EFHK");
        const TCHAR* EFTP = TEXT("EFTP");
        TArray<FJob> Out;
        auto Add = [&](FJob Job) { Out.Add(Job); };
        // Driving.
        Add({TEXT("brake"),TEXT("Emergency stop"),TEXT("On the handling course, get above 100 km/h and brake to a stop. The distance is measured from 100 km/h."),
            false,FJob::Stop,0,1,0,44,TEXT("Drive?Summer?Sky=Clear"),Nowhere,Nowhere,None,{},true,false,None});
        Add({TEXT("lap1"),TEXT("First clean lap"),TEXT("One lap of Ahvenisto inside the white lines, in the school's car."),
            false,FJob::Lap,0,1,0,135,TEXT("Track?Summer?Sky=Clear"),Nowhere,Nowhere,None,{},true,false,None});
        Add({TEXT("shuttle"),TEXT("Shuttle drive"),TEXT("Bring a customer's Skyline from your garage to Hangar 01. The customer pays for the wear, not for dents."),
            false,FJob::Deliver,0,0,300,200,TEXT("Drive?Sky=Clear"),Home,At(Hangar),TEXT("Hangar 01"),{},true,false,None});
        Add({TEXT("roam"),TEXT("Drive your own car"),TEXT("No task and no clock. Wear, fuel and damage stay with the car."),
            false,FJob::Roam,0,0,0,0,TEXT("Drive"),Home,Nowhere,None,{},false,false,None});
        Add({TEXT("parcel"),TEXT("Parts for the lake"),TEXT("Take a box of boat parts from Hangar 01 to the parking place at the lake. Hard knocks cost part of the pay."),
            false,FJob::Deliver,1,0,900,330,TEXT("Drive"),Hangar,At(Shore),TEXT("the lake"),{},false,false,None});
        Add({TEXT("winter"),TEXT("Winter night run"),TEXT("From the lake back home on snow and ice, in the dark, on studded tyres."),
            false,FJob::Deliver,1,0,1500,480,TEXT("Drive?Winter?Hour=21.5?Sky=Shower"),Shore,At(Home),TEXT("home"),{},false,false,None});
        Add({TEXT("club"),TEXT("Club race"),TEXT("Three laps of Ahvenisto against relaxed drivers. The first three get into the National class."),
            false,FJob::Race,1,2,2500,3,TEXT("Track?Race?Summer?Sky=Clear"),Nowhere,Nowhere,None,{3,0,0,1,false},false,false,None});
        Add({TEXT("lap2"),TEXT("Fast lap"),TEXT("One clean lap of Ahvenisto in your own car."),
            false,FJob::Lap,1,2,0,118,TEXT("Track?Summer?Sky=Clear"),Nowhere,Nowhere,None,{},false,false,None});
        Add({TEXT("national"),TEXT("National race"),TEXT("One lap of qualifying and five laps of racing against drivers who mean it."),
            false,FJob::Race,2,3,5000,3,TEXT("Track?Race?Summer"),Nowhere,Nowhere,None,{5,1,1,1,false},false,false,None});
        Add({TEXT("lap3"),TEXT("Lap of a professional"),TEXT("One clean lap of Ahvenisto in your own car. Good tyres and a sound car help."),
            false,FJob::Lap,2,3,0,110,TEXT("Track?Summer?Sky=Clear"),Nowhere,Nowhere,None,{},false,false,None});
        Add({TEXT("international"),TEXT("International race"),TEXT("Qualifying and eight laps with a stop in the pits, against the best. Tyres and fuel go twice as fast."),
            false,FJob::Race,3,0,12000,3,TEXT("Track?Race?Summer"),Nowhere,Nowhere,None,{8,3,1,2,true},false,false,None});
        // Flying.
        Add({TEXT("climb"),TEXT("Take-off and climb"),TEXT("Take off from runway 36 and climb straight ahead to 3,000 ft. Bring the gear and flaps up and stay below 250 kt."),
            true,FJob::Climb,0,1,0,0,TEXT("Fly?Depart?From=EFHK?Summer?Sky=Clear"),Nowhere,Nowhere,None,{},true,false,None});
        Add({TEXT("circuit"),TEXT("Circuit and landing"),TEXT("Take off, fly once around the airport and land on the runway you came from."),
            true,FJob::Land,0,1,0,0,TEXT("Fly?Depart?From=EFHK?Summer?Sky=Clear"),Nowhere,Nowhere,None,{},true,false,EFHK});
        Add({TEXT("tampere"),TEXT("Passengers to Tampere"),TEXT("Helsinki to Tampere-Pirkkala by the flight computer's route. A soft landing pays more."),
            true,FJob::Land,1,0,6000,0,TEXT("Fly?Depart?From=EFHK?To=EFTP"),Nowhere,Nowhere,None,{},false,false,EFTP});
        Add({TEXT("fog"),TEXT("Fog at Helsinki"),TEXT("Tampere to Helsinki, where the runway shows only at the last moment. Follow the beams."),
            true,FJob::Land,1,2,6500,0,TEXT("Fly?Depart?From=EFTP?To=EFHK?Autumn?Hour=8.5?Sky=Fog"),Nowhere,Nowhere,None,{},false,false,EFHK});
        Add({TEXT("freight"),TEXT("Winter night freight"),TEXT("Mail to Tampere through snowfall, onto a slippery runway."),
            true,FJob::Land,2,0,9000,0,TEXT("Fly?Depart?From=EFHK?To=EFTP?Winter?Hour=22?Sky=Shower"),Nowhere,Nowhere,None,{},false,false,EFTP});
        Add({TEXT("engine"),TEXT("Engine failure"),TEXT("The right engine burns out just after take-off. Put out the fire, come round and land at Helsinki."),
            true,FJob::Land,2,3,0,0,TEXT("Fly?Depart?From=EFHK?Summer?Sky=Clear"),Nowhere,Nowhere,None,{},true,true,EFHK});
        Add({TEXT("captain"),TEXT("Evening charter"),TEXT("Tampere to Helsinki at sunset with important passengers, who notice every bump."),
            true,FJob::Land,3,0,14000,0,TEXT("Fly?Depart?From=EFTP?To=EFHK?Summer?Hour=21"),Nowhere,Nowhere,None,{},false,false,EFHK});
        return Out;
    }

}

float FCarWear::Tread() const
{
    float Out = Tire::NewDepth;
    for (const auto& Wheel : Parts.Depth) for (float D : Wheel) Out = FMath::Min(Out,D);
    return Out;
}

float FCarWear::Pads() const { return FMath::Min(FMath::Min(Parts.Pads[0],Parts.Pads[1]),FMath::Min(Parts.Pads[2],Parts.Pads[3])); }

FString FCarWear::Unfit() const
{
    if (Body.Engine>=.6f) return TEXT("The engine is finished");
    if (Body.Radiator>.3f) return TEXT("The radiator leaks");
    for (const auto& C : Body.Corners) if (C.Broken || C.Weak>.5f) return TEXT("The suspension is broken");
    for (const auto& C : Body.Corners) if (C.Gas<.7f) return TEXT("A tyre is flat");
    if (Tread()<1.6f) return TEXT("The tyres are below 1.6 mm");
    if (Pads()<1.f) return TEXT("The brake pads are worn out");
    if (Clutch>.7f) return TEXT("The clutch is burnt");
    if (Fuel<4) return TEXT("The tank is empty");
    return {};
}

FString FJetWear::Unfit() const
{
    return Inspect ? TEXT("The 737 needs its hard landing inspection") : Tyres>=.9f ? TEXT("The 737 needs tyres") :
        Brakes>=.9f ? TEXT("The 737 needs brakes") : FString();
}

TConstArrayView<FJob> FCareer::Jobs()
{
    static const TArray<FJob> All = Board();
    return All;
}

const FJob* FCareer::Find(const FString& Id)
{
    return Jobs().FindByPredicate([&](const FJob& J) { return Id==J.Id; });
}

const TCHAR* FCareer::LicenceName(bool Air,int32 Level)
{
    static const TCHAR* Names[2][Licences+1] = {{TEXT("No licence"),TEXT("Club licence"),TEXT("National licence"),TEXT("International licence")},
        {TEXT("Student"),TEXT("737 type rating"),TEXT("Instrument rating"),TEXT("Captain")}};
    return Names[Air][FMath::Clamp(Level,0,Licences)];
}

bool FCareer::Passed(const FJob& Job) const
{
    const FDone* D = Done.Find(Job.Id);
    return D && D->Times>0;
}

int32 FCareer::Licence(bool Air) const
{
    for (int32 Level=1; Level<=Licences; ++Level)
        for (const FJob& Job : Jobs())
            if (Job.Air==Air && Job.Grants==Level && !Passed(Job)) return Level-1;
    return Licences;
}

FString FCareer::Barred(const FJob& Job) const
{
    if (Licence(Job.Air)<Job.Needs) return FString::Printf(TEXT("Needs: %s"),LicenceName(Job.Air,Job.Needs));
    return Job.Loan ? FString() : Job.Air ? Jet.Unfit() : Car.Unfit();
}

void FCareer::Enter(const FJob& Job,const FString& Result,int32 Sum,bool Won,double Value)
{
    Money += Sum;
    if (Won)
    {
        FDone& D = Done.FindOrAdd(Job.Id);
        ++D.Times;
        if (Value>0 && (D.Best<=0 || Value<D.Best)) D.Best = Value;
    }
    Log.Insert({FDateTime::Now().ToString(TEXT("%Y-%m-%d")),Job.Title,Result,Sum},0);
    if (Log.Num()>40) Log.SetNum(40);
}

TArray<FCareer::FWork> FCareer::Workshop()
{
    TArray<FWork> Out;
    auto Add = [&](FString Title,FString State,int32 Price,TFunction<void(FCareer&)> Do) { Out.Add({MoveTemp(Title),MoveTemp(State),Price,MoveTemp(Do)}); };
    auto& B = Car.Body;
    static const int32 Prices[] = {900,1700,1550,1400,1500};
    Add(TEXT("Fill the tank"),FString::Printf(TEXT("%.0f of 65 L"),Car.Fuel),FMath::CeilToInt32((65-Car.Fuel)*2),[](FCareer& C) { C.Car.Fuel = 65; });
    // Fresh rubber is always on offer, since another kind may be wanted.
    Add(FString::Printf(TEXT("Tyres: %s"),Tire::Kind(Rubber).Name),FString::Printf(TEXT("%s, %.1f mm left"),Tire::Kind(Car.Compound).Name,Car.Tread()),Prices[Rubber],[](FCareer& C)
    {
        const FR34Wear New;
        const FR34Wear Old = C.Car.Parts;
        C.Car.Parts = New;
        for (int32 I=0; I<4; ++I) { C.Car.Parts.Pads[I] = Old.Pads[I]; C.Car.Body.Corners[I].Gas = 1; C.Car.Body.Corners[I].Leak = 0; }
        C.Car.Compound = C.Rubber;
    });
    Add(TEXT("Brake pads"),FString::Printf(TEXT("%.1f of %.0f mm"),Car.Pads(),Brake::NewPad),Car.Pads()>Brake::NewPad-.1f ? 0 : 600,[](FCareer& C) { for (float& P : C.Car.Parts.Pads) P = Brake::NewPad; });
    Add(TEXT("Clutch"),FString::Printf(TEXT("%.0f %% worn"),Car.Clutch*100),Car.Clutch<.01f ? 0 : 1200,[](FCareer& C) { C.Car.Clutch = 0; });
    const float Motor = B.Engine*9000+(B.Radiator>.01f ? 700 : 0)+(B.Intercooler>.01f ? 900 : 0);
    Add(TEXT("Engine and cooling"),Motor<1 ? FString(TEXT("Sound")) : FString::Printf(TEXT("Engine %.0f %%%s%s"),100-B.Engine*100,B.Radiator>.01f ? TEXT(", radiator holed") : TEXT(""),B.Intercooler>.01f ? TEXT(", intercooler bent") : TEXT("")),
        FMath::CeilToInt32(Motor),[](FCareer& C) { C.Car.Body.Engine = C.Car.Body.Radiator = C.Car.Body.Intercooler = 0; });
    int32 Bent = 0, Arms = 0;
    for (const auto& C : B.Corners) if (C.Hurt()) { ++Bent; Arms += C.Broken ? 2200 : 300+FMath::RoundToInt32(1200*C.Weak+60*FMath::Abs(C.Toe)+60*FMath::Abs(C.Camber)); }
    Add(TEXT("Suspension"),Bent ? FString::Printf(TEXT("%d %s bent"),Bent,Bent==1 ? TEXT("corner") : TEXT("corners")) : FString(TEXT("Straight")),Arms,[](FCareer& C) { for (auto& K : C.Car.Body.Corners) K = {}; });
    float Metal = 0;
    for (float Z : B.Zones) Metal += Z*45;
    for (bool L : B.Lamps) Metal += L ? 400 : 0;
    for (bool L : B.Lost) Metal += L ? 350 : 0;
    if (B.Windscreen>0) Metal += 600;
    if (!B.Hits.IsEmpty()) Metal = FMath::Max(Metal,60.f*B.Hits.Num())+150;
    Add(TEXT("Bodywork, glass and paint"),B.Hits.IsEmpty() && Metal<1 ? FString(TEXT("Without a dent")) : FString::Printf(TEXT("%d marks%s"),B.Hits.Num(),B.Lost[UCarDamage::Wing] ? TEXT(", wing gone") : TEXT("")),FMath::CeilToInt32(Metal),[](FCareer& C)
    {
        auto Keep = C.Car.Body;
        C.Car.Body = {};
        bool Still = Keep.Engine>0 || Keep.Radiator>0 || Keep.Intercooler>0;
        for (int32 I=0; I<4; ++I) { C.Car.Body.Corners[I] = Keep.Corners[I]; Still |= Keep.Corners[I].Hurt(); }
        C.Car.Body.Engine = Keep.Engine; C.Car.Body.Radiator = Keep.Radiator; C.Car.Body.Intercooler = Keep.Intercooler;
        C.Car.Body.Blows = Still;
        C.Car.Grime[3] = 0;
    });
    const float Dirt = FMath::Max3(Car.Grime[0],Car.Grime[1],Car.Grime[2]);
    Add(TEXT("Wash"),Dirt<.1f ? TEXT("Clean") : Dirt<.4f ? TEXT("Dusty") : TEXT("Filthy"),Dirt<.05f ? 0 : 15,[](FCareer& C) { for (int32 I=0; I<3; ++I) C.Car.Grime[I] = 0; });
    Add(TEXT("737: tyres"),FString::Printf(TEXT("%.0f %% worn"),Jet.Tyres*100),Jet.Tyres<.05f ? 0 : 4000,[](FCareer& C) { C.Jet.Tyres = 0; });
    Add(TEXT("737: brakes"),FString::Printf(TEXT("%.0f %% worn"),Jet.Brakes*100),Jet.Brakes<.05f ? 0 : 9000,[](FCareer& C) { C.Jet.Brakes = 0; });
    Add(TEXT("737: hard landing inspection"),Jet.Inspect ? TEXT("Due") : TEXT("Not needed"),Jet.Inspect ? 3500 : 0,[](FCareer& C) { C.Jet.Inspect = false; });
    return Out;
}

bool FCareer::Buy(const FWork& Work)
{
    if (Work.Price<=0 || Money-Work.Price<-Credit) return false;
    Money -= Work.Price;
    Work.Do(*this);
    return Save();
}

FString FCareer::File()
{
    // Automated checks have a career of their own.
    return FPaths::ProjectSavedDir()/(GIsAutomationTesting || FCString::Strifind(FCommandLine::Get(),TEXT("Automation ")) ? TEXT("Automation/Career.sav") : TEXT("Career.sav"));
}

FCareer& FCareer::Get()
{
    static FCareer One = [] { FCareer C; C.Load(); return C; }();
    return One;
}

void FCareer::Reset() { *this = FCareer(); }

bool FCareer::Save()
{
    TArray<uint8> Bytes;
    FMemoryWriter Out(Bytes);
    int32 Mark = Stamp, Number = Edition;
    Out << Mark << Number << Money << Done << Log << Car << Jet << Driven << Flown << Races << Wins << Flights;
    // Beside the old one first, so that a crash in the middle loses nothing.
    const FString To = File(), Fresh = To+TEXT(".new");
    if (FFileHelper::SaveArrayToFile(Bytes,*Fresh) && IFileManager::Get().Move(*To,*Fresh,true)) return true;
    UE_LOG(LogTemp,Error,TEXT("Cannot save the career to %s"),*To);
    return false;
}

void FCareer::Load()
{
    Reset();
    TArray<uint8> Bytes;
    if (!FFileHelper::LoadFileToArray(Bytes,*File(),FILEREAD_Silent)) return;
    FCareer Read;
    FMemoryReader In(Bytes);
    int32 Mark = 0, Number = 0;
    In << Mark << Number;
    if (Mark==Stamp && Number==Edition)
        In << Read.Money << Read.Done << Read.Log << Read.Car << Read.Jet << Read.Driven << Read.Flown << Read.Races << Read.Wins << Read.Flights;
    if (Mark!=Stamp || Number!=Edition || In.IsError())
    {
        // Kept for whoever wants to look into it.
        IFileManager::Get().Move(*(File()+TEXT(".unreadable")),*File(),true);
        UE_LOG(LogTemp,Error,TEXT("The saved career could not be read and was set aside"));
        return;
    }
    *this = MoveTemp(Read);
    // Whatever the file says, the car needs tyres that exist.
    Car.Compound = FMath::Clamp(Car.Compound,0,int32(Tire::Compounds)-1);
}
