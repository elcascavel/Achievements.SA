#include <plugin.h>
#include <CFont.h>
#include <CRGBA.h>
#include <CSprite2d.h>
#include <CTxdStore.h>
#include <CAudioEngine.h>
#include <CTheScripts.h>
#include <CHudColours.h>
#include <CMenuManager.h>
#include <CGenericGameStorage.h>
#include <CStats.h>
#include <CHud.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <queue>
#include <algorithm>

#include "Achievement.h"

using namespace plugin;

#define TOAST_HUD(x) ((x) * (SCREEN_HEIGHT / 448.0f))

static constexpr ULONGLONG kDurationMs   = 8000;
static constexpr ULONGLONG kSlideInMs    = 400;
static constexpr ULONGLONG kFadeStartMs  = 7000;
static constexpr float kTop      = 26.0f;
static constexpr float kPad      = 8.0f;
static constexpr float kIconSize = 32.0f;
static constexpr float kIconGap  = 8.0f;
static constexpr float kMinTextW = 120.0f;
static constexpr float kMaxTextW = 220.0f;

int g_achTxdSlot = -1;
static CSprite2d s_iconSprite;

static constexpr int kSaveWords       = (kAchCount + 31) / 32;
static constexpr int kLegacyGlobalBase = 7800;
static constexpr uintptr_t kCallGenericSave = 0x619081;
static constexpr uintptr_t kCallGenericLoad = 0x53C70B;

struct AchSaveData {
    char     magic[4];
    uint32_t setId;
    uint32_t count;
    uint32_t bits[kSaveWords];
    int32_t  counters[kAchCounters];
};

extern "C" IMAGE_DOS_HEADER __ImageBase;

static AchSaveData s_save;
static bool        s_justLoaded = false;

static void ClearSaveData() {
    memset(&s_save, 0, sizeof(s_save));
    memcpy(s_save.magic, "ACH1", 4);
    s_save.setId = kAchSetId;
    s_save.count = kAchCount;
}

static bool GetSaved(int i) { return (s_save.bits[i / 32] >> (i % 32)) & 1u; }
static void SetSaved(int i) { s_save.bits[i / 32] |= 1u << (i % 32); }
int& AchCounter(int slot) { return s_save.counters[slot]; }

static std::string SidecarPath(const char* savePath) { return std::string(savePath) + ".ach"; }

static void WriteSidecar(const char* savePath) {
    if (!savePath || !*savePath) return;
    if (FILE* f = fopen(SidecarPath(savePath).c_str(), "wb")) {
        fwrite(&s_save, sizeof(s_save), 1, f);
        fclose(f);
    }
}

static void ReadSidecar(const char* savePath) {
    ClearSaveData();
    AchSaveData in{};
    FILE* f = savePath && *savePath ? fopen(SidecarPath(savePath).c_str(), "rb") : nullptr;
    if (f) {
        bool ok = fread(&in, sizeof(in), 1, f) == 1 && memcmp(in.magic, "ACH1", 4) == 0 &&
                  in.setId == kAchSetId && in.count == kAchCount;
        fclose(f);
        if (ok) s_save = in;
        return;
    }
    uint32_t legacy = *reinterpret_cast<uint32_t*>(CTheScripts::ScriptSpace + kLegacyGlobalBase * 4);
    if constexpr (kAchCount < 32) legacy &= (1u << (kAchCount % 32)) - 1u;
    s_save.bits[0] = legacy;
}

static bool (__cdecl* s_origGenericSave)(int) = nullptr;
static bool (__cdecl* s_origGenericLoad)(bool*) = nullptr;

static bool __cdecl HookedGenericSave(int slot) {
    bool ok = s_origGenericSave(slot);
    if (ok) WriteSidecar(CGenericGameStorage::ms_SaveFileNameJustSaved);
    return ok;
}

static bool __cdecl HookedGenericLoad(bool* wrongVersion) {
    bool ok = s_origGenericLoad(wrongVersion);
    if (ok) {
        ReadSidecar(CGenericGameStorage::ms_LoadFileName);
        s_justLoaded = true;
    }
    return ok;
}

