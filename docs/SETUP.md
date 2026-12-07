# EnviroGuard – Setup Guide

Follow these steps in order. Steps 1–3 are done once; steps 4–7 show the cloud
features for the demonstration video.

## 1. Build and flash

1. Copy the `EnviroGuard` folder to a path **without spaces**, e.g. `C:\esp\EnviroGuard`.
2. VS Code → *File → Open Folder* → `EnviroGuard`.
3. Bottom bar: target **esp32c3**, select the COM port.
4. Click **Build, Flash and Monitor** (flame icon).
   The first build needs internet: the ESP-IDF Component Manager downloads
   `esp_rainmaker`, `rmaker_app_network` and `rmaker_app_insights` into
   `managed_components/`. This takes a few minutes.
5. The OLED shows `EnviroGuard / FW 1.0.0`, then `Setup PROV_xxxxxx`.
   The serial monitor prints a **QR code** and the provisioning details.

> If the build fails inside a RainMaker/Insights component (not in `main/`),
> install **ESP-IDF v5.5** next to v6.1 with the ESP-IDF Installation Manager and
> build this project with it. Delete `build/` and `managed_components/` first.

## 2. Provision with the ESP RainMaker app

1. Install **ESP RainMaker** (Play Store / App Store) and create an account.
2. Turn on Bluetooth and Location on the phone.
3. Make sure the hotspot is **2.4 GHz** (the ESP32-C3 has no 5 GHz Wi-Fi).
4. App → **Add Device** → scan the QR code from the serial monitor
   (or choose *I don't have a QR code* and pick `PROV_xxxxxx`).
5. Select the Wi-Fi network and enter the password.
6. When it finishes, the app shows four devices: **Climate Sensor, Fan, Light, Alarm**,
   and the OLED shows `WiFi OK  Cloud OK`.

Credentials are saved in flash, so after a power cut the board reconnects by itself.

## 3. ESP Insights dashboard

1. Open <https://dashboard.insights.espressif.com> and sign in with the **same**
   account as the RainMaker app.
2. The node appears under *Nodes*. Open it to see heap, Wi-Fi RSSI, reboot reasons,
   logs (the alert warnings are logged with `ESP_LOGW`, so they appear here) and
   metrics over time.
3. Take screenshots for the web report.

## 4. Push notifications

1. In the app, open **Climate Sensor** and set **High Temp Limit** to a value just
   below the current room temperature (e.g. 27 °C).
2. Within 2 s the phone gets: *Warning! High Temperature Detected: 28.0°C*,
   the red LED turns on and the buzzer sounds. The OLED shows `ALARM! Too Hot`.
3. Hold SW2 for 1.5 s (or turn the **Alarm** switch off) to silence the buzzer.
4. Set the limit back to 32 °C → *Temperature back to normal* notification.
   (Holding the DHT11 between your fingers also raises the temperature.)

## 5. Voice assistant

**Google Assistant:** Google Home app → **+** → *Set up device* → *Works with Google*
→ search **ESP RainMaker** → sign in with your RainMaker account → assign the devices to a room.

**Amazon Alexa:** Alexa app → *More → Skills & Games* → search **ESP RainMaker** →
*Enable to use* → sign in → *Discover devices*.

Example commands:

* “Hey Google, turn on the fan” / “Alexa, turn off the fan”
* “Hey Google, turn on the light”
* “Alexa, turn on the alarm” / “Alexa, turn off the alarm”
* “Alexa, what's the temperature of the Climate Sensor?” (temperature queries depend
  on the assistant and region; if it is not supported, show the value in the app instead)

## 6. OTA firmware update

1. In `CMakeLists.txt` change `set(PROJECT_VER "1.0.0")` to `"1.0.1"`
   (and, for the demo, a visible change, e.g. `BUZZER_TONE_HZ` or a threshold).
2. **Build** only (do not flash). The image is `build/EnviroGuard.bin`.
3. Open <https://dashboard.rainmaker.espressif.com> → sign in → **Firmware Images**
   → *Add Image* → upload `EnviroGuard.bin`.
4. Click **Start OTA**, select your node and start the job.
5. The OLED shows `OTA: starting → downloading → success → rebooting`, then the
   splash screen shows `FW 1.0.1`. The dashboard shows the job as successful.
   If the new image fails to boot, the bootloader rolls back to the old one.

## 7. Connectivity recovery (for the video)

| Test | Expected |
|---|---|
| Turn the hotspot off | OLED `WiFi --  Cloud --`, popup `Wi-Fi lost: retry`; sensing, alerts and buttons keep working |
| Turn the hotspot on again | reconnects within the back-off time (2 s → 60 s), `Cloud connected` |
| Unplug the board, plug it back in | reconnects and resumes automatically |
| SW1 short press | `Re-handshake...` → reconnects |
| SW1 hold 3 s | `Release: WiFi reset` → device reboots into provisioning (step 2) |

## Troubleshooting

| Problem | Fix |
|---|---|
| Component download fails | check internet, then *Full Clean* and build again |
| `fctry` / claiming errors | erase flash once (`idf.py erase-flash`) and provision again |
| Phone cannot find `PROV_…` | Bluetooth **and** Location on; restart provisioning with SW1 hold 3 s |
| Readings `--.-` / `SENSOR FAULT` | DHT11 DATA on D0, VCC on 3V3, pull-up resistor fitted |
| OLED blank | SDA D4, SCL D5, address 0x3C (`OLED_I2C_ADDR` in `app_config.h`) |

### "Device didn't come online" / `MQTT Connected` then `transport_read(): EOF`

Look for this line during provisioning:

```
esp_claim: Storing received MQTT Host: ...
```

If the host is `mqtt.neo.rainmaker.espressif.com`, the node was registered on
the newer RainMaker **Neo** cloud. Neo expects `rainmaker/nodes/<id>/...`
topics, while this firmware (built on the classic `esp_rainmaker` component)
uses `node/<id>/...` topics, so the broker closes the session right after it
connects. This happens with Espressif's unmodified examples too, so it is not
a firmware bug. Provision with the classic **ESP RainMaker** phone app so the
node is registered on the classic cloud, after a full `idf.py erase-flash`.
