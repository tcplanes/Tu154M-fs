#pragma once
#include <string>
#include <vector>
namespace t154 {
extern std::vector<std::string> g_written;
void tc_set(const std::string &name, double v);
double tc_get(const std::string &name);
void tc_init(const std::vector<std::string> &only);
void tc_command(const std::string &name, int ph);
void tc_frame(double dt);
}
