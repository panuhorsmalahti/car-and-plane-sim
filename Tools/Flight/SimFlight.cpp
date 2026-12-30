#include "SimFlight.h"
#include <FGFDMExec.h>
#include <models/FGPropulsion.h>
#include <models/propulsion/FGTurbine.h>
#include <cmath>
#include <memory>

struct FlightModel
{
    JSBSim::FGFDMExec sim;
    double north = 0, east = 0;
    double temperatureC = 15, seaLevelHpa = 1013.25, groundM = 0;
};

FlightModel* FlightStart(const char* root, int cold, double north, double east, double heading, double groundM)
{
    try
    {
        auto model = std::make_unique<FlightModel>();
        auto& sim = model->sim;
        sim.SetDebugLevel(0);
        sim.SetRootDir(SGPath::fromUtf8(root));
        sim.SetAircraftPath(SGPath("aircraft"));
        sim.SetEnginePath(SGPath("engine"));
        sim.SetSystemsPath(SGPath("systems"));
        sim.Setdt(FlightDelta);
        if (!sim.LoadModel("B738")) return nullptr;
        sim.SetPropertyValue("ic/lat-geod-deg",60.32);
        sim.SetPropertyValue("ic/long-gc-deg",24.96);
        sim.SetPropertyValue("ic/psi-true-deg",heading);
        sim.SetPropertyValue("ic/terrain-elevation-ft",groundM/0.3048);
        model->groundM = groundM;
        model->north = north;
        model->east = east;
        sim.SetPropertyValue("ic/h-agl-ft",11);
        sim.SetPropertyValue("ic/u-fps",0);
        sim.SetPropertyValue("gear/gear-cmd-norm",1);
        sim.SetPropertyValue("gear/gear-pos-norm",1);
        if (!sim.RunIC()) return nullptr;
        FlightInput idle;
        idle.groundM = groundM;
        if (cold) idle.engineOn[0] = idle.engineOn[1] = 0;
        else sim.SetPropertyValue("propulsion/set-running",-1);
        FlightState state;
        for (int i=0; i<600; ++i)
            if (!FlightStep(model.get(),&idle,&state)) return nullptr;
        return model.release();
    }
    catch (...) { return nullptr; }
}