static struct { bool active = false; ULONGLONG startTick = 0; std::string label, desc; } s_toast;
static std::queue<int> s_queue;

static void OnDraw() {
    static ULONGLONG s_lastDrawTick = 0;
    const ULONGLONG now = GetTickCount64();
    const ULONGLONG sinceLast = s_lastDrawTick ? now - s_lastDrawTick : 0;
    s_lastDrawTick = now;

    if (FrontEndMenuManager.m_bMenuActive) {
        if (s_toast.active) s_toast.startTick += sinceLast;
        return;
    }

    if (!s_toast.active && !s_queue.empty()) {
        int i = s_queue.front(); s_queue.pop();
        s_toast.active    = true;
        s_toast.startTick = GetTickCount64();
        s_toast.label     = kAch[i].label;
        s_toast.desc      = kAch[i].description ? kAch[i].description : "";

        if (g_achTxdSlot != -1) {
            s_iconSprite.Delete();
            CTxdStore::PushCurrentTxd();
            CTxdStore::SetCurrentTxd(g_achTxdSlot);
            s_iconSprite.SetTexture(const_cast<char*>(kAch[i].icon));
            CTxdStore::PopCurrentTxd();
        }

        AudioEngine.ReportFrontendAudioEvent(AE_FRONTEND_DISPLAY_INFO, 1.0f, 1.0f);
    }
    if (!s_toast.active) return;

    const ULONGLONG elapsed = GetTickCount64() - s_toast.startTick;
    if (elapsed >= kDurationMs) {
        s_toast.active = false;
        s_iconSprite.Delete();
        return;
    }

    float slideT = elapsed < kSlideInMs
        ? static_cast<float>(elapsed) / static_cast<float>(kSlideInMs)
        : 1.0f;
    slideT = 1.0f - (1.0f - slideT) * (1.0f - slideT);

    const float t = elapsed < kSlideInMs  ? slideT
                  : elapsed < kFadeStartMs ? 1.0f
                  : 1.0f - static_cast<float>(elapsed - kFadeStartMs) / static_cast<float>(kDurationMs - kFadeStartMs);
    const uint8_t alpha = static_cast<uint8_t>(255 * t);

    static const char kHeader[] = "Achievement Unlocked";
    const bool hasDesc = !s_toast.desc.empty();

    auto headerFont = [] {
        CFont::SetFontStyle(FONT_GOTHIC);
        CFont::SetScale(TOAST_HUD(0.62f), TOAST_HUD(0.95f));
        CFont::SetEdge(2);
    };
    auto titleFont = [] {
        CFont::SetFontStyle(FONT_MENU);
        CFont::SetScale(TOAST_HUD(0.4f), TOAST_HUD(0.8f));
        CFont::SetEdge(2);
    };
    auto descFont = [] {
        CFont::SetFontStyle(FONT_SUBTITLES);
        CFont::SetScale(TOAST_HUD(0.3f), TOAST_HUD(0.68f));
        CFont::SetEdge(1);
    };

    CFont::SetBackground(false, false);
    CFont::SetProportional(true);
    CFont::SetOrientation(ALIGN_LEFT);
    CFont::SetDropShadowPosition(0);
    CFont::SetWrapx(SCREEN_WIDTH);

    titleFont();
    float textW = CFont::GetStringWidth(s_toast.label.c_str(), true);
    if (hasDesc) {
        descFont();
        float w = CFont::GetStringWidth(s_toast.desc.c_str(), true);
        if (w > textW) textW = w;
    }
    headerFont();
    const float headerW = CFont::GetStringWidth(const_cast<char*>(kHeader), true);
    const float sx = SCREEN_WIDTH / 640.0f;
    const float spanR = SCREEN_WIDTH - 150.0f * sx;
    float spanL = SCREEN_WIDTH - spanR;
    if (CHud::m_pHelpMessage[0] != '\0') {
        const float helpR = (34.0f + CHud::m_fHelpMessageBoxWidth + 12.0f) * sx;
        if (helpR > spanL) spanL = helpR;
    }

    const float pad     = TOAST_HUD(kPad);
    const float iconSz  = TOAST_HUD(kIconSize);
    const float chromeW = pad + iconSz + TOAST_HUD(kIconGap) + pad;

    float maxTextW = TOAST_HUD(kMaxTextW);
    if (maxTextW > spanR - spanL - chromeW) maxTextW = spanR - spanL - chromeW;
    if (textW > maxTextW) textW = maxTextW;
    if (textW < TOAST_HUD(kMinTextW) && TOAST_HUD(kMinTextW) <= maxTextW) textW = TOAST_HUD(kMinTextW);

    float boxW = chromeW + textW;
    const float headerBoxW = headerW + TOAST_HUD(24.0f);
    if (boxW < headerBoxW && headerBoxW <= spanR - spanL) boxW = headerBoxW;

    static float s_centreX = -1.0f;
    const float targetX = (spanL + spanR) * 0.5f;
    if (s_centreX < 0.0f || elapsed < 50) s_centreX = targetX;
    else s_centreX += (targetX - s_centreX) * (std::min)(1.0f, static_cast<float>(sinceLast) / 120.0f);

    const float left  = s_centreX - boxW * 0.5f;
    const float right = left + boxW;
    const float textX = left + pad + iconSz + TOAST_HUD(kIconGap);
    const float wrapX = right - pad;

    titleFont();
    CFont::SetWrapx(wrapX);
    const float titleLineH = CFont::m_Scale->y * 18.0f;
    const int   titleLines = CFont::GetNumberLines(textX, 0.0f, s_toast.label.c_str());
    float descLineH = 0.0f;
    int   descLines = 0;
    if (hasDesc) {
        descFont();
        descLineH = CFont::m_Scale->y * 18.0f;
        descLines = CFont::GetNumberLines(textX, 0.0f, s_toast.desc.c_str());
    }
    const float textH  = titleLines * titleLineH + (hasDesc ? TOAST_HUD(3.0f) + descLines * descLineH : 0.0f);
    const float innerH = textH > iconSz ? textH : iconSz;
    const float boxH   = TOAST_HUD(6.0f) + pad + innerH + pad;

    const float hidden = boxH + TOAST_HUD(kTop) + TOAST_HUD(16.0f);
    const float top    = TOAST_HUD(kTop) - (1.0f - slideT) * hidden;
    const float innerY = top + TOAST_HUD(6.0f) + pad;

    CSprite2d::DrawRect(CRect(left, top, right, top + boxH), CRGBA(0, 0, 0, static_cast<uint8_t>(190 * t)));

    if (s_iconSprite.m_pTexture) {
        RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, reinterpret_cast<void*>(rwFILTERLINEAR));
        RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, reinterpret_cast<void*>(TRUE));
        const float iconY = innerY + (innerH - iconSz) * 0.5f;
        s_iconSprite.Draw(left + pad, iconY, iconSz, iconSz, CRGBA(255, 255, 255, alpha));
    }

    auto setDropColor = [&] {
        CFont::SetAlphaFade(255.0f);
        CFont::SetDropColor(CRGBA(0, 0, 0, alpha));
        CFont::SetAlphaFade(255.0f * t);
    };
    CFont::SetAlphaFade(255.0f * t);

    const float textY = innerY + (innerH - textH) * 0.5f;

    titleFont();
    CFont::SetWrapx(wrapX);
    CFont::SetColor(CRGBA(172, 203, 241, 255));
    setDropColor();
    CFont::PrintString(textX, textY, s_toast.label.c_str());

    if (hasDesc) {
        descFont();
        CFont::SetWrapx(wrapX);
        CFont::SetColor(CRGBA(225, 225, 225, 255));
        setDropColor();
        CFont::PrintString(textX, textY + titleLines * titleLineH + TOAST_HUD(3.0f), s_toast.desc.c_str());
    }

    headerFont();
    CFont::SetWrapx(SCREEN_WIDTH);
    CFont::SetColor(CRGBA(225, 225, 225, 255));
    setDropColor();
    CFont::PrintString(left + TOAST_HUD(12.0f), top - TOAST_HUD(12.0f), const_cast<char*>(kHeader));

    CFont::SetEdge(0);
    CFont::SetAlphaFade(255.0f);
}

