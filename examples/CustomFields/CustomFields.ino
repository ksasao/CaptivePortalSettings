/*
 * CustomFields - all field types, Wi-Fi setup, and the options of the library
 *
 * The settings page of this sketch has:
 *   - a device name (text)
 *   - the Wi-Fi network to use in normal mode (text + password)
 *   - a measurement interval (number, 1 to 3600)
 *   - an LED mode (select)
 *   - "Print debug messages" (checkbox)
 *
 * In normal mode the board joins the Wi-Fi network and "measures" every interval.
 * When no Wi-Fi network is set yet (first start), it goes to settings mode by itself.
 *
 * Required libraries: ESP Async WebServer and Async TCP (both by ESP32Async)
 *
 * Copyright 2026 ksasao
 * SPDX-License-Identifier: Apache-2.0
 */

#include <WiFi.h>
#include <CaptivePortalSettings.h>

const int BUTTON_PIN = 0;               // BOOT button (GPIO 9 on ESP32-C3)

// "myapp" is the name of the storage area (NVS namespace) for the values
CaptivePortalSettings portal("myapp");

void setup()
{
    Serial.begin(115200);
    delay(500);

    // ---- The access point of settings mode
    // With a password of 8 characters or more, the network is protected (WPA2).
    // Without one ("" or nullptr), anyone nearby can join while settings mode is on.
    portal.setAccessPoint("myapp-setup", "password123");
    portal.setIdleTimeout(5 * 60 * 1000);   // back to normal mode after 5 minutes idle
    portal.setButton(BUTTON_PIN, 1500);     // long-press 1.5 s, then release

    // ---- Text of the page (any language, UTF-8)
    portal.setPageTitle("My Sensor Settings");
    portal.setLabels("Save and restart", "Cancel",
                     "Saved! The sensor restarts in normal mode.",
                     "Nothing was changed. The sensor restarts in normal mode.");

    // ---- Your own look (CSS). It is added after the built-in style.
    // Each field is a <label id="f-<key>">, and the buttons are #save and #exit.
    portal.setCustomCss(
        "body{background:#f4f7fb}"
        "h1{color:#0a5bd8}"
        "button#save{background:#0a5bd8;color:#fff;border:0;border-radius:8px}"
        "#f-pass{color:#a33}");

    // ---- The fields, in the order they are shown
    // Keys are at most 15 characters. They are also used to read the values.
    portal.addHeading("Device");
    portal.addText("name", "Device name", "sensor-1", 31);

    portal.addHeading("Wi-Fi (2.4 GHz)");
    portal.addText("ssid", "Network name (SSID)", "", 32);
    portal.addPassword("pass", "Password (leave empty to keep the current one)", 63);

    portal.addHeading("Measurement");
    portal.addNumber("interval", "Interval [s]", 10, 1, 3600);
    portal.addSelect("led", "LED", "off:Off|slow:Slow blink|fast:Fast blink", "slow");
    portal.addCheckbox("debug", "Print debug messages", false);

    // Called once after "Save", just before the restart
    portal.onSave([]() {
        Serial.printf("New name: %s\n", portal.getString("name").c_str());
    });

    portal.begin();

    if (portal.isSettingsMode()) {
        // Print the text of a QR code. Put it on a label: scanning it joins the network.
        Serial.printf("Wi-Fi QR code text: %s\n", portal.wifiQrString().c_str());
        return;
    }

    // ---- Normal mode
    const String ssid = portal.getString("ssid");
    if (ssid.length() == 0) {
        Serial.println("Wi-Fi is not set yet. Starting settings mode...");
        portal.rebootIntoSettingsMode();     // does not return
    }

    Serial.printf("Name: %s, interval: %ld s, LED: %s, debug: %s\n",
                  portal.getString("name").c_str(), portal.getInt("interval"),
                  portal.getString("led").c_str(), portal.getBool("debug") ? "on" : "off");

    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid.c_str(), portal.getString("pass").c_str());
    Serial.printf("Connecting to %s ...\n", ssid.c_str());
}

void loop()
{
    portal.loop();
    if (portal.isSettingsMode()) return;

    static bool connected = false;
    if (!connected && WiFi.status() == WL_CONNECTED) {
        connected = true;
        Serial.printf("Connected. IP address: %s\n", WiFi.localIP().toString().c_str());
    }

    static uint32_t last = 0;
    const uint32_t intervalMs = (uint32_t)portal.getInt("interval") * 1000UL;
    if (millis() - last >= intervalMs) {
        last = millis();
        Serial.printf("[%s] measuring...\n", portal.getString("name").c_str());
        if (portal.getBool("debug")) {
            Serial.printf("  free heap: %u bytes\n", (unsigned)ESP.getFreeHeap());
        }
    }
}
