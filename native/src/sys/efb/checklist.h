#pragma once

namespace t154 {
namespace efb {
namespace chk {

enum { NROW = 20, NSEC = 9 };
struct Section {
  int side;
  bool right;
  int r0, r1;
  int set_lo, set_hi, set_v;
  int it_lo, it_hi;
  float bx, by, bw, bh;
};
extern const Section SEC[NSEC + 1];

const char *section_name(int n, int lang);
const char *side_name(int s, int lang);
const char *app_title(int lang);

int slider(int row);
void toggle(int row);
int side();
void set_side(int s);
int selected();
void choose(int n);
void stop();
int done_items(int n);
int total_items(int n);
bool started(int n);
bool completed(int n);
double pack();

}
}
}