int FlightStep(FlightModel* model, const FlightInput* controls, FlightState* state)
{
    if (!model || !controls || !state) return 0;
    try
    {
        auto& sim = model->sim;
        const auto& c = *controls;
        auto& s = *state;
        auto set = [&](const char* name,double value) { sim.SetPropertyValue(name,value); };
        auto get = [&](const char* name) { return sim.GetPropertyValue(name); };
        const char* running[] = {"propulsion/engine/set-running","propulsion/engine[1]/set-running"};
        const char* spool[] = {"propulsion/engine/n2","propulsion/engine[1]/n2"};
        for (int i=0; i<2; ++i)
        {
            // Let JSBSim spin the core on the starter before admitting fuel.
            const bool start = (c.engineOn[i] || c.crank[i]>1) && c.crank[i] && !get(running[i]);
            set("propulsion/active_engine",i);
            set("propulsion/starter_cmd",start);
            set("propulsion/cutoff_cmd",!c.engineOn[i] || (!get(running[i]) && get(spool[i])<=15));
        }
        set("propulsion/active_engine",-1);
        const bool ground = get("gear/wow") > 0;
        const bool reverse = ground && c.reverse>0;
        const double power = reverse ? 0.62 : c.throttle;
        set("inertia/pointmass-weight-lbs",c.payloadKg/0.45359237);
        set("fcs/throttle-cmd-norm",power);
        set("fcs/throttle-cmd-norm[1]",power);
        set("propulsion/engine/reverser-angle-rad",reverse ? 2.15 : 0);
        set("propulsion/engine[1]/reverser-angle-rad",reverse ? 2.15 : 0);
        set("fcs/elevator-cmd-norm",-c.pitch);
        set("fcs/pitch-trim-cmd-norm",-c.trim);
        set("fcs/aileron-cmd-norm",c.roll);
        set("fcs/rudder-cmd-norm",-c.yaw);
        set("fcs/steer-cmd-norm",c.yaw/(1+std::abs(get("velocities/vg-fps"))/15));
        set("fcs/flap-cmd-norm",c.flaps);
        set("gear/gear-cmd-norm",ground ? 1 : c.gear);
        set("fcs/speedbrake-cmd-norm",c.spoilers);
        // JSBSim uses Rankine temperature differences and pounds per square foot.
        if (model->temperatureC!=c.temperatureC || model->seaLevelHpa!=c.seaLevelHpa)
        {
            set("atmosphere/delta-T",(c.temperatureC-15)*1.8);
            set("atmosphere/P-sl-psf",c.seaLevelHpa*100/47.88025898);
            model->temperatureC = c.temperatureC;
            model->seaLevelHpa = c.seaLevelHpa;
        }
        set("atmosphere/RH",c.humidityPct);
        set("atmosphere/wind-north-fps",c.northWindMps/0.3048);
        set("atmosphere/wind-east-fps",c.eastWindMps/0.3048);
        set("atmosphere/wind-down-fps",c.downWindMps/0.3048);
        // Approximate wet braking authority, retaining full parking brakes.
        const double brake = c.brake*(1-(get("velocities/vg-fps")>8.44 ? 0.35*c.wetness : 0))*(1-c.slick);
        set("fcs/left-brake-cmd-norm",brake);
        set("fcs/right-brake-cmd-norm",brake);
        if (model->groundM!=c.groundM) set("position/terrain-elevation-asl-ft",(model->groundM = c.groundM)/0.3048);
        if (!sim.Run()) return 0;
        // Project local north/east velocities onto the level map.
        s.north = model->north += get("velocities/v-north-fps")*0.3048*FlightDelta;
        s.east = model->east += get("velocities/v-east-fps")*0.3048*FlightDelta;
        s.aboveGround = get("position/h-agl-ft")*0.3048;
        s.height = s.aboveGround+c.groundM;
        s.pitch = get("attitude/theta-deg");
        s.bank = get("attitude/phi-deg");
        s.heading = get("attitude/psi-deg");
        s.knots = get("velocities/vc-kts");
        s.groundKnots = get("velocities/vg-fps")*0.592484;
        s.trueKnots = get("velocities/vtrue-kts");
        s.track = s.groundKnots<1 ? s.heading :
            std::atan2(get("velocities/v-east-fps"),get("velocities/v-north-fps"))*180/M_PI;
        if (s.track<0) s.track+=360;
        s.totalAirC = get("propulsion/tat-c");
        s.climbFpm = -get("velocities/v-down-fps")*60;
        for (int i=0; i<2; ++i)
        {
            s.running[i] = get(running[i])>0;
            s.n2[i] = get(spool[i]);
            const auto turbine = std::dynamic_pointer_cast<JSBSim::FGTurbine>(sim.GetPropulsion()->GetEngine(i));
            if (!turbine) return 0;
            s.exhaustC[i] = turbine->GetEGT();
            s.oilPsi[i] = turbine->getOilPressure_psi();
            s.oilC[i] = (turbine->getOilTemp_degF()-32)*5/9;
            s.flowKgHour[i] = turbine->GetFuelFlowRate()*3600*0.45359237;
        }
        s.thrustLbs[0] = get("propulsion/engine/thrust-lbs");
        s.thrustLbs[1] = get("propulsion/engine[1]/thrust-lbs");
        s.n1Left = get("propulsion/engine/n1");
        s.n1Right = get("propulsion/engine[1]/n1");
        s.fuelKg = get("propulsion/total-fuel-lbs")*0.45359237;
        s.gear = get("gear/gear-pos-norm");
        s.flaps = get("fcs/flap-pos-norm");
        s.densityKgM3 = get("atmosphere/rho-slugs_ft3")*515.3788;
        s.onGround = get("gear/wow") > 0;
        s.massKg = get("inertia/weight-lbs")*0.45359237;
        s.load = get("accelerations/Nz");
        s.lift = -get("forces/fbz-aero-lbs")/get("inertia/weight-lbs");
        return std::isfinite(s.north+s.east+s.height+s.bank+s.pitch+s.heading+s.knots+s.climbFpm)
            && s.aboveGround > -1 && s.height < 50000;
    }
    catch (...) { return 0; }
}
void FlightStop(FlightModel* model) { delete model; }
