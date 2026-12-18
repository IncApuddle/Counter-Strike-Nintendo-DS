// SPDX-License-Identifier: MIT
//
// Copyright (c) 2021-2022, Fewnity - Grégory Machefer
//
// This file is part of Counter Strike Nintendo DS Multiplayer Edition (CS:DS)

#include "main.h"
#include "ui.h"
#include "camera.h"
#include "wifiSettings.h"
#include <dswifi9.h>
#include "localplay.h"
#include "hostage.h"
#include "lang.h"
#include "movements.h"
#include "collisions.h"
#include "keyboard.h"
#include "network.h"
#include "party.h"
#include "player.h"
#include "input.h"
#include "ai.h"
#include "map.h"
#include "sounds.h"
#include "gun.h"
#include "equipment.h"
#include "grenade.h"
#include "tutorial.h"
#include "keyboard.h"
#include "draw3d.h"
#include "stats.h"
#include "debug.h"
#include "droppedGuns.h"
#include "localplay.h"
#include <dswifi9.h>
#include "localhost.h"

enum shopCategory ShopCategory = PISTOLS; // 0 pistols, 1 Heavy, 2 sgm, 3 rifles, 4 equipment, 5 grenades

// Unused (Server list)
int selectedServer = 0;
int serverListOffset = 0;

// Current selected map in the map list menu
int currentSelectionMap = DUST2;

// Is showin the map in game
bool isShowingMap = false;
// Is showing the keyboard
bool isShowingKeyBoard = false;
// Is the gamepad in left mode
bool isLeftControls = false;

// Function to call to render the menu
void (*renderFunction)();
// Function to call after closing a menu
void (*onCloseMenu)();
// Function to call after closing a menu to open the last opened menu
void (*lastOpenedMenu)();
// Have to call the onCloseMenu function?
bool haveToCallOnCloseMenu = false;
// Is the menu using the quit button?
bool useQuitButton = false;

// Palettes of the gamepad menu buttons (jump and reload icons)
static NE_Palette *controllerJumpPalette = NULL;
static NE_Palette *controllerReloadPalette = NULL;
// Number of checkbox in the menu to render
int checkBoxToShow = 0;
// Number of Slider in the menu to render
int sliderToShow = 0;
// Current controls page (settings)
int controlsPage = 0; // [0,2]
// Error text to display
char errorText[ERROR_TEXT_LENGTH];

// Dialog text
char *dialogText = "";
// Game event notification text
char gameEventNotificationText[48] = "";
// Kill notification text
char killText[33] = "";

// for debug
int trace = 0;
float debugValue1 = -1;
float debugValue2 = -1;
float debugValue3 = -1;

// Is showing the final score of the party
bool showFinalScore = false;
// 0 Kill text, 1 connection/disconnection
int notificationType = 0;
// Show ping option
bool showPing = false;
// Number of frame remaining to show the shoot friend message
int showShootFriendMessage = 0;

float cursorTransparency = 1;

void *AllocateLargestFreeBlock(size_t *Size)
{
    size_t s0, s1;
    void *p;

    s0 = ~(size_t)0 ^ (~(size_t)0 >> 1);

    while (s0 && (p = malloc(s0)) == NULL)
        s0 >>= 1;

    if (p)
        free(p);

    s1 = s0 >> 1;

    while (s1)
    {
        if ((p = malloc(s0 + s1)) != NULL)
        {
            s0 += s1;
            free(p);
        }
        s1 >>= 1;
    }

    while (s0 && (p = malloc(s0)) == NULL)
        s0 ^= s0 & -s0;

    *Size = s0;
    return p;
}

size_t GetFreeSize()
{
    size_t total = 0;
    void *pFirst = NULL;
    void *pLast = NULL;

    for (;;)
    {
        size_t largest;
        void *p = AllocateLargestFreeBlock(&largest);

        if (largest < sizeof(void *))
        {
            if (p != NULL)
                free(p);
            break;
        }

        *(void **)p = NULL;

        total += largest;

        if (pFirst == NULL)
            pFirst = p;

        if (pLast != NULL)
            *(void **)pLast = p;

        pLast = p;
    }

    while (pFirst != NULL)
    {
        void *p = *(void **)pFirst;
        free(pFirst);
        pFirst = p;
    }

    return total;
}

void SetCheckBoxToShow(int value)
{
    checkBoxToShow = value;
}

void SetSliderToShow(int value)
{
    sliderToShow = value;
}

enum shopCategory GetShopCategory()
{
    return ShopCategory;
}

/**
 * @brief  Print a long text in a box
 *
 * @param minX Left border position (in characters)
 * @param maxX Right border position (in characters)
 * @param y Top position (in lines)
 * @param text Text to print
 * @return int The number of lines printed
 */
int printLongText(int minX, int maxX, int y, char *text)
{
    // TempText is a line of text (+2: the space after the last word and the
    // end of the string, the old size could be overflowed by 2 bytes)
    char tempText[maxX - minX + 2];
    tempText[0] = '\0';

    // Translation (the parts are printed with NE_TextPrint(): already translated)
    const char *translated = TR(text);

    // Store the text in ptrText to avoid modifying the original text (because of strtok)
    char ptrText[strlen(translated) + 1];
    strcpy(ptrText, translated);

    // Cut the text every spaces
    char *ptr = strtok(ptrText, " ");
    int currentLine = 0;
    // While there is still text to cut
    while (ptr != NULL)
    {
        // If the tempText with the next word to add is too long, print the tempText and start a new line
        int TempTextLen = strlen(tempText);
        if (TempTextLen > 0 && TempTextLen + 1 + strlen(ptr) > maxX - minX)
        {
            // Get the middle positon of the text in the box
            int fixedXPos = centerPositionOfAText(minX, maxX, TempTextLen);
            NE_TextPrint(0,                          // Font slot
                         fixedXPos, y + currentLine, // Coordinates x(column), y(row)
                         NE_White,                   // Color
                         tempText);

            for (int i = 0; i < TempTextLen; i++)
                tempText[i] = '\0';

            currentLine++;
        }

        // Copy the next word to print in the tempText variable
        // The word is not used as a format: a word like "100%" made sprintf()
        // read the memory after the text as format (with BlocksDS this froze
        // the game in the settings menu during online games).
        snprintf(tempText + strlen(tempText), sizeof(tempText) - strlen(tempText), "%s ", ptr);

        // Check for a new word
        ptr = strtok(NULL, " ");
    }

    // Print the last line
    int fixedXPos = centerPositionOfAText(minX, maxX, strlen(tempText));
    NE_TextPrint(0,                          // Font slot
                 fixedXPos, y + currentLine, // Coordinates x(column), y(row)
                 NE_White,                   // Color
                 tempText);

    return currentLine + 1;
}

/**
 * @brief Print a long text in a box
 *
 * @param minX Left border position (in characters)
 * @param maxX Right border position (in characters)
 * @param y Top position (in lines)
 * @param text Text to print
 * @return int The number of lines printed
 */
int printLongConstChar(int minX, int maxX, int y, const char *text)
{
    return printLongText(minX, maxX, y, (char *)text);
}

/**
 * @brief Get the middle positon of a text in a box
 *
 * @param xMin Left border position (in characters)
 * @param xMax Right border position (in characters)
 * @param textLength Text length (in characters)
 * @return int The middle position of the text (in characters)
 */
int centerPositionOfAText(int xMin, int xMax, int textLength)
{
    return xMin + ceil((xMax - xMin) / 2.0) - floor(textLength / 2.0);
}

/**
 * @brief Set dialog text
 *
 * @param text
 */
void setDialogText(char *text)
{
    // Copy the text to another text variable
    dialogText = text;
}

/**
 * @brief Draw the dialog box
 *
 */
