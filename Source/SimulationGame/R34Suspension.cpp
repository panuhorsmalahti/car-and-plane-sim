#include "R34Suspension.h"
#include "RoadSurface.h"
#include "PhysicsProxy/SingleParticlePhysicsProxy.h"
#include "ChaosVehicleManager.h"
#include "Engine/World.h"
#include "PBDRigidsSolver.h"

namespace R34Suspension
{
    // Quoted factory springs of 39 N/mm front and 49 N/mm rear, seen at the wheel through the arms.
    float SpringRate(bool Front) { return Front ? 34000.f : 33000.f; }

    float DamperForce(bool Front, float Velocity, float SprungMass)
    {
        // Digressive: firm for body motion, blowing off above 0.1 m/s for sharp bumps.
        const float Critical = 2.f*FMath::Sqrt(SpringRate(Front)*SprungMass);
        const float Low = Critical*(Velocity>0 ? (Front ? .36f : .38f) : (Front ? .70f : .72f));
        constexpr float Knee = .10f;
        const float Speed = FMath::Abs(Velocity);
        const float Force = Low*(FMath::Min(Speed,Knee)+.42f*FMath::Max(0.f,Speed-Knee));
        return Velocity>0 ? Force : -Force;
    }

    float ElasticForce(bool Front, float X, float StaticForce, float Stiffer)
    {
        float Force = StaticForce+SpringRate(Front)*Stiffer*X;
        // Progressive polyurethane bump stop over the last 35 mm of jounce.
        const float Packer = X-(Jounce*.01f-.035f);
        if (Packer>0) Force += 40000.f*Packer+4.5e7f*Packer*Packer;
        // Damper top-out spring over the last 25 mm of droop.
        const float TopOut = -(Droop*.01f-.025f)-X;
        if (TopOut>0) Force -= 30000.f*TopOut+2.5e6f*TopOut*TopOut;
        return Force;
    }

    // Multilink kinematics: camber builds in jounce, the rear gains toe-in.
    float Camber(bool Front, float Travel) { return Front ? -1.0f-.22f*Travel : -1.2f-.27f*Travel; }
    float Toe(bool Front, float Travel) { return Front ? -.012f*Travel : .10f+.035f*Travel; }

    float SteerGive(bool Front, float Fx, float Fy, float Side)
    {
        const float In = Front ? .05f*Fx : -.06f*Fx;
        return ((Front ? -.085f : .030f)*Fy-Side*In)*.001f;
    }
    float CamberGive(float Fy, float Side) { return -Side*.22f*Fy*.001f; }
}

namespace
{
using namespace R34Suspension;

class FR34Simulation final : public UChaosWheeledVehicleSimulation
{
public:
    explicit FR34Simulation(const TSharedRef<FR34Telemetry,ESPMode::ThreadSafe>& In) : Telemetry(In) {}

    virtual void PerformSuspensionTraces(const TArray<Chaos::FSuspensionTrace>& Traces, FCollisionQueryParams& Query,
        FCollisionResponseContainer& Response, TArray<FWheelTraceParams>& Params) override
    {
        UChaosWheeledVehicleSimulation::PerformSuspensionTraces(Traces,Query,Response,Params);
        // Rigid-ring envelope: probes ahead of and behind the hub let the tire
        // roll up an edge instead of stepping onto it.
        const FCollisionResponseParams ResponseParams(Response);
        const FVector Forward = VehicleState.VehicleForwardAxis;
        for (int32 I=0; I<Traces.Num() && I<4; ++I)
        {
            const float Radius = PVehicle->Wheels[I].GetEffectiveRadius();
            FHitResult& Centre = WheelState.TraceResult[I];
            const FVector Dir = (Traces[I].End-Traces[I].Start).GetSafeNormal();
            for (const float Offset : {-.75f,-.42f,.42f,.75f})
            {
                const FVector Shift = Forward*(Offset*Radius);
                FHitResult Hit;
                if (!World->LineTraceSingleByChannel(Hit,Traces[I].Start+Shift,Traces[I].End+Shift,
                    ECC_WorldDynamic,Query,ResponseParams) || Hit.bStartPenetrating) continue;
                const float Lift = Radius*(1.f-FMath::Sqrt(1.f-Offset*Offset));
                const float Distance = Hit.Distance+Lift;
                if (Centre.bBlockingHit && Distance>=Centre.Distance-.05f) continue;
                Hit.Distance = Distance;
                Hit.ImpactPoint = Traces[I].Start+Dir*Distance;
                Hit.Location = Hit.ImpactPoint;
                Centre = Hit;
            }
        }
    }

