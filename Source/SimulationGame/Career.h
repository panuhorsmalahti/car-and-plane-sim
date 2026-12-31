#pragma once
#include "CoreMinimal.h"
#include "CarDamage.h"
#include "R34Suspension.h"
#include "Race.h"

// The state of the player's own Skyline between drives.
struct FCarWear
{
    int32 Compound = Tire::Street;
    FR34Wear Parts;
    float Fuel = 40, Clutch = 0;        // litres, and share of the lining gone
    float Grime[4] = {.10f,0,.08f,.05f};
    double Km = 84200;
    UCarDamage::FRecord Body;
    friend FArchive& operator<<(FArchive& Ar,FCarWear& W)
    {
        Ar << W.Compound << W.Parts << W.Fuel << W.Clutch;
        for (float& G : W.Grime) Ar << G;
        return Ar << W.Km << W.Body;
    }
    float Tread() const;                // mm, the thinnest place of any tyre
    float Pads() const;                 // mm
    FString Unfit() const;              // why it may not go on the road, or nothing
};

// And of the 737 on lease.
struct FJetWear
{
    double Hours = 21400;
    int32 Landings = 11900;
    float Tyres = .1f, Brakes = .1f;    // 0 new, 1 worn out
    bool Inspect = false;               // after a hard landing
    friend FArchive& operator<<(FArchive& Ar,FJetWear& W) { return Ar << W.Hours << W.Landings << W.Tyres << W.Brakes << W.Inspect; }
    FString Unfit() const;
};

// One piece of work in the career. Exams together make a licence; the rest pays.
struct FJob
{
    enum EKind { Stop, Lap, Deliver, Race, Roam, Climb, Land };
    const TCHAR* Id;
    const TCHAR* Title;
    const TCHAR* Brief;
    bool Air;
    EKind Kind;
    int32 Needs;                        // licence
    int32 Grants;                       // the licence it is an exam for, or none
    int32 Pay;
    double Limit;                       // metres to stop in, or seconds
    const TCHAR* Options;               // the world it starts in
    FVector From, To;                   // cm and degrees; cm
    const TCHAR* Place;
    ARace::FRules Rules;
    bool Loan;                          // in somebody else's car, which costs nothing
    bool Failure;                       // an engine stops after take-off
    const TCHAR* Field;                 // where to land
};

// The player's career: money, licences, what is done, and the car and aircraft as they were left. Kept in Saved/Career.sav.
class FCareer
{
public:
    static FCareer& Get();
    static TConstArrayView<FJob> Jobs();
    static const FJob* Find(const FString& Id);
    static const TCHAR* LicenceName(bool Air,int32 Level);
    static constexpr int32 Licences = 3, Credit = 10000;

    struct FDone
    {
        int32 Times = 0;
        double Best = 0;
        friend FArchive& operator<<(FArchive& Ar,FDone& D) { return Ar << D.Times << D.Best; }
    };
    struct FEntry
    {
        FString Day, Title, Result;
        int32 Money = 0;
        friend FArchive& operator<<(FArchive& Ar,FEntry& E) { return Ar << E.Day << E.Title << E.Result << E.Money; }
    };
    int32 Money = 4000;
    TMap<FString,FDone> Done;
    TArray<FEntry> Log;                 // newest first
    FCarWear Car;
    FJetWear Jet;
    double Driven = 0, Flown = 0;       // km and hours in the career
    int32 Races = 0, Wins = 0, Flights = 0;

    int32 Licence(bool Air) const;
    bool Passed(const FJob& Job) const;
    // Why the job cannot be taken now, or nothing.
    FString Barred(const FJob& Job) const;
    void Enter(const FJob& Job,const FString& Result,int32 Sum,bool Won,double Value);

    // One thing the workshop can do. Paint, glass and metal are mended apart from what makes the car drive.
    struct FWork { FString Title, State; int32 Price = 0; TFunction<void(FCareer&)> Do; };
    TArray<FWork> Workshop();
    int32 Rubber = Tire::Street;        // the tyres picked in the workshop
    bool Buy(const FWork& Work);

    void Load();
    bool Save();
    void Reset();                       // start over
    static FString File();
};