void showDialog()
{
    // If the text is not empty and a menu is not on the top screen
    if (strlen(dialogText) > 0 && !isShowingKeyBoard && !isShowingMap)
    {
        NE_PolyFormat(31, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
        int ligneCount = printLongText(1, 30, 1, dialogText);
        NE_PolyFormat(20, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
        NE_2DDrawQuad(0, 0, 256, (ligneCount + 2) * 8, 1, RGB15(0, 0, 0));
    }
}

/**
 * @brief  To call before changing the menu
 *
 * @param menuToShow Menu to show
 */
void startChangeMenu(enum UiMenu menuToShow)
{
    // Reset UI
    SetButtonToShow(0);
    SetCheckBoxToShow(0);
    SetSliderToShow(0);
    isShowingKeyBoard = false;

    // Call the on close function
    if (haveToCallOnCloseMenu)
    {
        haveToCallOnCloseMenu = false;
        onCloseMenu();
    }

    // Re enable all buttons
    for (int i = 0; i < ButtonCount; i++)
    {
        AllButtons[i].isHidden = false;
    }

    // Set current menu
    currentMenu = menuToShow;

    // Refresh the screen
    UpdateBottomScreenFrameCount += 8;
}

/**
 * @brief Open a menu
 *
 * @param menuId Menu id to open
 */
void ChangeMenu(int menuId)
{
    // call the function to init the menu
    if (menuId == GAME)
    {
        initGameMenu();
    }
    else if (menuId == SCORE_BOARD) // Score board screen
    {
        initScoreMenu();
    }
    else if (menuId == SHOPCATEGORIES) // Shop categories
    {
        initShopCategoriesMenu();
    }
    else if (menuId == SETTINGS) // Settings menu
    {
        initSettingsMenu();
    }
    else if (menuId == GENERAL_SETTINGS) // Settings > General
    {
        initGeneralSettingsMenu();
    }
    else if (menuId == NETWORK_SETTINGS) // Settings > Network
    {
        initNetworkSettingsMenu();
    }
    else if (menuId == WIFI_SCAN) // Settings > Network > Search
    {
        initWifiScanMenu();
    }
    else if (menuId == WIFI_KEY) // Settings > Network > key
    {
        initWifiKeyMenu();
    }
    else if (menuId == QUIT) // Quit menu
    {
        initQuitMenu();
    }
    else if (menuId == SHOP) // SHOP
    {
        initShopMenu();
    }
    else if (menuId == CONTROLLER) // Game pad menu
    {
        initControllerMenu();
    }
    else if (menuId == MAIN) // Main menu
    {
        initMainMenu();
    }
    else if (menuId == CHANGENAME) // Change name menu
    {
        initChangeNameMenu();
    }
    else if (menuId == CHAT) // Online chat
    {
        initChatMenu();
    }
    else if (menuId == CONTROLSSETTINGS) // Controls settings
    {
        initControlsSettingsMenu();
    }
    else if (menuId == CONTROLSCHANGE) // Controls customization
    {
        initControlsChangeMenu();
    }
    else if (menuId == MAP_SELECTION_IMAGE)
    {
        initSelectionMapImageMenu();
    }
    else if (menuId == MAP_SELECTION_LIST)
    {
        initSelectionMapListMenu();
    }
    else if (menuId == PARTY_MODE_SELECTION_LIST)
    {
    }
    else if (menuId == FINAL_SCORE)
    {
        initFinalScoreMenu();
    }
    else if (menuId == JOIN_CREATE_PARTY)
    {
        initJoinCreatePartyMenu();
    }
    else if (menuId == ENTER_CODE)
    {
        initEnterCodeMenu();
    }
    else if (menuId == ENTER_IP)
    {
        initEnterIPMenu();
    }
    else if (menuId == AI_Set)
    {
        initEnterIPMenu();
    }
    else if (menuId == TOUCH_SETTINGS)
    {
        initTouchSettingsMenu();
    }
    else if (menuId == VOTE_MODE)
    {
        initVoteModeMenu();
    }
    else if (menuId == LOCAL_ROOMS)
    {
        initLocalRoomsMenu();
    }
    else if (menuId == LOCAL_LOBBY_MENU)
    {
        initLocalLobbyMenu();
    }
}

/**
 * @brief Open the shop category
 *
 * @param categoryId
 */
void OpenShopCategory(int categoryId)
{
    SetSelectedGunShop(-1);
    ShopCategory = categoryId;
    initShopMenu();
    ChangeShopElement(0);
}

/**
 * @brief Disable or enable the map
 *
 */
void changeMapState()
{
    isShowingMap = !isShowingMap;
    ForceUpdateLookRotation(localPlayer->cameraAngle);
}

/**
 * @brief Close the map
 *
 */
void closeMap()
{
    isShowingMap = false;
}

/**
 * @brief Buy a weapon (In online the game will send a packet to the server)
 *
 * @param unused
 */
void BuyWeapon(int unused)
{
    PlayBasicSound(SFX_KEYBOARD_SOUND);
    DisableAim();
    if (Connection != OFFLINE)
    {
        SetSendBuyWeapon(true);
    }
    else
    {
        buyGun();
    }
}

/**
 * @brief Change the selected element in the shop
 *
 * @param Left
 */
void ChangeShopElement(int Left)
{
    int Selected = GetSelectedGunShop();
    bool FoundNewGun = false;
    int FirstGunFound = -1;
    if (Left == 0)
    {
        // Go to the next element of the same category and team
        for (int i = 0; i < GunCount + equipementCount + shopGrenadeCount; i++)
        {
            if ((ShopCategory < EQUIPMENT && i < GunCount && (AllGuns[i].gunCategory == ShopCategory && (AllPlayers[0].Team == AllGuns[i].team || AllGuns[i].team == -1))) || (ShopCategory == GRENADES && i >= GunCount && i < GunCount + shopGrenadeCount && (AllPlayers[0].Team == GetAllGrenades()[i - GunCount].team || GetAllGrenades()[i - GunCount].team == -1)) || (ShopCategory == EQUIPMENT && i >= GunCount + shopGrenadeCount && !allEquipments[i - GunCount - shopGrenadeCount].isHided && (AllPlayers[0].Team == allEquipments[i - GunCount - shopGrenadeCount].team || allEquipments[i - GunCount - shopGrenadeCount].team == -1)))
            {
                if (FirstGunFound == -1)
                    FirstGunFound = i;

                if (i > Selected)
                {
                    Selected = i;
                    FoundNewGun = true;
                    break;
                }
            }
        }
    }
    else
    {
        // Go to the next element of the same category and team
        for (int i = GunCount + equipementCount + shopGrenadeCount - 1; i > -1; i--)
        {
            if ((ShopCategory < EQUIPMENT && i < GunCount && (AllGuns[i].gunCategory == ShopCategory && (AllPlayers[0].Team == AllGuns[i].team || AllGuns[i].team == -1))) || (ShopCategory == GRENADES && i >= GunCount && i < GunCount + shopGrenadeCount && (AllPlayers[0].Team == GetAllGrenades()[i - GunCount].team || GetAllGrenades()[i - GunCount].team == -1)) || (ShopCategory == EQUIPMENT && i >= GunCount + shopGrenadeCount && !allEquipments[i - GunCount - shopGrenadeCount].isHided && (AllPlayers[0].Team == allEquipments[i - GunCount - shopGrenadeCount].team || allEquipments[i - GunCount - shopGrenadeCount].team == -1)))
            {
                if (FirstGunFound == -1)
                    FirstGunFound = i;

                if (i < Selected)
                {
                    Selected = i;
                    FoundNewGun = true;
                    break;
                }
            }
        }
    }

    if (!FoundNewGun)
        Selected = FirstGunFound;

    // Update the texture (loaded during the vertical blank, no blinking)
    if (ShopCategory < EQUIPMENT)
        CS_TextureLoadDeferredBottom(&BottomScreenSpritesMaterials[6], &Palettes[10], AllGuns[Selected].texture, 1);
    else if (ShopCategory == GRENADES)
        CS_TextureLoadDeferredBottom(&BottomScreenSpritesMaterials[6], &Palettes[10], GetAllGrenades()[Selected - GunCount].texture, 1);
    else if (ShopCategory == EQUIPMENT)
        CS_TextureLoadDeferredBottom(&BottomScreenSpritesMaterials[6], &Palettes[10], allEquipments[Selected - GunCount - shopGrenadeCount].texture, 1);

    SetSelectedGunShop(Selected);

    // Refresh the screen
    SetUpdateBottomScreenOneFrame(4);
}

void AskGameMode()
{
    if (allMaps[currentSelectionMap].forcePartyMode == -1)
    {
        initPartyModeSelectionMenu();
    }
    else
    {
        StartSinglePlayer(allMaps[currentSelectionMap].forcePartyMode);
    }
}

/**
 * @brief Change map in the map selection screen
 *
 * @param Left
 */
void ChangeMap(int Left)
{
    if (Left == 0)
    {
        currentSelectionMap++;
        if (currentSelectionMap == MAP_COUNT)
            currentSelectionMap = 0;
    }
    else
    {
        currentSelectionMap--;
        if (currentSelectionMap == -1)
            currentSelectionMap = MAP_COUNT - 1;
    }

    MapImgToLoad = currentSelectionMap;

    // Update texture (loaded during the vertical blank, no blinking)
    CS_TextureLoadDeferredBottom(&BottomScreenSpritesMaterials[6], &Palettes[10], allMaps[currentSelectionMap].image, 1);
}

void setQuitButton(bool value)
{
    useQuitButton = value;
    // Set button sprite
    NE_SpriteVisible(BottomScreenSprites[0], value);
}

/**
 * @brief Set local player team (In online the game will send a packet to the server)
 *
 * @param i
 */
void SetTeam(int i)
{
    if (applyRules)
    {
        AllPlayers[0].Team = i;
        UpdateBottomScreenFrameCount += 8;
    }
    else if (!applyRules)
    {
        SetWaitForTeamResponse(true);
        AllButtons[1].isHidden = true;
        AllButtons[2].isHidden = true;
        SetTempTeam(i);
        SetSendTeam(true);
    }
}

/**
 * @brief Change the controls page in the settings controls menu
 *
 * @param isLeft
 */
void changeControlsPage(int isLeft)
{
    if (!isLeft)
    {
        controlsPage++;
        if (controlsPage == CONTROLS_PAGE_COUNT)
        {
            controlsPage = 0;
        }
    }
    else
    {
        controlsPage--;
        if (controlsPage == -1)
        {
            controlsPage = CONTROLS_PAGE_COUNT - 1;
        }
    }
    // Refresh the menu
    initControlsChangeMenu();
}

/**
 * @brief Show party event notification
 *
 * @param event Event type see TextEnum in ui.h
 */
void showPartyEventText(int event)
{
    if (event == TERRORISTS_WIN)
    {
        snprintf(gameEventNotificationText, sizeof(gameEventNotificationText), "%s", TR("Terrorists win"));
        PlayBasicSound(SFX_TERRORISTSWIN);
    }
    else if (event == COUNTER_TERRORISTS_WIN)
    {
        snprintf(gameEventNotificationText, sizeof(gameEventNotificationText), "%s", TR("Counter-Terrorists win"));
        PlayBasicSound(SFX_COUNTERTERRORISTWIN);
    }
    else if (event == BOMB_PLANTED)
    {
        snprintf(gameEventNotificationText, sizeof(gameEventNotificationText), "%s", TR("Bomb has been planted"));
        PlayBasicSound(SFX_BOMBHASBEENPLANTED);
    }
    else if (event == BOMB_DEFUSED)
    {
        snprintf(gameEventNotificationText, sizeof(gameEventNotificationText), "%s", TR("Bomb has been defused"));
        PlayBasicSound(SFX_BOMBHASBEENDEFUSED);
    }
    else if (event == HOSTAGE_RESCUED_TEXT)
    {
        snprintf(gameEventNotificationText, sizeof(gameEventNotificationText), "%s", TR("Hostage has been rescued"));
        PlayBasicSound(SFX_COUNTERTERRORISTWIN);
    }

    // Set the timer
    textToShowTimer = 360; // 6sec * 60 frames
}

/**
 * @brief Show party event notification
 *
 * @param event Event type see TextEnum in ui.h
 */
void showTopKillPlayer()
{
    for (int i = 0; i < MaxPlayer; i++)
    {
        if (AllPlayers[i].KillCount == TopKill)
        {
            sprintf(killText, "TThe player {%d%s {hhas won", (int)AllPlayers[i].Team, AllPlayers[i].name);

            KillTextShowTimer = 560;
            notificationType = 0;
        }
    }   
}

/**
 * @brief Show kill text between two players
 *
 * @param killerIndex Killer index
 * @param deadPlayerIndex Dead player index
 */
void showKillText(int killerIndex, int deadPlayerIndex)
{
    // End of a Deathmatch / GunGame: the players stay until the final score
    // and can still kill, the text of the winner (showTopKillPlayer()) is
    // kept (it was replaced by the kill texts)
    if (roundState == END && currentPartyMode >= 3)
        return;

    sprintf(killText, "{%d%s {2killed {%d%s", (int)AllPlayers[killerIndex].Team, AllPlayers[killerIndex].name, (int)AllPlayers[deadPlayerIndex].Team, AllPlayers[deadPlayerIndex].name);

    KillTextShowTimer = 240;
    notificationType = 0;
}

/**
 * @brief Show "<player> picked up a hostage" (like the kill texts)
 *
 * @param playerIndex Carrier index
 */
void showHostagePickedText(int playerIndex)
{
    if (playerIndex < 0 || playerIndex >= MaxPlayer || AllPlayers[playerIndex].Id == UNUSED)
        return;

    snprintf(killText, sizeof(killText), "{%d%s {2%s", (int)AllPlayers[playerIndex].Team, AllPlayers[playerIndex].name, TR("picked up a hostage"));

    KillTextShowTimer = 240;
    notificationType = 0;
}

/**
 * @brief Show connected notification
 *
 * @param connectedPlayerIndex Player index
 */
void showConnectedText(int connectedPlayerIndex)
{
    snprintf(killText, sizeof(killText), TR("%s connected"), AllPlayers[connectedPlayerIndex].name);

    KillTextShowTimer = 240;
    notificationType = 1;
}

/**
 * @brief Show disconnected notification
 *
 * @param disconnectedPlayerIndex Player index
 */
void showDisconnectedText(int disconnectedPlayerIndex)
{
    snprintf(killText, sizeof(killText), TR("%s disconnected"), AllPlayers[disconnectedPlayerIndex].name);

    KillTextShowTimer = 240;
    notificationType = 1;
}

/**
 * @brief Start input scan for the controls menu
 *
 * @param inputIndex Input index to scan
 */
void startScanForInput(int inputIndex)
{
    stopScanForInput();

    if (inputs[inputIndex].value != -1) // Unassign input
    {
        inputs[inputIndex].value = -1;
        inputs[inputIndex].nameIndex = 12;
    }
    else if (inputs[inputIndex].nameIndex != 13) // if the input to scan is not in scan mode, start scan for it
    {
        scanForInput = true;
        currentInputScanned = inputIndex;
        inputs[inputIndex].nameIndex = 13;
    }
}

/**
 * @brief Stop input scan for the controls menu
 *
 */
void stopScanForInput()
{
    // Disable current scanning input
    if (inputs[currentInputScanned].nameIndex == 14 || inputs[currentInputScanned].nameIndex == 13)
    {
        inputs[currentInputScanned].nameIndex = 12;
    }

    scanForInput = false;
}

/**
 * @brief Set keyboard mode button text
 *
 */
void updateKeyboardModeButton()
{
    if (isAzerty)
    {
        AllButtons[2].text = "Azerty";
    }
    else
    {
        AllButtons[2].text = "Qwerty";
    }
}

// Error shown under the key of an access point (Settings > Network)
static const char *wifiKeyMessage = "";

/**
 * @brief Draw keyboard
 *
 */
void drawKeyboardInput()
{
    NE_2DDrawQuad(0, 0, ScreenWidth, ScreenHeightFixed, 3, RGB15(3, 3, 3)); // Background
    if (currentMenu == CHANGENAME)
    {
        TextPrint(0,        // Font slot
                     11, 2,    // Coordinates x(column), y(row)
                     NE_White, // Color
                     "Change name");

        char editedName[21];

        sprintf(editedName, "%s", tempText);

        int nameLength = strlen(editedName);
        for (int i = nameLength; i < maxInputLength; i++)
        {
            sprintf(editedName + nameLength, "_");
            nameLength++;
        }

        TextPrint(0,        // Font slot
                     10, 12,   // Coordinates x(column), y(row)
                     NE_White, // Color
                     editedName);
    }
    else if (currentMenu == ENTER_CODE)
    {
        TextPrint(0,        // Font slot
                     11, 2,    // Coordinates x(column), y(row)
                     NE_White, // Color
                     "Enter code");

        char code[21];

        sprintf(code, "%s", tempText);

        int codeLength = strlen(code);
        for (int i = codeLength; i < maxInputLength; i++)
        {
            sprintf(code + codeLength, "_");
            codeLength++;
        }

        TextPrint(0,        // Font slot
                     14, 12,   // Coordinates x(column), y(row)
                     NE_White, // Color
                     code);
    }
    else if (currentMenu == ENTER_IP)
    {
        TextPrint(0,        // Font slot
                     12, 2,    // Coordinates x(column), y(row)
                     NE_White, // Color
                     "Enter IP");

        char ChengedIP[21];

        sprintf(ChengedIP, "%s", tempText);

        int IPLength = strlen(ChengedIP);
        for (int i = IPLength; i < maxInputLength; i++)
        {
            sprintf(ChengedIP + IPLength, "_");
            IPLength++;
        }

        TextPrint(0,        // Font slot
                     9, 12,   // Coordinates x(column), y(row)
                     NE_White, // Color
                     ChengedIP);
    }
    else if (currentMenu == WIFI_KEY) // Key of an access point
    {
        TextPrint(0, 9, 2, NE_White, "Enter the key");

        // 2 lines of 30 characters (64 characters max)
        char line[31];
        snprintf(line, sizeof(line), "%.30s", tempText);
        NE_TextPrint(0, 1, 10, NE_White, line);
        if (strlen(tempText) > 30)
        {
            snprintf(line, sizeof(line), "%.30s", tempText + 30);
            NE_TextPrint(0, 1, 11, NE_White, line);
        }
        if (strlen(tempText) > 60)
            NE_TextPrint(0, 1, 12, NE_White, tempText + 60);

        if (wifiSelectedSecurity() == AP_SECURITY_WEP)
            printLongText(1, 31, 15, "WEP: 5 or 13 characters or 10 or 26 hexadecimal digits");
        else
            printLongText(1, 31, 15, "WPA: 8 to 63 characters");

        if (wifiKeyMessage[0] != '\0')
            printLongText(1, 31, 19, (char *)wifiKeyMessage);
    }
}

/**
 * @brief Draw the signal of the local game (4 bars, like the DS menu)
 *
 * Only 2D quads (no texture): 5 to 9 quads per frame.
 */
static void drawLocalSignal(void)
{
    int bars = localSignalBars();
    if (bars < 0)
        return;

    const int right = 254;
    const int bottom = 11;
    const int barWidth = 3;
    const int gap = 1;
    const int left = right - 4 * barWidth - 3 * gap;

    // Background
    NE_PolyFormat(13, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
    NE_2DDrawQuad(left - 2, 0, right + 1, bottom + 2, 1, RGB15(3, 3, 3));
    NE_PolyFormat(31, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);

    for (int i = 0; i < 4; i++)
    {
        int x = left + i * (barWidth + gap);
        int height = 3 + i * 2; // 3, 5, 7, 9
        u32 color;
        if (bars == 0)
            color = (i == 0) ? RGB15(31, 0, 0) : RGB15(8, 2, 2); // No signal
        else if (i < bars)
            color = RGB15(31, 31, 31);
        else
            color = RGB15(8, 8, 8);
        NE_2DDrawQuad(x, bottom - height, x + barWidth, bottom, 1, color);
    }
}

/**
 * @brief Draw top screen
 *
 */
void drawTopScreenUI()
{
    Player *selectPlayer = &AllPlayers[CurrentCameraPlayer];

    // Set view in 2D mode
    NE_2DViewInit();

    // Only for debug
    int TextYOffset = 0;
    if (!isDebugTopScreen)
        TextYOffset = -3;

    for (int i = 1; i < MaxPlayer; i++)
        if (AllPlayers[i].mapVisivilityTimer > 0)
            AllPlayers[i].mapVisivilityTimer--;

    if (isShowingKeyBoard)
    {
        drawKeyboardInput();
    }
    else if (isShowingMap)
    {
        NE_2DDrawQuad(0, 0, ScreenWidth, ScreenHeightFixed, 3, RGB15(0, 0, 0)); // Background

        // Calculate map position
        float mapXPos = map(selectPlayer->position.x, -46, 57.5, -170, 170);
        float mapYPos = map(selectPlayer->position.z, -41, 67, -177, 177);

        // Set map position and draw sprite
        NE_SpriteSetPos(TopScreenSprites[1], ScreenCenterWidth - 170 / 2 + ((mapXPos * zWithoutYForMap - 3.5) - (mapYPos * xWithoutYForMap - 2)) / 2, ScreenCenterHeight - 177 / 2 + (mapYPos * zWithoutYForMap + mapXPos * xWithoutYForMap) / 2);
        NE_SpriteSetRot(TopScreenSprites[1], (int)selectPlayer->Angle);
        NE_SpriteDraw(TopScreenSprites[1]);

        for (int i = 1; i < MaxPlayer; i++)
        {
            // Draw other player if he is alive, visible or in the same team as the local player or if the local player is dead in a cusual party mode
            if (AllPlayers[i].Id != UNUSED && AllPlayers[i].Team != SPECTATOR && !AllPlayers[i].IsDead && (AllPlayers[i].Team == localPlayer->Team || AllPlayers[i].mapVisivilityTimer > 0 || (currentPartyMode == 1 && localPlayer->IsDead)))
            {
                // Calculate other players points
                float xPos2 = map(AllPlayers[i].position.x, -46, 57.5, -170, 170);
                float ypos2 = map(AllPlayers[i].position.z, -41, 67, -177, 177);
                float xPoint = ScreenCenterWidth - ((xPos2 - mapXPos) * zWithoutYForMap + (ypos2 - mapYPos) * -xWithoutYForMap) / 2.0;
                float yPoint = ScreenCenterHeight + ((ypos2 - mapYPos) * -zWithoutYForMap + (xPos2 - mapXPos) * -xWithoutYForMap) / 2.0;
                float finalXPoint1 = xPoint - 4, finalYPoint1 = yPoint - 2;
                float finalXPoint2 = xPoint + 2, finalYPoint2 = yPoint + 4;

                // Set point color and draw it
                if (AllPlayers[i].Team == AllPlayers[0].Team)
                    CS_2DDrawTexturedQuadColor(finalXPoint1, finalYPoint1, finalXPoint2, finalYPoint2, 1, BottomScreenSpritesMaterials[2], RGB15(0, 31, 31)); // Friends points
                else
                    CS_2DDrawTexturedQuadColor(finalXPoint1, finalYPoint1, finalXPoint2, finalYPoint2, 1, BottomScreenSpritesMaterials[2], RGB15(31, 0, 0)); // Enemies points
            }
        }

        if (bombDropped)
        {
            float bombXPos = map(droppedBombPositionAndRotation.x, -46, 57.5, -170, 170);
            float bombYpos = map(droppedBombPositionAndRotation.z, -41, 67, -177, 177);
            float bombXPoint = ScreenCenterWidth - ((bombXPos - mapXPos) * zWithoutYForMap + (bombYpos - mapYPos) * -xWithoutYForMap) / 2.0;
            float bombYPoint = ScreenCenterHeight + ((bombYpos - mapYPos) * -zWithoutYForMap + (bombXPos - mapXPos) * -xWithoutYForMap) / 2.0;
            float bombFinalXPoint1 = bombXPoint - 4, bombFinalYPoint1 = bombYPoint - 2;
            float bombFinalXPoint2 = bombXPoint + 4, bombFinalYPoint2 = bombYPoint + 4;

            CS_2DDrawTexturedQuadColor(bombFinalXPoint1, bombFinalYPoint1, bombFinalXPoint2, bombFinalYPoint2, 1, TopScreenSpritesMaterials[5], RGB15(31, 0, 0)); // Bomb
        }

        CS_2DDrawTexturedQuadColor(ScreenCenterWidth - 4, ScreenCenterHeight - 2, ScreenCenterWidth + 2, ScreenCenterHeight + 4, 1, BottomScreenSpritesMaterials[2], RGB15(0, 31, 0)); // Background
    }
    else
    {
        // Draw teams indicators
        if (!isInTutorial && currentMap != TUTORIAL)
        {
            int counterCount = 0;
            int terroristCount = 0;
            for (int i = 0; i < MaxPlayer; i++)
            {
                if (AllPlayers[i].Team == SPECTATOR || AllPlayers[i].Id == UNUSED)
                    continue;

                // Add an offset (right or left position for the point)
                int xoffset = 28 + terroristCount * 8;

                // Set grey color for dead players
                int color = ColorTerroristsTeam;
                if (AllPlayers[i].Team == COUNTERTERRORISTS)
                {
                    color = ColorCounterTeam;
                    xoffset = -32 + counterCount * -8;
                    counterCount++;
                }
                else
                {
                    terroristCount++;
                }

                // If the player is dead, set the color to grey
                if (AllPlayers[i].IsDead)
                    color = RGB15(7, 7, 7);

                // Draw point
                NE_2DDrawQuad(ScreenCenterWidth + xoffset, 4, ScreenCenterWidth + 3 + xoffset, 7, 1, color);
                NE_2DDrawQuad(ScreenCenterWidth - 1 + xoffset, 5, ScreenCenterWidth - 1 + 5 + xoffset, 6, 1, color);
                NE_2DDrawQuad(ScreenCenterWidth + 1 + xoffset, 3, ScreenCenterWidth + 2 + xoffset, 8, 1, color);
            }
        }

        // if (true)
        if (isDebugTopScreen)
        {
            // DEBUG show player position
            char PositionText[30];
            sprintf(PositionText, "%f %f %f", localPlayer->position.x, localPlayer->position.y, localPlayer->position.z);
            TextPrint(0,        // Font slot
                         1, 0,     // Coordinates x(column), y(row)
                         NE_White, // Color
                         PositionText);

            // DEBUG show CPU usage
            char CPU[40];

            // sprintf(CPU, "CPU: %d%%, Mem: %d%%", NE_GetCPUPercent(), NE_TextureFreeMemPercent());
            // sprintf(CPU, "%0.3f %0.3f %0.3f", debugValue1, debugValue2, debugValue3);
            // sprintf(CPU, "FREE MEM %d", GetFreeSize());
            sprintf(CPU, "CON %d", Connection);
            // sprintf(CPU, "%0.3f %0.3f %0.3f", debugValue1, debugValue2, debugValue3);
            //  sprintf(CPU, "%d %d", AllGuns[selectPlayer->AllGunsInInventory[selectPlayer->currentGunInInventory]].isDualGun, selectPlayer->AllGunsInInventory[selectPlayer->currentGunInInventory]);

            TextPrint(0,        // Font slot
                         1, 1,     // Coordinates x(column), y(row)
                         NE_White, // Color
                         CPU);

            char CPU2[120] = "";
            for (int i = 0; i < MaxPlayer; i++)
            {
                sprintf(CPU2 + strlen(CPU2), "%s %d %d\n", AllPlayers[i].name, AllPlayers[i].Health, AllPlayers[i].armor);
                //  sprintf(CPU2 + strlen(CPU2), "%s %d %d\n", AllPlayers[i].name, AllPlayers[i].Health, AllPlayers[i].armor);
                // sprintf(CPU2 + strlen(CPU2), "%s t%d i%d i%d\n", AllPlayers[i].name, AllPlayers[i].Team, AllPlayers[i].Id, AllPlayers[i].client.id);
                // sprintf(CPU2 + strlen(CPU2), "%s %d %d\n", AllPlayers[i].name, AllPlayers[i].target, AllPlayers[i].lastSeenTarget);
            }

            TextPrint(0,        // Font slot
                         0, 9,     // Coordinates x(column), y(row)
                         NE_White, // Color
                         CPU2);

            // DEBUG show map zone to show
            char Occlusion[20];
            sprintf(Occlusion, "Zone to show: ");
            for (int i = 0; i < allMaps[currentMap].AllZones[localPlayer->CurrentOcclusionZone].ZoneCount; i++)
                sprintf(Occlusion + strlen(Occlusion), "%d ", allMaps[currentMap].AllZones[localPlayer->CurrentOcclusionZone].visibleMapPart[i]);

            TextPrint(0,        // Font slot
                         1, 2,     // Coordinates x(column), y(row)
                         NE_White, // Color
                         Occlusion);
        }

        if (!BombPlanted)
        {
            // Also shown when the player is dead (spectator, like in CS)
            if (!allPartyModes[currentPartyMode].infiniteTimer && !partyFinished)
            {
                char Timer[30];
                int timerXOffset = 0;
                // Online warm up (votes). Not in local multiplayer games (no
                // votes, Deathmatch and GunGame are always in this state)
                if (roundState == TRAINING && Connection != OFFLINE && Connection != LOCAL_GAME)
                {
                    {
                        const char *forceLaunchText = TR("Please VOTE in the menu BELOW.");
                        int backgroundSize = strlen(forceLaunchText) * 8;
                        int backgroundOffset = 8; // 1*8
                        NE_PolyFormat(13, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
                        NE_2DDrawQuad(backgroundOffset - 1, (6 + TextYOffset) * 8 - 1, backgroundOffset + backgroundSize, (7 + TextYOffset) * 8 + 1, 1, RGB15(3, 3, 3));
                        NE_PolyFormat(31, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);

                        TextPrint(0,                  // Font slot
                                     1, 6 + TextYOffset, // Coordinates x(column), y(row)
                                     NE_White,           // Color
                                     forceLaunchText);
                    }

                    snprintf(Timer, sizeof(Timer), "%s", TR("Waiting for players "));

                    NE_PolyFormat(13, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
                    NE_2DDrawQuad(ScreenCenterWidth - 105, 8, ScreenCenterWidth + 104, 16, 1, RGB15(3, 3, 3));
                    NE_PolyFormat(31, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
                    timerXOffset = 10;
                }
                else
                {
                    NE_PolyFormat(13, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
                    NE_2DDrawQuad(ScreenCenterWidth - 25, 8, ScreenCenterWidth + 24, 16, 1, RGB15(3, 3, 3));
                    NE_PolyFormat(31, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
                    strncpy(Timer, "", 30);
                }

                // Show party timer if bomb is not planted
                sprintf(Timer + strlen(Timer), "%02d::%02d", PartyMinutes, PartySeconds);

                if (isDebugTopScreen)
                    sprintf(Timer + strlen(Timer), " State: %d", roundState);

                TextPrint(0,                                  // Font slot
                             13 - timerXOffset, 4 + TextYOffset, // Coordinates x(column), y(row)
                             NE_White,                           // Color
                             Timer);
            }

            // Show planting bomb animation
            if (localPlayer->bombTimer < bombPlantingTime && localPlayer->bombTimer > 0 && !localPlayer->IsDead)
            {
                // Draw Background
                NE_PolyFormat(20, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
                NE_2DDrawQuad(ScreenWidthDivided4, 155, ScreenWidth - mapInt(localPlayer->bombTimer, -2, bombPlantingTime - 0, ScreenWidthDivided4 * 3, ScreenWidthDivided4), 170, 1, RGB15(3, 3, 3));
                NE_PolyFormat(24, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
                NE_2DDrawQuad(84, 140, 176, 155, 1, RGB15(3, 3, 3));
                NE_PolyFormat(31, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);

                // Show planting text
                char plantingText[24];
                snprintf(plantingText, sizeof(plantingText), "%s", TR("Planting..."));
                TextPrint(0,        // Font slot
                             11, 18,   // Coordinates x(column), y(row)
                             NE_White, // Color
                             plantingText);
            }
        }
        else
        {
            // Show defusing bomb animation
            if (localPlayer->bombTimer < getDefuseTime(localPlayer) && localPlayer->bombTimer > 0 && !localPlayer->IsDead)
            {
                // Draw Background
                NE_PolyFormat(20, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
                NE_2DDrawQuad(ScreenWidthDivided4, 155, ScreenWidth - mapInt(localPlayer->bombTimer, -2, getDefuseTime(localPlayer), ScreenWidth / 4 * 3, ScreenWidthDivided4), 170, 1, RGB15(3, 3, 3));
                NE_PolyFormat(24, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
                NE_2DDrawQuad(84, 140, 176, 155, 1, RGB15(3, 3, 3));
                NE_PolyFormat(31, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);

                // Show defusing text
                char defusingText[24];
                snprintf(defusingText, sizeof(defusingText), "%s", TR("Defusing..."));
                TextPrint(0,        // Font slot
                             11, 18,   // Coordinates x(column), y(row)
                             NE_White, // Color
                             defusingText);
            }
        }

        // Hostages: pick up bar, carrying text
        HostagesDrawUI();

        if (!allPartyModes[currentPartyMode].noScore)
        {
            NE_PolyFormat(13, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
            NE_2DDrawQuad(ScreenCenterWidth - 25, 0, ScreenCenterWidth + 24, 8, 1, RGB15(3, 3, 3));
            NE_PolyFormat(31, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
            // Show party score
            char PartyScore[15];
            //  CountersT score
            sprintf(PartyScore, "%02d  ", CounterScore);

            TextPrint(0,                   // Font slot
                         13, 3 + TextYOffset, // Coordinates x(column), y(row)
                         ColorCounterTeam,    // Color
                         PartyScore);

            // Terrosists score
            sprintf(PartyScore, "%02d", TerroristsScore);

            TextPrint(0,                   // Font slot
                         17, 3 + TextYOffset, // Coordinates x(column), y(row)
                         ColorTerroristsTeam, // Color
                         PartyScore);
        }

        if (Connection != OFFLINE && showPing)
        {
            char PING[8];
            sprintf(PING, "Ping %d", ping);
            // DEBUG for player show ping
            int backgroundSize = strlen(PING) * 8;
            int backgroundOffset = 0; // 1 * 8
            NE_PolyFormat(13, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
            NE_2DDrawQuad(backgroundOffset, 0, backgroundOffset + backgroundSize, (1) * 8 + 1, 1, RGB15(3, 3, 3));
            NE_PolyFormat(31, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);

            TextPrint(0,        // Font slot
                         0, 0,     // Coordinates x(column), y(row)
                         NE_White, // Color
                         PING);
        }

        // Signal of the local game (antenna, top right corner)
        drawLocalSignal();

        // Show event text
        if (textToShowTimer > 0)
        {
            int backgroundSize = strlen(gameEventNotificationText) * 8;
            int backgroundOffset = 1;
            NE_PolyFormat(13, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
            NE_2DDrawQuad(backgroundOffset, (7 + TextYOffset) * 8 - 1, backgroundOffset + backgroundSize, (8 + TextYOffset) * 8 + 1, 1, RGB15(3, 3, 3));
            NE_PolyFormat(31, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);

            TextPrint(0,                  // Font slot
                         0, 7 + TextYOffset, // Coordinates x(column), y(row)
                         NE_White,           // Color
                         gameEventNotificationText);
        }

        // Show kill text
        if (KillTextShowTimer > 0)
        {
            int currentLine = 0;
            if (notificationType == 0)
            {
                char DamageText[50];
                sprintf(DamageText, "%s", killText);

                char *ptr = strtok(DamageText, "{");

                while (ptr != NULL)
                {
                    if (strncmp(ptr, "1", 1) == 0)
                    {
                        TextPrint(0,                            // Font slot
                                     currentLine, 8 + TextYOffset, // Coordinates x(column), y(row)
                                     ColorCounterTeamLiter,        // Color
                                     ptr + 1);
                    }
                    else if (strncmp(ptr, "0", 1) == 0)
                    {
                        TextPrint(0,                            // Font slot
                                     currentLine, 8 + TextYOffset, // Coordinates x(column), y(row)
                                     ColorTerroristsTeam,          // Color
                                     ptr + 1);
                    }
                    else
                    {
                        TextPrint(0,                            // Font slot
                                     currentLine, 8 + TextYOffset, // Coordinates x(column), y(row)
                                     NE_White,                     // Color
                                     ptr + 1);
                    }

                    currentLine += strlen(ptr) - 1;
                    ptr = strtok(NULL, "{");
                }
            }
            else if (notificationType == 1)
            {
                TextPrint(0,                  // Font slot
                             0, 8 + TextYOffset, // Coordinates x(column), y(row)
                             RGB15(31, 31, 31),  // Color
                             killText);

                currentLine = strlen(killText);
            }

            int backgroundSize = currentLine * 8;
            int backgroundOffset = 0;
            NE_PolyFormat(13, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
            NE_2DDrawQuad(backgroundOffset, (8 + TextYOffset) * 8 - 1, backgroundOffset + backgroundSize, (9 + TextYOffset) * 8 + 1, 1, RGB15(3, 3, 3));
            NE_PolyFormat(31, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
        }

        if (redHealthTextCounter != 0)
        {
            redHealthTextCounter--;
        }

        if (showShootFriendMessage != 0)
        {
            showShootFriendMessage--;
            NE_PolyFormat(13, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
            NE_2DDrawQuad(31, 160, 224, 168, 1, RGB15(11, 0, 0));
            NE_PolyFormat(31, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);

            TextPrint(0,        // Font slot
                         4, 20,    // Coordinates x(column), y(row)
                         NE_White, // Color
                         "Don't shoot your friends!");
        }

        if (selectPlayer->Team != SPECTATOR)
        {
            if (!selectPlayer->IsDead)
            {
                if (CurrentCameraPlayer != 0)
                {
                    int selectedPlayerNameLength = strlen(selectPlayer->name);
                    int backgroundSize = selectedPlayerNameLength * 8;
                    int textPosition = maxCharAtScreenDivided2 - selectedPlayerNameLength / 2;
                    int backgroundOffset = textPosition * 8;
                    NE_PolyFormat(13, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
                    NE_2DDrawQuad(backgroundOffset, 168, backgroundOffset + backgroundSize, 176, 1, RGB15(3, 3, 3));
                    NE_PolyFormat(31, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);

                    char ViewedBotName[21] = "";
                    sprintf(ViewedBotName, "%s", selectPlayer->name);
                    TextPrint(0,                // Font slot
                                 textPosition, 21, // Coordinates x(column), y(row)
                                 NE_White,         // Color
                                 ViewedBotName);
                }

                // Show gun ammo
                if (selectPlayer->currentGunInInventory == 1 || selectPlayer->currentGunInInventory == 2)
                {
                    char AmmoText[16];
                    sprintf(AmmoText, "%d/%d", selectPlayer->AllAmmoMagazine[selectPlayer->currentGunInInventory - 1].AmmoCount, selectPlayer->AllAmmoMagazine[selectPlayer->currentGunInInventory - 1].TotalAmmoCount);

                    int backgroundSize = strlen(AmmoText) * 8;
                    int backgroundOffset = 8;
                    NE_PolyFormat(13, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
                    NE_2DDrawQuad(backgroundOffset - 1, 175, backgroundOffset + backgroundSize, 184, 1, RGB15(3, 3, 3));
                    NE_PolyFormat(31, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);

                    TextPrint(0,        // Font slot
                                 1, 22,    // Coordinates x(column), y(row)
                                 NE_White, // Color
                                 AmmoText);
                }

                // Show health
                char HealthText[16];
                sprintf(HealthText, "+%d arm:%d", selectPlayer->Health, selectPlayer->armor);

                int backgroundSize = strlen(HealthText) * 8;
                int backgroundOffset = 8;
                NE_PolyFormat(13, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
                NE_2DDrawQuad(backgroundOffset - 1, 183, backgroundOffset + backgroundSize, 193, 1, RGB15(3, 3, 3));
                NE_PolyFormat(31, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);

                // Print white text
                if (redHealthTextCounter == 0)
                {
                    TextPrint(0,        // Font slot
                                 1, 23,    // Coordinates x(column), y(row)
                                 NE_White, // Color
                                 HealthText);
                }
                else // Print red text after taking damage
                {
                    int ColorAmount = 31 - redHealthTextCounter / 2;
                    TextPrint(0,                                   // Font slot
                                 1, 23,                               // Coordinates x(column), y(row)
                                 RGB15(31, ColorAmount, ColorAmount), // Color
                                 HealthText);
                }
            }

            if (CurrentScopeLevel == 0) // Draw gun if player doesn't aim with his gun
            {
                // Draw cross air (not with the sniper rifles, like in CS)
                int crosshairGun = getPlayerCurrentGunIndex(&AllPlayers[CurrentCameraPlayer]);
                if (crosshairGun < 0 || crosshairGun >= GunCount || !AllGuns[crosshairGun].hideCrosshair)
                {
                    NE_SpriteSetParams(TopScreenSprites[0], cursorTransparency * 31, 0, NE_White);
                    NE_SpriteDraw(TopScreenSprites[0]);
                }
                NE_PolyFormat(31, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);

                //  Draw gun
                if (!selectPlayer->IsDead)
                {
                    // Set new gun position with head bobbing
                    if (selectPlayer->AllGunsInInventory[selectPlayer->currentGunInInventory] >= GunCount || !AllGuns[selectPlayer->AllGunsInInventory[selectPlayer->currentGunInInventory]].isKnife) // TODO Remove first condition?
                    {
                        rightGunX = GunPositionX + selectPlayer->rightGunXRecoil + sinf(selectPlayer->BobbingOffset) * 4;
                        rightGunY = GunPositionY + 4 + selectPlayer->rightGunYRecoil + cosf(selectPlayer->BobbingOffset * 2) * 6;
                        leftGunX = -selectPlayer->leftGunXRecoil + sinf(selectPlayer->BobbingOffset) * 4;
                        leftGunY = GunPositionY + 4 + selectPlayer->leftGunYRecoil + cosf(selectPlayer->BobbingOffset * 2) * 6;
                    }
                    else
                    {
                        rightGunX = GunPositionX - selectPlayer->rightGunXRecoil + GunMaxRecoil * 1.15 + sinf(selectPlayer->BobbingOffset) * 4;
                        rightGunY = GunPositionY + 4 - selectPlayer->rightGunYRecoil + GunMaxRecoil * 1.4 + cosf(selectPlayer->BobbingOffset * 2) * 6;
                    }

                    if (selectPlayer->isReloading && selectPlayer->AllGunsInInventory[selectPlayer->currentGunInInventory] < GunCount)
                    {
                        float valueToAdd = sinf((float)selectPlayer->GunReloadWaitCount / (float)AllGuns[selectPlayer->AllGunsInInventory[selectPlayer->currentGunInInventory]].ReloadTime * M_PI) * 70;
                        rightGunY += valueToAdd;
                        leftGunY += valueToAdd;
                    }
                    int lightCoef = 31 * selectPlayer->lightCoef;
                    CS_2DDrawTexturedQuadColor(rightGunX, rightGunY, rightGunX + 96, rightGunY + 96, 1, TopScreenSpritesMaterials[1], RGB15(lightCoef, lightCoef, lightCoef));
                    if (selectPlayer->AllGunsInInventory[selectPlayer->currentGunInInventory] < GunCount && AllGuns[selectPlayer->AllGunsInInventory[selectPlayer->currentGunInInventory]].isDualGun)
                    {
                        NE_PolyFormat(31, 0, NE_LIGHT_0, NE_CULL_FRONT, NE_MODULATION); // Polygon is inverted for mirroring, so we need to invert the culling
                        CS_2DDrawTexturedQuadColor(leftGunX + 96, leftGunY, leftGunX, leftGunY + 96, 1, TopScreenSpritesMaterials[1], RGB15(lightCoef, lightCoef, lightCoef));
                        NE_PolyFormat(31, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
                    }
                }

                // Draw gun muzzle flash
                if (selectPlayer->AllGunsInInventory[selectPlayer->currentGunInInventory] < GunCount && ShowMuzzle > 0 && !AllGuns[selectPlayer->AllGunsInInventory[selectPlayer->currentGunInInventory]].isKnife)
                {
                    NE_PolyFormat(10 * ShowMuzzle, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
                    if (selectPlayer->isRightGun)
                        CS_2DDrawTexturedQuad(rightGunX + AllGuns[selectPlayer->AllGunsInInventory[selectPlayer->currentGunInInventory]].xMuzzleFlashOffset, rightGunY + AllGuns[selectPlayer->AllGunsInInventory[selectPlayer->currentGunInInventory]].yMuzzleFlashOffset, rightGunX + 40 + AllGuns[selectPlayer->AllGunsInInventory[selectPlayer->currentGunInInventory]].xMuzzleFlashOffset, rightGunY + 42 + AllGuns[selectPlayer->AllGunsInInventory[selectPlayer->currentGunInInventory]].yMuzzleFlashOffset, 2, TopScreenSpritesMaterials[2]); // Gun muzzle flash
                    else
                        CS_2DDrawTexturedQuad(leftGunX + AllGuns[selectPlayer->AllGunsInInventory[selectPlayer->currentGunInInventory]].xMuzzleFlashOffset + 30, leftGunY + AllGuns[selectPlayer->AllGunsInInventory[selectPlayer->currentGunInInventory]].yMuzzleFlashOffset, leftGunX + 70 + AllGuns[selectPlayer->AllGunsInInventory[selectPlayer->currentGunInInventory]].xMuzzleFlashOffset, leftGunY + 42 + AllGuns[selectPlayer->AllGunsInInventory[selectPlayer->currentGunInInventory]].yMuzzleFlashOffset, 2, TopScreenSpritesMaterials[2]); // Gun muzzle flash
                }
            }
            else // Draw scope screen when aiming
            {
                NE_2DDrawQuad(0, 0, 46, 196, 1, RGB15(1, 1, 1));                                        // Left border
                NE_2DDrawQuad(ScreenWidth - 46, 0, ScreenWidth, 196, 1, RGB15(1, 1, 1));                // Right border
                NE_2DDrawQuad(0, 0, ScreenWidth, 12, 1, RGB15(1, 1, 1));                                // Top border
                NE_2DDrawQuad(0, ScreenHeight - 12, ScreenWidth, ScreenHeightFixed, 1, RGB15(1, 1, 1)); // Bottom border

                NE_PolyFormat(10, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);                      // Set alpha
                NE_2DDrawQuad(ScreenCenterWidth, 0, ScreenCenterWidth, 196, 1, NE_Black);           // Top to bottom line
                NE_2DDrawQuad(0, ScreenCenterHeight, ScreenWidth, ScreenCenterHeight, 1, NE_Black); // Left to Right line

                NE_PolyFormat(31, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION); // Set alpha
                // Draw scope image
                CS_2DDrawTexturedQuad(ScreenCenterWidth - 82, ScreenCenterHeight - 84, ScreenCenterWidth + 82, ScreenCenterHeight + 84, 1, TopScreenSpritesMaterials[3]); // Circle
            }
        }

        float totalDis = 0;
        int totalEndAnimation = 0;
        for (int i = 0; i < GrenadeCount; i++)
        {
            if (grenades[i] != NULL && grenades[i]->GrenadeType == SMOKE && grenades[i]->Timer == 0)
            {
                // Calculate distances
                float smokeDistance = sqrtf(powf(selectPlayer->PlayerModel->x - grenades[i]->Model->x, 2.0) + powf(selectPlayer->PlayerModel->y - grenades[i]->Model->y, 2.0) + powf(selectPlayer->PlayerModel->z - grenades[i]->Model->z, 2.0)) / 26000.0; // fFor smoke detection

                // Set a minimum limit to the smoke detection distance
                if (smokeDistance > 1)
                {
                    smokeDistance = 1;
                }
                // Invert distance (more distance decrease the value)
                smokeDistance = map(1 - smokeDistance, 0, 0.2, 0, 1);
                totalDis += smokeDistance;
                totalEndAnimation += grenades[i]->EffectTimer;

                if (totalDis >= 1)
                {
                    totalDis = 1;
                    isInFullSmoke = true;
                    break;
                }
            }
        }

        // If player is in a smoke area
        if (totalDis > 0)
        {
            if (totalEndAnimation > 20)
            {
                totalEndAnimation = 20;
            }

            // Calculate smoke screen alpha
            totalEndAnimation = map(totalEndAnimation, 0, 20, 31, 0);
            int finalAlpha = 31 * totalDis - totalEndAnimation;
            if (finalAlpha < 0)
                finalAlpha = 0;

            NE_PolyFormat(finalAlpha, 1, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION); // Set alpha
            // Draw smoke screen
            NE_2DDrawQuad(0, 0, ScreenWidth, ScreenHeightFixed, 0, RGB15(9, 9, 9));
        }
    }
    showDialog();
    for (int i = 0; i < MaxPlayer; i++)
    {
        Player *player = &AllPlayers[i];

        // If player is flashed, show white screen
        if (player->flashed)
        {
            if (player->IsDead || player->Id == NO_PLAYER)
            {
                player->flashed = false;
                player->flashAnimation = 0;
                continue;
            }

            player->flashAnimation += flashAnimationSpeed;

            int alpha = 31;
            if (player->flashAnimation < flashAnimationSpeed * 5.0)
            {
                alpha = (int)((player->flashAnimation / (flashAnimationSpeed * 5.0)) * 31.0);
            }
            else if (player->flashAnimation >= flashAnimationSpeed * 120.0)
            {
                alpha = map(player->flashAnimation, flashAnimationSpeed * 120.0, 1, 31, 0);
            }
            if (alpha < 1)
                alpha = 1;

            if (!isShowingMap && !isShowingKeyBoard && selectPlayer == player)
            {
                NE_PolyFormat(alpha, 1, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION); // Set alpha
                NE_2DDrawQuad(0, 0, ScreenWidth, ScreenHeightFixed, 0, RGB15(31, 31, 31));
            }

            if (player->flashAnimation >= 1)
            {
                player->flashed = false;
                player->flashAnimation = 0;
            }
        }
    }
    if (KillTextShowTimer > 0)
        KillTextShowTimer--;

    if (textToShowTimer > 0)
        textToShowTimer--;

    // Reduce muzzle timer
    if (ShowMuzzle > 0)
        ShowMuzzle--;
}

/**
 * @brief Draw bottom screen UI
 *
 */
void drawBottomScreenUI()
{
    // Set view in 2D mode
    NE_2DViewInit();

    if (isShowingKeyBoard)
    {
        drawKeyBoard();
    }
    else
    {
        // Draw quit button
        NE_SpriteDraw(BottomScreenSprites[0]);

        // Draw menu background
        NE_2DDrawQuad(0, 0, 256, 196, 20, RGB15(3, 3, 3));

        // Draw the menu
        renderFunction();

        // Draw menu elements
        drawButtons();
        drawCheckboxs();
        drawSliders();
    }
    // Change screen update mode (30 fps with 2 screens update or 60 fps with main game screen update)
    if (NeedChangeScreen)
    {
        NeedChangeScreen = false;
        AlwaysUpdateBottomScreen = TwoScreenModeTarget;
        UpdateBottomScreenFrameCount = 4;
    }
}

/**
 * @brief Drop button of the game menu
 *
 * @param unused Button parameter (unused)
 */
static void onDropGunButton(int unused)
{
    (void)unused;
    dropCurrentGun(0);
}

/**
 * @brief Init in game menu
 *
 */
void initGameMenu()
{
    SetTwoScreenMode(false);

    startChangeMenu(GAME);

    renderFunction = &drawGameMenu;

    lastOpenedMenu = &initGameMenu;

    setQuitButton(false);

    // Show score button
    AllButtons[0].xPos = 80;
    AllButtons[0].yPos = 104;
    AllButtons[0].xSize = 100;
    AllButtons[0].ySize = 24;
    AllButtons[0].OnClick = &initScoreMenu;
    AllButtons[0].xTextPos = 11;
    AllButtons[0].yTextPos = 14;
    if (localPlayer->Team == SPECTATOR)
        AllButtons[0].text = "Choose team";
    else
        AllButtons[0].text = "Show score";

    // Open shop categories button
    AllButtons[1].xPos = 80;
    AllButtons[1].yPos = 72;
    AllButtons[1].xSize = 100;
    AllButtons[1].ySize = 24;
    AllButtons[1].OnClick = &initShopCategoriesMenu;
    AllButtons[1].xTextPos = 12;
    AllButtons[1].yTextPos = 10;
    AllButtons[1].text = "Open shop";

    // Settings button
    AllButtons[2].xPos = 80;
    AllButtons[2].yPos = 136;
    AllButtons[2].xSize = 100;
    AllButtons[2].ySize = 24;
    AllButtons[2].OnClick = &initSettingsMenu;
    AllButtons[2].xTextPos = 12;
    AllButtons[2].yTextPos = 18;
    AllButtons[2].text = "Settings";

    // Quit game button
    AllButtons[3].xPos = 80;
    AllButtons[3].yPos = 168;
    AllButtons[3].xSize = 100;
    AllButtons[3].ySize = 24;
    AllButtons[3].OnClick = &initQuitMenu;
    AllButtons[3].xTextPos = 12;
    AllButtons[3].yTextPos = 22;
    AllButtons[3].text = "Quit game";

    // Game pad button
    AllButtons[4].xPos = 80;
    AllButtons[4].yPos = 40;
    AllButtons[4].xSize = 100;
    AllButtons[4].ySize = 24;
    AllButtons[4].OnClick = &initControllerMenu;
    AllButtons[4].xTextPos = 13;
    AllButtons[4].yTextPos = 6;
    AllButtons[4].text = "Gamepad";

    // Vote for the next mode (online warm up)
    AllButtons[5].xPos = 190;
    AllButtons[5].yPos = 40;
    AllButtons[5].xSize = 60;
    AllButtons[5].ySize = 24;
    AllButtons[5].OnClick = &initVoteModeMenu;
    AllButtons[5].xTextPos = 25;
    AllButtons[5].yTextPos = 6;
    AllButtons[5].text = "Vote";
    AllButtons[5].isHidden = applyRules || roundState != TRAINING || Connection == OFFLINE || Connection == LOCAL_GAME;

    if (AllPlayers[0].Team == SPECTATOR)
    {
        AllButtons[1].isHidden = true;
        AllButtons[4].isHidden = true;
    }
    if (isInTutorial)
    {
        AllButtons[0].isHidden = true;
        AllButtons[1].isHidden = true;
    }

    SetButtonToShow(6);
}

/**
 * @brief Init score menu
 *
 */
void initScoreMenu()
{
    SetTwoScreenMode(false);

    startChangeMenu(SCORE_BOARD);

    renderFunction = &drawScoreMenu;

    lastOpenedMenu = &initGameMenu;

    setQuitButton(true);

    if (AllPlayers[0].Team == -1)
    {
        // Join counter button
        AllButtons[0].xPos = 18; // 128-20-90
        AllButtons[0].yPos = 169;
        AllButtons[0].xSize = 90;
        AllButtons[0].ySize = 20;
        AllButtons[0].OnClick = &SetTeam;
        AllButtons[0].parameter = COUNTERTERRORISTS;
        AllButtons[0].xTextPos = 6;
        AllButtons[0].yTextPos = 22;
        AllButtons[0].text = "Join";

        // Join terrorists button
        AllButtons[1].xPos = 148; // 128+20
        AllButtons[1].yPos = 169;
        AllButtons[1].xSize = 90;
        AllButtons[1].ySize = 20;
        AllButtons[1].OnClick = &SetTeam;
        AllButtons[1].parameter = TERRORISTS;
        AllButtons[1].xTextPos = 22;
        AllButtons[1].yTextPos = 22;
        AllButtons[1].text = "Join";

        SetButtonToShow(2);
    }
    else
        SetButtonToShow(0);

    showFinalScore = false;
}

/**
 * @brief Init final score menu
 *
 */
void initFinalScoreMenu()
{
    SetTwoScreenMode(false);

    startChangeMenu(FINAL_SCORE);

    // Menu view of the map behind the final score (see initMainMenu())
    setCameraMapPosition();

    renderFunction = &drawScoreMenu;

    lastOpenedMenu = &initMainMenu;

    setQuitButton(true);

    totalFinishedParty++;

    if ((CounterScore > TerroristsScore && localPlayer->Team == COUNTERTERRORISTS) || (TerroristsScore > CounterScore && localPlayer->Team == TERRORISTS))
    {
        totalWins++;
    }

    uiTimer = 8;
    actionOfUiTimer = SAVE;

    showFinalScore = true;
}

/**
 * @brief Init shop categories menu
 *
 */
void initShopCategoriesMenu()
{
    if (!localPlayer->IsDead && (shopDisableTimer != 0 || !allPartyModes[currentPartyMode].limitedShopByZoneAndTimer) && isInShopZone)
    {
        SetTwoScreenMode(false);

        startChangeMenu(SHOPCATEGORIES);

        renderFunction = &drawShopCategoriesMenu;

        lastOpenedMenu = &initGameMenu;

        setQuitButton(true);

        for (int buttonIndex = 0; buttonIndex < 6; buttonIndex++)
        {
            // Set all categories buttons
            AllButtons[buttonIndex].xPos = (ScreenWidth / 2) * (buttonIndex / 3);
            AllButtons[buttonIndex].yPos = ((198 - 23) / 3) * (buttonIndex % 3) + 23;
            AllButtons[buttonIndex].xSize = ScreenWidth / 2;
            AllButtons[buttonIndex].ySize = (198 - 23) / 3;
            AllButtons[buttonIndex].OnClick = &OpenShopCategory;
            AllButtons[buttonIndex].parameter = buttonIndex;
            AllButtons[buttonIndex].text = "";
        }
        SetButtonToShow(6);
    }
}

/**
 * @brief Init settings menu
 *
 */
void initSettingsMenu()
{
    SetTwoScreenMode(true);

    startChangeMenu(SETTINGS);

    renderFunction = &drawSettingsMenu;

    if (Connection == UNSELECTED)
        lastOpenedMenu = &initMainMenu;
    else
        lastOpenedMenu = &initGameMenu;

    setQuitButton(true);

    // Settings: sub menus (the settings are saved when this menu is closed,
    // see input.c)
    AllButtons[0].xPos = 58;
    AllButtons[0].yPos = 44;
    AllButtons[0].xSize = 140;
    AllButtons[0].ySize = 28;
    AllButtons[0].OnClick = &initGeneralSettingsMenu;
    AllButtons[0].xTextPos = 13;
    AllButtons[0].yTextPos = 7;
    AllButtons[0].text = "General";

    AllButtons[1].xPos = 58;
    AllButtons[1].yPos = 84;
    AllButtons[1].xSize = 140;
    AllButtons[1].ySize = 28;
    AllButtons[1].OnClick = &initControlsSettingsMenu;
    AllButtons[1].xTextPos = 12;
    AllButtons[1].yTextPos = 12;
    AllButtons[1].text = "Controls";

    AllButtons[2].xPos = 58;
    AllButtons[2].yPos = 124;
    AllButtons[2].xSize = 140;
    AllButtons[2].ySize = 28;
    AllButtons[2].OnClick = &initNetworkSettingsMenu;
    AllButtons[2].xTextPos = 13;
    AllButtons[2].yTextPos = 17;
    AllButtons[2].text = "Network";

    SetButtonToShow(3);
}

/**
 * @brief Init settings > general menu
 *
 */
void initGeneralSettingsMenu()
{
    SetTwoScreenMode(true);

    startChangeMenu(GENERAL_SETTINGS);

    renderFunction = &drawGeneralSettingsMenu;

    lastOpenedMenu = &initSettingsMenu;

    setQuitButton(true);

    // Set rumble checkbox
    AllCheckBoxs[0].xPos = 50;
    AllCheckBoxs[0].yPos = 56;
    AllCheckBoxs[0].xSize = 20;
    AllCheckBoxs[0].ySize = 20;
    AllCheckBoxs[0].value = &useRumble;

    // Set change name button
    AllButtons[0].xPos = 15;
    AllButtons[0].yPos = 88;
    AllButtons[0].xSize = 100;
    AllButtons[0].ySize = 24;
    AllButtons[0].OnClick = &initChangeNameMenu;
    AllButtons[0].xTextPos = 3;
    AllButtons[0].yTextPos = 12;
    AllButtons[0].text = "Change name";

    // Unused (the indexes of the keyboard mode and language buttons are used
    // by updateKeyboardModeButton() and updateLanguageButton())
    AllButtons[1].isHidden = true;

    // Keyboard mode button, at the height of the change name button
    AllButtons[2].xPos = 140;
    AllButtons[2].yPos = 88;
    AllButtons[2].xSize = 100;
    AllButtons[2].ySize = 24;
    AllButtons[2].OnClick = &changeKeyboardMode;
    AllButtons[2].xTextPos = 21;
    AllButtons[2].yTextPos = 12;
    updateKeyboardModeButton();

    AllSliders[0].xPos = 20;
    AllSliders[0].yPos = 158;
    AllSliders[0].xSize = 100;
    AllSliders[0].min = 0;
    AllSliders[0].max = 1;
    AllSliders[0].step = 0.1;
    AllSliders[0].value = &cursorTransparency;

    // Language button (lang.h), under the keyboard mode button and its
    // "Language:" title
    AllButtons[3].xPos = 140;
    AllButtons[3].yPos = 130;
    AllButtons[3].xSize = 100;
    AllButtons[3].ySize = 22;
    AllButtons[3].OnClick = &changeLanguage;
    AllButtons[3].yTextPos = 17;
    updateLanguageButton();

    SetSliderToShow(1);
    SetButtonToShow(4);
    SetCheckBoxToShow(1);
}

/**
 * @brief Init settings > network menu
 *
 * Access point used by the online mode, like the Nintendo WFC settings of the
 * DS games (wifiSettings.h). Only out of a game (the wifi is used by the game).
 */
static bool networkSettingsAvailable(void)
{
    // Not in an online game, not in a local room (the wifi is used)
    return Connection == UNSELECTED && !localIsActive();
}

static void onWifiSearch()
{
    initWifiScanMenu();
}

static void onWifiTest()
{
    wifiTestStart();
    UpdateBottomScreenFrameCount += 8;
}

static void onWifiDelete()
{
    wifiClearSavedAccessPoint();
    uiTimer = 8;
    actionOfUiTimer = SAVE;
    initNetworkSettingsMenu();
}

void initNetworkSettingsMenu()
{
    SetTwoScreenMode(true);

    startChangeMenu(NETWORK_SETTINGS);

    renderFunction = &drawNetworkSettingsMenu;

    lastOpenedMenu = &initSettingsMenu;

    setQuitButton(true);

    // Set show ping checkbox (just under its text)
    AllCheckBoxs[0].xPos = 50;
    AllCheckBoxs[0].yPos = 38;
    AllCheckBoxs[0].xSize = 20;
    AllCheckBoxs[0].ySize = 20;
    AllCheckBoxs[0].value = &showPing;
    SetCheckBoxToShow(1);

    if (!networkSettingsAvailable())
        return;

    // Search for an access point
    AllButtons[0].xPos = 16;
    AllButtons[0].yPos = 108;
    AllButtons[0].xSize = 108;
    AllButtons[0].ySize = 24;
    AllButtons[0].OnClick = &onWifiSearch;
    AllButtons[0].xTextPos = 5;
    AllButtons[0].yTextPos = 15;
    AllButtons[0].text = "Search";

    // Test of the connection
    AllButtons[1].xPos = 132;
    AllButtons[1].yPos = 108;
    AllButtons[1].xSize = 108;
    AllButtons[1].ySize = 24;
    AllButtons[1].OnClick = &onWifiTest;
    AllButtons[1].xTextPos = 21;
    AllButtons[1].yTextPos = 15;
    AllButtons[1].text = "Test";

    // Delete the access point (back to the console settings)
    AllButtons[2].xPos = 74;
    AllButtons[2].yPos = 138;
    AllButtons[2].xSize = 108;
    AllButtons[2].ySize = 22;
    AllButtons[2].OnClick = &onWifiDelete;
    AllButtons[2].xTextPos = 13;
    AllButtons[2].yTextPos = 18;
    AllButtons[2].text = "Delete";
    AllButtons[2].isHidden = !wifiHasSavedAccessPoint();

    SetButtonToShow(3);
}

// Access points list
static char wifiButtonTexts[WIFI_LIST_PAGE_SIZE][32];
static int wifiListPage = 0;
static const char *wifiListMessage = "";

static void leaveWifiScanMenu()
{
    wifiScanStop();
    initNetworkSettingsMenu();
}

static void onWifiSelect(int index)
{
    index += wifiListPage * WIFI_LIST_PAGE_SIZE;
    if (!wifiScanCompatible(index))
    {
        wifiListMessage = "Not supported by the DS (WPA)";
        UpdateBottomScreenFrameCount += 8;
        return;
    }

    if (wifiScanSelect(index))
    {
        // Key needed
        wifiScanStop();
        initWifiKeyMenu();
    }
    else
    {
        // Open network: saved, then tested
        uiTimer = 8;
        actionOfUiTimer = SAVE;
        leaveWifiScanMenu();
        wifiTestStart();
    }
}

static void onWifiPage(int way)
{
    int pages = (wifiScanCount() + WIFI_LIST_PAGE_SIZE - 1) / WIFI_LIST_PAGE_SIZE;
    if (pages < 1)
        pages = 1;
    wifiListPage = (wifiListPage + way + pages) % pages;
    UpdateBottomScreenFrameCount += 8;
}

void initWifiScanMenu()
{
    SetTwoScreenMode(true);

    startChangeMenu(WIFI_SCAN);

    renderFunction = &drawWifiScanMenu;

    lastOpenedMenu = &leaveWifiScanMenu;

    setQuitButton(true);

    wifiListPage = 0;
    wifiListMessage = "";
    wifiScanStart();

    // Access points of the page (updated in drawWifiScanMenu())
    for (int i = 0; i < WIFI_LIST_PAGE_SIZE; i++)
    {
        AllButtons[i].xPos = 16;
        AllButtons[i].yPos = 24 + i * 26;
        AllButtons[i].xSize = 224;
        AllButtons[i].ySize = 22;
        AllButtons[i].OnClick = &onWifiSelect;
        AllButtons[i].parameter = i;
        AllButtons[i].xTextPos = 3;
        AllButtons[i].yTextPos = (24 + i * 26 + 8) / 8; // Text in the middle of the button
        wifiButtonTexts[i][0] = '\0';
        AllButtons[i].text = wifiButtonTexts[i];
        AllButtons[i].isHidden = true;
    }

    // Pages
    AllButtons[5].xPos = 16;
    AllButtons[5].yPos = 156;
    AllButtons[5].xSize = 40;
    AllButtons[5].ySize = 20;
    AllButtons[5].OnClick = &onWifiPage;
    AllButtons[5].parameter = -1;
    AllButtons[5].xTextPos = 3;
    AllButtons[5].yTextPos = 20;
    AllButtons[5].text = "<-";

    AllButtons[6].xPos = 200;
    AllButtons[6].yPos = 156;
    AllButtons[6].xSize = 40;
    AllButtons[6].ySize = 20;
    AllButtons[6].OnClick = &onWifiPage;
    AllButtons[6].parameter = 1;
    AllButtons[6].xTextPos = 27;
    AllButtons[6].yTextPos = 20;
    AllButtons[6].text = "->";

    SetButtonToShow(7);
}

void drawWifiScanMenu()
{
    TextPrint(0, 9, 1, NE_White, "Access points");

    bool changed = wifiScanUpdate();
    int count = wifiScanCount();
    int pages = (count + WIFI_LIST_PAGE_SIZE - 1) / WIFI_LIST_PAGE_SIZE;
    if (pages < 1)
        pages = 1;
    if (wifiListPage >= pages)
        wifiListPage = pages - 1;

    for (int i = 0; i < WIFI_LIST_PAGE_SIZE; i++)
    {
        int index = wifiListPage * WIFI_LIST_PAGE_SIZE + i;
        bool visible = index < count;
        if (visible)
            wifiScanText(index, wifiButtonTexts[i], sizeof(wifiButtonTexts[i]));
        if (AllButtons[i].isHidden == visible)
        {
            AllButtons[i].isHidden = !visible;
            changed = true;
        }
    }
    AllButtons[5].isHidden = pages <= 1;
    AllButtons[6].isHidden = pages <= 1;
    if (changed)
        UpdateBottomScreenFrameCount += 8;

    if (count == 0)
    {
        TextPrint(0, 2, 6, NE_White, "Searching...");
    }
    else if (pages > 1)
    {
        // Max 16 access points: pages 1 to 4 (the buffer fits any int)
        char pageText[24];
        snprintf(pageText, sizeof(pageText), "%d/%d", wifiListPage + 1, pages);
        NE_TextPrint(0, 15, 20, NE_White, pageText);
    }

    if (wifiListMessage[0] != '\0')
        printLongText(1, 31, 22, (char *)wifiListMessage);
}

static void onWifiKeyEntered(int menu)
{
    (void)menu;
    if (!wifiSetSelectedKey(tempText))
    {
        // Typed again
        wifiKeyMessage = "Invalid key length";
        initWifiKeyMenu();
        return;
    }
    wifiKeyMessage = "";
    uiTimer = 8;
    actionOfUiTimer = SAVE;
    initNetworkSettingsMenu();
    wifiTestStart();
}

static void onWifiKeyCancel(int menu)
{
    (void)menu;
    wifiKeyMessage = "";
    initNetworkSettingsMenu();
}

void initWifiKeyMenu()
{
    SetTwoScreenMode(false);

    startChangeMenu(WIFI_KEY);
    renderFunction = &drawChangeNameMenu; // Nothing on the bottom screen but the keyboard

    setQuitButton(false);

    isShowingKeyBoard = true;
    returnToMenuOnCancel = NETWORK_SETTINGS;
    returnToMenuOnSucces = NETWORK_SETTINGS;
    keyboardAction = KEYBOARD_ACTION_WIFI_KEY;
    onKeyboardCloseSucces = &onWifiKeyEntered;
    onKeyboardCloseCancel = &onWifiKeyCancel;
    // WEP: 5 or 13 characters, 10 or 26 hexadecimal digits. WPA (DSi mode):
    // 8 to 63 characters.
    if (wifiSelectedSecurity() == AP_SECURITY_WEP)
    {
        maxInputLength = 26;
        minInputLength = 5;
    }
    else
    {
        maxInputLength = 63;
        minInputLength = 8;
    }
    SetCanChangeCase(true);

    isUpperCase = false;
    tempText[0] = '\0';
}

/**
 * @brief Text of the language button of the settings menu (name of the
 * current language, in this language)
 *
 */
void updateLanguageButton()
{
    AllButtons[3].text = langNames[currentLanguage];
    AllButtons[3].xTextPos = (AllButtons[3].xPos + AllButtons[3].xSize / 2) / 8 - (int)strlen(langNames[currentLanguage]) / 2;
}

/**
 * @brief Language button: next language (saved when the settings menu is
 * closed)
 *
 */
void changeLanguage()
{
    langSetLanguage((currentLanguage + 1) % LANG_COUNT);
    updateLanguageButton();
    UpdateBottomScreenFrameCount += 8;
}

/**
 * @brief Init change name menu
 *
 */
void initChangeNameMenu()
{
    SetTwoScreenMode(false);

    startChangeMenu(CHANGENAME);
    onCloseMenu = &unloadChangeNameMenu;
    haveToCallOnCloseMenu = true;
    renderFunction = &drawChangeNameMenu;

    setQuitButton(true);

    isShowingKeyBoard = true;
    returnToMenuOnCancel = GENERAL_SETTINGS;
    returnToMenuOnSucces = GENERAL_SETTINGS;
    keyboardAction = KEYBOARD_ACTION_CHANGE_NAME;
    onKeyboardCloseSucces = &ChangeMenu;
    onKeyboardCloseCancel = &ChangeMenu;
    maxInputLength = 13;
    minInputLength = 1;
    SetCanChangeCase(true);

    isUpperCase = false;
    strncpy(tempText, localPlayer->name, 21);
}

/**
 * @brief Init quit menu
 *
 */
void initQuitMenu()
{
    SetTwoScreenMode(false);

    startChangeMenu(QUIT);

    renderFunction = &drawQuitMenu;

    setQuitButton(false);

    // No button
    AllButtons[0].xPos = ScreenWidth - 80 - 40;
    AllButtons[0].yPos = 98;
    AllButtons[0].xSize = 80;
    AllButtons[0].ySize = 20;
    AllButtons[0].OnClick = &initGameMenu;
    AllButtons[0].xTextPos = 21;
    AllButtons[0].yTextPos = 13;
    AllButtons[0].text = "No";

    // Yes button
    AllButtons[1].xPos = 40;
    AllButtons[1].yPos = 98;
    AllButtons[1].xSize = 80;
    AllButtons[1].ySize = 20;
    AllButtons[1].OnClick = &QuitParty;
    AllButtons[1].xTextPos = 9;
    AllButtons[1].yTextPos = 13;
    AllButtons[1].text = "Yes";

    SetButtonToShow(2);
}

/**
 * @brief Init shop menu
 *
 */
void initShopMenu()
{
    SetTwoScreenMode(false);

    startChangeMenu(SHOP);

    renderFunction = &drawShopMenu;

    onCloseMenu = &unloadShopMenu;
    haveToCallOnCloseMenu = true;

    lastOpenedMenu = &initShopCategoriesMenu;

    // The image is loaded during the vertical blank (no blinking). The old
    // image stays until then.

    // OpenShopCategory() calls this function with SelectedGunShop = -1, and
    // then ChangeShopElement() loads the right image. The image of item -1 was
    // read from the memory before AllGuns (a garbage pointer). Only load the
    // image if the index is valid.
    int selected = GetSelectedGunShop();
    if (ShopCategory < EQUIPMENT)
    {
        if (selected >= 0 && selected < GunCount)
            CS_TextureLoadDeferredBottom(&BottomScreenSpritesMaterials[6], &Palettes[10], AllGuns[selected].texture, 1);
    }
    else if (ShopCategory == GRENADES)
    {
        int index = selected - GunCount;
        if (index >= 0 && index < shopGrenadeCount)
            CS_TextureLoadDeferredBottom(&BottomScreenSpritesMaterials[6], &Palettes[10], GetAllGrenades()[index].texture, 1);
    }
    else if (ShopCategory == EQUIPMENT)
    {
        // This used the grenades array instead of the equipment array
        int index = selected - GunCount - shopGrenadeCount;
        if (index >= 0 && index < equipementCount)
            CS_TextureLoadDeferredBottom(&BottomScreenSpritesMaterials[6], &Palettes[10], allEquipments[index].texture, 1);
    }
    setQuitButton(true);

    // Buy button
    AllButtons[0].xPos = 88;
    AllButtons[0].yPos = 170;
    AllButtons[0].xSize = 80;
    AllButtons[0].ySize = 20;
    AllButtons[0].OnClick = &BuyWeapon;
    AllButtons[0].parameter = 0;
    AllButtons[0].xTextPos = 14;
    AllButtons[0].yTextPos = 22;
    AllButtons[0].text = "Buy!";

    // Left button
    AllButtons[1].xPos = 48;
    AllButtons[1].yPos = 170;
    AllButtons[1].xSize = 30;
    AllButtons[1].ySize = 20;
    AllButtons[1].OnClick = &ChangeShopElement;
    AllButtons[1].parameter = 1;
    AllButtons[1].xTextPos = 7;
    AllButtons[1].yTextPos = 22;
    AllButtons[1].text = "<-";

    // Right button
    AllButtons[2].xPos = 88 + 80 + 10;
    AllButtons[2].yPos = 170;
    AllButtons[2].xSize = 30;
    AllButtons[2].ySize = 20;
    AllButtons[2].OnClick = &ChangeShopElement;
    AllButtons[2].parameter = 0;
    AllButtons[2].xTextPos = 23;
    AllButtons[2].yTextPos = 22;
    AllButtons[2].text = "->";

    SetButtonToShow(3);
}

/**
 * @brief Init game pad menu
 *
 */
void initControllerMenu()
{
    SetTwoScreenMode(false);

    startChangeMenu(CONTROLLER);

    renderFunction = &drawControllerMenu;

    onCloseMenu = &unloadControllerMenu;
    haveToCallOnCloseMenu = true;
    lastOpenedMenu = &initGameMenu;

    setQuitButton(true);

    // Loaded during the vertical blank (no blinking)
    // Own palettes: Palettes[15] is the palette of the player shadow, it must
    // not be replaced here.
    CS_TextureLoadDeferredBottom(&BottomScreenSpritesMaterials[7], &controllerJumpPalette, (void *)JumpArrow_bin, 1);
    CS_TextureLoadDeferredBottom(&BottomScreenSpritesMaterials[8], &controllerReloadPalette, (void *)reload_bin, 1);

    int buttonXPosition = 2;
    int mapButtonXPosition = 2;
    int mapTextXPosition = 2;
    int textXPosition = 2;
    if (isLeftControls)
    {
        buttonXPosition = 218; // 256 - 36 - 2
        mapButtonXPosition = 185; // The map button ends at 229 (quit button at 236)
        mapTextXPosition = 24;
        textXPosition = 29;
    }

    // Jump button
    AllButtons[0].xPos = buttonXPosition;
    AllButtons[0].yPos = 30;
    AllButtons[0].xSize = 36;
    AllButtons[0].ySize = 36;
    AllButtons[0].OnClick = &SetNeedJump;
    AllButtons[0].parameter = 0;
    AllButtons[0].text = "";

    // Reload button
    AllButtons[1].xPos = buttonXPosition;
    AllButtons[1].yPos = 72;
    AllButtons[1].xSize = 36;
    AllButtons[1].ySize = 36;
    AllButtons[1].OnClick = &startReloadGun;
    AllButtons[1].parameter = 0;
    AllButtons[1].text = "";

    // Right button
    AllButtons[2].xPos = buttonXPosition;
    AllButtons[2].yPos = 114;
    AllButtons[2].xSize = 36;
    AllButtons[2].ySize = 36;
    AllButtons[2].OnClick = &ChangeGunInInventoryForLocalPlayer;
    AllButtons[2].parameter = 0;
    AllButtons[2].xTextPos = textXPosition;
    AllButtons[2].yTextPos = 16;
    AllButtons[2].text = ">";

    // Left button
    AllButtons[3].xPos = buttonXPosition;
    AllButtons[3].yPos = 156;
    AllButtons[3].xSize = 36;
    AllButtons[3].ySize = 36;
    AllButtons[3].OnClick = &ChangeGunInInventoryForLocalPlayer;
    AllButtons[3].parameter = 1;
    AllButtons[3].xTextPos = textXPosition;
    AllButtons[3].yTextPos = 21;
    AllButtons[3].text = "<";

    // Map button (44 pixels: 5 letters of the translations, like "Karte")
    AllButtons[4].xPos = mapButtonXPosition;
    AllButtons[4].yPos = 2;
    AllButtons[4].xSize = 44;
    AllButtons[4].ySize = 20;
    AllButtons[4].OnClick = &changeMapState;
    AllButtons[4].parameter = 0;
    AllButtons[4].xTextPos = mapTextXPosition;
    AllButtons[4].yTextPos = 1;
    AllButtons[4].text = "Map";
    if (currentMap == TUTORIAL)
        AllButtons[4].isHidden = true;
    else
        AllButtons[4].isHidden = false;

    // Drop the gun in the hands (Competitive and Casual), right of the map
    // button. With the left controls, the map button is on the right of the
    // screen: the drop button is on its left.
    AllButtons[5].xPos = isLeftControls ? mapButtonXPosition - 46 : mapButtonXPosition + 48;
    AllButtons[5].yPos = 2;
    AllButtons[5].xSize = 42;
    AllButtons[5].ySize = 20;
    AllButtons[5].OnClick = &onDropGunButton;
    AllButtons[5].parameter = 0;
    AllButtons[5].xTextPos = (AllButtons[5].xPos + 9) / 8; // Text centered
    AllButtons[5].yTextPos = 1;
    AllButtons[5].text = "Drop";
    AllButtons[5].isHidden = !canDropGunsInCurrentMode() || isInTutorial;

    SetButtonToShow(6);
}

/**
 * @brief Init main menu
 *
 */
void initMainMenu()
{
    SetTwoScreenMode(true);

    startChangeMenu(MAIN);

    renderFunction = &drawMainMenu;

    lastOpenedMenu = &initMainMenu;

    if (Connection != OFFLINE && Connection != UNSELECTED)
    {
        SendLeave = true;
    }
    Connection = UNSELECTED;

    // Leave the local multiplayer room if any (not at the end of a local game:
    // everybody goes back to the room)
    if (!localKeepRoom && !isLocalHostGame())
        localLeave();

    setQuitButton(false);

    removeAllPlayers();

    // Menu view of the map. Coming from the final score (end of all the
    // rounds, GunGame won), OnPartyQuit() wasn't called: the camera stayed
    // where the player was, looking at parts of the map that the menu doesn't
    // draw (only the sky was seen).
    setCameraMapPosition();

    if (isInTutorial)
    {
        endTutorial();
        uiTimer = 8;
        actionOfUiTimer = SAVE;
    }

    // Single player button
    AllButtons[0].xPos = 40;
    AllButtons[0].yPos = 40;
    AllButtons[0].xSize = ScreenWidth - 80;
    AllButtons[0].ySize = 24;
    AllButtons[0].OnClick = &initSelectionMapImageMenu;
    AllButtons[0].parameter = 0;
    AllButtons[0].xTextPos = 10;
    AllButtons[0].yTextPos = 6;
    AllButtons[0].text = "Single Player";

    // Multiplayer button
    AllButtons[1].xPos = 40;
    AllButtons[1].yPos = 87;
    AllButtons[1].xSize = ScreenWidth - 80;
    AllButtons[1].ySize = 24;
    AllButtons[1].OnClick = &initJoinCreatePartyMenu;
    AllButtons[1].isHidden = false;
    AllButtons[1].xTextPos = 11;
    AllButtons[1].yTextPos = 12;
    AllButtons[1].text = "Multiplayer";

    // Settings button
    AllButtons[2].xPos = 40;
    AllButtons[2].yPos = 135;
    AllButtons[2].xSize = ScreenWidth - 80;
    AllButtons[2].ySize = 24;
    AllButtons[2].OnClick = &initSettingsMenu;
    AllButtons[2].xTextPos = 12;
    AllButtons[2].yTextPos = 18;
    AllButtons[2].text = "Settings";

    AllButtons[3].xPos = 76;
    AllButtons[3].yPos = 170;
    AllButtons[3].xSize = ScreenWidth - 160;
    AllButtons[3].ySize = 20;
    AllButtons[3].OnClick = &initStatsMenu;
    AllButtons[3].xTextPos = 12;
    AllButtons[3].yTextPos = 22;
    AllButtons[3].text = "Authors";

    launchMusic();

    SetButtonToShow(4);
}

/**
 * @brief Init chat menu (TODO)
 *
 */
void initChatMenu()
{
    // To Fill
}

/**
 * @brief Init controls settings menu
 *
 */
void initControlsSettingsMenu()
{

    SetTwoScreenMode(true);

    startChangeMenu(CONTROLSSETTINGS);

    renderFunction = &drawControlsSettingsMenu;

    lastOpenedMenu = &initSettingsMenu;

    setQuitButton(true);

    // Set rumble checkbox
    AllCheckBoxs[0].xPos = 58;
    AllCheckBoxs[0].yPos = 56;
    AllCheckBoxs[0].xSize = 20;
    AllCheckBoxs[0].ySize = 20;
    AllCheckBoxs[0].value = &isLeftControls;

    // Set change controls button
    AllButtons[0].xPos = 140;
    AllButtons[0].yPos = 40;
    AllButtons[0].xSize = 100;
    AllButtons[0].ySize = 32;
    AllButtons[0].OnClick = &initControlsChangeMenu;
    AllButtons[0].xTextPos = 17;
    AllButtons[0].yTextPos = 6;
    AllButtons[0].text = "";

    // Buttons (X/Y) camera sensitivity. The touch screen sensitivity is in
    // the touch camera menu.
    AllSliders[0].xPos = 53;
    AllSliders[0].yPos = 136;
    AllSliders[0].xSize = 150;
    AllSliders[0].min = MIN_SENSITIVITY;
    AllSliders[0].max = MAX_SENSITIVITY;
    AllSliders[0].step = 0.1;
    AllSliders[0].value = &buttonsSensitivity;

    // Touch camera settings button
    AllButtons[1].xPos = 70;
    AllButtons[1].yPos = 162;
    AllButtons[1].xSize = 116;
    AllButtons[1].ySize = 24;
    AllButtons[1].OnClick = &initTouchSettingsMenu;
    AllButtons[1].xTextPos = 10;
    AllButtons[1].yTextPos = 21;
    AllButtons[1].text = "Touch camera";

    SetSliderToShow(1);
    SetButtonToShow(2);
    SetCheckBoxToShow(1);
}

/**
 * @brief Reset touch camera settings to default values
 *
 */
void resetTouchSettings()
{
    sensitivity = DEFAULT_SENSITIVITY;
    touchAcceleration = DEFAULT_TOUCH_ACCELERATION;
    touchMaxGain = DEFAULT_TOUCH_MAX_GAIN;
    UpdateBottomScreenFrameCount += 8;
}

/**
 * @brief Init touch camera settings menu
 *
 */
void initTouchSettingsMenu()
{
    SetTwoScreenMode(true);

    startChangeMenu(TOUCH_SETTINGS);

    renderFunction = &drawTouchSettingsMenu;

    lastOpenedMenu = &initControlsSettingsMenu;

    setQuitButton(true);

    // Touch screen sensitivity slider
    AllSliders[0].xPos = 28;
    AllSliders[0].yPos = 48;
    AllSliders[0].xSize = 200;
    AllSliders[0].min = MIN_SENSITIVITY;
    AllSliders[0].max = MAX_SENSITIVITY;
    AllSliders[0].step = 0.1;
    AllSliders[0].value = &sensitivity;

    // Acceleration slider
    AllSliders[1].xPos = 28;
    AllSliders[1].yPos = 88;
    AllSliders[1].xSize = 200;
    AllSliders[1].min = MIN_TOUCH_ACCELERATION;
    AllSliders[1].max = MAX_TOUCH_ACCELERATION;
    AllSliders[1].step = 0.01;
    AllSliders[1].value = &touchAcceleration;

    // Max gain slider
    AllSliders[2].xPos = 28;
    AllSliders[2].yPos = 128;
    AllSliders[2].xSize = 200;
    AllSliders[2].min = MIN_TOUCH_MAX_GAIN;
    AllSliders[2].max = MAX_TOUCH_MAX_GAIN;
    AllSliders[2].step = 0.1;
    AllSliders[2].value = &touchMaxGain;

    // Reset button
    AllButtons[0].xPos = 78;
    AllButtons[0].yPos = 146;
    AllButtons[0].xSize = 100;
    AllButtons[0].ySize = 24;
    AllButtons[0].OnClick = &resetTouchSettings;
    AllButtons[0].xTextPos = 12;
    AllButtons[0].yTextPos = 19;
    AllButtons[0].text = "Default";

    SetSliderToShow(3);
    SetButtonToShow(1);
    SetCheckBoxToShow(0);
}

/**
 * @brief Init AI settings menu
 *
 */
void initAISettingsMenu()
{

    SetTwoScreenMode(true);

    startChangeMenu(AI_Set);

    renderFunction = &drawAISettingsMenu;

    lastOpenedMenu = &initSelectionMapImageMenu;

    setQuitButton(true);

    // Set AI Settings
    AllButtons[0].xPos = 18;
    AllButtons[0].yPos = 130;
    AllButtons[0].xSize = 55;
    AllButtons[0].ySize = 24;
    AllButtons[0].OnClick = &setBotAmount4;
    AllButtons[0].xTextPos = 3;
    AllButtons[0].yTextPos = 17;
    AllButtons[0].text = "2 vs 2";

    AllButtons[1].xPos = 100;
    AllButtons[1].yPos = 130;
    AllButtons[1].xSize = 55;
    AllButtons[1].ySize = 24;
    AllButtons[1].OnClick = &setBotAmount6;
    AllButtons[1].xTextPos = 13;
    AllButtons[1].yTextPos = 17;
    AllButtons[1].text = "3 vs 3";

    AllButtons[2].xPos = 180;
    AllButtons[2].yPos = 130;
    AllButtons[2].xSize = 55;
    AllButtons[2].ySize = 24;
    AllButtons[2].OnClick = &setBotAmount10;
    AllButtons[2].xTextPos = 23;
    AllButtons[2].yTextPos = 17;
    AllButtons[2].text = "5 vs 5";

    AllCheckBoxs[0].xPos = 50;
    AllCheckBoxs[0].yPos = 58;
    AllCheckBoxs[0].xSize = 20;
    AllCheckBoxs[0].ySize = 20;
    AllCheckBoxs[0].value = &equalTeam;

    // Set show Anim checkbox
    AllCheckBoxs[1].xPos = 165;
    AllCheckBoxs[1].yPos = 58;
    AllCheckBoxs[1].xSize = 20;
    AllCheckBoxs[1].ySize = 20;
    AllCheckBoxs[1].value = &PlayerAnim;

    SetButtonToShow(3);
    SetCheckBoxToShow(2);
}

void setBotAmount4()
{
    amountOfBots = 4;
}
void setBotAmount6()
{
    amountOfBots = 6;
}
void setBotAmount10()
{
    amountOfBots = 10;
}

/**
 * @brief Init controls change menu
 *
 */
void initControlsChangeMenu()
{
    SetTwoScreenMode(true);

    startChangeMenu(CONTROLSCHANGE);

    renderFunction = &drawControlsChangeMenu;

    lastOpenedMenu = &initControlsSettingsMenu;

    onCloseMenu = &unloadControlsChangeMenu;
    haveToCallOnCloseMenu = true;

    setQuitButton(true);

    // Set change controls button
    AllButtons[0].xPos = 15;
    AllButtons[0].yPos = 167;
    AllButtons[0].xSize = 100;
    AllButtons[0].ySize = 24;
    AllButtons[0].OnClick = &changeControlsPage;
    AllButtons[0].parameter = 1;
    AllButtons[0].xTextPos = 7;
    AllButtons[0].yTextPos = 22;
    AllButtons[0].text = "<-";

    AllButtons[1].xPos = 140;
    AllButtons[1].yPos = 167;
    AllButtons[1].xSize = 100;
    AllButtons[1].ySize = 24;
    AllButtons[1].OnClick = &changeControlsPage;
    AllButtons[1].parameter = 0;
    AllButtons[1].xTextPos = 23;
    AllButtons[1].yTextPos = 22;
    AllButtons[1].text = "->";

    // Set change controls button
    AllButtons[2].xPos = 15;
    AllButtons[2].yPos = 40;
    AllButtons[2].xSize = 100;
    AllButtons[2].ySize = 24;
    AllButtons[2].OnClick = &startScanForInput;
    if (controlsPage == 0)
    {
        AllButtons[2].parameter = FIRE_BUTTON;
        AllButtons[2].xTextPos = 6;
        AllButtons[2].yTextPos = 4;
        AllButtons[2].text = "Fire";

        AllButtons[3].parameter = JUMP_BUTTON;
        AllButtons[3].xTextPos = 22;
        AllButtons[3].yTextPos = 4;
        AllButtons[3].text = "Jump";

        AllButtons[4].parameter = LEFT_BUTTON;
        AllButtons[4].xTextPos = 4;
        AllButtons[4].yTextPos = 9;
        AllButtons[4].text = "Move left";

        AllButtons[5].parameter = RIGHT_BUTTON;
        AllButtons[5].xTextPos = 19;
        AllButtons[5].yTextPos = 9;
        AllButtons[5].text = "Move right";

        AllButtons[6].parameter = UP_BUTTON;
        AllButtons[6].xTextPos = 3;
        AllButtons[6].yTextPos = 14;
        AllButtons[6].text = "Move forward";

        AllButtons[7].parameter = DOWN_BUTTON;
        AllButtons[7].xTextPos = 18;
        AllButtons[7].yTextPos = 14;
        AllButtons[7].text = "Move backward";

        SetButtonToShow(8);
    }
    else if (controlsPage == 1)
    {
        AllButtons[2].parameter = LOOK_LEFT_BUTTON;
        AllButtons[2].xTextPos = 4;
        AllButtons[2].yTextPos = 4;
        AllButtons[2].text = "Look left";

        AllButtons[3].parameter = LOOK_RIGHT_BUTTON;
        AllButtons[3].xTextPos = 19;
        AllButtons[3].yTextPos = 4;
        AllButtons[3].text = "Look right";

        AllButtons[4].parameter = LOOK_UP_BUTTON;
        AllButtons[4].xTextPos = 5;
        AllButtons[4].yTextPos = 9;
        AllButtons[4].text = "Look up";

        AllButtons[5].parameter = LOOK_DOWN_BUTTON;
        AllButtons[5].xTextPos = 19;
        AllButtons[5].yTextPos = 9;
        AllButtons[5].text = "Look down";

        AllButtons[6].parameter = DEFUSE_BUTTON;
        AllButtons[6].xTextPos = 5;
        AllButtons[6].yTextPos = 14;
        AllButtons[6].text = "Defuse";

        AllButtons[7].parameter = SCOPE_BUTTON;
        AllButtons[7].xTextPos = 21;
        AllButtons[7].yTextPos = 14;
        AllButtons[7].text = "Scope";

        SetButtonToShow(8);
    }
    else if (controlsPage == 2)
    {
        AllButtons[2].parameter = LEFT_GUN;
        AllButtons[2].xTextPos = 1;
        AllButtons[2].yTextPos = 4;
        AllButtons[2].text = "Previous weapon";

        AllButtons[3].parameter = RIGHT_GUN;
        AllButtons[3].xTextPos = 18;
        AllButtons[3].yTextPos = 4;
        AllButtons[3].text = "Next weapon";

        AllButtons[4].parameter = DROP_GUN_BUTTON;
        AllButtons[4].xTextPos = 3;
        AllButtons[4].yTextPos = 9;
        AllButtons[4].text = "Drop weapon";

        SetButtonToShow(5);
    }

    AllButtons[3].xPos = 140;
    AllButtons[3].yPos = 40;
    AllButtons[3].xSize = 100;
    AllButtons[3].ySize = 24;
    AllButtons[3].OnClick = &startScanForInput;

    // Set change controls button
    AllButtons[4].xPos = 15;
    AllButtons[4].yPos = 80;
    AllButtons[4].xSize = 100;
    AllButtons[4].ySize = 24;
    AllButtons[4].OnClick = &startScanForInput;

    AllButtons[5].xPos = 140;
    AllButtons[5].yPos = 80;
    AllButtons[5].xSize = 100;
    AllButtons[5].ySize = 24;
    AllButtons[5].OnClick = &startScanForInput;

    // Set change controls button
    AllButtons[6].xPos = 15;
    AllButtons[6].yPos = 120;
    AllButtons[6].xSize = 100;
    AllButtons[6].ySize = 24;
    AllButtons[6].OnClick = &startScanForInput;

    AllButtons[7].xPos = 140;
    AllButtons[7].yPos = 120;
    AllButtons[7].xSize = 100;
    AllButtons[7].ySize = 24;
    AllButtons[7].OnClick = &startScanForInput;
}

/**
 * @brief Init map slection with image menu
 *
 */
void initSelectionMapImageMenu()
{
    SetTwoScreenMode(true);

    startChangeMenu(MAP_SELECTION_IMAGE);

    renderFunction = &drawSelectionMapImageMenu;

    // Local multiplayer host: back to the room
    if (localIsHost && localState == LOCAL_LOBBY)
        lastOpenedMenu = &initLocalLobbyMenu;
    else
        lastOpenedMenu = &initMainMenu;

    onCloseMenu = &unloadSelectionMapImageMenu;
    haveToCallOnCloseMenu = true;

    setQuitButton(true);

    // Loaded during the vertical blank (no blinking)
    CS_TextureLoadDeferredBottom(&BottomScreenSpritesMaterials[6], &Palettes[10], allMaps[currentSelectionMap].image, 1);

    // Set change controls button
    AllButtons[0].xPos = 35;
    AllButtons[0].yPos = 164;
    AllButtons[0].xSize = 40;
    AllButtons[0].ySize = 32;
    AllButtons[0].OnClick = &ChangeMap;
    AllButtons[0].parameter = 0;
    AllButtons[0].xTextPos = 6;
    AllButtons[0].yTextPos = 22;
    AllButtons[0].text = "<-";

    AllButtons[1].xPos = 256 - 35 - 40;
    AllButtons[1].yPos = 164;
    AllButtons[1].xSize = 40;
    AllButtons[1].ySize = 32;
    AllButtons[1].OnClick = &ChangeMap;
    AllButtons[1].parameter = 1;
    AllButtons[1].xTextPos = 24;
    AllButtons[1].yTextPos = 22;
    AllButtons[1].text = "->";

    AllButtons[2].xPos = 256 / 2 - 40;
    AllButtons[2].yPos = 164;
    AllButtons[2].xSize = 80;
    AllButtons[2].ySize = 32;
    AllButtons[2].OnClick = &AskGameMode;
    AllButtons[2].xTextPos = 14;
    AllButtons[2].yTextPos = 22;
    AllButtons[2].text = "Start";

    AllButtons[3].xPos = 5;
    AllButtons[3].yPos = 26;
    AllButtons[3].xSize = 25;
    AllButtons[3].ySize = 20;
    AllButtons[3].OnClick = &initAISettingsMenu;
    AllButtons[3].xTextPos = 1;
    AllButtons[3].yTextPos = 4;
    AllButtons[3].text = "Mod";

    SetButtonToShow(4);
}

/**
 * @brief Init map selection as basic list (not implemented, maybe to remove)
 *
 */
void initSelectionMapListMenu()
{
    SetTwoScreenMode(true);

    startChangeMenu(MAP_SELECTION_LIST);

    renderFunction = &drawSelectionMapListMenu;

    lastOpenedMenu = &initSelectionMapImageMenu;

    setQuitButton(true);

    // Set change controls button
    AllButtons[0].xPos = 40;
    AllButtons[0].yPos = 40;
    AllButtons[0].xSize = 100;
    AllButtons[0].ySize = 32;
    AllButtons[0].OnClick = &initControlsChangeMenu;
    AllButtons[0].xTextPos = 5;
    AllButtons[0].yTextPos = 6;
    AllButtons[0].text = "<-";

    AllButtons[1].xPos = 140;
    AllButtons[1].yPos = 40;
    AllButtons[1].xSize = 100;
    AllButtons[1].ySize = 32;
    AllButtons[1].OnClick = &initControlsChangeMenu;
    AllButtons[1].xTextPos = 17;
    AllButtons[1].yTextPos = 6;
    AllButtons[1].text = "->";

    SetButtonToShow(2);
}

/**
 * @brief Init online error menu
 *
 */
void initPartyModeSelectionMenu()
{
    SetTwoScreenMode(false);

    startChangeMenu(PARTY_MODE_SELECTION_LIST);

    renderFunction = &drawPartyModeSelectionMenu;
    lastOpenedMenu = &initSelectionMapImageMenu;

    // Single player button
    AllButtons[0].xPos = 40;
    AllButtons[0].yPos = 56;
    AllButtons[0].xSize = ScreenWidth - 80;
    AllButtons[0].ySize = 24;
    AllButtons[0].OnClick = &StartSinglePlayer;
    AllButtons[0].parameter = 1;
    AllButtons[0].xTextPos = 13;
    AllButtons[0].yTextPos = 8;
    AllButtons[0].text = "Casual";

    // Multiplayer button
    AllButtons[1].xPos = 40;
    AllButtons[1].yPos = 88;
    AllButtons[1].xSize = ScreenWidth - 80;
    AllButtons[1].ySize = 24;
    AllButtons[1].OnClick = &StartSinglePlayer;
    AllButtons[1].parameter = 0;
    AllButtons[1].isHidden = false;
    AllButtons[1].xTextPos = 11;
    AllButtons[1].yTextPos = 12;
    AllButtons[1].text = "Competitive";

    // Deathmatch
    AllButtons[2].xPos = 40;
    AllButtons[2].yPos = 120;
    AllButtons[2].xSize = ScreenWidth - 80;
    AllButtons[2].ySize = 24;
    AllButtons[2].OnClick = &StartSinglePlayer;
    AllButtons[2].parameter = 3;
    AllButtons[2].isHidden = false;
    AllButtons[2].xTextPos = 11;
    AllButtons[2].yTextPos = 16;
    AllButtons[2].text = "Deathmatch";

    // Deathmatch
    AllButtons[3].xPos = 40;
    AllButtons[3].yPos = 152;
    AllButtons[3].xSize = ScreenWidth - 80;
    AllButtons[3].ySize = 24;
    AllButtons[3].OnClick = &StartSinglePlayer;
    AllButtons[3].parameter = 4;
    AllButtons[3].isHidden = false;
    AllButtons[3].xTextPos = 12;
    AllButtons[3].yTextPos = 20;
    AllButtons[3].text = "GunGame";

    SetButtonToShow(4);
    setQuitButton(true);
}

/**
 * @brief Init multiplayer menu
 *
 */
void initJoinCreatePartyMenu()
{
    SetTwoScreenMode(true);

    startChangeMenu(JOIN_CREATE_PARTY);

    renderFunction = &drawJoinCreatePartyMenu;

    lastOpenedMenu = &initMainMenu;

    setQuitButton(true);

    // Set change controls button
    AllButtons[0].xPos = 36;
    AllButtons[0].yPos = 68;
    AllButtons[0].xSize = 190;
    AllButtons[0].ySize = 26;
    AllButtons[0].OnClick = &JoinParty;
    AllButtons[0].parameter = JOIN_RANDOM_PARTY;
    AllButtons[0].xTextPos = 7;
    AllButtons[0].yTextPos = 9;
    AllButtons[0].text = "Join a random party";

    AllButtons[1].xPos = 36;
    AllButtons[1].yPos = 104;
    AllButtons[1].xSize = 190;
    AllButtons[1].ySize = 26;
    AllButtons[1].OnClick = &initEnterCodeMenu;
    AllButtons[1].xTextPos = 6;
    AllButtons[1].yTextPos = 14;
    AllButtons[1].text = "Join a private party";

    AllButtons[2].xPos = 36;
    AllButtons[2].yPos = 140;
    AllButtons[2].xSize = 190;
    AllButtons[2].ySize = 26;
    AllButtons[2].OnClick = &JoinParty;
    AllButtons[2].parameter = CREATE_PRIVATE_PARTY;
    AllButtons[2].xTextPos = 5;
    AllButtons[2].yTextPos = 18;
    AllButtons[2].text = "Create a private party";

    AllButtons[3].xPos = 1;
    AllButtons[3].yPos = 2;
    AllButtons[3].xSize = 28;
    AllButtons[3].ySize = 22;
    AllButtons[3].OnClick = &initEnterIPMenu;
    AllButtons[3].xTextPos = 1;
    AllButtons[3].yTextPos = 1;
    AllButtons[3].text = "IP";

    // Local multiplayer (NiFi), above the online buttons
    AllButtons[4].xPos = 36;
    AllButtons[4].yPos = 32;
    AllButtons[4].xSize = 190;
    AllButtons[4].ySize = 26;
    AllButtons[4].OnClick = &initLocalRoomsMenu;
    AllButtons[4].xTextPos = 11;
    AllButtons[4].yTextPos = 5;
    AllButtons[4].text = "Local game";

    SetButtonToShow(5);
}

/**
 * @brief Init enter code menu
 *
 */
void initEnterCodeMenu()
{
    SetTwoScreenMode(false);

    startChangeMenu(ENTER_CODE);

    renderFunction = &drawEnterCodeMenu;

    isShowingKeyBoard = true;
    returnToMenuOnCancel = JOIN_CREATE_PARTY;
    returnToMenuOnSucces = 2;
    keyboardAction = KEYBOARD_ACTION_ENTER_CODE;

    onKeyboardCloseCancel = &ChangeMenu;
    onKeyboardCloseSucces = &JoinParty;

    maxInputLength = 5;
    minInputLength = 5;
    SetCanChangeCase(false);
    isUpperCase = true;
    strncpy(tempText, "", 21);
}

/**
 * @brief Init enter Ip menu
 *
 */
 void initEnterIPMenu()
 {
     SetTwoScreenMode(false);
 
     startChangeMenu(ENTER_IP);
 
     renderFunction = &drawEnterCodeMenu;
 
     isShowingKeyBoard = true;
     returnToMenuOnCancel = JOIN_CREATE_PARTY;
     returnToMenuOnSucces = JOIN_CREATE_PARTY;
     keyboardAction = KEYBOARD_ACTION_ENTER_IP;
 
     onKeyboardCloseCancel = &ChangeMenu;
     onKeyboardCloseSucces = &ChangeMenu;
 
     maxInputLength = 15;
     minInputLength = 5;
     SetCanChangeCase(true);
     isUpperCase = false;
     strncpy(tempText, IpToGo, 21);
 }

/**
 * @brief Init online error menu
 *
 */
void initOnlineErrorMenu()
{
    SetTwoScreenMode(false);

    startChangeMenu(ONLINE_ERROR);

    renderFunction = &drawOnlineErrorMenu;
    lastOpenedMenu = &initMainMenu;

    setQuitButton(true);
}

void initStatsMenu()
{
    SetTwoScreenMode(false);

    startChangeMenu(STATS);

    renderFunction = &drawStatsMenu;
    lastOpenedMenu = &initMainMenu;

    setQuitButton(true);
}

/**
 * @brief Draw game menu
 *
 */
void drawGameMenu()
{
    // Print texts
    TextPrint(0,        // Font slot
                 12, 1,    // Coordinates x(column), y(row)
                 NE_White, // Color
                 "Main menu");

    if (isPrivate)
    {
        char PartyCodeText[40];
        snprintf(PartyCodeText, sizeof(PartyCodeText), "%s", TR("Party code: "));
        sprintf(PartyCodeText + strlen(PartyCodeText), "%s ", partyCode);
        printLongText(10, 23, 3, PartyCodeText);
    }
}

/**
 * @brief Draw score menu
 *
 */
void drawScoreMenu()
{
    if (!WaitForTeamResponse && localPlayer->Team == SPECTATOR)
        ButtonToShow = 2;
    else if (!WaitForTeamResponse) /////////////////////////////////////////////////////////////////////////////////////////////CHECK THIS
        ButtonToShow = 0;

    // Draw white bars
    NE_2DDrawQuad(0, 25, 256, 28, 19, RGB15(31, 31, 31));
    NE_2DDrawQuad(126, 28, 130, 180, 19, RGB15(31, 31, 31));
    if (!showFinalScore)
    {
        TextPrint(0,        // Font slot
                     11, 1,    // Coordinates x(column), y(row)
                     NE_White, // Color
                     "Score table");
    }
    else
    {
        TextPrint(0,        // Font slot
                     9, 1,     // Coordinates x(column), y(row)
                     NE_White, // Color
                     "Party finished");
    }

    // Counter terrorists text
    char CounterScoreText[40];
    snprintf(CounterScoreText, sizeof(CounterScoreText), "%s", TR("Counter t"));
    int offset = 0;
    if (!allPartyModes[currentPartyMode].noScore)
    {
        sprintf(CounterScoreText + strlen(CounterScoreText), ": %d ", CounterScore);
    }
    else
    {
        offset = 2;
    }
    TextPrint(0,             // Font slot
                 1 + offset, 4, // Coordinates x(column), y(row)
                 NE_White,      // Color
                 CounterScoreText);

    // Show each counter terrorists player
    int Count1 = 0;
    for (int i = 0; i < MaxPlayer; i++)
    {
        if (AllPlayers[i].Team == COUNTERTERRORISTS)
        {
            int y = 6 + Count1 * 4;

            char playerName[PLAYER_MAX_LENGTH];

            sprintf(playerName, "%s", AllPlayers[i].name);
            TextPrint(0,        // Font slot
                         1, y,     // Coordinates x(column), y(row)
                         NE_White, // Color
                         playerName);

            char playerValues[PLAYER_MAX_LENGTH];
            snprintf(playerValues, sizeof(playerValues), TR("Kills:  %d"), AllPlayers[i].KillCount);
            TextPrint(0,                 // Font slot
                         1, y + 1,          // Coordinates x(column), y(row)
                         RGB15(17, 17, 17), // Color
                         playerValues);
            snprintf(playerValues, sizeof(playerValues), TR("Deaths: %d"), AllPlayers[i].DeathCount);
            TextPrint(0,                 // Font slot
                         1, y + 2,          // Coordinates x(column), y(row)
                         RGB15(17, 17, 17), // Color
                         playerValues);

            Count1++;
        }
    }

    // Counter terrorists text
    char TerroristsScoreText[40];
    snprintf(TerroristsScoreText, sizeof(TerroristsScoreText), "%s", TR("Terrorists"));
    if (!allPartyModes[currentPartyMode].noScore)
    {
        sprintf(TerroristsScoreText + strlen(TerroristsScoreText), ": %d ", TerroristsScore);
    }

    TextPrint(0,              // Font slot
                 17 + offset, 4, // Coordinates x(column), y(row)
                 NE_White,       // Color
                 TerroristsScoreText);

    // Show each terrorists player
    int Count2 = 0;
    for (int i = 0; i < MaxPlayer; i++)
    {
        if (AllPlayers[i].Team == TERRORISTS)
        {
            int y = 6 + Count2 * 4;

            char playerName[PLAYER_MAX_LENGTH];
            // sprintf(playerName, "id: %d", AllPlayers[i].Id);
            sprintf(playerName, "%s", AllPlayers[i].name);
            TextPrint(0,        // Font slot
                         17, y,    // Coordinates x(column), y(row)
                         NE_White, // Color
                         playerName);

            char playerValues[PLAYER_MAX_LENGTH];
            snprintf(playerValues, sizeof(playerValues), TR("Kills:  %d"), AllPlayers[i].KillCount);
            TextPrint(0,                 // Font slot
                         17, y + 1,         // Coordinates x(column), y(row)
                         RGB15(17, 17, 17), // Color
                         playerValues);
            snprintf(playerValues, sizeof(playerValues), TR("Deaths: %d"), AllPlayers[i].DeathCount);
            TextPrint(0,                 // Font slot
                         17, y + 2,         // Coordinates x(column), y(row)
                         RGB15(17, 17, 17), // Color
                         playerValues);

            Count2++;
        }
    }
}

/**
 * @brief Draw shop categories menu
 *
 */
void drawShopCategoriesMenu()
{
    // Draw white bars
    NE_2DDrawQuad(ScreenCenterWidth - 1, 23, ScreenCenterWidth + 1, ScreenHeightFixed, 0, RGB15(31, 31, 31));
    NE_2DDrawQuad(0, (198 - 23) / 3 - 1 + 23, ScreenWidth, (198 - 23) / 3 + 2 + 23, 0, RGB15(31, 31, 31));
    NE_2DDrawQuad(0, (198 - 23) / 3 * 2 - 1 + 23, ScreenWidth, (198 - 23) / 3 * 2 + 2 + 23, 0, RGB15(31, 31, 31));

    // Show texts
    TextPrint(0,        // Font slot
                 14, 1,    // Coordinates x(column), y(row)
                 NE_White, // Color
                 "Shop");

    char MoneyText[30];
    sprintf(MoneyText, "%d$", localPlayer->Money);
    TextPrint(0,        // Font slot
                 1, 1,     // Coordinates x(column), y(row)
                 NE_White, // Color
                 MoneyText);

    TextPrint(0,        // Font slot
                 4, 6,     // Coordinates x(column), y(row)
                 NE_White, // Color
                 "PISTOLS");

    TextPrint(0,        // Font slot
                 5, 13,    // Coordinates x(column), y(row)
                 NE_White, // Color
                 "HEAVY");

    TextPrint(0,        // Font slot
                 6, 21,    // Coordinates x(column), y(row)
                 NE_White, // Color
                 "SMG");

    TextPrint(0,        // Font slot
                 21, 6,    // Coordinates x(column), y(row)
                 NE_White, // Color
                 "RIFLES");

    TextPrint(0,        // Font slot
                 20, 13,   // Coordinates x(column), y(row)
                 NE_White, // Color
                 "EQUIPMENT");

    TextPrint(0,        // Font slot
                 20, 21,   // Coordinates x(column), y(row)
                 NE_White, // Color
                 "GRENADES");
}

/**
 * @brief Draw settings menu
 *
 */
void drawSettingsMenu()
{
    TextPrint(0,        // Font slot
                 12, 1,    // Coordinates x(column), y(row)
                 NE_White, // Color
                 "Settings");
}

/**
 * @brief Draw settings > general menu
 *
 */
void drawGeneralSettingsMenu()
{
    TextPrint(0,        // Font slot
                 12, 1,    // Coordinates x(column), y(row)
                 NE_White, // Color
                 "General");

    TextPrint(0,        // Font slot
                 18, 10,   // Coordinates x(column), y(row)
                 NE_White, // Color
                 "Keyboard mode");

    TextPrint(0, 18, 15, NE_White, "Language:");

    printLongText(1, 16, 3, "Use Rumble Pack (cause crash on 3DS)");

    char gamePadSensitivityText[40];
    snprintf(gamePadSensitivityText, sizeof(gamePadSensitivityText), TR("Crosshair transparency: %d%%"), (int)(*AllSliders[0].value * 100));
    printLongText(1, 16, 15, gamePadSensitivityText);
}

/**
 * @brief Draw settings > network menu
 *
 */
void drawNetworkSettingsMenu()
{
    TextPrint(0,        // Font slot
                 12, 1,    // Coordinates x(column), y(row)
                 NE_White, // Color
                 "Network");

    printLongText(1, 16, 3, "Show Ping");

    if (!networkSettingsAvailable())
    {
        printLongText(1, 31, 12, "Not available during a game");
        return;
    }

    // Access point used by the online mode
    TextPrint(0, 1, 10, NE_White, "Access point:");
    if (wifiHasSavedAccessPoint())
    {
        char ssid[WIFI_SSID_MAX + 1];
        snprintf(ssid, sizeof(ssid), "%.30s", wifiSavedSsid);
        NE_TextPrint(0, 1, 11, NE_White, ssid);
    }
    else
    {
        TextPrint(0, 1, 11, NE_White, "Console settings");
    }

    // Result of the test
    const char *testText = wifiTestText();
    if (testText[0] != '\0')
        printLongText(1, 31, 21, (char *)testText);
    const char *testDetail = wifiTestDetail();
    if (testDetail[0] != '\0')
        NE_TextPrint(0, 1, 23, NE_White, testDetail);
}

/**
 * @brief Draw quit menu
 *
 */
void drawQuitMenu()
{
    if (isInTutorial)
    {
        TextPrint(0,        // Font slot
                     7, 3,     // Coordinates x(column), y(row)
                     NE_White, // Color
                     "Skip the tutorial?");
    }
    else
    {
        printLongText(2, 30, 3, "Are you sure you want to quit the game?");
    }
}

/**
 * @brief Draw shop menu
 *
 */
void drawShopMenu()
{
    NE_2DDrawQuad(160, 26, 255, 144, 1, RGB15(4, 4, 4));                                   // Draw gun details background
    // Draw gun: real size x1.25 (96x96 -> 120x120), centered in the old
    // 118x118 area (26..144). Before, the images were stretched to 118x118
    // (x1.23: the wider pixels were placed irregularly), now one pixel out of
    // 4 is wider.
    NE_Material *gunMaterial = BottomScreenSpritesMaterials[6];
    if (gunMaterial != NULL && gunMaterial->texindex != NE_NO_TEXTURE)
    {
        int gunWidth, gunHeight;
        CS_TextureGetRealSize(gunMaterial, &gunWidth, &gunHeight);
        gunWidth = gunWidth * 5 / 4;
        gunHeight = gunHeight * 5 / 4;
        int gunX = 85 - gunWidth / 2;
        int gunY = 85 - gunHeight / 2;
        CS_2DDrawTexturedQuad(gunX, gunY, gunX + gunWidth, gunY + gunHeight, 1, gunMaterial);
    }

    // Title
    TextPrint(0,        // Font slot
                 14, 1,    // Coordinates x(column), y(row)
                 NE_White, // Color
                 "Shop");

    char MoneyText[30];
    sprintf(MoneyText, "%d$", localPlayer->Money);
    TextPrint(0,        // Font slot
                 1, 1,     // Coordinates x(column), y(row)
                 NE_White, // Color
                 MoneyText);

    if (GetShopCategory() < 4) // If current shop category is guns
    {
        // Gun name
        printLongConstChar(21, 31, 4, AllGuns[SelectedGunShop].name);

        // Gun damage
        TextPrint(0,        // Font slot
                     21, 7,    // Coordinates x(column), y(row)
                     NE_White, // Color
                     "Damage");
        char DamageText[4];

        sprintf(DamageText, "%d", AllGuns[SelectedGunShop].Damage);
        TextPrint(0,        // Font slot
                     21, 8,    // Coordinates x(column), y(row)
                     NE_White, // Color
                     DamageText);

        // Gun fire rate
        TextPrint(0,        // Font slot
                     21, 11,   // Coordinates x(column), y(row)
                     NE_White, // Color
                     "Fire rate");
        char FireRateText[10];
        sprintf(FireRateText, "%d RPM", (int)(1.0 / (AllGuns[SelectedGunShop].fireRate / 3600.0)));
        TextPrint(0,        // Font slot
                     21, 12,   // Coordinates x(column), y(row)
                     NE_White, // Color
                     FireRateText);

        // Gun price
        TextPrint(0,        // Font slot
                     21, 15,   // Coordinates x(column), y(row)
                     NE_White, // Color
                     "Price");
        char PriceText[7];
        sprintf(PriceText, "%d$", AllGuns[SelectedGunShop].Price);
        TextPrint(0,        // Font slot
                     21, 16,   // Coordinates x(column), y(row)
                     NE_White, // Color
                     PriceText);
    }
    else if (GetShopCategory() == 4) // If current shop category is equipements
    {
        // Gun name
        printLongConstChar(21, 31, 4, allEquipments[SelectedGunShop - GunCount - shopGrenadeCount].name);

        // Gun price
        TextPrint(0,        // Font slot
                     21, 15,   // Coordinates x(column), y(row)
                     NE_White, // Color
                     "Price");

        char PriceText[7];
        sprintf(PriceText, "%d$", allEquipments[SelectedGunShop - GunCount - shopGrenadeCount].Price);
        TextPrint(0,        // Font slot
                     21, 16,   // Coordinates x(column), y(row)
                     NE_White, // Color
                     PriceText);

        // Print description
        printLongConstChar(21, 31, 7, allEquipments[SelectedGunShop - GunCount - shopGrenadeCount].description);
    }
    else if (GetShopCategory() == 5) // If current shop category is grenades
    {
        // Gun name
        printLongConstChar(21, 31, 4, AllGrenades[SelectedGunShop - GunCount].name);

        // Gun price
        TextPrint(0,        // Font slot
                     21, 15,   // Coordinates x(column), y(row)
                     NE_White, // Color
                     "Price");

        char PriceText[7];
        sprintf(PriceText, "%d$", AllGrenades[SelectedGunShop - GunCount].Price);
        TextPrint(0,        // Font slot
                     21, 16,   // Coordinates x(column), y(row)
                     NE_White, // Color
                     PriceText);

        // Print description
        printLongConstChar(21, 31, 7, AllGrenades[SelectedGunShop - GunCount].description);
    }
}

/**
 * @brief Draw gamepad menu
 *
 */
void drawControllerMenu()
{
    if (!isLeftControls)
    {
        NE_2DDrawQuad(40, 30, 255, 194, 1, RGB15(4, 4, 4));                                        // touch pad area
        CS_2DDrawTexturedQuad(4, 32, 4 + 36 - 4, 30 + 36 - 2, 1, BottomScreenSpritesMaterials[7]); // Jump button
        CS_2DDrawTexturedQuad(4, 74, 4 + 36 - 4, 72 + 36 - 2, 1, BottomScreenSpritesMaterials[8]); // Reload button
    }
    else
    {
        NE_2DDrawQuad(0, 30, 215, 194, 1, RGB15(4, 4, 4));                                             // touch pad area
        CS_2DDrawTexturedQuad(220, 32, 220 + 36 - 4, 30 + 36 - 2, 1, BottomScreenSpritesMaterials[7]); // Jump button
        CS_2DDrawTexturedQuad(220, 74, 220 + 36 - 4, 72 + 36 - 2, 1, BottomScreenSpritesMaterials[8]); // Reload button
    }

    // Print texts (with the left controls, the drop button is on the right of
    // the title: the title is moved to the left)
    TextPrint(0,                         // Font slot
                 isLeftControls ? 9 : 13, 1, // Coordinates x(column), y(row)
                 NE_White,                  // Color
                 "Gamepad");

}

/**
 * @brief Draw main menu
 *
 */
void drawMainMenu()
{

    // Print texts
    TextPrint(0,        // Font slot
                 10, 1,    // Coordinates x(column), y(row)
                 NE_White, // Color
                 GAME_NAME);

    TextPrint(0,        // Font slot
                 1, 22,    // Coordinates x(column), y(row)
                 NE_White, // Color
                 GAME_VERSION);

}

/**
 * @brief Draw change name menu
 *
 */
void drawChangeNameMenu()
{
    // Nothing here
}

/**
 * @brief Draw chat menu (TODO)
 *
 */
void drawChatMenu()
{
    // Nothing here
}

/**
 * @brief Draw controls settings menu
 *
 */
void drawControlsSettingsMenu()
{
    // Print texts
    TextPrint(0,        // Font slot
                 12, 1,    // Coordinates x(column), y(row)
                 NE_White, // Color
                 "Controls");

    printLongText(2, 15, 4, "Left-handed gamepad");
    printLongText(20, 28, 6, "Change controls");

    // Print texts
    TextPrint(0,        // Font slot
                 13, 11,   // Coordinates x(column), y(row)
                 NE_White, // Color
                 "Camera");

    char buttonsSensitivityText[33];
    snprintf(buttonsSensitivityText, sizeof(buttonsSensitivityText), TR("Button sensitivity: %0.1f"), *AllSliders[0].value);
    TextPrint(0, 4, 14, NE_White, buttonsSensitivityText);
}

/**
 * @brief Vote for a mode
 *
 * @param index 0 Competitive, 1 Casual, 2 Deathmatch, 3 GunGame
 */
static void voteForMode(int index)
{
    voteModeIndex = index;
    myModeVote = index;
    SendVoteMode = true;
    UpdateBottomScreenFrameCount += 8;
}

static const char *voteModeNames[MODE_VOTE_COUNT] = {"Competitive", "Casual", "Deathmatch", "GunGame"};

/**
 * @brief Init the menu to vote for the next mode (online warm up)
 *
 */
void initVoteModeMenu()
{
    SetTwoScreenMode(false);

    startChangeMenu(VOTE_MODE);

    renderFunction = &drawVoteModeMenu;
    lastOpenedMenu = &initGameMenu;

    setQuitButton(true);

    for (int i = 0; i < MODE_VOTE_COUNT; i++)
    {
        AllButtons[i].xPos = 40;
        AllButtons[i].yPos = 40 + i * 36;
        AllButtons[i].xSize = 130;
        AllButtons[i].ySize = 28;
        AllButtons[i].OnClick = &voteForMode;
        AllButtons[i].parameter = i;
        AllButtons[i].xTextPos = 6;
        AllButtons[i].yTextPos = (54 + i * 36) / 8; // Centered in the button
        AllButtons[i].text = voteModeNames[i];
    }

    SetButtonToShow(MODE_VOTE_COUNT);
    SetCheckBoxToShow(0);
    SetSliderToShow(0);
}

/**
 * @brief Draw the vote menu: votes of each mode
 *
 */
void drawVoteModeMenu()
{
    TextPrint(0, 8, 1, NE_White, "Next game mode");

    for (int i = 0; i < MODE_VOTE_COUNT; i++)
    {
        char text[16];
        snprintf(text, sizeof(text), "%d%s", modeVotes[i], myModeVote == i ? " <" : "");
        TextPrint(0, 23, (54 + i * 36) / 8, NE_White, text);
    }
}

/**
 * @brief Draw touch camera settings menu
 *
 */
void drawTouchSettingsMenu()
{
    TextPrint(0,        // Font slot
                 10, 1,    // Coordinates x(column), y(row)
                 NE_White, // Color
                 "Touch camera");

    char text[32];
    snprintf(text, sizeof(text), TR("Sensitivity: %0.1f"), *AllSliders[0].value);
    TextPrint(0, 4, 4, NE_White, text);

    snprintf(text, sizeof(text), TR("Acceleration: %0.2f"), *AllSliders[1].value);
    TextPrint(0, 4, 9, NE_White, text);

    snprintf(text, sizeof(text), TR("Max gain: %0.1f"), *AllSliders[2].value);
    TextPrint(0, 4, 14, NE_White, text);
}

/**
 * @brief Draw AI settings menu
 *
 */
void drawAISettingsMenu()
{
    // Print texts
    TextPrint(0,        // Font slot
                 10, 1,    // Coordinates x(column), y(row)
                 NE_White, // Color
                 "Mod settings");

    printLongText(4, 12, 4, "Equal teams:");
    printLongText(12, 31, 4, "Animated model:");
    printLongText(19, 33, 20, "(May cause crashes)");

    char aiAmountText[26];
    snprintf(aiAmountText, sizeof(aiAmountText), TR("The amount of bots: %d"), amountOfBots);
    printLongText(5, 28, 13, aiAmountText);
}

/**
 * @brief Draw controls change menu
 *
 */
void drawControlsChangeMenu()
{
    // Print texts
    TextPrint(0,        // Font slot
                 9, 1,     // Coordinates x(column), y(row)
                 NE_White, // Color
                 "Change controls");

    if (ButtonToShow >= 3)
        // Print texts
        TextPrint(0,        // Font slot
                     3, 6,     // Coordinates x(column), y(row)
                     NE_White, // Color
                     inputsNames[inputs[0 + (controlsPage * 6)].nameIndex]);

    if (ButtonToShow >= 4)
        // Print texts
        TextPrint(0,        // Font slot
                     19, 6,    // Coordinates x(column), y(row)
                     NE_White, // Color
                     inputsNames[inputs[1 + (controlsPage * 6)].nameIndex]);

    if (ButtonToShow >= 5)
        // Print texts
        TextPrint(0,        // Font slot
                     3, 11,    // Coordinates x(column), y(row)
                     NE_White, // Color
                     inputsNames[inputs[2 + (controlsPage * 6)].nameIndex]);

    if (ButtonToShow >= 6)
        // Print texts
        TextPrint(0,        // Font slot
                     19, 11,   // Coordinates x(column), y(row)
                     NE_White, // Color
                     inputsNames[inputs[3 + (controlsPage * 6)].nameIndex]);

    if (ButtonToShow >= 7)
        // Print texts
        TextPrint(0,        // Font slot
                     3, 16,    // Coordinates x(column), y(row)
                     NE_White, // Color
                     inputsNames[inputs[4 + (controlsPage * 6)].nameIndex]);

    if (ButtonToShow >= 8)
        // Print texts
        TextPrint(0,        // Font slot
                     19, 16,   // Coordinates x(column), y(row)
                     NE_White, // Color
                     inputsNames[inputs[5 + (controlsPage * 6)].nameIndex]);
}

/**
 * @brief Draw map selection with image menu
 *
 */
void drawSelectionMapImageMenu()
{
    // Print texts
    TextPrint(0,        // Font slot
                 11, 1,    // Coordinates x(column), y(row)
                 NE_White, // Color
                 "Select map");

    CS_2DDrawTexturedQuad(0 + 32, 20, 192 + 32, 139 + 20, 3, BottomScreenSpritesMaterials[6]); // Draw map image

    // Text background
    NE_PolyFormat(15, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);
    NE_2DDrawQuad(0 + 32, 20, 192 + 32, 16 + 20, 2, RGB15(0, 0, 0));
    NE_PolyFormat(31, 0, NE_LIGHT_0, NE_CULL_BACK, NE_MODULATION);

    // Print map name
    printLongConstChar(4, 31 - 4, 3, allMaps[currentSelectionMap].name);
}

/**
 * @brief Draw map selection with list menu (not implemented, maybe to remove)
 *
 */
void drawSelectionMapListMenu()
{
    // Print texts
    TextPrint(0,        // Font slot
                 11, 1,    // Coordinates x(column), y(row)
                 NE_White, // Color
                 "Select map");
}

/**
 * @brief Draw online error menu
 *
 */
void drawPartyModeSelectionMenu()
{
    TextPrint(0,        // Font slot
                 7, 1,     // Coordinates x(column), y(row)
                 NE_White, // Color
                 "Select a game mode");
}

/**
 * @brief Draw multiplayer menu
 *
 */
void drawJoinCreatePartyMenu()
{
    // Print texts
    TextPrint(0,        // Font slot
                 11, 1,    // Coordinates x(column), y(row)
                 NE_White, // Color
                 "Multiplayer");

    TextPrint(0,        // Font slot
                 4, 23,    // Coordinates x(column), y(row)
                 NE_White, // Color
                 DISCORD_LINK);
}

/**
 * @brief Draw enter code menu
 *
 */
void drawEnterCodeMenu()
{
    // Nothing here
}

/**
 * @brief Draw online error menu
 *
 */
void drawOnlineErrorMenu()
{
    TextPrint(0,        // Font slot
                 11, 1,    // Coordinates x(column), y(row)
                 NE_White, // Color
                 "Information:");

    printLongText(2, 30, 5, errorText);
}

void drawStatsMenu()
{
    // Authors
    TextPrint(0,        // Font slot
                 12, 1,    // Coordinates x(column), y(row)
                 NE_White, // Color
                 "Authors:");

    printLongText(1, 31, 4, "Fewnity - the original idea and code");
    printLongText(1, 31, 7, "IncApuddle - Modeling and visual");
    printLongText(1, 31, 10, "Claude - Porting, code and fixes");

    // Statistics
    TextPrint(0,        // Font slot
                 11, 14,   // Coordinates x(column), y(row)
                 NE_White, // Color
                 "Statistics:");

    char timerText[26];
    snprintf(timerText, sizeof(timerText), TR("Time played: %02dh:%02dm"), totalPlayedHours, totalPlayedMinutes);
    printLongText(1, 31, 16, timerText);

    char deathCountText[26];
    snprintf(deathCountText, sizeof(deathCountText), TR("Death count: %d"), totalDeathCount);
    printLongText(1, 31, 18, deathCountText);

    char botKillCountText[26];
    snprintf(botKillCountText, sizeof(botKillCountText), TR("Bots killed: %d"), totalBotsKillCount);
    printLongText(1, 31, 20, botKillCountText);
}

/**
 * @brief Draw every buttons of the menu
 *
 */
void drawButtons()
{
    for (int i = 0; i < ButtonToShow; i++)
    {
        if (!AllButtons[i].isHidden)
        {
            int ButtonXPosition = AllButtons[i].xPos, ButtonYPosition = AllButtons[i].yPos, ButtonXSize = AllButtons[i].xSize, ButtonYSize = AllButtons[i].ySize;
            NE_2DDrawQuad(ButtonXPosition, ButtonYPosition, ButtonXPosition + ButtonXSize, ButtonYPosition + ButtonYSize, 1, RGB15(5, 5, 5)); // Button background

            // Translated text: centered in the button (the positions were
            // made for the English texts)
            const char *buttonText = TR(AllButtons[i].text);
            if (buttonText != AllButtons[i].text)
            {
                // Centered to the pixel (with columns, the text of small
                // buttons like Drop was moved to the left)
                int textX = ButtonXPosition + (ButtonXSize - (int)strlen(buttonText) * 8) / 2;
                if (textX < 0)
                    textX = 0;
                NE_TextPrintFree(0, textX, AllButtons[i].yTextPos * 8, NE_White, buttonText);
            }
            else
            {
                NE_TextPrint(0,                                       // Font slot
                             AllButtons[i].xTextPos, AllButtons[i].yTextPos, // Coordinates x(column), y(row)
                             NE_White,                                // Color
                             buttonText);
            }
        }
    }
}

/**
 * @brief Draw every checkboxs of the menu
 *
 */
void drawCheckboxs()
{
    for (int i = 0; i < checkBoxToShow; i++)
    {
        int CheckBoxXPosition = AllCheckBoxs[i].xPos, CheckBoxYPosition = AllCheckBoxs[i].yPos, CheckBoxXSize = AllCheckBoxs[i].xSize, CheckBoxYSize = AllCheckBoxs[i].ySize;
        CS_2DDrawTexturedQuadColor(CheckBoxXPosition - 3, CheckBoxYPosition - 3, CheckBoxXPosition + CheckBoxXSize + 3, CheckBoxYPosition + CheckBoxYSize + 3, 2, BottomScreenSpritesMaterials[5], RGB15(4, 4, 4)); // Border
        CS_2DDrawTexturedQuadColor(CheckBoxXPosition - 1, CheckBoxYPosition - 1, CheckBoxXPosition + CheckBoxXSize + 1, CheckBoxYPosition + CheckBoxYSize + 1, 1, BottomScreenSpritesMaterials[5], RGB15(5, 5, 5)); // Background
        if (*AllCheckBoxs[i].value)
            CS_2DDrawTexturedQuadColor(CheckBoxXPosition, CheckBoxYPosition, CheckBoxXPosition + CheckBoxXSize, CheckBoxYPosition + CheckBoxYSize, 0, BottomScreenSpritesMaterials[4], RGB15(31, 31, 31)); // CheckMark
    }
}

/**
 * @brief Draw every sliders of the menu
 *
 */
void drawSliders()
{
    for (int i = 0; i < sliderToShow; i++)
    {
        int SliderXPosition = AllSliders[i].xPos, SliderYPosition = AllSliders[i].yPos, SliderXSize = AllSliders[i].xSize;
        NE_2DDrawQuad(SliderXPosition - 1, SliderYPosition - 2, SliderXPosition + SliderXSize + 1, SliderYPosition + 2, 2, RGB15(5, 5, 5));

        int sliderHandXPos = (int)map(*AllSliders[i].value, AllSliders[i].min, AllSliders[i].max, AllSliders[i].xPos, AllSliders[i].xPos + AllSliders[i].xSize);
        CS_2DDrawTexturedQuadColor(sliderHandXPos - 10, SliderYPosition - 10, sliderHandXPos + 10, SliderYPosition + 10, 1, BottomScreenSpritesMaterials[5], RGB15(7, 7, 7));
    }
}

/**
 * @brief Unload the shop menu
 *
 */
void unloadShopMenu()
{
    // Delete shop gun preview image
    CS_MaterialDeleteSafe(&BottomScreenSpritesMaterials[6]);
    CS_PaletteDeleteSafe(&Palettes[10]);
}

/**
 * @brief Unload the gamepad menu
 *
 */
void unloadControllerMenu()
{
    closeMap();

    // Delete button images
    CS_MaterialDeleteSafe(&BottomScreenSpritesMaterials[7]);
    CS_PaletteDeleteSafe(&controllerJumpPalette);
    CS_MaterialDeleteSafe(&BottomScreenSpritesMaterials[8]);
    CS_PaletteDeleteSafe(&controllerReloadPalette);
}

/**
 * @brief Unload the selection map with image menu
 *
 */
void unloadSelectionMapImageMenu()
{
    // Delete shop gun preview image
    CS_MaterialDeleteSafe(&BottomScreenSpritesMaterials[6]);
    CS_PaletteDeleteSafe(&Palettes[10]);
}

/**
 * @brief Unload change name menu
 *
 */
void unloadChangeNameMenu()
{
    SendPlayerName = true;
}

/**
 * @brief Unloads controls change menu
 *
 */
void unloadControlsChangeMenu()
{
    stopScanForInput();
}
//////////////////////////////////////////////////////////////////////////////
// Local multiplayer (NiFi) menus

static char localRoomButtonTexts[LOCAL_MAX_ROOMS][48];

/**
 * @brief Leave the local mode and go back to the multiplayer menu
 *
 */
static void leaveLocalToMultiplayerMenu()
{
    localLeave();
    initJoinCreatePartyMenu();
}

static void onCreateLocalRoom(int unused)
{
    (void)unused;
    localCreateRoom();
    if (localState == LOCAL_LOBBY)
        initLocalLobbyMenu();
}

static void onJoinLocalRoom(int roomIndex)
{
    localJoinRoom(roomIndex);
    if (localState == LOCAL_CONNECTING)
        initLocalLobbyMenu();
}

/**
 * @brief Init the local multiplayer menu: create a room or join a room found
 * by the scan
 *
 */
void initLocalRoomsMenu()
{
    SetTwoScreenMode(true);

    startChangeMenu(LOCAL_ROOMS);

    renderFunction = &drawLocalRoomsMenu;

    lastOpenedMenu = &leaveLocalToMultiplayerMenu;

    setQuitButton(true);

    // Look for rooms
    localStartScan();

    AllButtons[0].xPos = 56;
    AllButtons[0].yPos = 28;
    AllButtons[0].xSize = 144;
    AllButtons[0].ySize = 24;
    AllButtons[0].OnClick = &onCreateLocalRoom;
    AllButtons[0].parameter = 0;
    AllButtons[0].xTextPos = 10;
    AllButtons[0].yTextPos = 4;
    AllButtons[0].text = "Create room";

    // Rooms found (updated in drawLocalRoomsMenu())
    for (int i = 0; i < LOCAL_MAX_ROOMS; i++)
    {
        AllButtons[i + 1].xPos = 16;
        AllButtons[i + 1].yPos = 80 + i * 26;
        AllButtons[i + 1].xSize = 224;
        AllButtons[i + 1].ySize = 22;
        AllButtons[i + 1].OnClick = &onJoinLocalRoom;
        AllButtons[i + 1].parameter = i;
        AllButtons[i + 1].xTextPos = 3;
        AllButtons[i + 1].yTextPos = (80 + i * 26 + 8) / 8; // Text in the middle of the button
        localRoomButtonTexts[i][0] = '\0';
        AllButtons[i + 1].text = localRoomButtonTexts[i];
        AllButtons[i + 1].isHidden = true;
    }

    SetButtonToShow(1 + LOCAL_MAX_ROOMS);
}

void drawLocalRoomsMenu()
{
    TextPrint(0, 8, 1, NE_White, "Local multiplayer");
    TextPrint(0, 2, 8, NE_White, "Rooms near you:");

    // Update the buttons of the rooms
    for (int i = 0; i < LOCAL_MAX_ROOMS; i++)
    {
        bool visible = i < localRoomCount;
        if (visible)
        {
            snprintf(localRoomButtonTexts[i], sizeof(localRoomButtonTexts[i]), "%-15.15s %d/%d",
                     localRooms[i].hostName, localRooms[i].playersCurrent, LOCAL_MAX_PLAYERS);
        }
        if (AllButtons[i + 1].isHidden == visible)
        {
            AllButtons[i + 1].isHidden = !visible;
            UpdateBottomScreenFrameCount += 8;
        }
    }

    if (localRoomCount == 0)
        TextPrint(0, 2, 11, NE_White, "Searching...");
}

/**
 * @brief Init the room menu (players in the room)
 *
 */
void initLocalLobbyMenu()
{
    SetTwoScreenMode(true);

    startChangeMenu(LOCAL_LOBBY_MENU);

    renderFunction = &drawLocalLobbyMenu;

    lastOpenedMenu = &leaveLocalToMultiplayerMenu;

    setQuitButton(true);

    // Host: choose the map and the mode (like single player), then the game starts
    AllButtons[0].xPos = 76;
    AllButtons[0].yPos = 140;
    AllButtons[0].xSize = 104;
    AllButtons[0].ySize = 24;
    AllButtons[0].OnClick = &initSelectionMapImageMenu;
    AllButtons[0].parameter = 0;
    AllButtons[0].xTextPos = 13;
    AllButtons[0].yTextPos = 18;
    AllButtons[0].text = "Start";
    AllButtons[0].isHidden = !localIsHost;

    SetButtonToShow(1);
}

void drawLocalLobbyMenu()
{
    TextPrint(0, 11, 1, NE_White, localIsHost ? "Your room" : "Room");

    // The counters of the connection are only shown on the error screen

    if (localState == LOCAL_CONNECTING)
    {
        TextPrint(0, 2, 5, NE_White, "Connecting...");
        return;
    }

    char text[32];
    int count = 0;
    for (int i = 0; i < LOCAL_MAX_PLAYERS; i++)
    {
        if (!localLobbyPlayers[i].used)
            continue;
        snprintf(text, sizeof(text), "%d. %s%s", count + 1, localLobbyPlayers[i].name, i == 0 ? TR(" (host)") : "");
        TextPrint(0, 4, 4 + count * 2, NE_White, text); // 6 players: rows 4 to 14
        count++;
    }

    snprintf(text, sizeof(text), TR("Players: %d/%d"), count, LOCAL_MAX_PLAYERS);
    TextPrint(0, 4, 16, NE_White, text);

    if (!localIsHost)
        TextPrint(0, 2, 19, NE_White, "Waiting for the host...");
}