struct AchievementsPlugin {
    bool   m_initialized  = false;
    ULONGLONG m_lastPollTick = 0;
    bool   m_unlocked[kAchCount] = {};

    AchievementsPlugin() {
        ClearSaveData();
        if (GetGameVersion() == GAME_10US_COMPACT || GetGameVersion() == GAME_10US_HOODLUM) {
            s_origGenericSave = reinterpret_cast<bool (__cdecl*)(int)>(
                injector::GetBranchDestination(kCallGenericSave).as_int());
            s_origGenericLoad = reinterpret_cast<bool (__cdecl*)(bool*)>(
                injector::GetBranchDestination(kCallGenericLoad).as_int());
            patch::RedirectCall(kCallGenericSave, HookedGenericSave);
            patch::RedirectCall(kCallGenericLoad, HookedGenericLoad);
        }

        Events::gameProcessEvent += [this] { OnProcess(); };
        Events::drawAfterFadeEvent += [] { OnDraw(); };
        Events::reInitGameEvent  += [this] { Reset(); };
        Events::restartGameEvent += [this] { Reset(); };

        static char s_txdPath[MAX_PATH];
        GetModuleFileNameA(reinterpret_cast<HMODULE>(&__ImageBase), s_txdPath, MAX_PATH);
        if (char* p = strrchr(s_txdPath, '\\')) strcpy_s(p + 1, MAX_PATH - (p + 1 - s_txdPath), "achievements.txd");

        Events::initRwEvent += [] {
            if (GetFileAttributesA(s_txdPath) == INVALID_FILE_ATTRIBUTES) return;
            g_achTxdSlot = CTxdStore::AddTxdSlot("achievements");
            CTxdStore::LoadTxd(g_achTxdSlot, s_txdPath);
            CTxdStore::AddRef(g_achTxdSlot);
        };
        Events::shutdownRwEvent += [] {
            s_iconSprite.Delete();
            if (g_achTxdSlot == -1) return;
            CTxdStore::RemoveRef(g_achTxdSlot);
            CTxdStore::RemoveTxdSlot(g_achTxdSlot);
            g_achTxdSlot = -1;
        };
    }