    // The solver's crank follows the wheels with a quarter of a second's lag. Tie it to them through a clutch that
    // slips to pull away, and let the turbochargers take their time.
    virtual void ProcessMechanicalSimulation(float Dt) override
    {
        if (PVehicle->HasEngine() && PVehicle->HasTransmission() && PVehicle->Wheels.Num()==4)
        {
            auto& Motor = PVehicle->GetEngine();
            auto& Box = PVehicle->GetTransmission();
            const float Ratio = FMath::Abs(Box.GetGearRatio(Box.GetCurrentGear()));
            const float Idle = Motor.Setup().EngineIdleRPM, Limit = Motor.Setup().MaxRPM;
            if (!Box.IsOutOfGear() && Ratio>0 && Dt<.2f)
            {
                const float Rear = (FMath::Abs(PVehicle->Wheels[2].Omega)+FMath::Abs(PVehicle->Wheels[3].Omega))*.5f;
                const float Locked = Rear*Ratio*60.f/UE_TWO_PI;
                const float Slipping = Ratio>10 ? FMath::Lerp(Idle,4600.f,FMath::Clamp(ThrottleAmount*1.2f-.2f,0.f,1.f)) : Idle;
                const float Now = Motor.GetEngineRPM();
                // The clutch pulls the crank to the gearbox, or holds it at the slipping speed until the car catches up.
                const float Next = Now+(FMath::Max(Locked,Slipping)-Now)*FMath::Min(1.f,Dt*(Locked<Slipping ? 9.f : 22.f));
                const float Aim = FMath::Clamp(Locked,Idle,Limit), Share = 4.f*Dt;
                Motor.SetEngineOmega((Next-Aim*Share)/(1.f-Share)*UE_TWO_PI/60.f);
            }
            const float Spin = Motor.GetEngineRPM();
            const float Wanted = ThrottleAmount*FMath::Clamp((Spin-1400.f)/1900.f,0.f,1.f);
            Boost += (Wanted-Boost)*FMath::Min(1.f,Dt*(Wanted>Boost ? 1.2f+Spin/2200.f : 9.f));
        }
        UChaosWheeledVehicleSimulation::ProcessMechanicalSimulation(Dt);
    }

    // Replaces the engine's single drag and downforce figures.
    virtual void ApplyAerodynamics(float Dt) override
    {
        if (PVehicle->Wheels.Num()!=4 || PVehicle->Suspension.Num()!=4 || !RigidHandle) return;
        FR34Air Air;
        {
            FScopeLock Lock(&Telemetry->Lock);
            Air = Telemetry->Air;
            Hurt = Telemetry->Damage;
        }
        const FTransform& Body = VehicleState.VehicleWorldTransform;
        const FVector Flow = Body.InverseTransformVectorNoScale(Air.Wind-VehicleState.VehicleWorldVelocity*.01f);
        Aero::FForces F = Aero::Forces(Flow.X,Flow.Y,Air.Density,Air.Wing,
            (State[0].Travel+State[1].Travel)*.005f,Air.Wake);
        F.X *= Hurt.Drag;
        F.FrontDown *= Hurt.Front;
        F.RearDown *= Hurt.Rear;
        const FVector Forward = VehicleState.VehicleForwardAxis, Right = VehicleState.VehicleRightAxis;
        const FVector Up = VehicleState.VehicleUpAxis;
        // The body handle gives the centre of mass in body space, despite the engine's "world" copy of it.
        const FVector Centre = Body.TransformPosition(RigidHandle->CenterOfMass());
        // Newtons to the engine's centimetre units.
        AddForceAtPosition(Forward*(F.X*100.f),Centre+Up*10.f);
        AddForceAtPosition(Right*(F.Y*100.f),Centre+Forward*(Aero::SideForceAhead*100.f)+Up*10.f);
        const float ComX = RigidHandle->CenterOfMass().X;
        const float Front = PVehicle->Suspension[0].GetLocalRestingPosition().X;
        const float Rear = PVehicle->Suspension[2].GetLocalRestingPosition().X;
        AddForceAtPosition(-Up*(F.FrontDown*100.f),Centre+Forward*(Front-ComX));
        AddForceAtPosition(-Up*(F.RearDown*100.f),Centre+Forward*(Rear-ComX));
        FScopeLock Lock(&Telemetry->Lock);
        Telemetry->Aero = F;
    }

