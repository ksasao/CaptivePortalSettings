/*
 * M5Stack - show a Wi-Fi QR code on the screen in settings mode
 *
 * Works with M5Stack Basic / Gray / Fire / Core2 / CoreS3 and other boards
 * supported by M5Unified.
 *
 *   Normal mode  : the screen shows the saved values.
 *                  Hold button A for 1.5 s and release it to enter settings mode.
 *   Settings mode: the screen shows a QR code. Scan it with the phone camera to
 *                  join the network; the settings page opens by itself.
 *                  Hold button A again to leave without saving.
 *
 * Here the button is read with M5Unified (not with setButton()), because the
 * buttons of Core2 / CoreS3 are on the touch screen, not on a GPIO pin.
 *
 * Required libraries: M5Unified, ESP Async WebServer, Async TCP
 *
 * Copyright 2026 ksasao
 * SPDX-License-Identifier: Apache-2.0
 */

#include <M5Unified.h>
#include <CaptivePortalSettings.h>

CaptivePortalSettings portal;

void showNormalScreen()
{
    M5.Display.fillScreen(TFT_BLACK);
    M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
    M5.Display.setCursor(0, 0);
    M5.Display.setTextSize(2);
    M5.Display.println("Normal mode\n");
    M5.Display.printf("Name : %s\n", portal.getString("name").c_str());
    M5.Display.printf("Color: %s\n", portal.getString("color").c_str());
    M5.Display.printf("Level: %ld\n", portal.getInt("level"));
    M5.Display.println("\nHold A: settings");
}

void showSettingsScreen()
{
    M5.Display.fillScreen(TFT_WHITE);
    const int size = min(M5.Display.width(), M5.Display.height()) - 60;
    M5.Display.qrcode(portal.wifiQrString().c_str(), (M5.Display.width() - size) / 2, 4, size);
    M5.Display.setTextColor(TFT_BLACK, TFT_WHITE);
    M5.Display.setTextSize(1);
    M5.Display.setTextDatum(top_center);
    M5.Display.drawString("Wi-Fi: " + portal.apSsid(), M5.Display.width() / 2, size + 12);
    M5.Display.drawString(portal.portalUrl(), M5.Display.width() / 2, size + 26);
    M5.Display.drawString("Hold A: exit", M5.Display.width() / 2, size + 40);
}

void setup()
{
    M5.begin();
    Serial.begin(115200);

    portal.setPageTitle("M5Stack Settings");
    portal.addText("name", "Name", "M5Stack", 20);
    portal.addSelect("color", "Color", "red|green|blue", "green");
    portal.addNumber("level", "Level (0-100)", 50, 0, 100);

    if (portal.begin()) showSettingsScreen();
    else                showNormalScreen();
}

void loop()
{
    M5.update();
    portal.loop();

    // Long-press button A, then release: switch the mode
    if (M5.BtnA.wasReleaseFor(1500)) {
        if (portal.isSettingsMode()) portal.rebootIntoNormalMode();
        else                         portal.rebootIntoSettingsMode();
    }
    delay(1);
}