    void Reset() {
        if (!s_justLoaded) ClearSaveData();
        s_justLoaded  = false;
        m_initialized = false;
        memset(m_unlocked, 0, sizeof(m_unlocked));
        while (!s_queue.empty()) s_queue.pop();
        s_toast.active = false;
        ResetAchievementState();
    }

    static bool UnlocksBlocked() {
        if constexpr (kAchSetId == 0)
            return CStats::GetStatValue(STAT_TIMES_CHEATED) > 0.0f;
        return false;
    }

    void OnProcess() {
        if (!m_initialized) {
            const bool blocked = UnlocksBlocked();
            for (int i = 0; i < kAchCount; i++) {
                m_unlocked[i] = GetSaved(i);
                if (m_unlocked[i] || blocked) continue;
                try { if (kAch[i].check()) { m_unlocked[i] = true; SetSaved(i); } } catch (...) {}
            }
            m_initialized = true;
            m_lastPollTick = GetTickCount64();
        }

        if (GetTickCount64() - m_lastPollTick < 500) return;
        m_lastPollTick = GetTickCount64();

        if (UnlocksBlocked()) return;
        for (int i = 0; i < kAchCount; i++) {
            if (m_unlocked[i]) continue;
            try {
                if (kAch[i].check()) { m_unlocked[i] = true; SetSaved(i); s_queue.push(i); }
            } catch (...) {}
        }
    }
} gInstance;

bool IsAchievementUnlocked(int i) { return gInstance.m_unlocked[i] || GetSaved(i); }
