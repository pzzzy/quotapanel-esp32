# Changelog

## 0.1.0-alpha.10

- Keep the allowance, runway, burn rate and reset timer on the same labeled Codex window. Open details on that window and distinguish Code Review. Accept numeric or decimal-string balances and show unknown values as `--`.
- Show `1/2` when only one account is fresh and display the specific Wi-Fi sign-in command when needed. Retire old banners permanently across long uptimes.
- Check quota payloads before updating readings or alert baselines. Honor per-account retry delays without pausing a healthy peer.
- Continue polling with RAM-only history after a journal failure. Retry failed checkpoints and report storage health.
- Defer battery warnings at zero volume and reflect silence on the speaker icon.
- Add `wifi_update.py health`, recover interrupted sign-in result checks without reusing codes and check for required sign-in before uploading.
- Refresh the Mozilla trust bundle, ArduinoJson and Python tools. Existing speech, account storage and partition layout are unchanged.

## 0.1.0-alpha.9

- Announce each account that needs sign-in once, with its own chime and a latch that survives reboot. A successful data poll rearms that account.
- Store every voice clip losslessly, including the battery warning. Decode the full spoken message before playback to avoid processing gaps between clips.
- Open Sound from the touchscreen speaker control. Tap or drag the alert volume slider from 0 to 100%. Save the final setting on release and restore it at boot.
- Limit drag previews to the volume area and apply audio gain when the touch is released.
- Add authenticated Wi-Fi reboot and boot diagnostics. Keep immediate redraws and update service retries working across long uptimes.
- Losslessly compress the 5% and 10% speech clips to recover USB recovery image space.

## 0.1.0-alpha.8

- Recover existing accounts over pinned HTTPS using the same device profile as Wi-Fi updates and the default browser. Confirm a fresh quota poll after sign-in.
- Include per-account connection diagnostics in authenticated Wi-Fi status. Retry one interrupted quota read per account cycle while Wi-Fi is still connected.
- Boot at 100% volume when no volume has been saved. Show the active volume in authenticated Wi-Fi status.

## 0.1.0-alpha.7

- Add guided USB `reauth` for affected accounts, bind browser recovery to the existing slot identity, resume polling after sign-in, and verify usage and reset-credit reads.
- Rotate access tokens closer to expiry. Preserve a safe refresh failure reason across reboots and keep using a valid access token after a refresh connection failure before transmission. Preserve the fail-closed marker for uncertain rotations.
- Keep polling a healthy account when its peer needs sign-in. Distinguish usage access denial from a refresh failure, and retain the latest completed diagnostics during polling and browser commands.
- Wait for account operations before a USB software restart and check response body completion before accepting account data or rotated credentials.

## 0.1.0-alpha.6

- Fix false battery percentages from the charger-driven empty BAT socket. Default to unconfirmed power and require an explicit battery-only run for percentage, runtime and warnings; revoke confirmation on suspicious readings or a connected USB host.
- Add low-battery speech at sustained estimated 15% and 5% levels, persistent warning latches, hysteresis and a voice preview button. Respect sound settings and keep account alerts independent.
- Estimate runtime to a 5% reserve from sustained discharge history with minimum duration/drop requirements, recent-trend validation and a broad low-confidence range. Never mix unconfirmed/charging intervals into a discharge run.
- Add a compact mu-law battery voice while preserving existing account PCM clips. Extend native tests for ambiguous power, supply changes, runtime validity, warning persistence/hysteresis and voice encoding.

## 0.1.0-alpha.5

- Add a tappable battery badge with a voltage-derived percentage estimate, measured terminal voltage, low-level colors and a ten-minute voltage sparkline.
- Sample the GPIO 9 battery divider with calibrated ADC conversion, trimmed multisampling and smoothing. Reject invalid/unstable readings and restart trend learning after gaps or abrupt changes.
- Show voltage slope in mV/min after three minutes of observations. Explicitly report charging state, current and USB input voltage as not sensed; voltage movement is not proof of charging or current flow.
- Include battery diagnostics in the existing authenticated Wi-Fi status response. Keep account voice alerts active on the battery detail screen.

## 0.1.0-alpha.4

- Add signed Wi-Fi updates using certificate-pinned HTTPS, device-specific authorization, ECDSA P-256 image signatures and monotonically increasing release sequences.
- Stage in inactive OTA slots; verify signed metadata, streamed hash and ESP image integrity before activation. Require successful application health checks before confirming the new boot; retain bootloader rollback and a loop watchdog.
- Pause account operations under a mutex before update-triggered reboot so token rotation can finish. Preserve account/history addresses and fail closed on account-storage initialization errors.
- Add USB pairing, Wi-Fi status/upload and maintainer signing tools. USB migration initializes OTA metadata without erasing credentials or history.

## 0.1.0-alpha.3

- Rotate the default display 180° with matching touch coordinates. Boot unmuted at the saved volume; mute lasts until reboot.
- Include recent quiet/low-consumption horizons in the runway rate so slowdowns are reflected earlier.
- Reuse recent saved trends after an offline gap, clearly labeled as past pace with low confidence and wider age-dependent bounds. Require fresh allowance data; discard pre-correction slopes and expire fallback trends after six hours.
- Preserve the existing history format; checkpoint significant usage changes sooner. Exercise the production journal against reboot, all partial-write lengths, corruption, sector wrap, sequence wrap and storage failures. Surface history-save failures without discarding live readings.

## 0.1.0-alpha.2

- Fix usage retrieval after a server certificate rotates from Let's Encrypt to another Mozilla-trusted authority. Embed a pinned, reproducible full CA bundle with provenance and regeneration checks.
- Enforce certificate validity dates before HTTP transmission, compensating for the pinned SDK being built without certificate-date verification. Keep standard chain and hostname verification and reject expired, wrong-host and untrusted certificates.
- Synchronize the clock after every boot, resume promptly after Wi-Fi reconnection, and use bounded retry delays with per-account errors and a retry countdown.
- Preserve retryability when token refresh fails before any HTTP request is sent; retain conservative reauthorization for ambiguous requests.
- Add USB connection diagnostics and positive/negative certificate tests. Remove obsolete Mac-bridge recovery text.

## 0.1.0-alpha.1

First public experimental release of QuotaPanel ESP32.

- Standalone direct usage and reset-credit polling for two accounts, with browser PKCE setup and on-device refresh.
- Touch dashboard with remaining allowance, credits, banked reset count/earliest expiry, reset timers and conditional runway forecasts.
- Persistent alerts for 10%, 5%, exhaustion, reset, inferred bank use and bank gain; redistributable offline speech and chimes.
- Portable USB tools, verified backup/flash/restore flow, pinned builds, tests, dependency notices and explicit hardware documentation.

Known limits: one tested board variant, two accounts required, internal endpoint dependency, unencrypted credential storage, no OTA in alpha.1, no long-duration reliability claim. See docs/RELEASE_READINESS.md.