    // Replaces the engine's friction circle with the tyre model, and integrates wheel
    // spin with the differentials in the same small steps.
    virtual void ApplyWheelFrictionForces(float Dt) override
    {
        if (PVehicle->Wheels.Num()!=4 || Dt<=0 || !RigidHandle) return;
        Tire::FEnvironment Env;
        float Leak;
        Tire::FGround Ground[4];
        {
            FScopeLock Lock(&Telemetry->Lock);
            Env = Telemetry->Environment;
            Leak = Telemetry->FrontRightLeak;
            for (int32 I=0; I<4; ++I) Ground[I] = Telemetry->Ground[I];
            Setup = Telemetry->Setup;
            for (int32 I=0; I<4; ++I) Tires[I].Fill = (Setup.Pressure[I/2]+1.013f)/(Tire::ColdPressure+1.013f);
            if (Telemetry->ResetTires)
            {
                for (auto& T : Tires) { T.Compound = Setup.Compound; Tire::Reset(T,Env.Air); }
                for (auto& B : Discs) Brake::Reset(B,Env.Air);
                if (Telemetry->Worn)
                    for (int32 I=0; I<4; ++I)
                    {
                        const FR34Wear& W = *Telemetry->Worn;
                        for (int32 K=0; K<3; ++K) Tires[I].Depth[K] = W.Depth[I][K];
                        Tires[I].Graining = W.Graining[I]; Tires[I].Blister = W.Blister[I]; Tires[I].FlatSpot = W.FlatSpot[I];
                        Discs[I].Pad = W.Pads[I];
                    }
                Telemetry->Worn.Reset();
                Telemetry->ResetTires = false;
            }
        }
        for (int32 I=0; I<4; ++I) Tires[I].Leak = FMath::Min(I==1 ? Leak : 1.f,Hurt.Gas[I]);
        const float CornerMass = RigidHandle->M()*.25f;

        float Vx[4], Vy[4], Load[4], Omega[4], Drive = 0, Pedal[4], Engine[4], Radius[4];
        bool Down[4];
        for (int32 I=0; I<4; ++I)
        {
            auto& Wheel = PVehicle->Wheels[I];
            const FHitResult& Hit = WheelState.TraceResult[I];
            Down[I] = Wheel.InContact();
            const FRotator Steer(0.f,Wheel.SteeringAngle,0.f);
            const FVector Local = Steer.UnrotateVector(WheelState.LocalWheelVelocity[I]);
            Wheel.SetVehicleGroundSpeed(Down[I] ? Local : FVector::ZeroVector);
            Vx[I] = Down[I] ? Local.X*.01f : Wheel.Omega*Wheel.Re*.01f;
            Vy[I] = Down[I] ? Local.Y*.01f : 0.f;
            Load[I] = Down[I] ? State[I].TireLoad : 0.f;
            Radius[I] = Wheel.Re*.01f;
            Omega[I] = Wheel.Omega;
            Drive += Wheel.GetDriveTorque()/10000.f*(.62f+.38f*Boost);
            // The engine folds pedal, handbrake and engine braking into one torque;
            // only the first two pass through the discs.
            const float Total = FMath::Abs(Wheel.GetBrakeTorque())/10000.f;
            const bool Held = HandbrakeAmount>0 && I>1;
            Pedal[I] = Held ? Wheel.HandbrakeTorque*HandbrakeAmount : Wheel.MaxBrakeTorque*PedalAmount*(I<2 ? Setup.BrakeFront/FR34Setup::StandardBalance : (1-Setup.BrakeFront)/(1-FR34Setup::StandardBalance));
            Engine[I] = Held ? 0.f : FMath::Max(0.f,Total-Wheel.MaxBrakeTorque*PedalAmount);
        }

        // Engine inertia is felt at the driven wheels through the square of the gearing.
        float Gearing = 0;
        if (PVehicle->HasTransmission() && PVehicle->HasEngine())
            Gearing = PVehicle->GetTransmission().GetGearRatio(PVehicle->GetTransmission().GetCurrentGear());
        const float Inertia = 1.3f+.17f*Gearing*Gearing*.25f;
        // In neutral the engine is off the wheels, though the solver still asks for engine braking.
        if (Gearing==0)
            for (float& Braking : Engine) Braking = 0;

        const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt/.001f),1,100);
        const float Step = Dt/Steps;
        const float Damping = FMath::Min(5000.f,.5f*CornerMass/Dt);
        float SumX[4]{}, SumY[4]{}, Trail[4]{}, Power[4]{}, Work[4]{};
        for (int32 N=0; N<Steps; ++N)
        {
            // ATTESA E-TS: rear drive until the rear axle slips, then up to half forward.
            const float RearOver = (FMath::Abs(Omega[2])*Radius[2]+FMath::Abs(Omega[3])*Radius[3]
                -FMath::Abs(Vx[2])-FMath::Abs(Vx[3]))*.5f;
            const float Wanted = FMath::Clamp((RearOver-.4f)*.22f,0.f,.5f);
            DriveFront += (Wanted-DriveFront)*FMath::Min(1.f,Step*25.f);
            float Torque[4] = {Drive*DriveFront*.5f,Drive*DriveFront*.5f,
                Drive*(1.f-DriveFront)*.5f,Drive*(1.f-DriveFront)*.5f};
            // The rear limited slip differential drags the faster wheel towards the slower.
            const float Lock = 150.f+.45f*FMath::Abs(Torque[2]+Torque[3]);
            const float Coupling = FMath::Clamp(140.f*(Omega[2]-Omega[3]),-Lock,Lock);
            Torque[2] -= Coupling;
            Torque[3] += Coupling;
            // A torn half shaft turns nothing.
            for (int32 I=0; I<4; ++I) if (Hurt.Broken[I]) Torque[I] = 0;

            for (int32 I=0; I<4; ++I)
            {
                auto& T = Tires[I];
                // A flat spot thumps once a revolution.
                const float Thump = 1.f+.35f*T.FlatSpot*FMath::Cos(PVehicle->Wheels[I].AngularPosition+Omega[I]*Step*N-T.FlatAngle);
                const auto Force = Tire::Contact(T,Load[I]*Thump,Vx[I],Vy[I],Omega[I]*Radius[I],Ground[I],Step,Damping);
                float Stop = Brake::Torque(Discs[I],Pedal[I],Step);
                const bool Hydraulic = !(HandbrakeAmount>0 && I>1);
                if (Hydraulic && Stop>0 && Down[I] && FMath::Abs(Vx[I])>2.f)
                {
                    const float Ratio = (Omega[I]*Radius[I]-Vx[I])/Vx[I];
                    AbsPressure[I] = FMath::Clamp(AbsPressure[I]+Step*(Ratio<-.13f ? -18.f : 7.f),.05f,1.f);
                    Stop *= AbsPressure[I];
                }
                else AbsPressure[I] = 1.f;
                const float Wheel = Inertia*(I<2 ? FMath::Lerp(.35f,1.f,DriveFront*2.f) : 1.f);
                const float Rolling = Down[I] ? ((Tire::RollingResistance(T)+.05f*Ground[I].Soft+.012f*Ground[I].Snow)*Load[I]+Tire::Ploughing(Ground[I].Pool,FMath::Abs(Vx[I])))*Radius[I] : 0.f;
                Omega[I] += (Torque[I]-Force.X*Radius[I])*Step/Wheel;
                // Brakes and rolling drag oppose rotation and can stop it, never reverse it.
                Work[I] += Stop*FMath::Abs(Omega[I]);
                const float Drag = (Stop+Engine[I]+Rolling+Hurt.Rub[I])*Step/Wheel;
                Omega[I] = FMath::Abs(Omega[I])<=Drag ? 0.f : Omega[I]-FMath::Sign(Omega[I])*Drag;
                if (Down[I])
                {
                    Vx[I] += Force.X*Step/CornerMass;
                    Vy[I] += Force.Y*Step/CornerMass;
                }
                SumX[I] += Force.X;
                SumY[I] += Force.Y;
                Trail[I] += Force.Trail;
                Power[I] += Force.SlipPower;
            }
        }

