# Flipper FM App

FM App maps nearby RF activity with the Sigmanortec Si4713 breakout. The v0.2 preview adds analog mono and stereo FM transmission and a scan-based quiet-frequency search. The v0.1 release is the receive-only FM Scanner and has its original `fm-scanner-*.fap` downloads. [Si4713 breakout](https://sigmanortec.ro/en/fm-transmitter-module-si4713-i2c-3-5vdc) · [FM Scanner v0.1](https://github.com/andrian-vyslotskyi/flipper-fm-app/releases/tag/v0.1)

## Wire and install

Use the physical connector diagram and soldering checklist. Each connected breakout pin goes to its own Flipper pin. Wire breakout **CS to pin 8 (GND)** to select I²C address `0x11`. Wire breakout **GND to pin 11 (GND)**. [Connection diagram](docs/wiring.svg) · [Soldering checklist](docs/wiring.md)

1. Download `fm-app-<firmware>.fap` for official 1.5.1, Momentum mntm-012, or Momentum dev d3f89dfe. [FM App v0.2 preview.3](https://github.com/andrian-vyslotskyi/flipper-fm-app/releases/tag/v0.2-preview.3)
2. In qFlipper, copy the FAP to `apps/GPIO/` as `fm_app.fap` on the Flipper microSD card. Use that filename when updating so the app keeps its settings. Open **Apps → GPIO → [Si4713] FM App**.
3. Use **Up/Down** to select **Scan**, **Transmit**, or **Settings**, and press **OK** to open it.

## Scan the FM band

1. Select **Scan**. Wait for **Si4713 OK (I2C 0x11)** and a reading at 98.0 MHz. This checks communication, chip identification, and the measurement command. If the check fails, follow the wiring checklist. [Soldering checklist](docs/wiring.md#solder-and-power-check)
2. Attach the antenna to the `Ant` pad. Press **OK** to measure 206 frequencies from 87,500,000 Hz to 108,000,000 Hz in 100,000 Hz steps. The sweep can take about 20 seconds and uses the Si4713's receive-power mode with RF output off.
3. Use **Left/Right** to select a peak and read its frequency and level in dBµV. **Up/Down** adjusts the cutoff, initially 35 dBµV. **OK** rescans. **Back** returns to the main menu. The current sweep is available for automatic frequency selection until you exit the app.

The plot shows received noise level (RNL). It marks the strongest bin in each continuous group at or above the cutoff. The Si4713 reports total RF energy at the antenna, so peaks can come from broadcasts, noise, or adjacent-channel power. [Skyworks receive-power scan primer](https://www.skyworksinc.com/-/media/Skyworks/SL/documents/public/application-notes/AN307.pdf#page=3)

## Transmit from an iPhone

1. Attach a wire antenna to the breakout’s separate **Ant** pad before transmitting. Connect the iPhone’s headphone jack or analog headphone adapter to the Si4713 audio jack with a 3.5 mm stereo cable, then start playback. [Antenna and audio connections](docs/wiring.md#connect-iphone-audio-for-v02) · [Apple headphone adapters](https://support.apple.com/en-us/108042)
2. Open **Transmit** and review the frequency, power, and audio mode. Press **Right** to open Settings. Choose **Mono** there for a mono transmission.
3. In **Auto** mode, press **OK** to search if the app has no complete sweep. Press **OK** again when the frequency appears to start transmission. If the screen shows **No clear channel**, rescan or choose Manual in Settings.
4. Tune your FM receiver to the displayed frequency. The Flipper shows the tuned frequency, the Si4713 power setting, and the analog input level in dBFS. The audio meter labels a low input level as **Audio quiet**.
5. Press **OK** to stop and return to the transmit screen, or **Back** to stop and return to the main menu. The app also resets the module and stops transmission if a status check fails.

If the receiver hisses the same with TX on and off, confirm the antenna wire is soldered to **Ant** and the receiver is manually tuned to the Flipper’s displayed frequency. A moving audio meter confirms input to the Si4713. The displayed dBµV value is the chip’s programmed output setting. [Si4713 TX status reference](https://cdn-shop.adafruit.com/datasheets/SiLabs%20Programming%20guide%20AN332.pdf#page=22)

## Settings

Use **Up/Down** to select a row and **Left/Right** to change its value. **OK** saves the settings to the microSD card. **Back** discards your changes.

Select **Settings → Wiring diagram** and press **OK** to open the GPIO page. Press **Right** for the separate **Ant** wire and 3.5 mm audio jack connections, **Left** to return to GPIO, or **Back** to return to Settings. The diagram is available with the Si4713 disconnected. Match the pin labels and use any jumper color. [Full wiring diagram and checklist](docs/wiring.md)

| Setting | Values | Default |
| --- | --- | --- |
| Frequency mode | Auto or Manual | Auto |
| Manual frequency | 87.5–108.0 MHz in 0.1 MHz steps | 99.5 MHz |
| Transmit power | 88–115 dBµV | 88 dBµV |
| Audio | Stereo or Mono | Stereo |

Auto requires a quiet center and checks RF energy up to 400 kHz on both sides. It rejects channels with elevated energy in that window, then ranks the remaining channels by their strongest nearby reading. Auto centers range from 87.9 to 107.6 MHz so each has a full measurement window. [Skyworks receive-power scan primer](https://www.skyworksinc.com/-/media/Skyworks/SL/documents/public/application-notes/AN307.pdf#page=2)

For a manual config edit, close FM App and edit `apps_data/fm_app/settings.txt` on the microSD card. The data folder matches the installed FAP filename without `.fap`. Keep the fields in this order. `Auto frequency` is `1` for Auto or `0` for Manual. The saved frequency is in units of 100 kHz, so `995` means 99.5 MHz. `Mono audio` is `1` for Mono or `0` for Stereo. Version 1 settings carry over in Stereo until you choose Mono and save.

```text
Filetype: Flipper FM App Settings
Version: 2
Auto frequency: 0
Frequency 100 kHz: 995
Power dBuV: 88
Mono audio: 1
```

## Build and release

Run `make test` for the host tests. For a local FAP, install uFBT with `python -m pip install ufbt==0.2.6`. Use the SDK URL for your firmware from the build workflow. [uFBT](https://github.com/flipperdevices/flipperzero-ufbt) · [Build workflow](.github/workflows/build.yml)

```sh
ufbt update --hw-target f7 --url "$SDK_URL"
ufbt
```

The build writes `dist/flipper_fm_scanner.fap`. GitHub Actions runs the host tests and all three firmware builds on `feature/fm-app-v0.2`, on pull requests into `main`, and on pushes to `main`. Stable tags and releases publish automatically after a successful PR merge into `main` when `fap_version` in `application.fam` is new. [Releases](https://github.com/andrian-vyslotskyi/flipper-fm-app/releases)
