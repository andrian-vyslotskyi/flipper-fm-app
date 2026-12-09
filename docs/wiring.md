# Flipper Zero and Si4713 wiring

This wiring is for the Sigmanortec 3–5 V Si4713 breakout with a 3.5 mm audio jack. Use the pin labels printed on your module to locate each connection. [Module listing and pinout](https://sigmanortec.ro/en/fm-transmitter-module-si4713-i2c-3-5vdc)

On the Flipper, select **[Si4713] FM App → Settings → Wiring diagram** and press **OK** to open the GPIO page. Press **Right** to see how to connect an antenna wire to **Ant** and a stereo audio cable to the 3.5 mm jack. Press **Left** to return to GPIO or **Back** to return to Settings. You can open the diagram with the module disconnected. Use any jumper color and follow the labels. The gaps where lines cross show separate connections.

![Flipper Zero to Si4713 connection diagram](wiring.svg)

Hold the Si4713 with the components facing you, the eleven-pin header along the bottom, and the 3.5 mm jack pointing right. Read the header left to right as shown below. The last pad, RIN, is square. [Sigmanortec board photo](https://sigmanortec.ro/2240/fm-transmitter-module-si4713-i2c-3-5vdc.jpg)

| Breakout position, left to right | Silkscreen | Flipper Zero GPIO | Function |
| --- | --- | --- | --- |
| 1 | RST | Pin 4 · PA4 | Active-low reset |
| 2 | CS | Pin 8 · GND | Selects I²C address `0x11` |
| 3 | SCL | Pin 16 · PC0 | I²C clock |
| 4 | SDA | Pin 15 · PC1 | I²C data |
| 5 | GP1 | Open | Module GPIO |
| 6 | GP2 | Open | Module GPIO |
| 7 | 3Vo | Open | Regulator output |
| 8 | GND | Pin 11 · GND | Common ground |
| 9 | Vin | Pin 9 · +3.3 V | Power input |
| 10 | LIN | Open | Left audio input |
| 11 | RIN | Open | Right audio input |

Hold the Flipper with the screen facing you and the GPIO edge above it. Pin 1 is on the left by the IR end. Pin 18 is on the right toward USB-C. The sockets run in this order. [Flipper GPIO pinout](https://docs.flipper.net/zero/gpio-and-modules) · [Flipper product photo](https://cdn.flipper.net/zero-landing-features_2.png)

- Left bank, pins 1–8: `5V`, `A7`, `A6`, `A4`, `B3`, `B2`, `C3`, `GND`.
- Right bank, pins 9–18: `3V3`, `SWC`, `GND`, `SIO`, `TX`, `RX`, `C1`, `C0`, `1W`, `GND`.

Use the six individual jumpers shown, or route the same connections on an adapter. The module has a continuous 11-pin header and the Flipper has two banks with a gap.

For the first wiring check, the antenna is optional. For an RF scan, solder the antenna wire to the separate pad marked `ANT` or `Ant`. If your antenna wire is enamel-coated litz wire, make sure the stripped or tinned end makes electrical contact with that pad. [Module photos and ANT label](https://sigmanortec.ro/en/fm-transmitter-module-si4713-i2c-3-5vdc)

## Solder and power check

1. Turn off the Flipper and unplug USB. Inspect the breakout and header joints under a bright light for solder bridges and loose wires.
2. With the module and wire harness unplugged from the Flipper, use continuity mode to check each intended wire from its Flipper-side connector contact to its breakout pad. Check that VIN and GND have no sustained low-resistance short, and check adjacent pads for unintended bridges.
3. Connect the module, power on the Flipper, and measure between the module's VIN and GND. Expect roughly 3.3 V. Measure CS against GND. Expect roughly 0 V, which selects the app's `0x11` address.
4. Open **[Si4713] FM App → Scan**. Earlier v0.2 builds use **FM App → Scan**, and v0.1 opens directly to the check as **FM Scanner**. The scan screen should show `Si4713 OK (I2C 0x11)` and one measurement at 98.0 MHz before you start the full scan. This checks the reset line and I²C communication. If the app cannot find the module, recheck Vin, GND, CS, RST, and the SDA/SCL labels at both ends. If neither I²C line idles high, check the module's I²C pullups to 3.3 V. [Flipper external I²C GPIO configuration](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/targets/f7/furi_hal/furi_hal_i2c_config.c#L113-L121) · [Module troubleshooting](https://sigmanortec.ro/en/fm-transmitter-module-si4713-i2c-3-5vdc)
5. To check reception, attach the antenna, rescan, and compare the stronger readings with a known local FM frequency. Recheck the antenna joint if the sweep completes but shows little activity.

The Si4713 measures received noise level in dBµV with RF output disabled during each measurement. The graph shows energy at each sampled frequency. A peak can come from an FM station or other RF energy, and its height depends on antenna and location. [Silicon Labs AN332, commands `TX_TUNE_MEASURE` and `TX_TUNE_STATUS`](https://cdn-shop.adafruit.com/datasheets/SiLabs%20Programming%20guide%20AN332.pdf#page=21)

## Connect iPhone audio for v0.2

Plug a 3.5 mm stereo cable into the breakout’s audio jack. Connect the other end to the iPhone's headphone jack or to a USB-C or Lightning headphone adapter that outputs analog audio. The cable supplies left and right audio to the module. Leave the **LIN** and **RIN** header pads open when using the jack. [Module audio inputs](https://sigmanortec.ro/en/fm-transmitter-module-si4713-i2c-3-5vdc) · [Apple headphone adapters](https://support.apple.com/en-us/108042)
