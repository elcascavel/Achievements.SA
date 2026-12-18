#include <plugin.h>
#include <CFont.h>
#include <CRGBA.h>
#include <CSprite2d.h>
#include <CTxdStore.h>
#include "Achievement.h"
#include "MenuExtender.h"

using namespace plugin;

bool IsAchievementUnlocked(int i);

extern int g_achTxdSlot;

static constexpr int kPageSize = 5;

static plugin::MenuExtender s_ext;
static CMenuItem*           s_achPage = nullptr;
static int                  s_scroll  = 0;

typedef const char* (__thiscall* CTextGetFn)(void*, const char*);
static CTextGetFn s_origCTextGet = nullptr;
static char       s_achLabel[]   = "Achievements";
static constexpr const char* kTitleKey = "ACHMENU";
static constexpr uintptr_t   kCTextGet = 0x6A0050;

static const char* __fastcall HookCTextGet(void* self, void* /*edx*/, const char* key) {
    if (key && key[0] == 'A') {
        if (strcmp(key, kTitleKey) == 0)
            return s_achLabel;

        if (key[1]=='C' && key[2]=='H' && key[3]=='S' && key[4]=='L'
            && key[5] >= '0' && key[5] <= '9' && key[6] == '\0')
            return "";

        if (key[1]=='C' && key[2]=='H' && key[3]=='D' && key[4]=='S' && key[5]=='C' && key[6]=='\0') {
            int idx = s_scroll + plugin::MenuExtender::GetCurrentEntryIndex();
            return (idx >= 0 && idx < kAchCount) ? kAch[idx].description : "";
        }
    }
    return s_origCTextGet(self, key);
}

static void InstallCTextHook() {
    static bool done = false;
    if (done) return; done = true;

    auto* site = reinterpret_cast<uint8_t*>(kCTextGet);
    if (site[0] == 0xE9) {
        s_origCTextGet = reinterpret_cast<CTextGetFn>(kCTextGet + 5 + *reinterpret_cast<int32_t*>(site + 1));
    } else {
        auto* tramp = static_cast<uint8_t*>(VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (!tramp) return;
        memcpy(tramp, site, 5);
        tramp[5] = 0xE9;
        *reinterpret_cast<int32_t*>(tramp + 6) = static_cast<int32_t>((kCTextGet + 5) - reinterpret_cast<uintptr_t>(tramp + 10));
        s_origCTextGet = reinterpret_cast<CTextGetFn>(tramp);
    }

    DWORD old;
    VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old);
    site[0] = 0xE9;
    *reinterpret_cast<int32_t*>(site + 1) = static_cast<int32_t>(reinterpret_cast<uintptr_t>(HookCTextGet) - (kCTextGet + 5));
    VirtualProtect(site, 5, old, &old);
}

static constexpr float kListTop = 86.0f;
static constexpr float kRowH    = 54.0f;
static constexpr float kListL   = 84.0f;
static constexpr float kListR   = 556.0f;
static constexpr float kIconSz  = 44.0f;

static float SX(float x) { return x * SCREEN_WIDTH / 640.0f; }
static float SY(float y) { return y * SCREEN_HEIGHT / 448.0f; }

static void RebuildPage() {
    if (!s_achPage) return;
    memset(s_achPage->m_aEntries, 0, sizeof(s_achPage->m_aEntries));

    for (int i = 0; i < kPageSize; ++i) {
        CMenuEntryData& e = s_achPage->m_aEntries[i];
        if (s_scroll + i >= kAchCount) {
            e.m_nActionType = MENU_ACTION_SKIP;
            continue;
        }
        e.m_nActionType = (unsigned char)MenuExtender::dummy_action;
        snprintf(e.m_szName, sizeof(e.m_szName), "ACHSL%d", i);
        e.m_nType  = MENU_ENTRY_BUTTON;
        e.m_nAlign = 1;
        e.m_wPosnX = static_cast<short>(kListL);
        e.m_wPosnY = static_cast<short>(kListTop + i * kRowH + 10.0f);
    }

    CMenuEntryData& back = s_achPage->m_aEntries[kPageSize];
    back.m_nActionType = MENU_ACTION_BACK;
    strncpy(back.m_szName, "FEDS_TB", sizeof(back.m_szName));
    back.m_nType  = MENU_ENTRY_BUTTON;
    back.m_nAlign = 3;
    back.m_wPosnX = 320;
    back.m_wPosnY = 380;
}

