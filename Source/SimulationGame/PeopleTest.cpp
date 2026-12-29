#if WITH_DEV_AUTOMATION_TESTS
#include "Helsinki.h"
#include "HelsinkiTraffic.h"
#include "PersonRig.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPeopleTest,"Simulation.Helsinki.People",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

// One figure is led along a line of its own: it stands, walks, stops, turns round and walks back.
class FPeopleSequence final : public IAutomationLatentCommand
{
public:
    explicit FPeopleSequence(FAutomationTestBase& InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        auto* World = GEngine->GetCurrentPlayWorld();
        if (!World || !World->GetFirstPlayerController() || !World->GetFirstPlayerController()->GetPawn()) return false;
        AHelsinkiTraffic* Town = nullptr;
        for (TActorIterator<AHelsinkiTraffic> It(World); It; ++It) Town = *It;
        if (!Town) return false;
        TArray<UPersonRig*> All;
        Town->GetComponents(All);
        Test.TestEqual(TEXT("Everybody has a figure"),All.Num(),7);
        for (const FString& Name : UPersonRig::Names())
        {
            auto* One = NewObject<UPersonRig>(Town);
            One->RegisterComponent();
            if (!Test.TestTrue(Name+TEXT(" is in the project"),One->Dress(Name,.3f))) return true;
            Lead(*One,Name);
            One->DestroyComponent();
        }
        return true;
    }

private:
    void Lead(UPersonRig& One,const FString& Name)
    {
        const float Dt = 1/60.f;
        FVector At(-1500,Helsinki::Parking+400,0), Way(1,0,0);
        double Slid = 0, Longest = 0, Low = 1e9, High = -1e9, Straight = 0, Most = 0, Sunk = 0;
        FVector Was[2];
        bool Held[2] = {};
        int32 Before = 0;
        FString Knees;
        for (int32 Frame=0; Frame<60*12; ++Frame)
        {
            const double T = Frame*Dt;
            const float Speed = T<1 ? 0 : T<5 ? FMath::Min(135.,(T-1)*190) : T<8 ? FMath::Max(0.,135-(T-5)*330) : FMath::Min(135.,(T-8)*190);
            if (T>=6) Way = FVector(-1,0,0);
            At += Way*Speed*Dt;
            One.Advance(Dt,At,Way,Speed,false);
            const bool Steady = T>2.5 && T<5;
            for (int32 I=0; I<2; ++I)
            {
                const TCHAR* S = I ? TEXT("_r") : TEXT("_l");
                auto J = [&](const TCHAR* Bone) { return One.Joint(*(FString(Bone)+S)); };
                const FVector Hip = J(TEXT("thigh")), Knee = J(TEXT("calf")), Ankle = J(TEXT("foot")), Ball = J(TEXT("ball"));
                const auto& F = One.Feet[I];
                const double Bend = FMath::RadiansToDegrees(FMath::Acos((Knee-Hip).GetSafeNormal()|(Ankle-Knee).GetSafeNormal()));
                Sunk = FMath::Max(Sunk,-Ball.Z);
                // Over the ball of the foot nothing may move on the ground.
                const bool Down = !F.Swinging && F.Pitch<=0 && T>1.2;
                if (Down && Held[I]) Slid = FMath::Max(Slid,FVector::Dist2D(Ball,Was[I]));
                Held[I] = Down;
                Was[I] = Ball;
                if (Steady)
                {
                    if (!F.Swinging) { Straight = FMath::Max(Straight,F.Pitch>-8 ? Bend : 0.); Longest = FMath::Max(Longest,FMath::Abs((Ankle-Hip).X)); }
                    else Most = FMath::Max(Most,Bend);
                    if (I==0 && Frame%4==0 && T<4) Knees += FString::Printf(TEXT("%s%.0f "),F.Swinging ? TEXT("~") : TEXT(""),Bend);
                }
            }
            if (Steady) { const double Z = One.Joint(TEXT("pelvis")).Z; Low = FMath::Min(Low,Z); High = FMath::Max(High,Z); }
            if (Frame==int32(2.5/Dt)) Before = One.Steps;
            if (Frame==int32(5/Dt)) Test.TestTrue(Name+TEXT(" takes about two steps a second"),FMath::IsNearlyEqual((One.Steps-Before)/2.5,2.,.45));
            if (Frame==int32(7.9/Dt))
            {
                Test.TestTrue(Name+TEXT(" has turned round"),FMath::Abs(FRotator::NormalizeAxis(One.Facing()-180))<8);
                Test.TestTrue(Name+TEXT(" stands with both feet under the body"),FVector::Dist2D((One.Feet[0].Now+One.Feet[1].Now)/2,At)<8 && !One.Feet[0].Swinging && !One.Feet[1].Swinging);
            }
        }
        Test.AddInfo(FString::Printf(TEXT("%s: feet slide %.2f cm a frame at most, hips move %.1f cm up and down, knee %.0f degrees under load and %.0f in the swing, reach %.0f cm, toes %.1f cm under the ground"),
            *Name,Slid,High-Low,Straight,Most,Longest,Sunk));
        Test.AddInfo(Name+TEXT(" knee: ")+Knees);
        Test.TestTrue(Name+TEXT(" does not slide"),Slid<.6);
        Test.TestTrue(Name+TEXT(" walks upright"),High-Low>1 && High-Low<6.5 && Straight<32);
        Test.TestTrue(Name+TEXT(" lifts the feet"),Most>38 && Most<80);
        Test.TestTrue(Name+TEXT(" stays above ground"),Sunk<1);
    }
    FAutomationTestBase& Test;
};

bool FPeopleTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FPeopleSequence(*this));
    return true;
}
#endif
