#pragma once
#include <unordered_map>
#include <unordered_set>
#include <plugin.h>
#include <CPed.h>
#include <CPlayerPed.h>
#include <CPools.h>
#include <CTaskComplexKillPedOnFoot.h>

namespace Ach_Assassin {
    static bool  s_wasDetected   = false;
    static bool  s_nonStealth    = false;
    static bool  s_wasInMansion  = false;
    static bool  s_prevInMansion = false;
    static int   s_stealthKills  = 0;
    static std::unordered_set<CPed*>        s_seen;
    static std::unordered_map<CPed*, float> s_hp;
    static std::unordered_set<CPed*>        s_stealthVictims;

    static bool InMansion() {
        CPed* p = FindPlayerPed();
        return p && p->m_nAreaCode == 5;
    }

    static void Reset() {
        s_wasDetected   = false;
        s_nonStealth    = false;
        s_wasInMansion  = false;
        s_prevInMansion = false;
        s_stealthKills  = 0;
        s_seen.clear();
        s_hp.clear();
        s_stealthVictims.clear();
    }

    static void OnFrame() {
        bool inMansion = InMansion();
        if (inMansion && !s_prevInMansion)
            Reset();
        s_prevInMansion = inMansion;
        if (!inMansion) return;

        s_wasInMansion = true;
        CPed*       player     = FindPlayerPed();
        eWeaponType curWep     = player->GetWeapon()->m_eWeaponType;

        for (int i = 0; i < CPools::ms_pPedPool->m_nSize; i++) {
            CPed* ped = CPools::ms_pPedPool->GetAt(i);
            if (!ped || ped->m_nPedType != PED_TYPE_MISSION1 || ped->m_nAreaCode != 5)
                continue;

            s_seen.insert(ped);

            if (ped->m_pIntelligence) {
                auto* kill = static_cast<CTaskComplexKillPedOnFoot*>(
                    ped->m_pIntelligence->m_TaskMgr.FindActiveTaskByType(TASK_COMPLEX_KILL_PED_ON_FOOT));
                if (kill && kill->m_pTarget == player)
                    s_wasDetected = true;
            }

            if (ped->m_ePedState == PEDSTATE_DIE_BY_STEALTH)
                s_stealthVictims.insert(ped);

            float hp = ped->m_fHealth;
            auto  it = s_hp.find(ped);
            if (it != s_hp.end() && it->second > 0.0f && hp <= 0.0f) {
                uint8_t lastWep = *reinterpret_cast<uint8_t*>(&ped->m_nLastWeaponDamage);
                bool silenced = lastWep == WEAPONTYPE_PISTOL_SILENCED ||
                                (lastWep == 0xFF && curWep == WEAPONTYPE_PISTOL_SILENCED);
                bool stealth  = s_stealthVictims.count(ped) || silenced;
                if (stealth) s_stealthKills++;
                else         s_nonStealth = true;
            }
            s_hp[ped] = hp;
        }
    }

    static struct Init {
        Init() { plugin::Events::gameProcessEvent += OnFrame; }
    } s_init;
}
