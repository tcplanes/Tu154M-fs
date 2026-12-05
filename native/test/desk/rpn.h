// TEST stream - MSFS RPN subset (cockpit <CallbackCode> clicks + execute_calculator_code in the mock).
// Tokens seen in the model (native/test/tools/extract_clicks.js): numbers, 'strings', (L:x, unit), (>L:x, unit),
// (A:x[:i], unit), (>A:..), (>K:x), (M:Event|RelativeX|RelativeY|X|Y), if{ els{ }, quit, + - * / == != > < >= <=,
// and or not ! min max near abs flr ceil neg scmi d p r, s0..s9 l0..l9.
#pragma once
#include <string>
#include <vector>

namespace desk {

struct RpnEnv {
  virtual double getL(const std::string &name) = 0;
  virtual void setL(const std::string &name, double v) = 0;
  virtual double getA(const std::string &name, const std::string &unit) = 0;
  virtual void setA(const std::string &name, const std::string &unit, double v) = 0;
  virtual void key(const std::string &name, double v, bool hasValue) = 0;
  virtual double getM(const std::string &name) { (void)name; return 0; }
  virtual std::string mevent() { return ""; }
  virtual ~RpnEnv() {}
};

struct RpnResult { bool ok = true; double value = 0; std::string err; };
RpnResult rpn_exec(const std::string &code, RpnEnv &env);

}  // namespace desk
