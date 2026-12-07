## Datalogger
- **When it records:** a log starts when the engine starts and closes 5 s after it stops, so each engine run is one file. If the engine stalls, a new file starts.
- **Where it writes:** to the SD card when one is present. If there's no card, or the card fails, it writes to the unused 1.9 MB flash partition and deletes the oldest log when that fills up.
- **How it writes:** samples collect in a 15 KB RAM buffer and are written in bursts every ~20 s, plus a final burst when the session ends. The SD card shares a bus with the touchscreen, so each SD burst briefly switches touch off (I estimate ~0.3 s, not measured). Please check whether you notice it.
- **Files:** in `LOGS/` there are three:
  - `LOG00012.CSV`: about 10 samples per second with all channels, ready for MegaLogViewer or Excel.
  - `SESSIONS.CSV`: one summary line per session (duration, km, max RPM, max coolant, min battery, alarms).
  - `EVENTS.CSV`: alarms, timer results and markers.
- **REC icon** in the header: red when logging to SD, amber when logging to flash. Tap it to drop a marker into the log.
- **Statistics screen (reused):** the existing VIAGENS tile and trip list now show the logged sessions.

## Alarms
There are seven, and each one has to hold for a moment before it fires so noisy readings don't trigger it:

| Alarm | Fires when |
|---|---|
| Coolant hot | ≥ 105 °C |
| Over-rev | ≥ 6200 rpm |
| Not charging | engine running, battery < 12.5 V |
| High voltage | > 15.2 V |
| Lean under load | TPS ≥ 70 %, rpm ≥ 2500, O2 < 0.60 V (the PDF says WOT should read 0.8–0.9 V) |
| Fan not on | coolant ≥ 103 °C with the fan bit still off |
| ECU fault | the ECU reports trouble codes |

A pulsing red banner covers the header on every page; tap it to acknowledge. While the alarm is still active, the existing check-engine icon stays red. The thresholds are all in one place in [alarm_monitor.cpp](main/vehicle/analytics/alarm_monitor.cpp).

## New pages
The swipe order is now Dashboard → Fuel → DTC → Engine → **Mixture** → Graphs → **Performance** → Statistics → Connections → Settings.

- **Mixture:** an 8×6 RPM × MAP grid, filled only while the engine is warm (> 75 °C).
  - **BLM view:** the long-term fuel correction; `+` means the ECU is adding fuel because the engine runs lean.
  - **O2 RICO view:** the share of time the O2 sensor read rich, where about 50 % is healthy.
  - **TEMPO view:** where you spend your driving time.
  - The cell you're driving in is outlined live. The map is saved when each session ends. **ZERAR** clears it after a second tap to confirm.
- **Performance:** 0-100, 400 m (with trap speed), 60-100 and 100-0 (with braking distance). They start by themselves: stop the car to arm 0-100 and 400 m. It shows a live clock, the last and best result for each, and highlights a new record. Best times are saved. **ZERAR RECORDES** resets them, also with two taps.

## Things to know
- **If the dashboard loses power with the ignition:** the last ≤20 s of each drive and its summary line are lost. Wiring it to constant 12 V with an ignition-sense input would fix that, and I can add it.
- **First flash use:** the first time it logs to flash, it formats the partition, which takes a while. It runs in the background and the buffer covers about 40 s.
- **Two task stacks went from 4 to 6 KB:** the telemetry and UI-refresh tasks now do more work.
- **Nothing is committed yet.** That's 12 modified files plus the new `vehicle/analytics/` folder, the alarm banner, and the two new screens.