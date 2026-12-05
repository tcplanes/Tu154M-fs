-- TEST probe (TEST-5): the stop lever (mixture) vs the tu154 fuel-pump failure 6 (fns.cpp fuel_cut_tick)
local function show(t) SC.log(string.format("%-22s fuepmp2 %g ele %g  mix[2] %g  A:MIXTURE:3 %g  cutoff_3 %g", t, SC.g("sim/operation/failures/rel_fuepmp2"),
  SC.g("sim/operation/failures/rel_ele_fuepmp2"), SC.g("sim/cockpit2/engine/actuators/mixture_ratio", 2),
  SC.getA("GENERAL ENG MIXTURE LEVER POSITION", "percent", 3), SC.g("tu154b2/custom/controlls/fuel_cutoff_3"))) end
SC.frame(5); show("boot")
SC.set("sim/cockpit2/engine/actuators/mixture_ratio", 1, 2); SC.frame(3); show("lever 1")
SC.set("sim/operation/failures/rel_fuepmp2", 0); SC.set("sim/operation/failures/rel_ele_fuepmp2", 0)
SC.set("sim/cockpit2/engine/actuators/mixture_ratio", 1, 2); SC.frame(3); show("failure 0 + lever 1")
