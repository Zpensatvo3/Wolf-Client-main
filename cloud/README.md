# OneStep Sync

The Windows client automatically syncs the friends and configs sections of
%LOCALAPPDATA%\onestep\profile.json to onestep-sync. Other profile sections stay
on the machine. Private configs still contain the saved author name. The first
successful sync uploads existing profiles, not just new edits. The local file
remains the offline cache. Sync starts at launch and repeats after 30 seconds;
use Configs > Cloud > Sync now before closing if you need changes on another PC.

- Copy recovery code once and store it privately. This 64-character code gives
  full read/write access, is reusable, and is not a public sharing code. Clear
  the clipboard after saving it. Losing both this code and the DPAPI file means
  losing access. Recovery does not revoke other devices. No password reset.
- The application keeps the seed and sync baseline in sync.dpapi, protected by
  the current Windows user. It sends SHA256("OneStep:access:v1:" + seed) over
  HTTPS. The Worker uses a hash of that bearer capability as the D1 row key.
  Data is not end-to-end encrypted. Do not log credentials or commit profile data.
- Restore replaces local friends and saved profiles, not active game settings.
  Local rollback files profile.json.before-sync and sync.dpapi.before-restore
  are single-generation backups. Copy them elsewhere before another restore.
- A revision conflict pauses automatic overwrites. Choose which entire copy
  to keep in Cloud; there is no per-item merge. Use one instance per Windows profile.
- Select a saved profile, then Cloud > Make public by code. Anyone with the
  32-character code can read the saved name, description and module settings.
  Review settings for private strings. Revoke blocks future reads, not past copies.
  Editing or deleting the profile invalidates its link on successful sync.
  Imported profiles are saved locally and must be explicitly loaded.

## Verification

Run npm ci and npm test in cloud/ (Node 24.22+ on 24.x). Tests use SQLite in
memory. Use npx cf deploy --dry-run to check the Worker bundle and bindings.
Migration 0001 is for the isolated onestep-sync D1 database, not legacy public_configs.

Optional live integration test from repository root with LLVM MinGW:
g++ -std=c++20 tests/cloud_smoke.cpp src/configs/configs.cpp -lcrypt32 -lbcrypt -lwinhttp -o build/cloud-smoke.exe
Run build/cloud-smoke.exe --live NEW_TEMP_DIRECTORY. It refuses an existing directory,
writes only synthetic profiles, leaves an empty test account on success, and never
prints credentials. It does not exercise the in-game UI or JNI.
