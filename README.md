# Flipper FM Scanner

FM Scanner maps nearby RF activity in the 87.5–108.0 MHz broadcast band using the [Sigmanortec Si4713 breakout](https://sigmanortec.ro/en/fm-transmitter-module-si4713-i2c-3-5vdc). It uses the chip's receive-power scan and keeps its RF output off. The sweep measures 206 frequencies, from 87,500,000 Hz to 108,000,000 Hz in 100,000 Hz steps.

## Wire and check the module

Use the [physical connection diagram](docs/wiring.svg) and [soldering checklist](docs/wiring.md). Each connected breakout pin goes to its own Flipper pin. The app expects the `0x11` I²C address selected by wiring **CS to pin 8 (GND)**. Wire breakout GND separately to **pin 11 (GND)**.

## Install and scan

1. Download the FAP matching your firmware from the [latest release](https://github.com/andrian-vyslotskyi/flipper-fm-scanner/releases/latest). Firmware-specific assets are labeled **official-1.5.1**, **momentum-mntm-012**, and **momentum-dev-d3f89dfe**.
2. In qFlipper, copy the file to `apps/GPIO/` on the Flipper microSD card. Open **Apps → GPIO → FM Scanner**.
3. Wait for **Si4713 OK (I2C 0x11)** and a reading at 98.0 MHz. This verifies communication, chip identification, and the measurement command. Use the soldering checklist if the app reports an error.
4. Attach the antenna to the `Ant` pad for the RF scan. Press **OK** to sweep the band. The full sweep can take about 20 seconds.
5. The plot displays received noise level (RNL). Use **Left/Right** to select a marked peak and read its frequency and level in dBµV. **Up/Down** adjusts the cutoff, initially 35 dBµV. **OK** reruns the scan. **Back** exits.

The app marks the strongest bin in each continuous group at or above the cutoff. The Si4713 measures total RF energy at the antenna, so peaks indicate candidate active frequencies. Noise and adjacent-channel power can also produce peaks. The chip's scan function provides energy readings only. [Skyworks receive-power scan primer](https://www.skyworksinc.com/-/media/Skyworks/SL/documents/public/application-notes/AN307.pdf#page=3)

## Build and release

Run `make test` for the host tests. For a local FAP, install [uFBT](https://github.com/flipperdevices/flipperzero-ufbt) with `python -m pip install ufbt==0.2.6`. Use the SDK URL for your firmware from [the build workflow](.github/workflows/build.yml).

```sh
ufbt update --hw-target f7 --url "$SDK_URL"
ufbt
```

The build writes `dist/flipper_fm_scanner.fap`. After a PR merges into `main`, GitHub Actions publishes a release when the host tests and all three firmware builds pass and `fap_version` in `application.fam` is new.