        float Rack = 0;
        for (int32 I=0; I<4; ++I)
        {
            auto& Wheel = PVehicle->Wheels[I];
            const FHitResult& Hit = WheelState.TraceResult[I];
            const float X = SumX[I]/Steps, Y = SumY[I]/Steps;
            const float Side = I%2 ? 1.f : -1.f;
            Wheel.Omega = Omega[I];
            Wheel.AngularPosition = FMath::Fmod(Wheel.AngularPosition+Omega[I]*Dt,UE_TWO_PI);
            Wheel.ForceFromFriction = Down[I] ? FVector(X*100.f,Y*100.f,0) : FVector::ZeroVector;
            const float HubSpeed = FMath::Abs(Wheel.GroundVelocityVector.X)*.01f;
            Tire::FEnvironment Here = Env;
            Here.Soft = FMath::Max(Ground[I].Loose(),Ground[I].Ice);
            Here.Water = FMath::Max(Ground[I].Water,Ground[I].Pool);
            Tire::Heat(Tires[I],Here,Load[I],Down[I] ? Wheel.GroundVelocityVector.Size2D()*.01f : 0.f,Power[I]/Steps,Y,Side,
                State[I].Camber,Omega[I]*Radius[I],.6f*Discs[I].Core,Dt);
            Brake::Heat(Discs[I],I<2,Work[I]/Steps,FMath::Abs(Vx[I]),Env.Air,Env.Water,Dt);
            SlipRatios[I] = Down[I] && HubSpeed>1.f ? (Omega[I]*Radius[I]-Wheel.GroundVelocityVector.X*.01f)/HubSpeed : 0.f;
            SlipAngles[I] = Down[I] && HubSpeed>1.f ? FMath::RadiansToDegrees(FMath::Atan2(Wheel.GroundVelocityVector.Y,FMath::Abs(Wheel.GroundVelocityVector.X))) : 0.f;
            if (!Down[I]) continue;
            const FVector Up = Hit.Normal;
            const FVector Forward = FVector::CrossProduct(VehicleState.VehicleRightAxis,Up);
            const FVector Right = FVector::CrossProduct(Up,Forward);
            const FRotator Steer(0.f,Wheel.SteeringAngle,0.f);
            const FVector Planar = Steer.RotateVector(FVector(X,Y,0));
            const FVector Heading = Steer.RotateVector(FVector::ForwardVector);
            // Applying the side force behind the hub gives the self-aligning moment.
            const FVector Point = Hit.ImpactPoint-(Forward*Heading.X+Right*Heading.Y)*(Trail[I]/Steps*100.f);
            AddForceAtPosition((Forward*Planar.X+Right*Planar.Y)*100.f,Point);
            // What reaches the steering arms: the side force behind the swivel axis, by the tyre's own trail and that of
            // the caster, the drive and brake force beside it, and the weight that turning lifts.
            if (I<2) Rack += -Y*(Trail[I]/Steps+.022f)-Side*X*.012f-Load[I]*.006f*FMath::Sin(FMath::DegreesToRadians(Wheel.SteeringAngle));
        }

