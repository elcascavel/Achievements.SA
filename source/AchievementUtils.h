#pragma once
#include <functional>
#include <CTheScripts.h>
#include <CRunningScript.h>
#include <cstring>
#include <CStats.h>
#include "ScmGlobals.h"

static constexpr int INTERIOR_OTB          = 3;
static constexpr int INTERIOR_CLUCKIN_BELL = 9;

static constexpr uintptr_t TAGS_SPRAYED_ADDR = 0x00A9AD74; // CTagManager::ms_numTagged

template <typename T>
static T ReadAddr(uintptr_t addr) { return *reinterpret_cast<T*>(addr); }

static CRunningScript* FindScript(const char* name, CRunningScript* after = nullptr) {
    for (CRunningScript* s = after ? after->m_pNext : CTheScripts::pActiveScripts; s; s = s->m_pNext)
        if (_strnicmp(s->m_szName, name, 8) == 0) return s;
    return nullptr;
}

static int MissionLocal(int idx) { return CTheScripts::LocalVariablesForCurrentMission[idx].iParam; }

static bool ScriptLocal(const char* name, int idx, int& out) {
    CRunningScript* s = FindScript(name);
    if (!s || s->m_bIsMission) return false;
    out = s->m_aLocalVars[idx].iParam;
    return true;
}

static int ScmGlobal(int idx) {
    return *reinterpret_cast<int*>(CTheScripts::ScriptSpace + idx * 4);
}

static auto Flag(int var, int min = 1) -> std::function<bool()> {
    return [=] { return ScmGlobal(var) >= min; };
}

static auto FlagBefore(int var, int min = 1) -> std::function<bool()> {
    return [=] { return ScmGlobal(FLAG_INTRO_MISSION_COUNTER) == 0 && ScmGlobal(var) >= min; };
}

static auto Stat(int id, float min) -> std::function<bool()> {
    return [=] { return CStats::GetStatValue(static_cast<unsigned short>(id)) >= min; };
}

static auto StatBefore(int id, float min) -> std::function<bool()> {
    return [=] { return ScmGlobal(FLAG_INTRO_MISSION_COUNTER) == 0 && CStats::GetStatValue(static_cast<unsigned short>(id)) >= min; };
}
