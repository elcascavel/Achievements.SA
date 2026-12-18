#pragma once
#include <algorithm>
#include <vector>
#include <CPlayerPed.h>
#include <CPlayerInfo.h>
#include <CPools.h>
#include <CKeyGen.h>
#include <CObject.h>
#include <CCoronas.h>
#include <CMenuManager.h>
#include <CPostEffects.h>
#include <CTimer.h>
#include "AchievementUtils.h"

// f1_*_best_score
static constexpr int kDrivingSchoolScores[] = { 91, 92, 94, 96, 97, 98, 100, 101, 102, 103, 105, 107 };
// boat_*_goldachieved
static constexpr int kBoatSchoolGold[] = { 1972, 1975, 1978, 1981, 1984 };
// bs_*_goldachieved
static constexpr int kBikeSchoolGold[] = { 2173, 2176, 2179, 2182, 2185, 2188 };

static constexpr int kPropsStart[]     = { 3, 10, 12, 15, 26, 30 };
static constexpr int kPropsCountry[]   = { 8, 19, 22, 25, 31 };
static constexpr int kPropsSanFierro[] = { 11, 13, 14, 18, 20, 21 };
static constexpr int kPropsDesert[]    = { 5, 23, 24 };
static constexpr int kPropsVenturas[]  = { 4, 6, 7, 9, 16, 17, 27, 28, 29 };

template <size_t N>
static bool AllAtLeast(const int (&vars)[N], int min) {
    for (int v : vars) if (ScmGlobal(v) < min) return false;
    return true;
}

template <size_t N>
static bool AllBought(const int (&houses)[N]) {
    for (int h : houses) if (ScmGlobal(ALREADY_BOUGHT_HOUSE_0 + h) == 0) return false;
    return true;
}

static int ExportListsDone() {
    int got = 0;
    for (int i = 0; i < 10; ++i) if (ScmGlobal(CURRENT_WANTED_CAR_STATUS_0 + i) == 1) ++got;
    return ScmGlobal(CURRENT_WANTED_LIST) + (got == 10 ? 1 : 0);
}

static bool RacesWon(int first, int last) {
    for (int i = first; i <= last; ++i) if (ScmGlobal(CPRACE_BEST_POSITION_0 + i) != 1) return false;
    return true;
}

static bool RacesTimed(int first, int last) {
    for (int i = first; i <= last; ++i) if (ScmGlobal(CPRACE_BEST_TIMES_0 + i) >= 999999999) return false;
    return true;
}

static auto AirRace(int race, int maxSeconds) -> std::function<bool()> {
    return [=] {
        const int time = ScmGlobal(CPRACE_BEST_TIMES_0 + race);
        return time > 10 && time <= maxSeconds;
    };
}

static auto Chiliad(int routeOpen) -> std::function<bool()> {
    return [=] {
        return ScmGlobal(FLAG_MTBIKE_PASSED_1STIME) >= 1 ||
               (routeOpen <= 3 && ScmGlobal(MTBIKERACE_SELECTION) >= routeOpen);
    };
}

static constexpr uintptr_t STORED_CARS_ADDR = 0x96ABD8;
static constexpr int STORED_CAR_SIZE  = 0x40;
static constexpr int HIDEOUT_SANTA_MARIA = 1;
static constexpr int HIDEOUT_EL_CORONA   = 10;
static constexpr int HIDEOUT_VERDANT_HANGAR = 19;

struct StoredCarView { int hideout; uint16_t model; uint16_t bits; const int16_t* mods; };

template <typename F>
static bool AnyStoredCar(F&& pred) {
    for (int h = 0; h < 20; ++h)
        for (int c = 0; c < 4; ++c) {
            auto* car = reinterpret_cast<const uint8_t*>(STORED_CARS_ADDR) + (h * 4 + c) * STORED_CAR_SIZE;
            const uint16_t model = *reinterpret_cast<const uint16_t*>(car + 0x12);
            if (model == 0) continue;
            StoredCarView v{ h, model, *reinterpret_cast<const uint16_t*>(car + 0x10), reinterpret_cast<const int16_t*>(car + 0x14) };
            if (pred(v)) return true;
        }
    return false;
}

