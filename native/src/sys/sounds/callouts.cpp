#include "callouts.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include "crew.h"
#include "snd_table.h"

namespace t154 {
namespace snd {
namespace callouts {
using crew::phrase_row;

struct Item { const char *key; int g; const char *nm[3]; const char *ds[3]; const char *phr; };
#define T3(r, e, p) {r, e, p}
static const Item IT_FIXED[] = {
  {"eng_start", G_GROUND, T3("Запуск двигателей", "Engine start dialogue", "Rozruch silników"),
   T3("На стоянке: запуск ВСУ, проверки перед запуском с техником (двери, заглушки, колодки), запуск каждого двигателя, двигатели работают, генераторы включены.",
      "On the stand: APU start, start checks with the ground crew (doors, covers, chocks), each engine start, engines running and generators on.",
      "Na stanowisku: rozruch APU, kontrola przed rozruchem z obsługą naziemną (drzwi, osłony, kliny), rozruch każdego silnika, silniki pracują, prądnice włączone."),
   "e:start_apu g:apu_start_ready e:check_before_start g:eng_start_ready g:doors_open g:covers_not_removed g:blocks_not_removed e:clear_engines "
   "e:start_1 e:start_2 e:start_3 g:start_1 g:start_2 g:start_3 e:engines_run g:engines_run e:generators_on c:turn_on_users c:engies_go_goodbye g:good_bye"},
  {"valves", G_GROUND, T3("Клапаны перепуска закрыты", "Bleed valves closed", "Zawory upustowe zamknięte"),
   T3("После запуска или на разбеге: все три двигателя выше примерно 75 % N2 — клапаны перепуска воздуха закрылись.",
      "After engine start or on the take-off run: all three engines above about 75 % N2, the compressor bleed valves have closed.",
      "Po rozruchu lub na rozbiegu: wszystkie trzy silniki powyżej ok. 75 % N2, zawory upustowe sprężarki zamknięte."),
   "e:valves_closed"},
  {"taxi", G_GROUND, T3("Руление и проверка тормозов", "Taxi and brake check", "Kołowanie i próba hamulców"),
   T3("Стояночный тормоз снят: готов к рулению, начинаем руление; через несколько секунд руления — проверка тормозов.",
      "Parking brake released: ready to taxi, start of taxi; after a few seconds of taxiing the brake check.",
      "Hamulec postojowy zwolniony: gotowi do kołowania, kołujemy; po kilku sekundach kołowania próba hamulców."),
   "o:ready_to_taxi c:attention_start_taxi c:check_brakes o:brakes_check"},
  {"nws", G_GROUND, T3("Разворот колеса 63°", "Nosewheel steering 63°", "Sterowanie przednim kołem 63°"),
   T3("На земле перед взлётом или после посадки, когда переключатель разворота переднего колеса поставлен на 63°.",
      "On the ground before take-off or after landing, when the nosewheel steering selector is set to 63°.",
      "Na ziemi przed startem lub po lądowaniu, gdy przełącznik sterowania przednim kołem jest ustawiony na 63°."),
   "e:turn_63_on"},
  {"tks", G_GROUND, T3("Курсовая система согласована", "Heading system check", "Zgodność układu kursowego"),
   T3("На рулении после первого разворота: курсовая система и указатель поворота согласованы.",
      "While taxiing, after the first turn: the heading system and the turn indicator agree.",
      "Podczas kołowania po pierwszym zakręcie: układ kursowy i wskaźnik zakrętu są zgodne."),
   "n:tks_eup"},
  {"to_mode", G_TAKEOFF, T3("Взлётный режим", "Take-off power", "Moc startowa"),
   T3("На ВПП, когда двигателям установлен взлётный режим.", "On the runway when the engines are set to take-off power.",
      "Na pasie, gdy silniki są ustawione na moc startową."),
   "c:takeoff_mode e:takeoff_mode"},
  {"to_speeds", G_TAKEOFF, T3("Скорости на разбеге", "Take-off roll speeds", "Prędkości na rozbiegu"),
   T3("Разбег: «скорость растёт», затем 160, 200, 220 и 240 км/ч по прибору.", "Take-off roll: \"speed increasing\", then 160, 200, 220 and 240 km/h IAS.",
      "Rozbieg: \"prędkość rośnie\", potem 160, 200, 220 i 240 km/h IAS."),
   "n:spd_alive n:spd_160 n:spd_200 n:spd_220 n:spd_240"},
  {"v1", G_TAKEOFF, T3("Решение (V1)", "V1 (decision)", "V1 (decyzja)"),
   T3("Разбег: за 5 км/ч до скорости V1 из взлётных скоростей.", "Take-off roll: 5 km/h before V1 from the take-off speeds.",
      "Rozbieg: 5 km/h przed prędkością V1 z prędkości startowych."),
   "n:v1"},
  {"rotate", G_TAKEOFF, T3("Подъём", "Rotate", "Podnosimy"),
   T3("Разбег: на скорости VR.", "Take-off roll: at VR.", "Rozbieg: przy prędkości VR."), "n:rotate"},
  {"pos_rate", G_TAKEOFF, T3("Набор, шасси убрать", "Positive rate, gear up", "Wznoszenie dodatnie, podwozie w górę"),
   T3("После отрыва выше V2 с набором; командир даёт команду убрать шасси.", "After lift-off, above V2 and climbing; the captain orders gear up.",
      "Po oderwaniu, powyżej V2 i we wznoszeniu; kapitan nakazuje schować podwozie."),
   "n:pos_rate c:gear_up"},
  {"alt50", G_TAKEOFF, T3("50 м после взлёта", "50 m after take-off", "50 m po starcie"),
   T3("Набор после взлёта: проход 50 м по радиовысотомеру.", "Climbing through 50 m radio altitude after take-off.",
      "Wznoszenie po starcie: przejście przez 50 m wysokości radiowej."),
   "n:alt_50"},
  {"climb_spd", G_CLIMB, T3("Скорости уборки закрылков", "Flap retraction speeds", "Prędkości chowania klap"),
   T3("Набор после взлёта: на 330 км/ч командир даёт команду закрылки 15, на 360 км/ч — закрылки 0.",
      "Climb after take-off: at 330 km/h the captain orders flaps 15, at 360 km/h flaps 0.",
      "Wznoszenie po starcie: przy 330 km/h kapitan nakazuje klapy 15, przy 360 km/h klapy 0."),
   "n:spd_330 n:spd_360 c:flaps_15 c:flaps_0"},
  {"flaps", G_CLIMB, T3("Закрылки и предкрылки", "Flaps and slats", "Klapy i sloty"),
   T3("При любом движении закрылков или предкрылков: «выпускаются / убираются», затем достигнутое положение (0, 15, 28, 36, 45, предкрылки убраны).",
      "Whenever flaps or slats move: \"extending / retracting\", then the position reached (0, 15, 28, 36, 45, slats retracted).",
      "Przy każdym ruchu klap lub slotów: \"wychodzą / chowają się\", potem osiągnięte położenie (0, 15, 28, 36, 45, sloty schowane)."),
   "n:flaps_extending n:flaps_retracting n:slats_extending n:slats_retracting n:flaps_0 n:flaps_15 n:flaps_28 n:flaps_36 n:flaps_45 n:slats_retracted"},
  {"stab", G_CLIMB, T3("Стабилизатор", "Stabilizer", "Stabilizator"),
   T3("При изменении закрылков: «стабилизатор перекладывается», затем его положение (0; 1,5; 3; 5,5).",
      "With a flap change: \"stabilizer moving\", then its position (0, 1.5, 3, 5.5).",
      "Przy zmianie klap: \"stabilizator się przestawia\", potem jego położenie (0; 1,5; 3; 5,5)."),
   "n:stab_move n:stab_0 n:stab_15 n:stab_30 n:stab_55"},
  {"ap", G_CLIMB, T3("Автопилот включён", "Autopilot engaged", "Autopilot włączony"),
   T3("Когда включены оба канала АБСУ (крен и тангаж).", "When both ABSU channels (roll and pitch) are engaged.",
      "Gdy włączone są oba kanały ABSU (przechylenie i pochylenie)."),
   "c:ap_enable"},
  {"at", G_CLIMB, T3("Автомат тяги включён", "Autothrottle engaged", "Automat ciągu włączony"),
   T3("В полёте, при включении автомата тяги.", "In flight, when the autothrottle is switched on.", "W locie, po włączeniu automatu ciągu."), "e:at_on"},
  {"baro", G_CLIMB, T3("Давление 1013", "Altimeters 1013", "Ciśnienie 1013"),
   T3("В наборе выше 600 м, когда оба высотомера установлены на 1013 гПа (стандарт).",
      "In the climb above 600 m, when both altimeters are set to 1013 hPa (standard).",
      "We wznoszeniu powyżej 600 m, gdy oba wysokościomierze są ustawione na 1013 hPa (standard)."),
   "o:pressure_1013"},
  {"ort", G_CLIMB, T3("Ортодромический курс", "Set orthodromic course", "Kurs ortodromiczny"),
   T3("В крейсерском полёте и в начале снижения: штурман просит установить ортодромический курс.",
      "In cruise and at the start of the descent: the navigator asks to set the orthodromic course.",
      "W przelocie i na początku zniżania: nawigator prosi o ustawienie kursu ortodromicznego."),
   "n:set_ort_course"},
  {"gear", G_APPROACH, T3("Шасси", "Landing gear", "Podwozie"),
   T3("Доклады об уборке шасси после взлёта, выпуск шасси на заходе (ниже 500 м и 450 км/ч), кран шасси в нейтраль.",
      "Gear retraction reports after take-off, gear extension on approach (below 500 m and 450 km/h), and the gear lever to neutral.",
      "Meldunki o schowaniu podwozia po starcie, wypuszczenie na podejściu (poniżej 500 m i 450 km/h), dźwignia podwozia w neutrum."),
   "o:gear_up e:gears_up e:gear_neutr o:gear_lever_neutr c:gear_down o:down_gear o:gear_down e:gear_down"},
  {"lights", G_APPROACH, T3("Фары", "Landing lights", "Reflektory"),
   T3("После взлёта: фары выключить. На заходе: выпустить фары (закрылки 28 и более), полный свет ниже 200 м; после посадки: убрать закрылки и фары.",
      "After take-off: lights off. On approach: extend the lights (flaps 28 or more), full on below 200 m; after landing: flaps and lights in.",
      "Po starcie: reflektory wyłączyć. Na podejściu: wypuścić reflektory (klapy 28 lub więcej), pełne światło poniżej 200 m; po lądowaniu: schować klapy i reflektory."),
   "c:lights_off n:lights_off c:lights_out c:lights_landing c:remove_flaps_lights"},
  {"score", G_APPROACH, T3("Оценка захода", "Approach assessment", "Ocena podejścia"),
   T3("Заход ниже 300 м: примерно за 40 м до высоты принятия решения (или ниже 60 м).",
      "Approach below 300 m: about 40 m above the decision height (or below 60 m).",
      "Podejście poniżej 300 m: około 40 m nad wysokością decyzji (lub poniżej 60 m)."),
   "n:score"},
  {"minimums", G_APPROACH, T3("Решение (минимум)", "Minimums", "Minimum"),
   T3("Заход: при загорании лампы опасной высоты радиовысотомера.", "Approach: when the radio altimeter decision-height lamp lights.",
      "Podejście: gdy zapala się lampka wysokości decyzji radiowysokościomierza."),
   "n:minimums"},
  {"spoilers", G_LANDING, T3("Интерцепторы выпущены", "Spoilers deployed", "Spojlery wypuszczone"),
   T3("После касания при выпуске интерцепторов.", "After touchdown, when the ground spoilers extend.", "Po przyziemieniu, gdy wysuną się spojlery."),
   "n:spoilers_out"},
  {"reverse", G_LANDING, T3("Реверс", "Reverse", "Rewers"),
   T3("Пробег: команда «реверс», реверс включён, выключение реверса в конце пробега.",
      "Landing roll: reverse ordered, reversers open, reverse off at the end of the roll.",
      "Dobieg: komenda \"rewers\", odwracacze otwarte, wyłączenie rewersu pod koniec dobiegu."),
   "c:reverse e:reverse_on c:reverse_off"},
  {"parking", G_LANDING, T3("На стоянке", "Parking", "Postój"),
   T3("На стоянке после полёта: стояночный тормоз, регистратор, выключение.", "On the stand after the flight: parking brake, recorder and switching off.",
      "Na stanowisku po locie: hamulec postojowy, rejestrator, wyłączanie."),
   "c:parking_brakes n:recorder o:turned_on"},
};
#undef T3
static const int NF = sizeof(IT_FIXED) / sizeof(IT_FIXED[0]);
static const int HT[] = {300, 200, 100, 90, 80, 70, 60, 50, 40, 30, 25, 20, 10, 8, 5, 4, 3, 2, 1};
enum { NH = sizeof(HT) / sizeof(HT[0]), NI = NF + NH, MAXP = 24 };

struct Rt { char key[16]; bool on; int rows[MAXP]; int nr; char nm[3][32]; char ds[3][200]; };
static Rt R[NI];
static int gRowItem[400];
static bool gInit = false, gChanged = false, gRegular = false;
static char gLoaded[1024] = "";
static bool gHaveLoad = false;

static int tbl_of(char c) { return c == 'c' ? crew::CPT : c == 'o' ? crew::COP : c == 'n' ? crew::NAV : c == 'e' ? crew::ENG : crew::GND; }
static void apply_off(const char *s);
static void init() {
  if (gInit) return;
  gInit = true;
  for (int &r : gRowItem) r = -1;
  for (int i = 0; i < NI; i++) {
    Rt &t = R[i];
    t.on = true; t.nr = 0;
    if (i < NF) {
      const Item &it = IT_FIXED[i];
      snprintf(t.key, sizeof t.key, "%s", it.key);
      char buf[600];
      snprintf(buf, sizeof buf, "%s", it.phr);
      for (char *tok = std::strtok(buf, " "); tok && t.nr < MAXP; tok = std::strtok(nullptr, " ")) {
        int row = tok[1] == ':' ? phrase_row(tbl_of(tok[0]), tok + 2) : -1;
        if (row >= 0) t.rows[t.nr++] = row;
      }
    } else {
      const int h = HT[i - NF];
      snprintf(t.key, sizeof t.key, "h%d", h);
      char nm[8];
      snprintf(nm, sizeof nm, "%dm", h);
      int row = phrase_row(crew::NAV, nm);
      if (row >= 0) t.rows[t.nr++] = row;
      snprintf(t.nm[0], sizeof t.nm[0], "%d м", h); snprintf(t.nm[1], sizeof t.nm[1], "%d m", h); snprintf(t.nm[2], sizeof t.nm[2], "%d m", h);
      if (h >= 20) {
        snprintf(t.ds[0], sizeof t.ds[0], "Заход, снижение: проход %d м по радиовысотомеру.", h);
        snprintf(t.ds[1], sizeof t.ds[1], "Approach, descending: radio altitude passing %d m.", h);
        snprintf(t.ds[2], sizeof t.ds[2], "Podejście, zniżanie: przejście przez %d m wysokości radiowej.", h);
      } else {
        snprintf(t.ds[0], sizeof t.ds[0], "Выравнивание: радиовысота подходит к %d м (с упреждением 0,3 с, при снижении).", h);
        snprintf(t.ds[1], sizeof t.ds[1], "Flare: radio altitude about to reach %d m (0.3 s ahead, descending).", h);
        snprintf(t.ds[2], sizeof t.ds[2], "Wyrównanie: wysokość radiowa dochodzi do %d m (0,3 s wcześniej, przy zniżaniu).", h);
      }
    }
    for (int k = 0; k < t.nr; k++) if (t.rows[k] < 400 && gRowItem[t.rows[k]] < 0) gRowItem[t.rows[k]] = i;
  }
  if (gHaveLoad) apply_off(gLoaded);
}

int count() { init(); return NI; }
int group(int i) { return i < NF ? IT_FIXED[i].g : G_HEIGHTS; }
const char *name(int i, int l) { init(); if (l < 0 || l > 2) l = 1; return i < NF ? IT_FIXED[i].nm[l] : R[i].nm[l]; }
const char *desc(int i, int l) { init(); if (l < 0 || l > 2) l = 1; return i < NF ? IT_FIXED[i].ds[l] : R[i].ds[l]; }
const char *group_name(int g, int l) {
  static const char *const G[G_N][3] = {
    {"На земле", "On the ground", "Na ziemi"}, {"Взлёт", "Take-off", "Start"},
    {"Набор высоты и системы", "Climb and systems", "Wznoszenie i systemy"}, {"Заход на посадку", "Approach", "Podejście"},
    {"Высоты на заходе (радиовысотомер)", "Approach heights (radio altimeter)", "Wysokości na podejściu (radiowysokościomierz)"},
    {"Посадка и стоянка", "Landing and parking", "Lądowanie i postój"}};
  if (l < 0 || l > 2) l = 1;
  return g >= 0 && g < G_N ? G[g][l] : "";
}
int voice_lang() { int l = (int)crew::lang; return l < 1 || l > 3 ? 1 : l; }
bool available(int i) {
  init();
  if (i < 0 || i >= NI) return false;
  const int l = voice_lang() - 1;
  for (int k = 0; k < R[i].nr; k++) if (kPhraseRows[R[i].rows[k]].idx[l] > 0) return true;
  return false;
}
bool enabled(int i) { init(); return i >= 0 && i < NI && R[i].on; }
void set_enabled(int i, bool on) { init(); if (i >= 0 && i < NI && R[i].on != on) { R[i].on = on; gChanged = true; } }
void set_group(int g, bool on) { init(); for (int i = 0; i < NI; i++) if (group(i) == g && available(i)) set_enabled(i, on); }

static void apply_off(const char *s) {
  for (int i = 0; i < NI; i++) R[i].on = true;
  char buf[1024];
  snprintf(buf, sizeof buf, "%s", s ? s : "");
  for (char *tok = std::strtok(buf, ","); tok; tok = std::strtok(nullptr, ","))
    for (int i = 0; i < NI; i++) if (!std::strcmp(R[i].key, tok)) R[i].on = false;
}
void load(const char *off) {
  snprintf(gLoaded, sizeof gLoaded, "%s", off ? off : "");
  gHaveLoad = true;
  if (gInit) apply_off(gLoaded);
}
const char *save() {
  init();
  static char out[1024];
  out[0] = 0;
  for (int i = 0; i < NI; i++) if (!R[i].on) {
    if (out[0]) std::strncat(out, ",", sizeof out - std::strlen(out) - 1);
    std::strncat(out, R[i].key, sizeof out - std::strlen(out) - 1);
  }
  gChanged = false;
  return out;
}
bool changed() { return gChanged; }
void preview(int i) { init(); if (i >= 0 && i < NI) crew::preview(R[i].rows, R[i].nr); }

void set_regular(bool on) { gRegular = on; }
bool allow_phrase(int pid) {
  if (!gRegular || pid <= 0) return true;
  init();
  const int row = (pid - 1) / 3;
  if (row < 0 || row >= 400) return true;
  const int it = gRowItem[row];
  if (it < 0) return true;
  if (!R[it].on) return false;
  return kPhraseRows[row].idx[voice_lang() - 1] > 0;
}

static bool gArmed[NH];
void heights(double rv, double vvi, bool on_ground) {
  init();
  if (on_ground) return;
  const double hp = rv + std::fmin(0.0, vvi) * 0.3;
  int fired[NH], nf = 0;
  for (int k = 0; k < NH; k++) {
    const int h = HT[k];
    if (h >= 20) {
      const double hyst = h >= 100 ? 20 : 8;
      if (rv > h + hyst) gArmed[k] = true;
      if (gArmed[k] && rv <= h && vvi < -0.3) fired[nf++] = k;
    } else {
      if (rv > 20 || vvi >= 0.5) gArmed[k] = true;
      if (gArmed[k] && vvi < 0.5 && hp < h + 0.05) fired[nf++] = k;
    }
  }
  if (!nf) return;
  int say = -1;
  for (int n = 0; n < nf; n++) {
    const int k = fired[n];
    gArmed[k] = false;
    for (int j = 0; j < k; j++) gArmed[j] = false;
    if (R[NF + k].on && available(NF + k) && R[NF + k].nr) say = k;
  }
  if (say < 0) return;
  const int h = HT[say];
  const double to = h >= 20 ? 0.8 : h == 10 ? 1.0 : h == 1 ? 2.0 : 0.5;
  crew::add_important(crew::Phr{(double)crew::phrase_id(R[NF + say].rows[0]), to});
}

}
}
}