        FScopeLock Lock(&Telemetry->Lock);
        Telemetry->Rack = Rack;
        for (int32 I=0; I<4; ++I)
        {
            auto& Out = Telemetry->Tires[I];
            Out.State = Tires[I];
            Telemetry->Brakes[I] = Discs[I];
            Out.Load = Load[I];
            Out.Friction = Tire::Friction(Tires[I],FMath::Max(Load[I],500.f),FMath::Abs(Vx[I]),Ground[I]);
            Out.SlipRatio = SlipRatios[I];
            Out.SlipAngle = SlipAngles[I];
            Out.Abs = AbsPressure[I]<.95f;
        }
    }

    virtual void ProcessSteering(const FControlInputs& Inputs) override
    {
        PedalAmount = Inputs.BrakeInput;
        ThrottleAmount = Inputs.ThrottleInput;
        HandbrakeAmount = Inputs.HandbrakeInput;
        bool Column;
        float Angle;
        {
            FScopeLock Lock(&Telemetry->Lock);
            Column = Telemetry->Column;
            Angle = Telemetry->ColumnAngle;
        }
        UChaosWheeledVehicleSimulation::ProcessSteering(Inputs);
        // The engine narrows the steering with speed, for keys. A real wheel has the whole rack at any speed.
        // The inner wheel turns more, so that both roll about one point.
        if (Column)
            for (int32 I=0; I<PVehicle->Wheels.Num() && I<2; ++I)
            {
                const float Radius = FMath::Abs(Angle)<.01f ? 1e6f : 2.665f/FMath::Tan(FMath::DegreesToRadians(Angle));
                PVehicle->Wheels[I].SetSteeringAngle(FMath::RadiansToDegrees(FMath::Atan(2.665f/(Radius-(I%2 ? .74f : -.74f)))));
            }
        for (int32 I=0; I<PVehicle->Wheels.Num() && I<4; ++I)
        {
            auto& Wheel = PVehicle->Wheels[I];
            const float Side = I%2 ? 1.f : -1.f;
            Wheel.SetSteeringAngle(Wheel.GetSteeringAngle()-Side*State[I].Toe+State[I].Give);
        }
    }

    virtual void ApplySuspensionForces(float Dt, TArray<FWheelTraceParams>& Params) override
    {
        if (PVehicle->Suspension.Num()!=4 || Dt<=0 || !RigidHandle) return;
        const float Mass = RigidHandle->M();
        const float ComX = RigidHandle->CenterOfMass().X;
        const float FrontX = PVehicle->Suspension[0].GetLocalRestingPosition().X;
        const float RearX = PVehicle->Suspension[2].GetLocalRestingPosition().X;
        const float FrontShare = FMath::Clamp((ComX-RearX)/(FrontX-RearX),.3f,.7f);
        const FVector Up = VehicleState.VehicleUpAxis;

        float Road[4], Static[4], Link[4];
        for (int32 I=0; I<4; ++I)
        {
            const bool Front = I<2;
            const float Side = I%2 ? 1.f : -1.f;
            const FHitResult& Hit = WheelState.TraceResult[I];
            auto& Wheel = PVehicle->Wheels[I];
            // Hub offset at which the tire would just touch the road, in metres.
            Road[I] = Hit.bBlockingHit ? (TraceRaise+Wheel.GetEffectiveRadius()-Hit.Distance)*.01f : -10.f;
            const float Corner = Mass*9.81f*(Front ? FrontShare : 1.f-FrontShare)*.5f;
            Static[I] = Corner-HubMass*9.81f;
            // Roll centre, anti-dive and anti-squat: the share of the tire force
            // that the links carry straight into the body, bypassing the springs.
            const FVector Grip = Wheel.GetForceFromFriction()*.01f;
            const float Steer = FMath::DegreesToRadians(Wheel.GetSteeringAngle());
            const float Fx = Grip.X*FMath::Cos(Steer)-Grip.Y*FMath::Sin(Steer);
            const float Fy = Grip.X*FMath::Sin(Steer)+Grip.Y*FMath::Cos(Steer);
            const float RollCentre = Front ? .06f : .09f;
            const float HalfTrack = Front ? .74f : .745f;
            // Fade in with road speed: static friction at a standstill is solver noise.
            const float Rolling = FMath::Clamp(FMath::Abs(VehicleState.ForwardSpeed)/150.f,0.f,1.f);
            const float Geometric = State[I].Contact ? -Side*Fy*RollCentre/HalfTrack+(Front ? -.055f : .075f)*Fx : 0.f;
            // The bushes yield within a few hundredths of a second.
            const float Yield = FMath::Min(1.f,Dt*45.f), Moving = State[I].Contact ? Rolling : 0.f;
            FlexX[I] += (Fx*Moving-FlexX[I])*Yield;
            FlexY[I] += (Fy*Moving-FlexY[I])*Yield;
            LinkForce[I] = FMath::Lerp(LinkForce[I],Geometric*Rolling,FMath::Min(1.f,Dt*30.f));
            Link[I] = LinkForce[I];
            if (!Started)
            {
                Hub[I] = FMath::Clamp(Road[I]-StaticTireDeflection*.01f,-Droop*.01f,Jounce*.01f);
                Speed[I] = 0;
                LastRoad[I] = Road[I];
            }
        }
        Started = true;

        // Unevenness along the way each wheel rolled since the last step.
        float Rough[4];
        {
            FScopeLock Lock(&Telemetry->Lock);
            for (int32 I=0; I<4; ++I) Rough[I] = Telemetry->Rough[I];
        }
        constexpr int32 Marks = 8;
        float Bumps[4][Marks+1]{};
        const FVector Rolled = VehicleState.VehicleWorldVelocity*Dt;
        for (int32 I=0; I<4; ++I)
        {
            Coarse[I] += (Rough[I]-Coarse[I])*FMath::Min(1.f,Dt*8.f);
            Bumps[I][0] = LastBump[I];
            const FVector At = WheelState.TraceResult[I].bBlockingHit ? FVector(WheelState.TraceResult[I].ImpactPoint) : FVector::ZeroVector;
            for (int32 K=1; K<=Marks && Road[I]>-5.f; ++K)
            {
                const FVector P = (At-Rolled*(1.-double(K)/Marks))*.01;
                Bumps[I][K] = RoadSurface::Height(P.X,P.Y,Coarse[I]);
            }
            LastBump[I] = Bumps[I][Marks];
        }

        const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt/.0005f),1,200);
        const float Step = Dt/Steps;
        float Body[4]{}, Load[4]{}, Strut[4]{}, Blow[4]{};
        for (int32 N=1; N<=Steps; ++N)
        {
            float Force[4];
            for (int32 I=0; I<4; ++I)
            {
                const bool Front = I<2;
                const float Limp = 1.f-.8f*Hurt.Weak[I];
                const float Sprung = (Static[I]+HubMass*9.81f)/9.81f;
                // Anti-roll bar couples the two ends of an axle.
                const float Bar = (Front ? 27000.f : 17000.f)*Setup.Bar[I/2]*(Hub[I]-Hub[I^1]);
                // A bent strut sags on its spring and hardly damps.
                Force[I] = ElasticForce(Front,Hub[I],Static[I]*(1.f-.22f*Hurt.Weak[I]),Setup.Spring[I/2])+DamperForce(Front,Speed[I],Sprung)*Setup.Damper[I/2]*Limp+Bar*Limp;
            }
            for (int32 I=0; I<4; ++I)
            {
                const bool Airborne = Road[I]<-5.f;
                const bool Was = LastRoad[I]>-5.f;
                const float Along = float(N)/Steps*Marks;
                const int32 Mark = FMath::Clamp(FMath::CeilToInt(Along)-1,0,Marks-1);
                const float Bump = FMath::Lerp(Bumps[I][Mark],Bumps[I][Mark+1],Along-Mark);
                const float Ground = Airborne ? -10.f : Bump+(Was ? FMath::Lerp(LastRoad[I],Road[I],float(N)/Steps) : Road[I]);
                const float Rate = !Airborne && Was ? (Road[I]-LastRoad[I]+(Bumps[I][Mark+1]-Bumps[I][Mark])*Marks)/Dt : 0.f;
                const float Deflection = Ground-Hub[I];
                // The carcass softens as the tyre loses pressure.
                const float Stiffness = .3f+.7f*Tire::PressureBar(Tires[I])/Tire::ColdPressure;
                const float Tyre = Deflection>0 ? FMath::Max(0.f,TireRate*Stiffness*Deflection+TireDamping*(Rate-Speed[I])) : 0.f;
                Speed[I] += Step*(Tyre-Force[I]-HubMass*9.81f-Link[I])/HubMass;
                Hub[I] += Step*Speed[I];
                float Stop = 0;
                if (Hub[I]>Jounce*.01f || Hub[I]<-Droop*.01f)
                {
                    const float Limit = Hub[I]>0 ? Jounce*.01f : -Droop*.01f;
                    // Metal to metal: whatever the hub still carries reaches the body.
                    if (Hub[I]>0) Stop = FMath::Max(0.f,Tyre-Force[I]-HubMass*9.81f);
                    Hub[I] = Limit;
                    Speed[I] = 0;
                }
                // What the arms and mounts have to take beyond their working load.
                Blow[I] += FMath::Max(0.f,Force[I]+Stop-Overload)*Step;
                Body[I] += Force[I]+HubMass*9.81f+Link[I]+Stop;
                Load[I] += Tyre;
                Strut[I] += Force[I];
            }
        }

        FR34Corner Out[4];
        for (int32 I=0; I<4; ++I)
        {
            LastRoad[I] = Road[I];
            const bool Front = I<2;
            const float Side = I%2 ? 1.f : -1.f;
            auto& Wheel = PVehicle->Wheels[I];
            auto& Suspension = PVehicle->Suspension[I];
            const FHitResult& Hit = WheelState.TraceResult[I];
            FR34Corner& C = State[I];
            C.Travel = Hub[I]*100.f;
            C.Velocity = Speed[I];
            C.Spring = Strut[I]/Steps;
            C.TireLoad = Load[I]/Steps;
            C.Contact = C.TireLoad>1.f;
            C.Camber = Camber(Front,C.Travel)+Hurt.Camber[I];
            C.Toe = Toe(Front,C.Travel)+Hurt.Toe[I];
            C.Camber += CamberGive(FlexY[I],Side);
            C.Give = SteerGive(Front,FlexX[I],FlexY[I],Side);
            C.Shift = FlexX[I]*.00011f;
            Out[I] = C;

            // Chaos derives wheel pose from this length; keep it in step with the hub.
            Suspension.SetSuspensionLength(FMath::Max(0.f,TraceRaise-C.Travel)+Wheel.GetEffectiveRadius(),Wheel.GetEffectiveRadius());
            Wheel.SetOnGround(C.Contact);
            Wheel.SetMassPerWheel(Mass/4.f);
            // Load sensitivity lives in the tyre model.
            Wheel.SetWheelLoadForce(C.Contact ? C.TireLoad*100.f : 0.f);

            const FVector Point = WheelState.WheelWorldLocation[I];
            const float Chassis = Body[I]/Steps;
            if (Hit.bBlockingHit || C.Travel>-Droop+.01f)
                AddForceAtPosition(Up*(Chassis*100.f),Point);
            if (C.Contact)
            {
                // Camber thrust from the wheel's lean to the road, not just to the body.
                const float Roll = FMath::Asin(FMath::Clamp(FVector::DotProduct(Hit.Normal,VehicleState.VehicleRightAxis),-1.f,1.f));
                const float Lean = FMath::DegreesToRadians(C.Camber)+Side*Roll;
                const FVector Across = FVector::VectorPlaneProject(VehicleState.VehicleRightAxis,Hit.Normal).GetSafeNormal();
                AddForceAtPosition(Across*(Side*.75f*Lean*C.TireLoad*100.f),Hit.ImpactPoint);
            }
        }
        FScopeLock Lock(&Telemetry->Lock);
        for (int32 I=0; I<4; ++I)
        {
            Telemetry->Corners[I] = Out[I];
            Telemetry->Shock[I] += Blow[I];
        }
    }