static auto StoredModel(std::initializer_list<int> models) -> std::function<bool()> {
    std::vector<int> m(models);
    return [m] { return AnyStoredCar([&](const StoredCarView& v) { return std::find(m.begin(), m.end(), v.model) != m.end(); }); };
}

static bool IsPlaneModel(int model) {
    static const int planes[] = { 460, 476, 511, 512, 513, 520, 593 };
    return std::find(std::begin(planes), std::end(planes), model) != std::end(planes);
}

static int   s_sprayWanted = 0;
static float s_sprayCount  = -1.0f;
static int   s_photoState  = -1;

static int s_resetGen = 0;

struct Watch {
    int   gen     = -1;
    bool  running = false;
    bool  good    = false;
    bool  spoiled = false;
    int   prev    = -1;
    int   step    = -1;
    int   count   = 0;
    float health  = 0.0f;
    float armour  = 0.0f;
    std::vector<int> seen;
};

static bool Running(Watch& w, const char* script) {
    if (w.gen != s_resetGen) { w = Watch{}; w.gen = s_resetGen; }
    const bool running = FindScript(script) != nullptr;
    if (running && !w.running) {
        w.good = w.spoiled = false;
        w.step = -1;
        w.count = 0;
        w.seen.clear();
        if (CPlayerPed* p = FindPlayerPed()) { w.health = p->m_fHealth; w.armour = p->m_fArmour; }
    }
    w.running = running;
    return running;
}

static bool Passed(Watch& w, int counterVar, int before) {
    const int now = ScmGlobal(counterVar);
    const bool hit = w.prev == before && now == before + 1;
    w.prev = now;
    return hit;
}

static auto PhoneCall(int firstCall, int lastCall, int line) -> std::function<bool()> {
    return [=, w = Watch{}]() mutable {
        if (w.gen != s_resetGen) { w = Watch{}; w.gen = s_resetGen; }
        const int call = ScmGlobal(CALL_NUMBER);
        if (call < firstCall || call > lastCall) { w.good = false; return false; }
        if (ScmGlobal(CELL_INDEX_START) < line) { w.good = true; return false; }
        return w.good;
    };
}

static bool PedDead(int handle) {
    CPed* ped = handle > 0 ? CPools::GetPed(handle) : nullptr;
    return ped && ped->m_fHealth <= 0.0f;
}

struct Rect { float x1, y1, x2, y2; };

template <size_t N>
static bool PlayerInRects(const Rect (&rects)[N]) {
    if (!FindPlayerPed()) return false;
    const CVector pos = FindPlayerCoors();
    for (const Rect& r : rects)
        if (pos.x >= r.x1 && pos.x <= r.x2 && pos.y >= r.y1 && pos.y <= r.y2) return true;
    return false;
}

static constexpr Rect kLasColinas[] = {
    { 1994.33f, -1100.82f, 2056.86f, -920.815f },
    { 2056.86f, -1126.32f, 2126.86f, -920.815f },
    { 2126.86f, -1126.32f, 2185.33f, -934.489f },
    { 2185.33f, -1154.59f, 2281.45f, -934.489f },
    { 2281.45f, -1135.04f, 2632.74f, -945.035f },
    { 2632.74f, -1135.04f, 2747.74f, -945.035f },
    { 2747.74f, -1120.04f, 2959.35f, -945.035f },
};

static constexpr Rect kDoherty[] = {
    { -2270.04f, -324.114f, -1794.92f, -222.589f },
    { -2173.04f, -222.589f, -1794.92f,  265.243f },
};

struct Box { float x1, y1, z1, x2, y2, z2; };

static bool PlayerInBox(const Box& b) {
    if (!FindPlayerPed()) return false;
    const CVector pos = FindPlayerCoors();
    return pos.x >= b.x1 && pos.x <= b.x2 && pos.y >= b.y1 && pos.y <= b.y2 && pos.z >= b.z1 && pos.z <= b.z2;
}

