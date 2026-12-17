# XBBM: Xbox Big Bean Module

XBBM is the reusable Cool Bean Apps Xbox module for GitHub updates and private bug reports. Transfer360 0.2.3-dev.1 is its first extracted implementation. It follows Jellyfin360 main commit `11a68ec5ea128f58c938d855009680c88766c4a2`: the application-updates panel in `skins/PM3.HD/Home.xml` and the QR/status/two-by-two controls in `skins/PM3.HD/JellyfinBugReport.xml`. Jellyfin360 itself has not been changed by this package.

## Shared presentation and input

`native/xbbm.h` and `native/xbbm.cpp` expose the application configuration, module state, display data, controller navigation and draw function. Transfer360 supplies a small `Painter` interface. The shared module generates its QR locally with the Nayuki encoder in `native/qrcodegen.cpp` and `.h`; its original MIT license is preserved in both files.

Set `Config` to an application name, version, GitHub repository and report website. Transfer360 uses `Transfer360`, its compiled version, `CoolBeanApps/Transfer360` and `https://coolbeanapps.lol`. A future app can reuse the presentation with another configuration and renderer/transport adapter. This is native C++ suitable for the classic Xbox compiler. It is not a binary plugin or a new dependency for existing Jellyfin installations.

The update panel has channel, check, install, automatic checks, previous versions, cancel and back controls in vertical display order. Developer and Official catalogs stay separate. Previous-version selection and channel switches still require confirmation before installing. Only compatible packages that contain the separate installer are selectable. Automatic checks run at startup and after pairing; they do not silently install.

The report panel keeps the Jellyfin geometry, 310-pixel QR, report ID, independent phone/TXT receipts, either-order explanation and explicit upload action. It starts with focus on Close. The buttons form a two-by-two spatial grid. App summary defaults on and safe events default off. Diagnostic selection is frozen when upload starts, so a retry cannot change an already accepted report.

## Transfer360 adapters

`native/update_control.h` runs application updates on a dedicated worker. `native/github_https.cpp` connects directly to GitHub using TLS 1.2 with certificate and hostname verification. `native/github_release.cpp` reads compatible release assets and extracts the six application files from the verified ZIP. `native/input_control.h` sends controller actions to the worker independently of companion requests.

On startup, automatic checks can run with the Xbox unpaired. Manual checks and channel changes read the public release catalog from `api.github.com`. Download requests use the versioned asset in the Transfer360 repository and can follow GitHub's release asset hosts over HTTPS. The console checks the catalog's ZIP size and SHA-256 digest before staging and keeps the installer's existing per-file verification and rollback.

`native/xbbm_runtime.h` handles private reports through the paired companion. `bridge/xbbm.py` uses the existing Cool Bean Apps TXT receiver.

| Report endpoint | Payload or result |
|---|---|
| `POST /api/xbbm/report/upload` | JSON version, private ID/date, explicit summary choice, fixed event names and anonymous counters |
| `GET /api/xbbm/report/status?id=...` | Private ID, `ok`/`expired`, separate phone and TXT receipt flags |

The console makes a random 128-bit private report ID and UTC date locally. Its phone URL is `/bug-report/?application=Transfer360&version=...&date=...&id=...`. No diagnostic upload occurs merely by opening or scanning the QR. The explicit upload calls `https://coolbeanapps.lol/api/bug-reports/{id}/upload.txt` with plain UTF-8 TXT and the same application/version/date headers as Jellyfin360. Status checks use that existing report API. No live report is sent by tests or previews.

Summary values are bounded numeric counters. Selected safe events are drawn only from `app_started`, `companion_found`, `paired`, `transfer_queued`, `transfer_complete`, `transfer_failed`, `update_checked`, `update_staged`. Filenames, paths, addresses, credentials, raw runtime logs, screenshots and configuration files are never included. When summary and events are both off, the explicit TXT upload contains only report/application/version/date metadata and the privacy note.

Update cancellation is available during network preparation and staging. Installed files are not replaced until all six staged files have been verified and the separate installer launches. The installer owns backup, replacement, journal recovery and rollback. Once installation begins, keep power on. Settings and queue entries are outside the allowlist.

The companion retains its update endpoints for older Transfer360 builds. Transfer360 0.2.4-dev.1 calls GitHub directly for application updates.
