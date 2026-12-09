#pragma once
#include <string>

namespace t154 {
namespace swr {

enum { NONE = 0, CDU1 = 1, CDU2 = 2, MFD = 3 };
enum { M_CDU1 = 1, M_CDU2 = 2, M_MFD = 4 };
void request(int mask, bool full);
bool take(std::string &out);
void frame();
void kill();

}
}
