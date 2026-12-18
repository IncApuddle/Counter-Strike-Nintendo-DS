// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026, Counter-Strike DS contributors
//
// Network settings of the game (Settings > Network), like the Nintendo WFC
// settings of the DS games: the player chooses an access point in a list and
// types its key. It is saved in the save file of the game (not in the
// firmware). Without access point saved, the game uses the access points of
// the console settings (Wifi_AutoConnect()), like before.
//
// The DS (DS mode) can only connect to open and WEP access points.

#ifndef WIFI_SETTINGS_H_
#define WIFI_SETTINGS_H_

#include <stdbool.h>

#define WIFI_SSID_MAX 32
#define WIFI_KEY_MAX 64
// Access points shown on a page of the list (buttons)
#define WIFI_LIST_PAGE_SIZE 5

// Saved access point (empty SSID: console settings)
extern char wifiSavedSsid[WIFI_SSID_MAX + 1];
extern char wifiSavedKey[WIFI_KEY_MAX + 1];
extern int wifiSavedSecurity;

enum WifiConnectState
{
    WIFI_CONNECT_IDLE = 0,
    WIFI_CONNECT_SEARCHING,  // Looking for the saved access point
    WIFI_CONNECT_CONNECTING, // Connecting (association, DHCP)
    WIFI_CONNECT_CONNECTED,
    WIFI_CONNECT_NOT_FOUND,  // Saved access point not found
    WIFI_CONNECT_FAILED,     // Found but can't connect (wrong key?)
};

bool wifiHasSavedAccessPoint(void);
void wifiClearSavedAccessPoint(void);

// Save file: the SSID and the key are saved in hexadecimal (they can have
// spaces)
void wifiSettingsWriteSave(char *text, int size);
// Returns true if the word was a word of the network settings (read)
bool wifiSettingsReadSave(const char *word, void *file);

// Connection to the saved access point (non blocking, call
// wifiConnectSavedStep() every frame until the state isn't SEARCHING or
// CONNECTING)
void wifiConnectSavedStart(void);
enum WifiConnectState wifiConnectSavedStep(void);

// Access points list (Settings > Network > Search)
void wifiScanStart(void);
void wifiScanStop(void);
// Updates the list (every few frames), returns true if it changed
bool wifiScanUpdate(void);
int wifiScanCount(void);
// Text of an access point of the list (SSID and security)
void wifiScanText(int index, char *text, int size);
// The DS can connect to it (open or WEP in DS mode)
bool wifiScanCompatible(int index);
// Choose an access point of the list: returns true if a key is needed (WEP,
// WPA), false if it is saved now (open)
bool wifiScanSelect(int index);
int wifiSelectedSecurity(void);
// Key typed for the selected access point: false if the key is invalid
// (length), else the access point is saved
bool wifiSetSelectedKey(const char *key);

// Test of the connection (Settings > Network > Test), non blocking
void wifiTestStart(void);
// Called every frame (main loop, not in game)
void wifiSettingsUpdate(void);
// Text of the last test (empty: no test)
const char *wifiTestText(void);
// Step where the test failed (dswifi status, not translated), empty if none
const char *wifiTestDetail(void);
bool wifiTestRunning(void);

#endif // WIFI_SETTINGS_H_
