// TEST stream - MSFS RPN subset interpreter (see rpn.h).
#include "rpn.h"
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <unordered_map>

namespace desk {
namespace {

struct Tok { int kind; std::string s; double v; int jump; };   // jump: if{ -> els{ or }, els{ -> }
enum { T_NUM, T_STR, T_VAR, T_WORD, T_IF, T_ELS, T_END };

struct Val { bool isStr; double v; std::string s; };

std::vector<Tok> tokenize(const std::string &c, std::string &err) {
  std::vector<Tok> t;
  size_t i = 0, n = c.size();
  while (i < n) {
    char ch = c[i];
    if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r') { i++; continue; }
    if (ch == '(') {
      size_t j = c.find(')', i);
      if (j == std::string::npos) { err = "unclosed ("; return t; }
      t.push_back({T_VAR, c.substr(i + 1, j - i - 1), 0, -1});
      i = j + 1;
      continue;
    }
    if (ch == '\'') {
      size_t j = c.find('\'', i + 1);
      if (j == std::string::npos) { err = "unclosed '"; return t; }
      t.push_back({T_STR, c.substr(i + 1, j - i - 1), 0, -1});
      i = j + 1;
      continue;
    }
    size_t j = i;
    while (j < n && c[j] != ' ' && c[j] != '\t' && c[j] != '\n' && c[j] != '\r') j++;
    std::string w = c.substr(i, j - i);
    i = j;
    if (w == "if{") t.push_back({T_IF, w, 0, -1});
    else if (w == "els{") t.push_back({T_ELS, w, 0, -1});
    else if (w == "}") t.push_back({T_END, w, 0, -1});
    else {
      char *e = nullptr;
      double v = strtod(w.c_str(), &e);
      if (e && *e == 0 && !w.empty()) t.push_back({T_NUM, w, v, -1});
      else t.push_back({T_WORD, w, 0, -1});
    }
  }
  // block matching
  // if{ A } els{ B }: if{ jumps to its } (no else) or to the els{ (false -> else body); els{ jumps to its }
  std::vector<int> st;
  int lastIf = -1, lastEnd = -1;
  for (int k = 0; k < (int)t.size(); k++) {
    if (t[k].kind == T_IF) st.push_back(k);
    else if (t[k].kind == T_ELS) {
      if (lastIf < 0 || lastEnd != k - 1) { err = "els{ without if{ }"; return t; }
      t[lastIf].jump = k;
      st.push_back(k);
    } else if (t[k].kind == T_END) {
      if (st.empty()) { err = "} without block"; return t; }
      int b = st.back(); st.pop_back();
      t[b].jump = k;
      lastIf = t[b].kind == T_IF ? b : -1;
      lastEnd = k;
    }
  }
  if (!st.empty()) err = "unclosed block";
  return t;
}

// "L:name, unit" -> name / unit (trimmed)
void split_var(const std::string &v, std::string &name, std::string &unit) {
  size_t c = v.find(',');
  name = v.substr(0, c);
  unit = c == std::string::npos ? "" : v.substr(c + 1);
  auto trim = [](std::string &s) {
    size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
    s = a == std::string::npos ? "" : s.substr(a, b - a + 1);
  };
  trim(name); trim(unit);
}

std::unordered_map<std::string, std::vector<Tok>> &cache() { static std::unordered_map<std::string, std::vector<Tok>> m; return m; }

}  // namespace

RpnResult rpn_exec(const std::string &code, RpnEnv &env) {
  RpnResult R;
  auto &C = cache();
  auto it = C.find(code);
  if (it == C.end()) {
    std::string err;
    auto t = tokenize(code, err);
    if (!err.empty()) { R.ok = false; R.err = err; return R; }
    it = C.emplace(code, std::move(t)).first;
  }
  const std::vector<Tok> &T = it->second;
  std::vector<Val> st;
  double reg[10] = {0};
  auto pop = [&]() -> Val { if (st.empty()) return Val{false, 0, ""}; Val v = st.back(); st.pop_back(); return v; };
  auto popn = [&]() -> double { Val v = pop(); return v.isStr ? atof(v.s.c_str()) : v.v; };
  auto push = [&](double v) { st.push_back(Val{false, v, ""}); };
  for (int k = 0; k < (int)T.size(); k++) {
    const Tok &t = T[k];
    switch (t.kind) {
      case T_NUM: push(t.v); break;
      case T_STR: st.push_back(Val{true, 0, t.s}); break;
      case T_IF: { double c = popn(); if (c == 0) { k = t.jump; } break; }   // lands on els{ (enters) or } (skips)
      case T_ELS: k = t.jump; break;      // reached els{ after a taken if{ body: skip the else body
      case T_END: break;
      case T_VAR: {
        std::string name, unit;
        split_var(t.s, name, unit);
        bool w = !name.empty() && name[0] == '>';
        if (w) name = name.substr(1);
        if (name.size() < 2 || name[1] != ':') { R.ok = false; R.err = "bad var " + t.s; return R; }
        char cls = name[0];
        std::string nm = name.substr(2);
        if (cls == 'L') { if (w) env.setL(nm, popn()); else push(env.getL(nm)); }
        else if (cls == 'A') { if (w) env.setA(nm, unit, popn()); else push(env.getA(nm, unit)); }
        else if (cls == 'K') { bool has = !st.empty(); double v = has ? popn() : 0; env.key(nm, v, has); }
        else if (cls == 'M') { if (nm == "Event") st.push_back(Val{true, 0, env.mevent()}); else push(env.getM(nm)); }
        else { R.ok = false; R.err = "unsupported var class " + t.s; return R; }
        break;
      }
      case T_WORD: {
        const std::string &w = t.s;
        if (w == "quit") { k = (int)T.size(); break; }
        if (w == "scmi" || w == "scmp") {
          Val b = pop(), a = pop();
          int r = w == "scmi" ? _stricmp(a.s.c_str(), b.s.c_str()) : strcmp(a.s.c_str(), b.s.c_str());
          push(r < 0 ? -1 : (r > 0 ? 1 : 0));
          break;
        }
        if (w == "d") { Val v = st.empty() ? Val{false, 0, ""} : st.back(); st.push_back(v); break; }
        if (w == "p") { pop(); break; }
        if (w == "r") { Val b = pop(), a = pop(); st.push_back(b); st.push_back(a); break; }
        if (w.size() == 2 && (w[0] == 's' || w[0] == 'l') && w[1] >= '0' && w[1] <= '9') {
          int r = w[1] - '0';
          if (w[0] == 's') reg[r] = st.empty() ? 0 : (st.back().isStr ? 0 : st.back().v); else push(reg[r]);
          break;
        }
        if (w == "!" || w == "not") { push(popn() == 0 ? 1 : 0); break; }
        if (w == "abs") { push(std::fabs(popn())); break; }
        if (w == "neg") { push(-popn()); break; }
        if (w == "near") { push(std::floor(popn() + 0.5)); break; }
        if (w == "flr") { push(std::floor(popn())); break; }
        if (w == "ceil") { push(std::ceil(popn())); break; }
        double b = popn(), a = popn();
        if (w == "+") push(a + b);
        else if (w == "-") push(a - b);
        else if (w == "*") push(a * b);
        else if (w == "/") push(b == 0 ? 0 : a / b);
        else if (w == "%") push(b == 0 ? 0 : std::fmod(a, b));
        else if (w == "==") push(a == b);
        else if (w == "!=") push(a != b);
        else if (w == ">") push(a > b);
        else if (w == "<") push(a < b);
        else if (w == ">=") push(a >= b);
        else if (w == "<=") push(a <= b);
        else if (w == "and" || w == "&&") push(a != 0 && b != 0);
        else if (w == "or" || w == "||") push(a != 0 || b != 0);
        else if (w == "min") push(a < b ? a : b);
        else if (w == "max") push(a > b ? a : b);
        else { R.ok = false; R.err = "unsupported op " + w; return R; }
        break;
      }
    }
  }
  R.value = st.empty() ? 0 : (st.back().isStr ? atof(st.back().s.c_str()) : st.back().v);
  return R;
}

}  // namespace desk
