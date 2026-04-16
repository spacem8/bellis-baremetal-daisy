/*
 * BellisMenu — encoder tap / long-hold + fokus-menu (Serial).
 *   Fra PLAY: tap → fokus MOM/TDM/TES/FTG; double-tap → tempo / drumkit / seq kit / guitar level (Serial stubs).
 *   I fokus: ét tap på en vilkårlig encoder = global lag 1→2→3→1 for alle kolonner (MOM/TDM/TES/FTG ens).
 *   Lang hold → PLAY (alle ENC1–4 ens; suppression gælder ikke exit).
 *   Fod tip+ring: kort tap → PLAY (btnSeq), eller lang hold → PLAY hvis seq er tap-tempo (FS2_TAP_USE_SEQ).
 */
#include "BellisMenu.h"
#include "BellisInputs.h"
#include "BellisRhythmSection.h"
#include "BellisTapTempo.h"
#include "BellisVirtualSmartButton.h"

#define BELLIS_MENU_LOG(...) ((void)0)
static inline void bellisPrintFocusPageState() {}
static inline void bellisPrintActiveEncDiff(bool) {}

SystemMode bellis_current_mode = MODE_PLAY;
uint32_t bellis_suppress_focus_until_ms = 0;
int bellis_last_play_return_encoder = -1;
int bellis_last_ui_encoder = 0;

static VirtualSmartButton g_enc1_btn;
static VirtualSmartButton g_enc2_btn;
static VirtualSmartButton g_enc3_btn;
static VirtualSmartButton g_enc4_btn;
/** mar20b btnSeq: tip+ring — kort tap → PLAY, eller lang hold → PLAY hvis seq bruges til tap-tempo. */
static VirtualSmartButton g_fs_seq_btn;

static int* pagesForMode(SystemMode mode) {
  switch (mode) {
    case MODE_FOCUS_MOM:
      return mom_lane_page;
    case MODE_FOCUS_FTG:
      return ftg_lane_page;
    default:
      return nullptr;
  }
}

static void resetAllLanes(SystemMode mode) {
  int* p = pagesForMode(mode);
  if (!p) return;
  for (int i = 0; i < 4; i++) p[i] = 1;
}

static void printModeTitle(SystemMode mode) {
  switch (mode) {
    case MODE_FOCUS_MOM:
      BELLIS_MENU_LOG("MOM (Modulation)");
      break;
    case MODE_FOCUS_TDM:
      BELLIS_MENU_LOG("TDM (Drum Machine)");
      break;
    case MODE_FOCUS_TES:
      BELLIS_MENU_LOG("TES (Sequencer)");
      break;
    case MODE_FOCUS_FTG:
      BELLIS_MENU_LOG("FTG (Freeze Pad)");
      break;
    default:
      BELLIS_MENU_LOG("?");
      break;
  }
}

/** Ét udtryk pr. (mode, encoder 0..3, layer 1..3). */
static void printLayerAssignment(SystemMode mode, int enc, int layer) {
  switch (mode) {
    case MODE_FOCUS_MOM:
      if (layer == 1) {
        const char* a[] = {
            "Delay Dotted 8th (vol)",
            "Delay time",
            "Delay feedback",
            "Delay flutter"};
        BELLIS_MENU_LOG("%s", a[enc]);
      } else {
        const char* a[] = {
            "Reverb room/hall",
            "Reverb modulation",
            "Reverb shimmer",
            "Reverb particle"};
        BELLIS_MENU_LOG("%s", a[enc]);
      }
      break;
    case MODE_FOCUS_TDM:
      if (layer == 1) {
        const char* a[] = {"Kick density", "Snare density", "Hihat density", "Perc density"};
        BELLIS_MENU_LOG("%s", a[enc]);
      } else if (layer == 2) {
        const char* a[] = {"Kick sounds", "Snare sounds", "Hihat sounds", "Perc sounds"};
        BELLIS_MENU_LOG("%s", a[enc]);
      } else {
        const char* a[] = {"Kick rotation", "Snare rotation", "Hihat rotation", "Perc rotation"};
        BELLIS_MENU_LOG("%s", a[enc]);
      }
      break;
    case MODE_FOCUS_TES:
      if (layer == 1) {
        const char* a[] = {"Sub density", "Bass density", "Mid density", "High density"};
        BELLIS_MENU_LOG("%s", a[enc]);
      } else if (layer == 2) {
        const char* a[] = {"Sub pitch shift", "Bass pitch shift", "Mid pitch shift", "High pitch shift"};
        BELLIS_MENU_LOG("%s", a[enc]);
      } else {
        const char* a[] = {"Sub rotation", "Bass rotation", "Mid rotation", "High rotation"};
        BELLIS_MENU_LOG("%s", a[enc]);
      }
      break;
    case MODE_FOCUS_FTG:
      if (layer == 1) {
        const char* a[] = {
            "Freeze phasor",
            "Freeze Tremolo",
            "Guitar OD (TS)",
            "Guitar Fuzz"};
        BELLIS_MENU_LOG("%s", a[enc]);
      } else if (layer == 2) {
        const char* a[] = {
            "Freeze jitter",
            "Bitcrush",
            "Guitar delay line",
            "Guitar EQ"};
        BELLIS_MENU_LOG("%s", a[enc]);
      } else {
        const char* a[] = {"(TBD)", "(TBD)", "(TBD)", "(TBD)"};
        BELLIS_MENU_LOG("%s", a[enc]);
      }
      break;
    default:
      BELLIS_MENU_LOG("-");
      break;
  }
}