static auto StandOn(Box b, unsigned int holdMs) -> std::function<bool()> {
    return [=, w = Watch{}]() mutable {
        if (w.gen != s_resetGen) { w = Watch{}; w.gen = s_resetGen; }
        CPlayerPed* p = FindPlayerPed();
        bool inside = false;
        if (p && !p->bInVehicle && p->bIsStanding) {
            const CVector& pos = p->GetPosition();
            inside = pos.x >= b.x1 && pos.x <= b.x2 && pos.y >= b.y1 && pos.y <= b.y2 && pos.z >= b.z1 && pos.z <= b.z2;
        }
        const unsigned int now = CTimer::m_snTimeInMilliseconds;
        if (!inside || now < static_cast<unsigned int>(w.step)) { w.step = -1; return false; }
        if (w.step < 0) w.step = static_cast<int>(now);
        return now - static_cast<unsigned int>(w.step) >= holdMs;
    };
}

static constexpr uintptr_t SHOP_BOUGHT_ADDR = 0xA972A0;
static constexpr uintptr_t SHOP_KEYS_ADDR   = 0xA97D90;
static constexpr int       SHOP_ITEM_COUNT  = 560;

static bool HasBoughtClothes(const char* name) {
    const unsigned int key = CKeyGen::GetUppercaseKey(name);
    auto* keys   = reinterpret_cast<const unsigned int*>(SHOP_KEYS_ADDR);
    auto* bought = reinterpret_cast<const bool*>(SHOP_BOUGHT_ADDR);
    for (int i = 0; i < SHOP_ITEM_COUNT; ++i)
        if (keys[i] == key) return bought[i];
    return false;
}

static const char* const kBinco[] = {
    "vest", "vestblack", "hoodyagreen", "tshirtwhite", "tshirtilovels", "tshirtblunts", "shirtbgang",
    "shirtbcheck", "field", "tshirterisyell", "tshirterisorn", "trackytop2eris", "legsblack", "legsheart",
    "worktrcamogrn", "worktrcamogry", "worktrgrey", "worktrkhaki", "tracktr", "jeansdenim", "tracktreris",
    "biegetr", "denimsgang", "tracktrgang", "sandal", "sandalsock", "flipflop", "cowboyboot2", "bask2semi",
    "bask1eris", "sneakerbincgang", "sneakerbincblu", "sneakerbincblk", "groucho", "zorro", "eyepatch",
    "bandred3", "bandblue3", "bandgang3", "bandblack3", "watchpink", "watchyellow", "dogtag", "neckafrica",
    "bandred", "bandblue", "bandgang", "bandblack", "bandred2", "bandblue2", "bandblack2", "bandgang2",
    "capknitgrn", "captruck", "cowboy", "hattiger",
};

static const char* const kProLaps[] = {
    "bbjackrim", "bballjackrstar", "baskballdrib", "baskballrim", "sixtyniners", "tshirtprored",
    "tshirtproblk", "bandits", "trackytop1pro", "shellsuit", "hockeytop", "bbjersey", "tracktrpro",
    "tracktrwhstr", "tracktrblue", "bbshortwht", "boxshort", "bbshortred", "shellsuittr", "hitop",
    "convproblk", "convproblu", "convprogrn", "sneakerprored", "sneakerproblu", "sneakerprowht",
    "bask1prowht", "bask1problk", "boxingshoe", "stopwatch", "necksaints", "watchpro", "watchpro2",
    "glasses01dark", "glasses04dark", "capgang", "capgangback", "capgangside", "capgangover", "capgangup",
    "boxingcap", "hockey", "moto", "bikerhelmet",
};

static const char* const kSubUrban[] = {
    "tshirtheatwht", "tshirtbobomonk", "tshirtbobored", "tshirtbase5", "tshirtsuburb", "hoodyamerc",
    "hoodyabase5", "hoodyarockstar", "wcoatblue", "coach", "coachsemi", "sweatrstar", "shortsgrey",
    "shortskhaki", "chongergrey", "chongergang", "chongerred", "chongerblue", "shortsgang", "denimsred",
    "convheatblk", "convheatred", "convheatorn", "sneakerheatwht", "sneakerheatgry", "sneakerheatblk",
    "bask2heatwht", "bask2heatband", "glasses03red", "glasses03blue", "necksilver", "neckls", "watchsub1",
    "watchsub2", "capred", "capredback", "capredside", "capredover", "capredup", "capblue", "capblueback",
    "capblueside", "capblueover", "capblueup", "skullyblk", "skullygrn",
};

