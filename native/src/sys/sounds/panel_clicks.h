#pragma once
namespace t154 {
namespace snd {
enum { CK_MAXREF = 24 };
struct ClickRow { const char *src; const char *sample; int kind; const char *refs[CK_MAXREF]; };
extern const ClickRow kClickRows[];
extern const int kClickRowN;
}
}