static void DrawRows() {
    int sel = plugin::MenuExtender::GetCurrentEntryIndex();

    CFont::SetBackground(false, false);
    CFont::SetProportional(true);
    CFont::SetOrientation(ALIGN_LEFT);
    CFont::SetWrapx(SX(kListR));

    CSprite2d sprites[kPageSize] = {};
    if (g_achTxdSlot != -1) {
        CTxdStore::PushCurrentTxd();
        CTxdStore::SetCurrentTxd(g_achTxdSlot);
        for (int i = 0; i < kPageSize && s_scroll + i < kAchCount; ++i)
            sprites[i].SetTexture(const_cast<char*>(kAch[s_scroll + i].icon));
        CTxdStore::PopCurrentTxd();
    }

    for (int i = 0; i < kPageSize; ++i) {
        int idx = s_scroll + i;
        if (idx >= kAchCount) break;
        bool unlocked = IsAchievementUnlocked(idx);
        float top = SY(kListTop + i * kRowH);

        float iconX = SX(kListL);
        float iconY = top + SY(5.0f);
        CRect iconRect(iconX, iconY, iconX + SY(kIconSz), iconY + SY(kIconSz));
        bool lit = unlocked || sel == i;
        if (sprites[i].m_pTexture)
            sprites[i].Draw(iconRect, lit ? CRGBA(255, 255, 255, 255) : CRGBA(70, 70, 70, 255));
        else
            CSprite2d::DrawRect(iconRect, lit ? CRGBA(172, 203, 241, 255) : CRGBA(74, 90, 107, 255));

        float textX = iconX + SY(kIconSz) + SX(10.0f);

        CFont::SetFontStyle(FONT_MENU);
        CFont::SetScale(SX(0.48f), SY(0.95f));
        float titleW = CFont::GetStringWidth(kAch[idx].label, true);
        float titleMaxW = SX(kListR) - textX;
        if (titleW > titleMaxW)
            CFont::SetScale(SX(0.48f) * titleMaxW / titleW, SY(0.95f));
        CFont::SetEdge(2);
        CFont::SetDropColor(CRGBA(0, 0, 0, 255));
        CFont::SetColor(sel == i   ? CRGBA(172, 203, 241, 255)
                      : unlocked   ? CRGBA(225, 225, 225, 255)
                                   : CRGBA(74, 90, 107, 255));
        CFont::PrintString(textX, top + SY(4.0f), kAch[idx].label);

        CFont::SetFontStyle(FONT_SUBTITLES);
        CFont::SetEdge(1);
        CFont::SetDropColor(CRGBA(0, 0, 0, 255));
        float descY = top + SY(23.0f);
        CFont::SetScale(SX(0.38f), SY(0.82f));
        if (CFont::GetNumberLines(textX, descY, kAch[idx].description) > 2)
            CFont::SetScale(SX(0.32f), SY(0.7f));
        CFont::SetColor(unlocked ? CRGBA(200, 200, 200, 255) : CRGBA(120, 132, 145, 255));
        CFont::PrintString(textX, descY, kAch[idx].description);
    }
    for (auto& sprite : sprites) sprite.Delete();

    if (kAchCount > kPageSize) {
        float trackTop = SY(kListTop);
        float trackH   = SY(kPageSize * kRowH);
        float thumbH   = trackH * kPageSize / kAchCount;
        float thumbY   = trackTop + (trackH - thumbH) * s_scroll / (kAchCount - kPageSize);
        CSprite2d::DrawRect(CRect(SX(566.0f), trackTop, SX(569.0f), trackTop + trackH), CRGBA(74, 90, 107, 255));
        CSprite2d::DrawRect(CRect(SX(566.0f), thumbY, SX(569.0f), thumbY + thumbH), CRGBA(172, 203, 241, 255));
    }

    int unlockedCount = 0;
    for (int i = 0; i < kAchCount; ++i)
        if (IsAchievementUnlocked(i)) ++unlockedCount;
    static char count[24];
    snprintf(count, sizeof(count), "%d / %d", unlockedCount, kAchCount);
    CFont::SetFontStyle(FONT_PRICEDOWN);
    CFont::SetScale(SX(0.6f), SY(0.8f));
    CFont::SetEdge(1);
    CFont::SetDropColor(CRGBA(0, 0, 0, 255));
    CFont::SetColor(CRGBA(225, 225, 225, 255));
    CFont::SetOrientation(ALIGN_RIGHT);
    CFont::SetRightJustifyWrap(0.0f);
    CFont::PrintString(SX(kListR + 13.0f), SY(40.0f), count);
}

struct AchievementsMenuPlugin {
    AchievementsMenuPlugin() {
        Events::initGameEvent += [] {
            InstallCTextHook();
            s_ext.Initialise();

            CMenuItem* statsPage = s_ext.GetPage(0); // SCREEN_STATS
            s_achPage = s_ext.RegisterMenuPage();

            if (statsPage && s_achPage) {
                memset(s_achPage->m_szTitleName, 0, sizeof(s_achPage->m_szTitleName));
                strcpy(s_achPage->m_szTitleName, kTitleKey);
                s_achPage->m_nPrevMenu = (char)s_ext.GetPageIndex(statsPage);

                CMenuEntryData* vanillaAch = plugin::MenuExtender::GetEntry(statsPage, "FES_ACH");
                if (vanillaAch) {
                    s_ext.SetTargetMenu(vanillaAch, s_achPage, "FES_ACH");
                    s_achPage->m_nStartingEntry = static_cast<char>(vanillaAch - &statsPage->m_aEntries[0]);
                }

                RebuildPage();
            }

            s_ext.RegisterUserInputListener([](plugin::MenuExtender::UserInputInfo& info) -> bool {
                if (info.page != s_achPage) return true;

                int cur = plugin::MenuExtender::GetCurrentEntryIndex();
                int vis = (kAchCount - s_scroll < kPageSize) ? (kAchCount - s_scroll) : kPageSize;

                if (info.wheel != 0) {
                    int maxScroll = (kAchCount > kPageSize) ? kAchCount - kPageSize : 0;
                    int next = s_scroll + (info.wheel > 0 ? -1 : 1);
                    if (next < 0) next = 0;
                    if (next > maxScroll) next = maxScroll;
                    if (next != s_scroll) { s_scroll = next; RebuildPage(); }
                    return false;
                }

                if (info.down && cur < kPageSize && cur >= vis - 1 && s_scroll + vis < kAchCount) {
                    ++s_scroll;
                    RebuildPage();
                    return false;
                }
                if (info.up && cur < kPageSize && cur <= 0 && s_scroll > 0) {
                    --s_scroll;
                    RebuildPage();
                    return false;
                }
                return true;
            });

            s_ext.RegisterDrawListener([](plugin::MenuExtender::DrawInfo& info) -> bool {
                if (info.page == s_achPage) DrawRows();
                return true;
            });
        };
    }
} gAchievementsMenuPlugin;
