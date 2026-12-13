# XBBM: Xbox Big Bean Module

XBBM is the reusable Cool Bean Apps Xbox module for GitHub updates and private bug reports. Transfer360 0.2.3-dev.1 is its first extracted implementation. It follows Jellyfin360 main commit `11a68ec5ea128f58c938d855009680c88766c4a2`: the application-updates panel in `skins/PM3.HD/Home.xml` and the QR/status/two-by-two controls in `skins/PM3.HD/JellyfinBugReport.xml`. Jellyfin360 itself has not been changed by this package.

## Shared presentation and input

`native/xbbm.h` and `native/xbbm.cpp` expose the application configuration, module state, display data, controller navigation and draw function. Transfer360 supplies a small `Painter` interface. The shared module generates its QR locally with the Nayuki encoder in `native/qrcodegen.cpp` and `.h`; its original MIT license is preserved in both files.

Set `Config` to an application name, version, GitHub repository and report website. Transfer360 uses `Transfer360`, its compiled version, `CoolBeanApps/Transfer360` and `https://coolbeanapps.lol`. A future app can reuse the presentation with another configuration and renderer/transport adapter. This is native C++ suitable for the classic Xbox compiler. It is not a binary plugin or a new dependency for existing Jellyfin installations.

The update panel has channel, check, install, automatic checks, previous versions, cancel and back controls in vertical display order. Developer and Official catalogs stay separate. Previous-version selection and channel switches still require confirmation before installing. Only compatible packages that contain the separate installer are selectable. Automatic checks run at startup and after pairing; they do not silently install.

The report panel keeps the Jellyfin geometry, 310-pixel QR, report ID, independent phone/TXT receipts, either-order explanation and explicit upload action. It starts with focus on Close. The buttons form a two-by-two spatial grid. App summary defaults on and safe events default off. Diagnostic selection is frozen when upload starts, so a retry cannot change an already accepted report.

## Transfer360 adapters

`native/xbbm_runtime.h` connects module actions to the paired local companion. `native/input_control.h` translates XInput A/B/X into shared module actions. Controller actions are exercised by the native integration tests. `bridge/xbbm.py` handles release catalogs and the existing Cool Bean Apps TXT receiver. The server holds no GitHub token or report-inbox credential.

All local endpoints below require `X-Transfer360-Key`. Requests use the existing local companion HTTP transport. Only the companion connects to GitHub/reporting over HTTPS, and it does not forward the pairing key.

| Endpoint | Payload or result |
|---|---|
| `GET /api/xbbm/releases?version=...&channel=developer` | `XBBM1` TSV header, ASCII release notes, up to 12 compatible previous versions |
| `POST /api/update/prepare` | JSON `installed`, `target`, `channel`, `previous`; fixed six-file SHA-256 manifest |
| `GET /api/update/file?version=...&path=...` | Only a previously verified, allowlisted application file |
| `POST /api/xbbm/report/upload` | JSON version, private ID/date, explicit summary choice, fixed event names and anonymous counters |
| `GET /api/xbbm/report/status?id=...` | Private ID, `ok`/`expired`, separate phone and TXT receipt flags |

The console makes a random 128-bit private report ID and UTC date locally. Its phone URL is `/bug-report/?application=Transfer360&version=...&date=...&id=...`. No diagnostic upload occurs merely by opening or scanning the QR. The explicit upload calls `https://coolbeanapps.lol/api/bug-reports/{id}/upload.txt` with plain UTF-8 TXT and the same application/version/date headers as Jellyfin360. Status checks use that existing report API. No live report is sent by tests or previews.

Summary values are bounded numeric counters. Selected safe events are drawn only from `app_started`, `companion_found`, `paired`, `transfer_queued`, `transfer_complete`, `transfer_failed`, `update_checked`, `update_staged`. Filenames, paths, addresses, credentials, raw runtime logs, screenshots and configuration files are never included. When summary and events are both off, the explicit TXT upload contains only report/application/version/date metadata and the privacy note.

Update cancellation is available during network preparation and staging. Installed files are not replaced until all six staged files have been verified and the separate installer launches. The installer owns backup, replacement, journal recovery and rollback. Once installation begins, keep power on. Settings and queue entries are outside the allowlist.

Legacy companion support endpoints remain for compatibility. The Transfer360 UI uses XBBM. Install the updated ZimaOS YAML once; Xbox self-updates do not update the server container.