private:
    TSharedRef<FR34Telemetry,ESPMode::ThreadSafe> Telemetry;
    FR34Corner State[4];
    Tire::FState Tires[4];
    FR34Damage Hurt;
    FR34Setup Setup;
    float AbsPressure[4] = {1,1,1,1}, SlipRatios[4]{}, SlipAngles[4]{}, DriveFront = 0;
    Brake::FState Discs[4];
    float ThrottleAmount = 0, Boost = 0;
    float PedalAmount = 0, HandbrakeAmount = 0;
    float FlexX[4]{}, FlexY[4]{}, Coarse[4]{}, LastBump[4]{};
    float Hub[4]{}, Speed[4]{}, LastRoad[4]{}, LinkForce[4]{};
    bool Started = false;
};
}

UR34Movement::UR34Movement(const FObjectInitializer& Init) : Super(Init)
{
    // Torn off bodywork is not a road.
    WheelTraceCollisionResponses.PhysicsBody = ECR_Ignore;
}

TUniquePtr<Chaos::FSimpleWheeledVehicle> UR34Movement::CreatePhysicsVehicle()
{
    VehicleSimulationPT = MakeUnique<FR34Simulation>(Telemetry);
    return UChaosVehicleMovementComponent::CreatePhysicsVehicle();
}

