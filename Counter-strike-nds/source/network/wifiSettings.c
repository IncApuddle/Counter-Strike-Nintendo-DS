// SPDX-License-Identifier: MIT
//
// Copyright (c) 2026, Counter-Strike DS contributors
//
// Network settings of the game (see wifiSettings.h)

#include <nds.h>
#include <dswifi9.h>
#include <stdio.h>
#include <string.h>

#include "wifiSettings.h"
#include "localplay.h"
#include "main.h"

char wifiSavedSsid[WIFI_SSID_MAX + 1] = "";
char wifiSavedKey[WIFI_KEY_MAX + 1] = "";
int wifiSavedSecurity = AP_SECURITY_OPEN;

// Frames
#define WIFI_SEARCH_TIME (60 * 6)   // Looking for the saved access point
#define WIFI_CONNECT_TIME (60 * 25) // Association and DHCP
#define WIFI_SCAN_REFRESH 30        // Update of the list

// Access points list
#define WIFI_LIST_MAX 16
static Wifi_AccessPoint scanList[WIFI_LIST_MAX];
static int scanCount = 0;
static bool scanning = false;
static int scanTimer = 0;
static Wifi_AccessPoint selectedAp;
static bool apSelected = false;

// Connection
static enum WifiConnectState connectState = WIFI_CONNECT_IDLE;
static int connectTimer = 0;
static bool connectWithConsoleSettings = false;
// Last step reached before a failure (shown under the result of the test)
static int lastConnectStatus = ASSOCSTATUS_DISCONNECTED;
// Frames of scan before taking an access point of the list (fresh data)
#define WIFI_SEARCH_MIN_TIME 30
// Frames during which ASSOCSTATUS_CANNOTCONNECT can be the status of the
// previous connection
#define WIFI_STALE_STATUS_TIME 120
// Attempts again when the access point refuses the connection
#define WIFI_CONNECT_RETRIES 1
static Wifi_AccessPoint connectAp;
static int connectRetries = 0;
static bool connectProgress = false;

// Test
static bool testRunning = false;
static const char *testText = "";
static const char *testDetail = "";

//////////////////////////////////////////////////////////////////////////////
// Saved access point

bool wifiHasSavedAccessPoint(void)
{
    return wifiSavedSsid[0] != '\0';
}

void wifiClearSavedAccessPoint(void)
{
    wifiSavedSsid[0] = '\0';
    wifiSavedKey[0] = '\0';
    wifiSavedSecurity = AP_SECURITY_OPEN;
    testText = "";
    testDetail = "";
}

static void toHex(const char *in, char *out, int outSize)
{
    static const char digits[] = "0123456789abcdef";
    int len = strlen(in);
    if (len == 0)
    {
        snprintf(out, outSize, "-");
        return;
    }
    int j = 0;
    for (int i = 0; i < len && j + 2 < outSize; i++)
    {
        unsigned char c = (unsigned char)in[i];
        out[j++] = digits[c >> 4];
        out[j++] = digits[c & 15];
    }
    out[j] = '\0';
}