static void printLaneSnapshot(SystemMode mode) {
  int* p = pagesForMode(mode);
  if (!p) return;
  BELLIS_MENU_LOG("[lanes L1..L4] ");
  for (int i = 0; i < 4; i++) {
    BELLIS_MENU_LOG("%d", p[i]);
    if (i < 3) BELLIS_MENU_LOG(" ");
  }
}

static void printMenuSnapshot(bool /*full*/) {
  BELLIS_MENU_LOG("[menu] ");
  printModeTitle(bellis_current_mode);
  BELLIS_MENU_LOG(" | ");
  printLaneSnapshot(bellis_current_mode);
  BELLIS_MENU_LOG("\n");
}

void bellisReturnToPlayMode() {
  bellis_current_mode = MODE_PLAY;
  BELLIS_MENU_LOG("\n-> RETURN TO PLAY MODE\n");
}

void bellisEnterFocusMode(uint8_t target_raw) {
  SystemMode target = static_cast<SystemMode>(target_raw);
  bellis_current_mode = target;
  resetAllLanes(target);
  if (target == MODE_FOCUS_TDM) bellisTdmNavReset();
  if (target == MODE_FOCUS_TES) bellisTesNavReset();

  BELLIS_MENU_LOG("---------------------------------\n");
  BELLIS_MENU_LOG(">>> MENU: ");
  printModeTitle(bellis_current_mode);
  BELLIS_MENU_LOG(" | entry: all columns layer 1\n");
  BELLIS_MENU_LOG("---------------------------------\n");
  printMenuSnapshot(true);
  bellisPrintFocusPageState();
  bellisPrintActiveEncDiff(true);
}

bool bellisTapFocusSuppressed() {
  return HAL_GetTick() < bellis_suppress_focus_until_ms;
}

static void cycleFocusLane(SystemMode mode, int lane) {
  int* pages = pagesForMode(mode);
  if (!pages || lane < 0 || lane > 3) return;

  int max_layer = 3;
  if (mode == MODE_FOCUS_MOM) max_layer = 2;
  int L = pages[lane] + 1;
  if (L > max_layer) L = 1;
  const bool global_layer_mode =
      (mode == MODE_FOCUS_MOM) || (mode == MODE_FOCUS_TDM) || (mode == MODE_FOCUS_TES) ||
      (mode == MODE_FOCUS_FTG);
  if (global_layer_mode) {
    for (int i = 0; i < 4; i++) pages[i] = L;
  } else {
    pages[lane] = L;
  }

  BELLIS_MENU_LOG("---------------------------------\n");
  BELLIS_MENU_LOG(">>> ");
  printModeTitle(mode);
  if (global_layer_mode) {
    BELLIS_MENU_LOG(" | global layer %d", L);
  } else {
    BELLIS_MENU_LOG(" | ENC%d -> layer %d", lane + 1, L);
  }
  BELLIS_MENU_LOG(" (");
  printLayerAssignment(mode, lane, L);
  BELLIS_MENU_LOG(")\n");
  BELLIS_MENU_LOG("---------------------------------\n");
  printMenuSnapshot(true);
  bellisPrintFocusPageState();
  bellisPrintActiveEncDiff(true);
}

void bellisHandleEncoderTap(int encoder_idx, uint8_t target_mode_raw) {
  bellis_last_ui_encoder = encoder_idx;
  if (bellis_current_mode == MODE_PLAY) {
    if (bellisTapFocusSuppressed()) return;
    bellisEnterFocusMode((uint8_t)target_mode_raw);
    return;
  }

  if (bellis_current_mode == MODE_FOCUS_TDM) {
    bellisTdmNavOnTap(encoder_idx);
    return;
  }
  
  if (bellis_current_mode == MODE_FOCUS_TES) {
    bellisTesNavOnTap(encoder_idx);
    return;
  }

  cycleFocusLane(bellis_current_mode, encoder_idx);
}