FR34Corner UR34Movement::Corner(int32 Wheel) const
{
    FScopeLock Lock(&Telemetry->Lock);
    return Telemetry->Corners[FMath::Clamp(Wheel,0,3)];
}

FR34Tire UR34Movement::TireState(int32 Wheel) const
{
    FScopeLock Lock(&Telemetry->Lock);
    return Telemetry->Tires[FMath::Clamp(Wheel,0,3)];
}

Brake::FState UR34Movement::BrakeState(int32 Wheel) const
{
    FScopeLock Lock(&Telemetry->Lock);
    return Telemetry->Brakes[FMath::Clamp(Wheel,0,3)];
}

void UR34Movement::SetGround(const Tire::FGround (&Ground)[4],const float (&Rough)[4])
{
    FScopeLock Lock(&Telemetry->Lock);
    for (int32 I=0; I<4; ++I) Telemetry->Ground[I] = Ground[I], Telemetry->Rough[I] = Rough[I];
}

void UR34Movement::SetTireEnvironment(const Tire::FEnvironment& Environment,float FrontRightLeak)
{
    FScopeLock Lock(&Telemetry->Lock);
    Telemetry->Environment = Environment;
    Telemetry->FrontRightLeak = FrontRightLeak;
}

void UR34Movement::SetSetup(const FR34Setup& Setup)
{
    FScopeLock Lock(&Telemetry->Lock);
    Telemetry->Setup = Setup;
}

