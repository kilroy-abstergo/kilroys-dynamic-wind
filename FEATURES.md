# Tuning the wind

Start with **Auto** and load outdoors. On a fresh installation it uses 15% Manual until the reader reports a supported weather type. To choose a fixed strength, select Manual and use F7 or F8. To let storms build naturally from a calmer baseline, select Adaptive.

## Three settings worth trying

- **A gentler afternoon**. Set Adaptive Calm to 10%. With the default 12% Cloud lift, a cloudy reading targets about 21%. This is expected. The lift acts on the remaining 90 percentage points.
- **A longer transition**. Choose Steady or Cinematic in Response. Classic, Steady and Cinematic normally wait for 0.25, 0.5 and 1.25 seconds of consistent readings before accepting a changed weather target. Storms can interrupt that wait.
- **Weather overrides**. With one active weather override in clear, cloudy or foggy conditions, Smart normally checks the player and controller readings for at least three seconds. If a load or a brief gap interrupted stable Smart control, five fresh matching readings over at least one second can shorten that check. Missing or conflicting readings cancel the shortcut. Rain, snow, storms, wind alone and multiple overrides keep this recovery path closed. Choose Keep scaling to retain the multiplier or Use native wind to yield to all fresh overrides. The count cannot identify the owner.

## Optional response controls

Open **F5 → Kilroy's Dynamic Wind → Response** and save your changes. Without the optional menu, edit your existing INI with the game closed. These values belong in `[Response]`.

| Setting | Default | Effect |
| --- | --- | --- |
| `FollowClouds` | 0 | Set to 1 to ease between Calm and the Cloud lift limit using valid dry-weather cloud readings. |
| `WindOnly` | 100 | Lower the target for a pure wind flag. Dust storms can share that flag. |
| `GustGuard` | 0 | Soften sustained dry gusts using recent native wind samples. Try 50 first. |
| `Breeze` | 0 | Allow gentle lulls in clear weather. |
| `CloudGust` | 0 | Add a short response to a rising dry cloud front when FollowClouds is enabled. |
| `RainGust` | 0 | Add a brief lift when dry weather gives way to confirmed rain with FollowClouds enabled. |

Wind-only lift, Gust Guard, Breeze and the two gust amounts range from 0 to 100. The last four controls start disabled. A storm flag still requests native strength.

## HUD

Choose a detailed or wide landscape layout. F10 shows 60 seconds of target and applied wind. The filter row records the reading when the panel opens. Other values continue updating. The optional F5 menu includes scale, position, opacity and animation controls. Open F10 before previewing layout changes.

In `[HUD]`, set `StartupBanner=0` to skip **Initializing**. Keep `Enabled=1` and opacity above zero to see warnings.

## Precipitation

Light showers can now feel different from heavy rain. Adaptive uses three matching weather samples to adjust wind strength when precipitation data is available. Snow gets a gentler adjustment. A lift of 100% keeps native wind, and storms still take priority. Weather overrides disable the precipitation adjustment. The adjustment can soften Rain lift by up to 40% and Snow lift by up to 12%. Missing, zero or out-of-range samples fall back to field flags.