static void enc1_tap() { bellisHandleEncoderTap(0, (uint8_t)MODE_FOCUS_MOM); }
static void enc2_tap() { bellisHandleEncoderTap(1, (uint8_t)MODE_FOCUS_TDM); }
static void enc3_tap() { bellisHandleEncoderTap(2, (uint8_t)MODE_FOCUS_TES); }
static void enc4_tap() { bellisHandleEncoderTap(3, (uint8_t)MODE_FOCUS_FTG); }

static void enc1_double_tap() {
  if (bellis_current_mode != MODE_PLAY) return;
  BELLIS_MENU_LOG("[PLAY double-tap ENC1] master tempo (stub)\n");
}

static void enc2_double_tap() {
  if (bellis_current_mode != MODE_PLAY) return;
  BELLIS_MENU_LOG("[PLAY double-tap ENC2] drumkit select (stub)\n");
}

static void enc3_double_tap() {
  if (bellis_current_mode != MODE_PLAY) return;
  BELLIS_MENU_LOG("[PLAY double-tap ENC3] seq kit select (stub)\n");
}

static void enc4_double_tap() {
  if (bellis_current_mode != MODE_PLAY) return;
  BELLIS_MENU_LOG("[PLAY double-tap ENC4] guitar level (stub)\n");
}

/** Lang hold → PLAY for alle ENC1–4 ens. (Suppression gælder kun tap fra PLAY i `bellisHandleEncoderTap`, ikke exit.) */
static void enc1_longhold_return_to_play() {
  bellis_last_ui_encoder = 0;
  bellis_last_play_return_encoder = 0;
  bellisReturnToPlayMode();
}
static void enc2_longhold_return_to_play() {
  bellis_last_ui_encoder = 1;
  bellis_last_play_return_encoder = 1;
  bellisReturnToPlayMode();
}
static void enc3_longhold_return_to_play() {
  bellis_last_ui_encoder = 2;
  bellis_last_play_return_encoder = 2;
  bellisReturnToPlayMode();
}
static void enc4_longhold_return_to_play() {
  bellis_last_ui_encoder = 3;
  bellis_last_play_return_encoder = 3;
  bellisReturnToPlayMode();
}

static void fs_seq_return_tap() {
  if (!bellisTapFocusSuppressed()) bellisReturnToPlayMode();
}

static void fs_seq_longhold_return() {
  if (!bellisTapFocusSuppressed()) bellisReturnToPlayMode();
}

void bellisMenuInit() {
  g_enc1_btn.onTap = enc1_tap;
  g_enc1_btn.onDoubleTap = enc1_double_tap;
  g_enc1_btn.onLongHold = enc1_longhold_return_to_play;
  g_enc2_btn.onTap = enc2_tap;
  g_enc2_btn.onDoubleTap = enc2_double_tap;
  g_enc2_btn.onLongHold = enc2_longhold_return_to_play;
  g_enc3_btn.onTap = enc3_tap;
  g_enc3_btn.onDoubleTap = enc3_double_tap;
  g_enc3_btn.onLongHold = enc3_longhold_return_to_play;
  g_enc4_btn.onTap = enc4_tap;
  g_enc4_btn.onDoubleTap = enc4_double_tap;
  g_enc4_btn.onLongHold = enc4_longhold_return_to_play;
#if BELLIS_FS2_TAP_USE_SEQ
  g_fs_seq_btn.onTap = nullptr;
  g_fs_seq_btn.onLongHold = fs_seq_longhold_return;
#else
  g_fs_seq_btn.onTap = fs_seq_return_tap;
  g_fs_seq_btn.onLongHold = nullptr;
#endif

  /* Cold boot / efter DFU: eksplicit PLAY og ingen “hængende” klik i VirtualSmartButton —
   * ellers kan ét falsk encoder-slip inden for 300 ms-vinduet hoppe til fokus og føles som “ikke PLAY”. */
  g_enc1_btn.hardReset();
  g_enc2_btn.hardReset();
  g_enc3_btn.hardReset();
  g_enc4_btn.hardReset();
  g_fs_seq_btn.hardReset();
  bellis_current_mode = MODE_PLAY;
  bellisTdmNavReset();
  bellisTesNavReset();
  uint32_t now = HAL_GetTick();
  uint32_t until = now + (uint32_t)BELLIS_MENU_BOOT_FOCUS_SUPPRESS_MS;
  if (until > bellis_suppress_focus_until_ms) bellis_suppress_focus_until_ms = until;
}

void bellisMenuPollEncoders() {
  g_enc1_btn.update(bellisEncSwDown(0));
  g_enc2_btn.update(bellisEncSwDown(1));
  g_enc3_btn.update(bellisEncSwDown(2));
  g_enc4_btn.update(bellisEncSwDown(3));
  g_fs_seq_btn.update(bellisFsComboSeq());
}