static int hexValue(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

// Returns the length, -1 if it isn't hexadecimal
static int fromHex(const char *in, char *out, int outSize)
{
    int len = strlen(in);
    if (len % 2 != 0)
        return -1;
    int j = 0;
    for (int i = 0; i < len && j < outSize - 1; i += 2)
    {
        int high = hexValue(in[i]);
        int low = hexValue(in[i + 1]);
        if (high < 0 || low < 0)
            return -1;
        out[j++] = (char)(high * 16 + low);
    }
    out[j] = '\0';
    return j;
}

void wifiSettingsWriteSave(char *text, int size)
{
    char hex[WIFI_KEY_MAX * 2 + 1];
    int len = strlen(text);
    toHex(wifiSavedSsid, hex, sizeof(hex));
    len += snprintf(text + len, size - len, "wifi_ssid %s\n", hex);
    toHex(wifiSavedKey, hex, sizeof(hex));
    len += snprintf(text + len, size - len, "wifi_key %s\n", hex);
    snprintf(text + len, size - len, "wifi_security %d\n", wifiSavedSecurity);
}

bool wifiSettingsReadSave(const char *word, void *file)
{
    FILE *savefile = file;
    char hex[WIFI_KEY_MAX * 2 + 2];

    if (strcmp(word, "wifi_ssid") == 0)
    {
        if (fscanf(savefile, "%130s", hex) == 1 && strcmp(hex, "-") != 0)
        {
            if (fromHex(hex, wifiSavedSsid, sizeof(wifiSavedSsid)) < 0)
                wifiSavedSsid[0] = '\0';
        }
        return true;
    }
    if (strcmp(word, "wifi_key") == 0)
    {
        if (fscanf(savefile, "%130s", hex) == 1 && strcmp(hex, "-") != 0)
        {
            if (fromHex(hex, wifiSavedKey, sizeof(wifiSavedKey)) < 0)
                wifiSavedKey[0] = '\0';
        }
        return true;
    }
    if (strcmp(word, "wifi_security") == 0)
    {
        int security;
        if (fscanf(savefile, "%d", &security) == 1)
            wifiSavedSecurity = security;
        return true;
    }
    return false;
}

//////////////////////////////////////////////////////////////////////////////
// Wifi modes

// Internet mode (access points), the local multiplayer mode is left
static bool startInternetMode(void)
{
    localLeave();

    if (!startWifiLibrary())
        return false;

    if (Wifi_AssocStatus() == ASSOCSTATUS_ASSOCIATED)
        Wifi_DisconnectAP();

    Wifi_InternetMode();
    // The mode changes on the ARM7: a few frames before checking it
    for (int i = 0; i < 2; i++)
        cothread_yield_irq(IRQ_VBLANK);
    for (int i = 0; i < 60 && !Wifi_LibraryModeReady(); i++)
        cothread_yield_irq(IRQ_VBLANK);
    return true;
}

// Disconnected, radio off (turned on again by startWifiLibrary())
static void stopWifi(void)
{
    if (Wifi_AssocStatus() == ASSOCSTATUS_ASSOCIATED)
        Wifi_DisconnectAP();
    stopWifiRadio();
}

static void apSsid(const Wifi_AccessPoint *ap, char *ssid)
{
    int len = strnlen(ap->ssid, WIFI_SSID_MAX);
    memcpy(ssid, ap->ssid, len);
    ssid[len] = '\0';
}

//////////////////////////////////////////////////////////////////////////////
// Connection to the saved access point

// Key in the format of Wifi_ConnectSecureAP(): WEP keys typed in hexadecimal
// (10 or 26 characters) are converted to 5 or 13 bytes
static int keyBytes(char *out, int outSize)
{
    int len = strlen(wifiSavedKey);
    if (wifiSavedSecurity == AP_SECURITY_WEP && (len == 10 || len == 26))
    {
        int bytes = fromHex(wifiSavedKey, out, outSize);
        if (bytes > 0)
            return bytes;
    }
    snprintf(out, outSize, "%s", wifiSavedKey);
    return len;
}

// Connection to connectAp (key of the saved access point)
static void startAssociation(void)
{
    Wifi_SetIP(0, 0, 0, 0, 0);
    char key[WIFI_KEY_MAX + 1];
    int keyLength = keyBytes(key, sizeof(key));
    if (connectAp.security_type == AP_SECURITY_OPEN || keyLength == 0)
        Wifi_ConnectSecureAP(&connectAp, NULL, 0);
    else
        Wifi_ConnectSecureAP(&connectAp, key, keyLength);
    connectState = WIFI_CONNECT_CONNECTING;
    connectTimer = WIFI_CONNECT_TIME;
    connectProgress = false;
    lastConnectStatus = ASSOCSTATUS_DISCONNECTED;
}

void wifiConnectSavedStart(void)
{
    connectWithConsoleSettings = false;
    if (!wifiHasSavedAccessPoint() || !startInternetMode())
    {
        connectState = WIFI_CONNECT_NOT_FOUND;
        return;
    }
    Wifi_ScanMode();
    connectState = WIFI_CONNECT_SEARCHING;
    connectTimer = WIFI_SEARCH_TIME;
}

// Console settings (Wifi_AutoConnect()), for the test without access point
// saved in the game
static void connectConsoleSettingsStart(void)
{
    connectWithConsoleSettings = true;
    if (!startInternetMode())
    {
        connectState = WIFI_CONNECT_FAILED;
        return;
    }
    Wifi_AutoConnect();
    lastConnectStatus = ASSOCSTATUS_DISCONNECTED;
    connectProgress = false;
    connectState = WIFI_CONNECT_CONNECTING;
    connectTimer = WIFI_CONNECT_TIME;
}

enum WifiConnectState wifiConnectSavedStep(void)
{
    if (connectState == WIFI_CONNECT_SEARCHING)
    {
        if (WIFI_SEARCH_TIME - connectTimer < WIFI_SEARCH_MIN_TIME)
        {
            connectTimer--;
            return connectState;
        }
        int count = Wifi_GetNumAP();
        for (int i = 0; i < count; i++)
        {
            Wifi_AccessPoint ap;
            if (Wifi_GetAPData(i, &ap) != 0)
                continue;
            char ssid[WIFI_SSID_MAX + 1];
            apSsid(&ap, ssid);
            if (strcmp(ssid, wifiSavedSsid) != 0 || !(ap.flags & WFLAG_APDATA_COMPATIBLE))
                continue;

            // Found: connect (DHCP)
            connectAp = ap;
            connectRetries = WIFI_CONNECT_RETRIES;
            startAssociation();
            return connectState;
        }
        if (--connectTimer <= 0)
        {
            stopWifi();
            connectState = WIFI_CONNECT_NOT_FOUND;
        }
    }
    else if (connectState == WIFI_CONNECT_CONNECTING)
    {
        int status = Wifi_AssocStatus();
        // The status of the previous connection (failed) can still be there
        // during the first frames: CANNOTCONNECT is taken only after a step
        // of this connection, or after a few seconds
        if (status != ASSOCSTATUS_CANNOTCONNECT && status != ASSOCSTATUS_DISCONNECTED)
        {
            lastConnectStatus = status;
            connectProgress = true;
        }
        bool cannotConnect = status == ASSOCSTATUS_CANNOTCONNECT &&
                             (connectProgress || WIFI_CONNECT_TIME - connectTimer > WIFI_STALE_STATUS_TIME);
        connectTimer--;
        if (status == ASSOCSTATUS_ASSOCIATED)
        {
            connectState = WIFI_CONNECT_CONNECTED;
        }
        else if (cannotConnect || connectTimer <= 0)
        {
            if (!connectWithConsoleSettings && connectRetries > 0)
            {
                // Some access points refuse the first attempt
                connectRetries--;
                Wifi_DisconnectAP();
                startAssociation();
            }
            else
            {
                stopWifi();
                connectState = WIFI_CONNECT_FAILED;
            }
        }
    }
    return connectState;
}

//////////////////////////////////////////////////////////////////////////////
// Access points list

void wifiScanStart(void)
{
    scanCount = 0;
    apSelected = false;
    if (!startInternetMode())
        return;
    Wifi_ScanMode();
    scanning = true;
    scanTimer = 0;
}

void wifiScanStop(void)
{
    if (!scanning)
        return;
    scanning = false;
    stopWifi();
}

bool wifiScanUpdate(void)
{
    if (!scanning || scanTimer-- > 0)
        return false;
    scanTimer = WIFI_SCAN_REFRESH;

    int oldCount = scanCount;
    scanCount = 0;
    int count = Wifi_GetNumAP();
    for (int i = 0; i < count && scanCount < WIFI_LIST_MAX; i++)
    {
        Wifi_AccessPoint ap;
        if (Wifi_GetAPData(i, &ap) != 0)
            continue;
        // Hidden networks (no name) and local multiplayer rooms
        if (ap.ssid[0] == '\0' || (ap.flags & WFLAG_APDATA_NINTENDO_TAG))
            continue;

        // Sorted: compatible first, then the strongest signal
        int pos = scanCount;
        bool compatible = ap.flags & WFLAG_APDATA_COMPATIBLE;
        while (pos > 0)
        {
            Wifi_AccessPoint *previous = &scanList[pos - 1];
            bool previousCompatible = previous->flags & WFLAG_APDATA_COMPATIBLE;
            if (previousCompatible > compatible || (previousCompatible == compatible && previous->rssi >= ap.rssi))
                break;
            scanList[pos] = *previous;
            pos--;
        }
        scanList[pos] = ap;
        scanCount++;
    }
    return scanCount != oldCount;
}

int wifiScanCount(void)
{
    return scanCount;
}

void wifiScanText(int index, char *text, int size)
{
    if (index < 0 || index >= scanCount)
    {
        text[0] = '\0';
        return;
    }
    Wifi_AccessPoint *ap = &scanList[index];
    char ssid[WIFI_SSID_MAX + 1];
    apSsid(ap, ssid);
    const char *security = ap->security_type == AP_SECURITY_OPEN ? "" : Wifi_ApSecurityTypeString(ap->security_type);
    // 26 columns in the button: name (20) and security
    snprintf(text, size, "%-20.20s %.5s", ssid, security);
}

bool wifiScanCompatible(int index)
{
    return index >= 0 && index < scanCount && (scanList[index].flags & WFLAG_APDATA_COMPATIBLE);
}

static void saveSelected(const char *key)
{
    apSsid(&selectedAp, wifiSavedSsid);
    snprintf(wifiSavedKey, sizeof(wifiSavedKey), "%s", key);
    wifiSavedSecurity = selectedAp.security_type;
    testText = "";
    testDetail = "";
}

bool wifiScanSelect(int index)
{
    if (!wifiScanCompatible(index))
        return false;
    selectedAp = scanList[index];
    apSelected = true;
    if (selectedAp.security_type == AP_SECURITY_OPEN)
    {
        saveSelected("");
        return false;
    }
    return true;
}

int wifiSelectedSecurity(void)
{
    return apSelected ? selectedAp.security_type : AP_SECURITY_OPEN;
}

static bool isHexText(const char *text)
{
    for (; *text; text++)
        if (hexValue(*text) < 0)
            return false;
    return true;
}

bool wifiSetSelectedKey(const char *key)
{
    if (!apSelected)
        return false;

    int len = strlen(key);
    bool valid;
    if (selectedAp.security_type == AP_SECURITY_WEP)
        valid = len == 5 || len == 13 || ((len == 10 || len == 26) && isHexText(key));
    else
        valid = len >= 8 && len <= 63; // WPA (DSi mode)

    if (valid)
        saveSelected(key);
    return valid;
}

//////////////////////////////////////////////////////////////////////////////
// Test

void wifiTestStart(void)
{
    wifiScanStop();
    testRunning = true;
    testText = "Connecting...";
    testDetail = "";
    if (wifiHasSavedAccessPoint())
        wifiConnectSavedStart();
    else
        connectConsoleSettingsStart();
}

void wifiSettingsUpdate(void)
{
    wifiRadioOffUpdate();

    if (!testRunning)
        return;

    // The TCP/IP stack (lwIP, DHCP) runs in its own thread: it only gets CPU
    // time when the main thread yields (like the online loop, network.c, and
    // connectToAccessPoint())
    cothread_yield();

    enum WifiConnectState state = wifiConnectSavedStep();
    if (state == WIFI_CONNECT_SEARCHING || state == WIFI_CONNECT_CONNECTING)
        return;

    testRunning = false;
    if (state == WIFI_CONNECT_CONNECTED)
        testText = "Connection successful!";
    else if (state == WIFI_CONNECT_NOT_FOUND)
        testText = "Access point not found";
    else if (connectWithConsoleSettings)
        testText = "Can't connect (console settings)";
    else if (wifiSavedSecurity == AP_SECURITY_OPEN)
        testText = "Can't connect to the access point";
    else
        testText = "Can't connect (check the key)";

    // Step where it failed (for example the access point refuses the DS:
    // association; no IP address: DHCP)
    if (state == WIFI_CONNECT_FAILED)
        testDetail = ASSOCSTATUS_STRINGS[lastConnectStatus];

    // The test only checks the connection: disconnected (the online mode
    // connects again)
    stopWifi();
    connectState = WIFI_CONNECT_IDLE;
    UpdateBottomScreenFrameCount += 8;
}

const char *wifiTestText(void)
{
    return testText;
}

const char *wifiTestDetail(void)
{
    return testDetail;
}

bool wifiTestRunning(void)
{
    return testRunning;
}
