# Counter Strike Nintendo DS
**Counter Strike demake on Nintendo DS with online multiplayer** (Works on **emulator** and on **real hardware**).


# New version! 1.1.2
The game now ported to a new version of Nitro Engine (0.16)<br/>
New maps(Aim_map, "$2000$", fy_snow, De_Mirage,),<br/>
New modes(Deathmatch, Gungame\Arms Race),<br/>
New "Mod" menu, <br/>
New texture for Terrorists,<br/>
New player models (Animated and Static),<br/>
Now you can choose to which server to connect via IP.<br/>
Now you can play local multiplayer game up to 6 people.<br/>
Now there is an acceleration to a touch screen.<br/>
Now there is a fall damage.<br/>
Now there is English, Russian, German, French, Spanish and Italian Languages. You can switch language in settings by clicking on a language button.<br/>
Now there is Hostage Rescue mode.<br/>

<img src="/Screenshots/1.png" width="31%"> <img src="/Screenshots/2.png" width="31%"> <img src="/Screenshots/3.png" width="31%">

For **multiplayer** on **emulator**, please use [RetroArch with "melonDS DS" core](https://www.retroarch.com/platforms.html).<br/>
Don't forget to configure button layout and Hotkeys.<br/>
Also it works on **Android**.<br/>

## How to install the game

### On DS flashcard
1. Put the .nds on the microSD card

### On DSi/3DS SD card
1. Install [TWiLight Menu++](https://wiki.ds-homebrew.com/twilightmenu/installing)
2. Put the .nds on the SD card
3. In TWiLight Menu++, find the game and press Y on it
4. Set **Run in** to **DS mode*

## Network Setup
- Create a Wi-Fi network without a password or with WEP security. You can use your Android phone, a compatible router, or a Linux/MacOS computer with Wi-Fi adapter to do a hotspot
### On DS
1. Start a game that **supports online multiplayer** like **Mario Kart DS**
2. Open the **Wi-Fi setup** and select an available Wi-Fi slot
3. Search for an access point and add your Wi-Fi

### On DSi
1. Open **System Settings**
2. Open **Internet**
3. Open **Connection Settings**
4. Select an available Wi-Fi slot (it must be Connection 1, 2, or 3!)
5. Search for an access point and add your Wi-Fi

### On 3DS
1. Open **Settings**
2. Open **Internet Settings**
3. Open the **Nintendo DS Connection** menu and select an available Wi-Fi slot
4. Search for an access point and add your Wi-Fi

## How to compile the game
1. Install BlocksDS: https://blocksds.skylyrac.net/docs/setup/
2. Install Nitro Engine 0.15.4 in one of the following ways:
  - using the package: `wf-pacman -Sy blocksds-nitroengine`;
  - from the source code: in the `nitro-engine-0.15.4` folder, run `make install`.<br/>
  This will build both versions of the library, `libNE` and `libNE_debug`.
3. In the **MSYS2 UCRT64** terminal (not cmd.exe), navigate to the game folder
(`cd /opt/Counter-Strike-nds`) and run `make`. This will create the file `counter_strike_ds.nds`.

Note : To avoid coding collisions, path finding..., there is a Godot and Unity projects to export code : https://github.com/IncApuddle/Counter-Strike-DS-MapTools-Project

## TODO
- [x] make a few strategies for bots
- [x] make shotgun reload work.
- [x] Smoke doesn't affect bots at this time
- [x] Add dropping weapons
- [x] Ad hoc (Ni-Fi) multiplayer
- [x] Add fall damage
- [x] Death animation?
- [x] Languege system
- [ ] Add network setup menu.
- [ ] Rearrange Setting menu. (Add General, Controls, Network Sub menus)
- [ ] Add Office map and hostage rescue mode
