#include "netplay.h"
#include "kdc_config.h"
#include <stdlib.h>

#include "netplay_match.h"

#include <stdio.h>
#include <string.h>

#if defined(SNES_HAS_LOBBY_CLIENT)
#include "common_rtl.h"
#include "crc32.h"
#include "desktop/sdl_compat.h"
#include "game_rtl.h"
#include "casual_rules.h"
#include "mod_runtime.h"
#include "snes_netplay_rb.h"
#include "snes_state_digest.h"
#endif

#ifndef SNES_GAME_REVISION
#define SNES_GAME_REVISION "unknown"
#endif
#ifndef SNES_GAME_VERSION
#define SNES_GAME_VERSION "dev"
#endif

static bool gated, show_refusal;

bool KdcNetplayGated(void)
{
    return gated;
}

int KdcNetplayPrepare(bool from_launcher, char *reason, size_t reason_cap)
{
    show_refusal = from_launcher;
#if defined(SNES_HAS_LOBBY_CLIENT)
#if defined(KDC_EXPERIMENTAL_STATE)
    gated = true;
    return 1;
#else
    snprintf(reason, reason_cap, "Netplay requires the guarded save-state build.");
    return 0;
#endif
#else
    snprintf(reason, reason_cap, "This build does not include netplay support.");
    return 0;
#endif
}

#if defined(SNES_HAS_LOBBY_CLIENT)
static char modset[1024];

static uint32_t HashText(const char *text)
{
    return crc32_final(crc32_update(CRC32_INIT, (const uint8_t *)text, strlen(text)));
}

static int CheckModset(const char *want, char *reason, uint32_t cap)
{
    if (want && !strcmp(want, modset)) return 0;
    snprintf(reason, cap, "Both players need the same version of the game, rules and gameplay mods.");
    return 1;
}
#endif

int KdcNetplayReady(char *reason, size_t reason_cap)
{
#if defined(SNES_HAS_LOBBY_CLIENT)
    if (!gated) return 1;
#if defined(SNESRECOMP_ENABLE_MODS)
    char mods[768] = {0};
    int mod_len = snes_mod_runtime_effective_set_c(mods, sizeof(mods));
    if (mod_len < 0 || mod_len >= (int)sizeof(mods)) {
        snprintf(reason, reason_cap, "The enabled mod set is too large to verify for netplay.");
        return 0;
    }
#else
    const char *mods = "";
#endif
    int len = snprintf(modset, sizeof(modset),
                       "kdc-netplay-v2;version=%s;revision=%s;match-setup;no-practice;no-cpu;no-editor;%s;mods=%s",
                       SNES_GAME_VERSION, SNES_GAME_REVISION, KdcRulesNetplayIdentity(), mods);
    if (len < 0 || len >= (int)sizeof(modset)) {
        snprintf(reason, reason_cap, "The netplay compatibility identity is too large.");
        return 0;
    }
    snes_netplay_rb_set_identity(HashText(SNES_GAME_REVISION), HashText(modset));
    snes_netplay_rb_set_modset(modset, CheckModset, NULL);
    snes_state_digest_set_extra(KdcGameDigestExtra);
    /* A scripted match has nobody to ask. */
    KdcNetplayUseCharacterScreen(KdcSettingsCurrent()->characters &&
                                 (!getenv("KDC_NETPLAY_SCRIPT") || getenv("KDC_SCREEN_SCRIPT")));
    KdcNetplayMatchPrepare(SNES_GAME_VERSION, SNES_GAME_REVISION, mods);

    /* Netplay boots from identical zeroed SRAM. Synchronized save-state files
     * still need a namespace that cannot overwrite either player's offline saves. */
    RtlSetSaveRoot("saves");
    RtlEnsureSaveDir();
    RtlSetSaveRoot("saves/netplay");
    RtlEnsureSaveDir();
    RtlSetSaveRoot("saves/netplay/kirby");
    RtlSetQuickSaveRoot("saves/netplay/kirby");
    RtlEnsureSaveDir();
    return 1;
#else
    (void)reason;
    (void)reason_cap;
    return 0;
#endif
}

void KdcNetplayShutdown(void)
{
#if defined(SNES_HAS_LOBBY_CLIENT)
    if (gated) {
        snes_state_digest_set_extra(NULL);
        /* The launcher opens again as a new process, which knows nothing of this one. */
        if (show_refusal && *KdcNetplayMatchRefusal())
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "The match did not start",
                                     KdcNetplayMatchRefusal(), NULL);
        KdcNetplayMatchEnd();
        RtlSetQuickSaveRoot(NULL);
        RtlSetSaveRoot("saves");
    }
#endif
    gated = false;
}
