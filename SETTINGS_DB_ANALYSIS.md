# `settingsDB.db` — full analysis (MB230 / Horizon / Medion)

Analyzed **2026-11-16** from:

- `/tmp/settingsDB.db` — 598,016 B, live copy of `/conf/sqlite_db/settingsDB.db`
- `/tmp/settingsDBBackup.db` — 598,016 B, the TV's `settingsDBBackup.db` (dated 2026-11-11)
- `strings /conf/.../aurora.elf` for cross-referencing key names
- Reference project: [Hosbulduk-Profil-Analiz](https://github.com/Hosbulduk/Hosbulduk-Profil-Analiz) (cloned, and release `v2.0.0` Linux `app` downloaded/inspected)

Secrets found in the DB (OpenWeatherMap APPID, Alexa/Google auth blobs, Wi-Fi
credentials) are **redacted** here.

## 1. Structural facts

- `PRAGMA integrity_check` → **ok**; page size 4096, 146 pages.
- **45 tables**, 1 row in most "Settings"-style tables, large channel tables
  (`SatTxTable` 1364, `DVBSerTable`/`EASISerTable` 243, `GraceNoteServiceTable` 227).
- Empty tables of note: `SatOADTxTable` (satellite OAD descriptors),
  `AmazonDRSTable`, `LNBTable`, `RecentSearchItems`, `ReminderTable`.
- `CREATE TABLE` statements embed the full column dictionaries as readable
  names (e.g. `m_auto_upgrade_on integer`) — no external dictionary is required
  to interpret the schema.

## 2. Update / OTA-related settings (the important part)

| Setting | Value | Meaning |
|---|---|---|
| `m_auto_upgrade_on` | **0** | Periodic automatic software-update search **disabled** (also 0 in the Nov 11 backup) |
| `m_USB_update_count` | 2 (was 1 in backup) | USB updates performed — tracks our own USB/jailbreak activity |
| `m_http_update_count` | 2 (unchanged) | HTTP OTA downloads performed — **no new one since Nov 11** |
| `m_side_load_update_count` | 255 | Side-load count (saturated sentinel) |
| `m_sw_downloaded` / `m_sw_download_cancelled` / `m_sw_installation_cancelled` | 0 | No software download/install in progress |
| `m_standby_search_available` / `m_standby_search_occured` | 0 | No standby update search |
| `m_standby_search_time_diff_in_mi` | 480 | Standby-search interval: 8 hours |
| `First/Second/ThirdSoftwareUpdateTime.value` | 0 / 0 / 0 | Manual/auto search timers not armed |
| `Old_Sw_Version_Name` | `V.0.51.19.0` | Current firmware string (matches `/vendor/version.txt` tag `Kylo_17MB230_V0_51_19_0`) |
| `LoggingConfig.m_polling_interval_hrs` | 24 | Diagnostic log polling interval |
| `LoggingConfig.m_update_date_time` | 1794841380 (was 1794483224) | Log-config refresh timestamp only — **not** a firmware timestamp |
| `TVLifeTime` | 12000 (was 10620) | TV lifetime counter (increments with uptime) |

**Conclusion:** the many `UPGRADE` entries in `/conf/wakeup_reasons.txt` correlate
with `m_USB_update_count` increasing (our USB work), **not** with a vendor HTTP
push. `m_auto_upgrade_on` was already off, so the previously documented manual
"set auto_update = 0" step is unnecessary.

## 3. Endpoints stored in `PortalUrlItem` (14 rows)

| ID | Name | Value |
|---|---|---|
| 1 | `GRACENOTE_URL` | `https://epgsrv.vstlsrv.com/eyeq/v1/` |
| 2 | `FOXXUM_APP_EXTRACTION_API_URL` | `https://7345023508.fxm9485766783.com/api/v1/vestel/api/recommend/app/?` |
| 3 | `FOXXUM_SEARCH_API_URL` | `https://7345023508.fxm9485766783.com/api/v1/vestel/api/search/?` |
| 4 | `SPEEDTEST_URL` | `http://s3-eu-west-1.amazonaws.com/vstlupdate/Essentials/speedtest.txt` |
| 5 | `CONNECTIONCHECK_URL` | `http://s3-eu-west-1.amazonaws.com/vstlupdate/Essentials/2kb.txt` |
| 6 | `FOXXUM_VIDEO_SEARCH_API_URL` | `https://7345023508.fxm9485766783.com/api/v1/vestel/api/search/video?` |
| 7 | `REMOTE_DIAGNOSTIC_URL` | `https://remotediag.vestek.com.tr/Diagnosticadmin/rdiagws.ashx?uuid=` |
| 8 | `RAKUTEN_URL` | `https://prod-vestel-ui40-app.rakuten.tv/?…` |
| 9 | `OPENWEATHERMAP_API_URL` | `http://api.openweathermap.org/data/2.5/weather?APPID=<redacted>` |
| 10 | `OPENWEATHERMAP_LOGO_URL` | `http://openweathermap.org/img/wn/` |
| 11 | `ADDITIONAL_LOGGING_API_URL` | `https://plog.vstlsrv.com` |
| 12 | `LOCATION_FALLBACK_API_URL` | `http://ip-api.com/json/?` |
| 13 | **`SWUPDATE_URL`** | **`https://d20j11dfuewm3u.cloudfront.net`** |
| 15 | **`SWUPDATE_TEST_URL`** | **`https://d1jf4g5z1kouka.cloudfront.net`** |

The two **CloudFront** hosts are the actual software-update CDN — this was the
missing piece. The earlier OTA plan only covered the AWS IoT endpoint, S3, and
the FXM hosts from `aurora.elf` strings; these CloudFront domains were not
blocked. **Action:** added to `ota-killer` host list and re-deployed.

Also note the FXM domain here is `fxm9485766783.com`, different from the
`fxm6413857471.com` hosts found in aurora — both are now blocked.

## 4. Backup diff (Nov 11 → Nov 16)

Changed `Settings` values (nothing update-related except the USB counter):

| Key | Backup | Current |
|---|---|---|
| `m_USB_update_count` | 1 | **2** |
| `m_current_datetime` / `m_grace_note_sync_time` | older | current |
| `m_current_service` / `m_previous_service` | 52 / 14 | 12 / 12 |
| `m_wifi_enabled` / `m_wifi_profile_num` | 1 / 1 | 0 / 2 |
| `m_selected_network_device` | 1 | 0 |
| `m_volume` | 7 | 9 |
| `m_auto_tv_off_mode` | 1 | 0 |

`PortalUrlItem` is **identical** in both backups; the three update-time tables
are all zero in both; `Old_Sw_Version_Name` is unchanged. No evidence of an
OTA having been applied in this window.

## 5. Reference project assessment

[Hosbulduk-Profil-Analiz](https://github.com/Hosbulduk/Hosbulduk-Profil-Analiz)
is a GTK/WebKit desktop wrapper (release `v2.0.0`: `app` 17 MB x86-64,
`app.exe` 16 MB) for editing **EFSL `hwprofile`/`swprofile`** binaries with a
3700+ entry hash dictionary. Its README advertises MB230 support, HEX editing,
dictionary resolution and UART-log parsing.

- It operates on **USB-exported profiles**, not on this SQLite settings DB.
- The source tree in the repo is only a landing page; the dictionary lives in
  the packaged release. `strings` on the Linux binary shows mostly embedded
  HTML/JS (a `sw_profile_modified_` marker, dictionary-related UI text), with
  no SQLite column dictionary.
- Verdict: useful as a **future reference for EFSL profile fields**, but it did
  not contribute additional decoding for `settingsDB.db` — the DB schema is
  already self-describing via its `CREATE TABLE` statements.

## 6. Actions taken

1. `ota-killer` host list extended with both CloudFront SWUPDATE domains and
   `7345023508.fxm9485766783.com` (11 blocked hosts total), re-committed and
   re-installed on the TV.
2. `ota-killer/README.md` updated: CloudFront URLs documented; the manual
   `m_auto_upgrade_on` step removed because it is already 0.
3. Remaining residual vector: **DVB broadcast SSU** (no network path to block).
   It is gated by `m_auto_upgrade_on = 0` and the deny-version file; consider
   also keeping `SatOADTxTable` empty (it already is) if SSU prompts ever appear.