static const char* const kZip[] = {
    "hoodyablue", "hoodyablack", "tshirt2horiz", "sleevtbrown", "shirtablue", "shirtayellow", "shirtagrey",
    "shirtbplaid", "tshirtzipcrm", "tshirtzipgry", "denimfade", "bowling", "chinosbiege", "chinoskhaki",
    "chinosblack", "chinosblue", "cutoffchinos", "cutoffchinosblue", "timbergrey", "timberred", "timberfawn",
    "timberhike", "neckhash", "neckgold", "watchzip1", "watchzip2", "glasses01", "glasses04", "hatmancblk",
    "hatmancplaid", "capzip", "capzipback", "capzipside", "capzipover", "capzipup",
};

static const char* const kVictim[] = {
    "hoodjackbeige", "suit1grey", "suit1blk", "leather", "painter", "hawaiiwht", "hawaiired", "sportjack",
    "leathertr", "leathertrchaps", "suit1trgrey", "suit1trblk", "cutoffdenims", "cowboyboot", "biker",
    "snakeskin", "neckropes", "neckropeg", "watchgno", "watchgno2", "glasses03dark", "glasses03", "beretred",
    "beretblk", "capblk", "capblkback", "capblkside", "capblkover", "capblkup", "tshirtmaddgrey",
    "tshirtmaddgrn", "tshirtlocgrey", "baskballloc",
};

static const char* const kDidierSachs[] = {
    "suit2grn", "suit1red", "suit1blue", "suit1yellow", "tuxedo", "suit1gang", "letter", "suit1trred",
    "suit1trblue", "suit1tryellow", "suit1trgreen", "suit1trblk2", "suit1trgang", "shoedressblk",
    "shoedressbrn", "shoespatz", "neckcross", "neckdollar", "glasses05dark", "glasses05", "watchcro",
    "watchcro2", "trilbydrk", "trilbylght", "bowler", "bowlerred", "bowlerblue", "bowleryellow", "bowlergang",
    "boater", "boaterblk",
};

static auto Every(unsigned int ms, std::function<bool()> check) -> std::function<bool()> {
    return [=, next = 0u, result = false]() mutable {
        const unsigned int now = CTimer::m_snTimeInMilliseconds;
        if (now >= next || now + ms < next) { result = check(); next = now + ms; }
        return result;
    };
}

template <size_t N>
static bool BoughtAll(const char* const (&items)[N]) {
    for (const char* item : items) if (!HasBoughtClothes(item)) return false;
    return true;
}

static int PlayerMoney() {
    CPlayerPed* p = FindPlayerPed();
    return p ? p->GetPlayerInfoForThisPlayerPed()->m_nMoney : 0;
}

static auto BeatTheCock(int selection, int prize) -> std::function<bool()> {
    return [=, w = Watch{}]() mutable {
        if (!Running(w, "TRIA")) { w.step = -1; return false; }
        const int money = PlayerMoney();
        const bool hit = w.step >= 0 && money - w.step == prize && ScmGlobal(TRIATHALON_SELECTION) == selection;
        w.step = money;
        return hit;
    };
}

static auto Dance(int trackA, int trackB, int target) -> std::function<bool()> {
    return [=, w = Watch{}]() mutable {
        if (w.gen != s_resetGen) { w = Watch{}; w.gen = s_resetGen; }
        CRunningScript* s = FindScript("DANCE");
        if (!s || s->m_aLocalVars[2].fParam <= 900.0f) { w.step = -1; return false; }  // fParZ
        const int track = s->m_aLocalVars[4].iParam;  // iSoundTrack
        const int score = ScmGlobal(DANCE_SCORE);
        const bool hit = (track == trackA || track == trackB) && w.step > 0 && w.step < target &&
                         score >= target && score < target + 1500;
        w.step = score;
        return hit;
    };
}
