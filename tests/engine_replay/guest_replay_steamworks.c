// tiramisu/tests/engine_replay/guest_replay_steamworks.c
// Synthetic engine replay harness: Steamworks API offline init/callbacks/shutdown.
//
// Sources:
// - Steamworks SDK steam_api.h / CSteamworks flat API startup
// - src/guest/guest_steam.c
#include "replay_common.h"

__attribute__((dllimport)) i32 GSTD SteamAPI_RestartAppIfNecessary(u32 appid);
__attribute__((dllimport)) i32 GSTD SteamAPI_Init(void);
__attribute__((dllimport)) i32 GSTD SteamAPI_InitFlat(char* out_err_msg);
__attribute__((dllimport)) i32 GSTD SteamAPI_IsSteamRunning(void);
__attribute__((dllimport)) u32 GSTD SteamAPI_GetHSteamUser(void);
__attribute__((dllimport)) u32 GSTD SteamAPI_GetHSteamPipe(void);
__attribute__((dllimport)) u64 GSTD SteamAPI_GetSteamID(void);
__attribute__((dllimport)) i32 GSTD SteamAPI_SetRichPresence(const char* key, const char* val);
__attribute__((dllimport)) void GSTD SteamAPI_RunCallbacks(void);
__attribute__((dllimport)) void GSTD SteamAPI_Shutdown(void);

u32 GSTD guest_main(u64 a, u64 b, u64 c) {
  (void)a; (void)b; (void)c;
  replay_begin("steamworks_offline");

  // 1. DRM restart gate (must return 0 so game continues offline)
  i32 restart = SteamAPI_RestartAppIfNecessary(480);
  if (restart == 0) replay_pass("restart_app_gate", "SteamAPI_RestartAppIfNecessary(480) -> 0");
  else replay_fail_code("restart_app_gate", "RestartAppIfNecessary returned non-zero", (u32)restart);

  // 2. SteamAPI_Init + IsSteamRunning
  i32 init_ok = SteamAPI_Init();
  i32 running = SteamAPI_IsSteamRunning();
  if (init_ok != 0 && running != 0) {
    replay_pass("steam_init_running", "SteamAPI_Init -> 1, IsSteamRunning -> 1");
  } else {
    replay_fail_code("steam_init_running", "SteamAPI_Init or IsSteamRunning failed",
                     ((u64)(u32)init_ok << 16) | (u32)running);
  }

  // 3. HSteamUser, HSteamPipe, SteamID
  u32 huser = SteamAPI_GetHSteamUser();
  u32 hpipe = SteamAPI_GetHSteamPipe();
  u64 sid = SteamAPI_GetSteamID();
  if (huser != 0 && hpipe != 0 && sid != 0) {
    replay_pass("steam_handles_id", "HSteamUser/HSteamPipe/SteamID non-zero");
  } else {
    replay_fail_code("steam_handles_id", "Zero handle or SteamID", sid);
  }

  // 4. RichPresence + RunCallbacks + SteamAPI_InitFlat (CSteamworks.dll path)
  i32 rp = SteamAPI_SetRichPresence("status", "engine_replay");
  SteamAPI_RunCallbacks();
  char err_buf[128];
  err_buf[0] = 0;
  i32 flat = SteamAPI_InitFlat(err_buf);
  if (rp != 0 && flat == 0) {
    replay_pass("steam_callbacks_flat", "SetRichPresence + RunCallbacks + SteamAPI_InitFlat");
  } else {
    replay_fail_code("steam_callbacks_flat", "RichPresence or InitFlat failed",
                     ((u64)(u32)rp << 16) | (u32)flat);
  }

  // 5. Shutdown -> IsSteamRunning == 0
  SteamAPI_Shutdown();
  i32 after = SteamAPI_IsSteamRunning();
  if (after == 0) replay_pass("steam_shutdown", "SteamAPI_Shutdown -> IsSteamRunning == 0");
  else replay_fail_code("steam_shutdown", "IsSteamRunning stayed non-zero after Shutdown", (u32)after);

  return replay_end();
}