void UR34Movement::FitNewTires()
{
    FScopeLock Lock(&Telemetry->Lock);
    Telemetry->ResetTires = true;
    Telemetry->Worn.Reset();
}

void UR34Movement::FitWorn(const FR34Wear& Wear)
{
    FScopeLock Lock(&Telemetry->Lock);
    Telemetry->ResetTires = true;
    Telemetry->Worn = Wear;
}

FR34Wear UR34Movement::Wear() const
{
    FScopeLock Lock(&Telemetry->Lock);
    // Not on the wheels yet.
    if (Telemetry->ResetTires) return Telemetry->Worn.Get(FR34Wear());
    FR34Wear Out;
    for (int32 I=0; I<4; ++I)
    {
        const Tire::FState& T = Telemetry->Tires[I].State;
        for (int32 K=0; K<3; ++K) Out.Depth[I][K] = T.Depth[K];
        Out.Graining[I] = T.Graining; Out.Blister[I] = T.Blister; Out.FlatSpot[I] = T.FlatSpot;
        Out.Pads[I] = Telemetry->Brakes[I].Pad;
    }
    return Out;
}

void UR34Movement::SetDamage(const FR34Damage& Damage)
{
    FScopeLock Lock(&Telemetry->Lock);
    Telemetry->Damage = Damage;
}

float UR34Movement::TakeShock(int32 Wheel)
{
    FScopeLock Lock(&Telemetry->Lock);
    float& Shock = Telemetry->Shock[FMath::Clamp(Wheel,0,3)];
    const float Sum = Shock;
    Shock = 0;
    return Sum;
}

void UR34Movement::SetAirEnvironment(const FR34Air& Air)
{
    FScopeLock Lock(&Telemetry->Lock);
    Telemetry->Air = Air;
}

Aero::FForces UR34Movement::AeroState() const
{
    FScopeLock Lock(&Telemetry->Lock);
    return Telemetry->Aero;
}

void UR34Movement::SetColumn(TOptional<float> Angle)
{
    // Keys are eased in; a foot on a pedal does that by itself.
    ThrottleInputRate.RiseRate = BrakeInputRate.RiseRate = Angle ? 60.f : 6.f;
    ThrottleInputRate.FallRate = BrakeInputRate.FallRate = Angle ? 60.f : 10.f;
    FScopeLock Guard(&Telemetry->Lock);
    Telemetry->Column = Angle.IsSet();
    Telemetry->ColumnAngle = Angle.Get(0.f);
}

float UR34Movement::RackTorque() const
{
    FScopeLock Guard(&Telemetry->Lock);
    return Telemetry->Rack;
}
