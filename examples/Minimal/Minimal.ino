/*
 * Minimal - the smallest sketch that uses CaptivePortalSettings
 *
 * 1. Upload this sketch and open the Serial Monitor (115200 bps).
 * 2. Hold the BOOT button for 1.5 seconds, then release it.
 *    The board restarts in settings mode and starts a Wi-Fi network
 *    named "esp32-setup-XXXXXX".
 * 3. Join that network with your phone. The settings page opens by itself.
 *    (If it does not, open http://192.168.4.1/ in the browser.)
 * 4. Change the message and press "Save". The board restarts in normal mode
 *    and prints the new message.
 *
 * Required libraries: ESP Async WebServer and Async TCP (both by ESP32Async)
 *
 * Copyright 2026 ksasao
 * SPDX-License-Identifier: Apache-2.0
 */

#include <CaptivePortalSettings.h>

// The BOOT button: GPIO 0 on most ESP32 boards, GPIO 9 on ESP32-C3,
// GPIO 39 for button A of M5Stack Basic / Gray / Fire
const int BUTTON_PIN = 0;

CaptivePortalSettings portal;

void setup()
{
    Serial.begin(115200);
    delay(500);

    // The fields on the settings page: key, label, default value
    portal.addText("message", "Message", "Hello, world!");

    // Long-press (and release) this button to enter / leave settings mode
    portal.setButton(BUTTON_PIN);

    portal.begin();
}

void loop()
{
    portal.loop();                      // call this every time
    if (portal.isSettingsMode()) return;   // the web page is doing the work

    // Normal mode: your own code, using the saved values
    static uint32_t last = 0;
    if (millis() - last >= 3000) {
        last = millis();
        Serial.println(portal.getString("message"));
    }
}
