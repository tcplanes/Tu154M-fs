#pragma once

namespace t154 {
namespace schook {
extern void (*pre_pull)();
extern bool slave;
extern bool session;
struct Blob { const char *name; void *p; int n; };
void blob_add(const char *name, void *p, int n);
int blob_count();
const Blob &blob(int i);
extern bool (*input)(int kind, const char *name, int idx, const char *lvar, double v);
extern void (*cmd)(const char *name, int phase);
extern void (*post_systems)();
extern bool (*touch)(int area, int kind, float x, float y, float v);
extern bool (*touch_remote)(int *area, int *kind, float *x, float *y, float *v);
int dyn_count();
const char *dyn_name(int j);
int arr_base();
}
}
