# Playing Burnout 3: Takedown on PC

This guide covers everything you need to play: what you need, how to install the port, the launcher, the controls,
saves, settings, mods, and what to do when something goes wrong. If you want to build the port yourself or work on
it, see [CONTRIBUTING.md](../CONTRIBUTING.md). If you want to make mods, see the [modding guide](modding/README.md).

**The game is not included.** This project never supplies the game, its files or a disc image, and never links to
places that do. You play from your own copy of the disc. The port reads your copy and never changes it.

- [1. What you need](#1-what-you-need)
- [2. Making a disc image of your own disc](#2-making-a-disc-image-of-your-own-disc)
- [3. Install and first run](#3-install-and-first-run)
- [4. The launcher](#4-the-launcher)
- [5. Controls](#5-controls)
- [6. Saves](#6-saves)
- [7. Settings worth knowing](#7-settings-worth-knowing)
- [8. Mods](#8-mods)
- [9. Troubleshooting and bug reports](#9-troubleshooting-and-bug-reports)
- [10. Known issues](#10-known-issues)

## 1. What you need

### Your own copy of the game

**Burnout 3: Takedown for PlayStation 2: the US release (NTSC-U, SLUS-21050), a European one (PAL: SLES-52584
with English, Spanish, Dutch and Swedish; SLES-52585 with French, German and Italian), the Korean one (SLKA-25206,
the English game), or the Japanese one (SLPM-65719).** Other regions and versions do not work yet. The launcher checks the game program on your disc and tells you if it is a different one.

**From a European disc** the port runs the same game as from the US disc: it takes what it needs from your disc's own
program, checks it, and plays at 60 Hz. The game is in your disc's languages (choose one with **LANGUAGE**; UK English
or French until you do), nothing to import. On the French, German and Italian disc the Crash FM DJ speaks your
disc's language (that disc has no English DJ; the game's own DJ setting still turns him off). The menu art, the
loading screens and some car models are your disc's own versions, which differ slightly from the US disc's.

**From the Korean disc** the port runs the same way: the game in English, with that disc's menu art and loading
screens.

**From the Japanese disc** the port runs the same way, in Japanese: the game's text in that disc's own fonts, the
Crash FM DJ in Japanese, and that disc's movies, menu art and loading screens. Its language is Japanese; English can
be imported (SETTINGS > GAME > IMPORT LANGUAGES, from the European disc with English, SLES-52584). The other European languages can't be
shown with that disc's font, so they aren't offered there.
The port's own rows and pages (the options it adds to the game, SETTINGS' PC pages) and the launcher are in Japanese
too, the ONLINE pages included. The launcher
shows Japanese text in its own Japanese font (Noto Sans JP, which comes with the port). In online and two-player
sessions a Japanese copy plays with the other discs' copies too, each player in their own language.

You can give the port the game in either of two forms:

- **a disc image** of your disc: an `.iso` file, a raw `.bin`, or a `.chd` (as `chdman` makes it from either). It is
  read in place and nothing is unpacked.
- **a folder** with every file and folder of the disc copied into it: `SYSTEM.CNF`, `SLUS_210.50`, `DATA`, `TRACKS`,
  `PVEH`, `SOUND`, `OVID` and the rest.

Section 2 shows how to make either one from your disc.

**Other languages.** From the US disc the game runs in English. If you also own a European copy (PAL), the launcher's
**Settings > GAME > LANGUAGE AND UNITS > IMPORT LANGUAGES** copies its languages once (French, German, Italian,
Spanish, Dutch, Swedish or UK English, whichever your disc has; two small files each), and **LANGUAGE** then switches
the game's menus, messages and hints to one of them, from the next start. The launcher and the port's own pages follow
the same choice; names (of mods, files, songs, keys and the disc's cars), mod makers' own texts, some error details as
the system gives them, and the developer and mod tools in the game window stay as they are. English stays the default;
the European disc is not needed afterwards. LANGUAGE also lists the European languages you haven't imported: picking
one says it needs the European disc and offers IMPORT LANGUAGES (or Cancel, which keeps your language).

Since the port runs from a European disc itself, the launcher remembers the disc you imported from: if your LANGUAGE is
on that disc, the game moves onto it once, and the Play page says "Now playing from your European disc" (**Change**
picks another disc or image). Replays recorded from the US disc still play from it.

**The DJ in your language.** The European discs also have the Crash FM DJ in French, German and Italian (the
Fr, De, It disc) and Spanish (the En, Es, Nl, Sv disc). After you choose the disc in IMPORT LANGUAGES, a **DJ VOICE**
row per language offers to copy the DJ's lines too (opt-in; 290 to 360 MB each, the size is shown, and the launcher checks
the free space first). The copy can be cancelled; nothing is kept then. **Remove** on the same row deletes it again.
With LANGUAGE set to that language the DJ speaks it from the next start. The race training's narrator speaks French,
German, Italian or Spanish too, with nothing to import (the US disc has those voices); its pictures with their
on-screen text are a second optional import, **TRAINING VIDEOS** (about 130 MB), and without them the training shows
the English pictures. **VOICES: English** keeps the US voices with translated menus. UK English, Dutch and Swedish
have the English voices, as on their own discs.

### Your PC

| | Windows | Linux | Mac |
|---|---|---|---|
| System | Windows 10 or 11, 64-bit | 64-bit Linux on an x86-64 PC (not ARM), glibc 2.35 or newer: for example Ubuntu 22.04 or newer, Debian 12, Fedora 36 or newer, Linux Mint 21 or newer, Arch, SteamOS 3 (Steam Deck) | A Mac with Apple Silicon (M1 or later); the macOS version the app's `README.txt` names |
| Graphics | A graphics card and driver with **Vulkan** (1.0 or newer) | A graphics driver with **Vulkan** (1.0 or newer), and the Vulkan loader (`libvulkan.so.1`) | Metal (every Apple Silicon Mac has it) |
| Other | | An X11 or Wayland desktop; sound through PipeWire, PulseAudio or ALSA | Nothing else: SDL 3 is inside the app |
| How you get it | A zip from the [Releases](../../../releases) page | A tarball from the [Releases](../../../releases) page | A disk image (`.dmg`) from the [Releases](../../../releases) page, or build it yourself (section 3) |

The exact minimum CPU, memory and graphics card are **not yet measured**. As a guide: on a current desktop PC (an
RTX 4080 SUPER) the game draws several hundred frames per second in a window, far above the game's own 60, and it
still holds full speed when it is allowed only 4, or even 2, of that processor's threads. On a slow PC a race can fall
behind real time, and the sound then stutters; section 9 says what to try.

The download itself is small (about 50 MB). Your disc image or folder is the big part, and it
stays where you put it.

## 2. Making a disc image of your own disc

You need a PC with a DVD drive and your own Burnout 3 disc. There are two ways, and both work equally well.

**The easiest way: copy the files.** Put the disc in the drive, open it in your file manager (Explorer, Finder, or
your Linux file manager), and copy *everything* on it into a new, empty folder, for example `Burnout3`. Then choose
that folder in the launcher.

**Or make a disc image (`.iso`):**

- **Windows:** use a disc imaging program that can save a DVD as an `.iso` file ("create image from disc" or "read
  disc to image"). Many free ones exist. Choose the `.iso` format.
- **Linux:** find the drive's name with `lsblk` (usually `/dev/sr0`), then in a terminal:
  ```sh
  dd if=/dev/sr0 of=~/Burnout3.iso bs=2048 status=progress
  ```
- **Mac:** a **folder** is the tried way on a Mac, so copy the disc's files in Finder as above. If you already have an
  `.iso` of your disc, double-click it to open it and copy its files into a folder. (The Mac launcher also offers
  Choose disc image..., but an image has not been tried on a Mac yet; the build-it-yourself steps take a folder only.)

When it is done, the launcher's Game Data page checks your image or folder: every needed file gets a green tick. If
the copy was cut short (an interrupted copy, a scratched disc), it says the image is incomplete and how much of it is
there. Make the image again in that case.

## 3. Install and first run

### Windows

1. Download `burnout3-native-<version>-win64.zip` and unzip it into a folder of its own, for example
   `Documents\Burnout3Port`. Keep all its files together.
2. Start **`Burnout3Launcher.exe`**.
   - Windows may warn that the program is from an unknown publisher (SmartScreen), because the build is not signed.
     Choose **More info**, then **Run anyway**.
3. Open the **Game Data** page and press **Choose disc image...** (your `.iso`, `.bin` or `.chd`) or **Choose
   folder...** (the folder with the disc's files). The launcher remembers your choice.
4. If you like, look through the **Settings** page: window or fullscreen, quality, frame rate limit, and more.
5. On the **Play** page, press **START GAME**. The launcher closes once the game runs.

### Linux

1. Download `burnout3-native-<version>-linux-x86_64.tar.gz` and unpack it into a folder of its own, either with
   "Extract here" in your file manager or in a terminal:
   ```sh
   mkdir -p ~/Games && tar -xzf burnout3-native-*-linux-x86_64.tar.gz -C ~/Games
   ```
2. Start **`b3launcher`**: in a terminal, `cd ~/Games/burnout3-native-*/ && ./b3launcher`. Some file managers also
   start it with a double-click.
3. Optional: run **`./add-to-menu.sh`** once. It puts a Burnout 3 entry with its icon into your desktop's application
   menu, and so also into Steam's "Add a Non-Steam Game" list. Run it again if you move the folder, and
   `./add-to-menu.sh --remove` takes the entry out again. It needs no root and installs nothing else.
4. Then as on Windows: the **Game Data** page, then **START GAME** on the **Play** page.

Everything the port needs ships in the folder, including its own copy of the SDL 3 library, so there is nothing to
install. With the mouse or the keyboard, the file and folder pickers are your desktop's own: they need
`xdg-desktop-portal` (GNOME, KDE and SteamOS have it) or `zenity`. Without them, and with a controller, the launcher
uses its own folder list (section 4).

**Steam Deck (and Steam on any Linux PC):**

1. In Desktop Mode, unpack the archive, for example into `/home/deck/Games`.
2. In Steam: **Games > Add a Non-Steam Game to My Library > BROWSE...**, show "All Files", choose `b3launcher` in the
   folder, then **ADD SELECTED PROGRAMS**. If you ran `./add-to-menu.sh` first, the Burnout 3 entry is in the list
   to tick instead. Or, with Steam closed, press **Add to Steam** on the launcher's **Settings** page (its LAUNCHER tab): it adds the
   entry with its cover, background and logo ([Adding the game to Steam](#adding-the-game-to-steam)).
3. In Gaming Mode it is in your library under Non-Steam. The launcher works with the Deck's controls alone, and the
   touch screen works too. Choose your game data, then START GAME.

On a Steam Deck the launcher's first start sets the **MEDIUM** preset with **VSYNC** on, which holds the Deck's 60 Hz
screen (HIGH runs at about 55 there). Change them in Settings like any other setting; a lower **RENDER SCALE** with
**UPSCALING Sharp** (Settings > GRAPHICS) frees more of the GPU.

You need no keyboard or mouse in Gaming Mode. If your disc image or folder is not found by itself, on the **Game Data**
page press **A** on **Choose disc image...** or **Choose folder...**: the launcher's own folder list opens (a desktop
file dialog cannot be used with a controller there). **Home**, the root folder and your SD card or USB drive
(under `/run/media`) are on its left as starting points; press **Y** to go there. Open folders with **A**, go up with
**B**, and press **Start** to choose the folder shown (or **A** on an `.iso` / `.bin` / `.chd` file). The same works
for the Music and HD Textures folders. "Type a path..." opens an on-screen keyboard; Steam's own keyboard may open over
it, and either one works (section 4).

Leave the shortcut's compatibility tool (Proton) **off**: this is a Linux program. Steam Input's gamepad layout works,
and the game sees an Xbox-style pad.

### Mac (Apple Silicon)

1. Download `burnout3-native-<version>-macos-arm64.dmg` and open it. Drag **Burnout 3 Native** onto the
   **Applications** folder beside it, then eject the disk image.
2. **The first start.** The app is not notarized by Apple (it has no Apple developer signature), so macOS blocks it
   the first time:
   - **macOS 15 (Sequoia) and newer:** open the app once from Applications. macOS says it cannot check it: click
     **Done**. Then open **System Settings > Privacy & Security**, scroll down to *"Burnout 3 Native.app" was
     blocked*, click **Open Anyway** and confirm.
   - **macOS 14 and earlier:** the same works, or right-click (Control-click) the app and choose **Open**, then
     **Open** again.
   - **Or, on any version,** once in Terminal:
     ```sh
     xattr -dr com.apple.quarantine "/Applications/Burnout 3 Native.app"
     ```
   After that it opens with a normal double-click. Each new version needs this once again.
3. The launcher opens: then as on Windows, the **Game Data** page (choose the folder with the disc's files, section
   2), then **START GAME** on the **Play** page.

Everything the port needs is inside the app, including its own copy of the SDL 3 library: no Homebrew, nothing else
to install. To update, drag the new version onto Applications and replace the old one; your saves and settings are in
the user data folder (section 6) and stay. The readme, the known issues and the licenses are inside the app
(right-click > **Show Package Contents** > Contents > Resources). More on the Mac app, and on building it yourself:
[docs/mac.md](mac.md).

**Or build it from source** (the developers' way, and for a Mac the download does not cover). The steps are in
[docs/mac.md](mac.md):

1. **One-time setup** ([section 1](mac.md#1-one-time-setup)): the Xcode command line tools
   (`xcode-select --install`), then [Homebrew](https://brew.sh) and `brew install sdl3 pkg-config make`. Then get the
   source code of this project (`git clone`).
2. **Copy your disc's files into a folder** (section 2 above).
3. **Build and play** (section 9 of [docs/mac.md](mac.md)): from the project folder, run
   ```sh
   tools/mac/native.sh <your disc folder>
   ```
   The first build compiles about 4,900 files, which takes roughly 10 to 20 minutes on an M1. After that, the same
   command only rebuilds what changed and starts the game. Close the window to quit.

   These steps start the game directly, without the launcher (`LAUNCHER=1 tools/mac/native.sh` opens the launcher
   instead). `tools/release/package_mac.sh` builds the same app as the download (docs/mac.md section 10).

## 4. The launcher

The launcher sets everything up before you play, so you do not need to start the game for it. Once it finds your
disc it takes on the look of the game's own menus. It works with the mouse, the keyboard or a gamepad, each on its
own. It only changes the port's own files, never your disc.

- **Up / Down** (arrow keys, D-pad or left stick) move between the rows of a page. Where a row holds several values
  side by side (the Controllers page's player and device, the Showroom's paint), Up / Down go through them one at a
  time. Down on the last row shows the rest of the page.
- **Left / Right** change the value of the row you are on, or move along a row of buttons.
- **Enter / A** presses, **Esc / B** goes back to the list of pages, **Tab / LB / RB** change the page, and
  **PgUp / PgDn / LT / RT** change a page's tab (Settings, Controllers, Game Data, HD Textures, Music and Stats have
  tabs) or the Showroom's car.
- With the mouse, click a row's value on its left half to step it back, and use the wheel to scroll.

**With a controller only** (a Steam Deck in Gaming Mode, a PC by the TV), everything works without a keyboard or a
mouse:

- **Choose folder...**, **Choose disc image...** and the other file buttons open the launcher's own **folder list**
  instead of your system's file dialog. Up / Down move through the folders, **A** opens one (or chooses a file of the
  kind asked for), **B** goes up a folder, **Start** chooses the folder shown, **Y** jumps to the places on the left
  (the current choice, your home folder, the drives, and SD cards and USB drives), **X** types a path instead and
  **Select / Back** cancels. LB / RB and LT / RT move a page at a time. The mouse works on it too: click a row twice
  to open it.
- **Type a path...** opens an **on-screen keyboard** under the field. The D-pad or the stick moves, **A** types the
  key, **B** deletes (on an empty field it closes), **X** is a space, **Y** switches between lower case, capitals and
  symbols, **LB / RB** move the cursor, and **Start** (or the Done key) confirms; **Select / Back** cancels. Its keys
  can also be clicked or touched, and a keyboard still types. Where the system has its own on-screen keyboard (Steam's,
  in a Steam Deck's Gaming Mode), that one opens over it as well, and you can use either; the launcher's "System
  keyboard" key brings Steam's back.
- A touch on the screen counts as a controller here: the folder list and the on-screen keyboard open for it too. In
  Steam's Gaming Mode and Big Picture the folder list is used for every input. Elsewhere, with the mouse or the
  keyboard you get your system's file dialog, and you type as usual; the small keyboard mark at the right of a text
  field opens the on-screen keyboard any time. (`B3LAUNCHER_FILE_DIALOG=launcher` or `=system` picks one for every
  input.)

| Page | What it is for |
|---|---|
| **Play** | **START GAME**, or **START IN SAFE MODE** (section 9). It shows whether your game data, save file and settings are in order, how the last run ended, and which mods are on. It also has **Start the game directly next time** (below), **Bug report...** (section 9) and **Quit**, and says when a newer version of the port is out. When your graphics driver is old enough to draw things wrongly (NVIDIA, AMD or Intel), a note under START GAME says so, with a **Driver page** button to the maker's download page (section 9, Common problems). |
| **Online** | Your **player name** (ONLINE needs one), your **player key** (**Export key...** keeps a copy or moves it to another PC; **Import key...** brings one in, and the key you had is kept as a backup) and **ROUTER PORT**. Online play itself is in the game: section 5, Playing online. |
| **Game Data** | Your disc image or folder, with a check of every file the game needs. |
| **Saves** | Your save files: which one the game uses, export, importing PS2, Xbox and Takedawn saves, and the records and achievements kept aside when another save replaced a file (section 6). |
| **Settings** | The same settings as the game's own SETTINGS page, in the same tabs, saved to the same file; the controls, the music folder and the HD pack have a row that opens their own launcher page. The last tab, **LAUNCHER**, holds the launcher's own: **OPEN THE LAUNCHER AT START**, **CHECK FOR UPDATES** (see below), **Add to Steam** and **Reset all settings**. |
| **Controllers** | Two tabs: **TEST**, your connected controllers live, with a button test and a rumble test; **BINDINGS**, the keys and buttons for each player, which you can change (section 5). |
| **HD Textures** | Choose an HD texture pack. **Download and install** gets Panda_Venom's Burnout 3: Takedown USA HD Remaster for you from GitHub: about 950 MB to download and 2.4 GB on the disk. The download is checked against the SHA-256 the port checked before anything is unpacked, installed into `hd-pack/SLUS-21050` in your data folder (**Change folder...** picks another place), and chosen as your pack, as choosing its folder by hand does. A download that stops (no connection, **Cancel**, the launcher closed) continues where it stopped the next time; **Delete partial download** throws it away. With a pack already installed or chosen, **Download again...** asks first. The creator's post and Ko-fi page are linked below it, and you can still download the pack yourself and choose its folder. The pack works from a European disc too: the four textures that are different there (the Dominator Muscle's livery, an icon on CRASH NAV, two loading screens) take the pack's replacements for the US ones. Packs made for PCSX2 work as they are (their `.dds` and `.png` files): choose the pack's `SLUS-21050` folder, its `replacements` folder, or the folder above it (PCSX2's `dumps` are left out; see section 8, "PCSX2 texture mods"). It is used from the next start. A pack that offers several versions of one texture in separate folders (colour options) uses the first in name order: copy the ones you want into a folder of their own, as for PCSX2. Packs of `.png` (or BC7 `.dds`) files take about four times the graphics memory of the usual compressed ones: HD TEXTURE MEMORY (Settings > GRAPHICS > TEXTURES) packs them when they load on a graphics card with less than 6 GB of its own memory (Auto), always (Compressed), or never (Full quality). In the game, F4 switches the pack off and on at once, to compare. **Import Xbox textures...** builds a pack on your PC from your own Xbox disc image of the game (`.iso` or `.xiso`), for players who want to use their Xbox disc. It is a small improvement: some building fronts, signs and car paint are somewhat sharper, in the PS2 colours; an HD texture pack looks far better. It takes about a minute and about 90 MB, and nothing is downloaded. Your own HD pack and the mods' textures come first; XBOX TEXTURES (Settings > GRAPHICS > TEXTURES) turns the import off, F4 switches it with the rest, and **Remove** deletes it. The game keeps the pack's textures as it converted them (`cache/hd/` in your data folder, up to 2 GB), so a car or truck seen before appears without a stutter and later races load faster; the page shows its size, and **Clear cache** empties it. |
| **Music** | Your own music on the game's radio (section 7). |
| **Mods** | Install mods, turn them on or off, and set their order (section 8). |
| **Get Mods** | Mods the port's maintainer has checked: install, update or uninstall them (section 8). |
| **Stats** | Each profile's stats as the game saved them, and its achievements: 13 worked out from the save's stats, then the port's own (Base and Extras), each with the day it was unlocked. RECORDS: the save file's records, and each records board of the races kept apart, track by track and junction by junction (a track opens to its five entries); the tracks' and cars' names show once the game has run with that save folder. Read only. |
| **Showroom** | Every player car on your disc in 3D on a turntable, with the game's names. Drag or use the right stick to turn it, the mouse wheel to come nearer or go back, and left / right for the next car. The series row above it groups the cars as SELECT CAR does, your custom cars in the same pages of 19 (CUSTOM, CUSTOM 2, ...). The cars use the same HD textures as the game: your HD pack when HD TEXTURES is on, and the textures of the mods you have turned on. |
| **Replays** | Sessions you recorded (turn on **RECORD REPLAYS** first: section 7). Play one back, exactly as it was played, or delete it. |
| **What's new** | The release notes of your version, then the earlier releases' notes, newest first. When an update is out, its notes (from its release page on GitHub, shown as plain text) come first, with the update's buttons. After an update, a dot beside **What's new** in the list of pages shows there is something new, until you open the page. |
| **Credits** | Who made the port, and the people and projects it builds on. It also shows your version and whether it is up to date. |

### Update check

Each time you open it, the launcher checks in the background whether a newer release of the port is out (a restart
within a few minutes reuses the last answer). If one is, the Play page shows **Update available** with the new
version's name and two buttons:

- **Install update** downloads the package for your system, checks it against the release's signed list of files
  (`SHA256SUMS` and `SHA256SUMS.sig`, signed with the port's release key), and installs it over your current copy (the
  old version is kept, for Undo);
  **Restart now** then starts the new version. On a Mac it opens the checked disk image: drag the app to Applications
  as the first time. If the download or its signature does not check out, nothing is installed.
- **Release page** opens the release in your browser, to download it yourself.

The **What's new** page shows what the new version changes before you install it.

Your settings and saves stay where they are, in your user data folder (in portable mode the `appdata` folder beside
the launcher, which an update never touches). **Undo the last update** on the Settings page's LAUNCHER tab
goes back to the version you had before. The Credits page shows the result: "Up to date", or "Couldn't check for
updates" when there was no answer (no internet, for example). Nothing else changes when the check fails.

**Privacy:** the check is one request to GitHub, where the port is published
(`https://api.github.com/repos/u0rhs/burnout3-native/releases/latest`). As with any web page you open, GitHub sees your
IP address. Nothing else is sent: no name, no email, no information about your PC, your game or your saves; the
request names only the launcher and its version. Install update downloads only the release's own files from
GitHub. To turn it off, set **CHECK FOR UPDATES** to Off on the
**LAUNCHER** tab of the launcher's **Settings** page: the launcher then makes no network request at all. **Check now** beside it checks at
once.

### Adding the game to Steam

**Add to Steam**, on the **LAUNCHER** tab of the launcher's **Settings** page, puts Burnout 3: Takedown into your Steam library as
a non-Steam game, with its own cover, background, logo and icon, so that it looks right in the library, in Big
Picture mode and on a Steam Deck. The entry starts the launcher (`Burnout3Launcher.exe`, `b3launcher`, or the app on a
Mac) in its own folder.

1. **Close Steam first.** On Windows, right-click the Steam icon by the clock and choose **Exit**; on a Mac, **Steam >
   Quit Steam**. On a Steam Deck (in Desktop Mode), right-click the Steam icon in the taskbar (bottom right) and choose
   **Exit Steam**. Steam keeps its list of games in memory and writes it back when it closes, which would drop the new entry, so the
   launcher adds nothing while Steam runs, and says so.
2. Press **Add to Steam**. Every Steam account that has signed in on this computer gets the entry. Your other
   non-Steam games stay exactly as they were; the list as it was before is kept beside it as `shortcuts.vdf.b3backup`
   (in Steam's `userdata/<account>/config/` folder).
3. Start Steam: Burnout 3: Takedown is in your library.

Pressing it again adds no second entry: it puts the pictures in again. If you move the port's folder, press it again
from the new place, and remove the old entry in Steam (it still points to the old folder).

**Your own pictures.** The port's pictures are made from its logo; the port never ships the game's box art. To use
pictures of your own (a photo of your own box, for example), choose **Cover image...**, **Background image...** or
**Logo image...** (PNG or JPEG files), then press **Add to Steam**; **Use the port's art** goes back to the port's.
What fits best: a 600 x 900 cover, a 1920 x 620 (or 3840 x 1240) background, a logo as a PNG with a transparent
background. Steam's own **Manage > Set custom artwork** works on the entry too.

Started from Steam, the game also gets Steam Input and the Steam overlay, and on Linux Steam's desktop controller
layout no longer clicks around the desktop while you play (section 9, Common problems).

Where it looks for Steam: on Windows, the folder the registry names, else `C:\Program Files (x86)\Steam`; on Linux
and the Steam Deck, `~/.local/share/Steam` (also reached as `~/.steam/steam`) and Flatpak's
`~/.var/app/com.valvesoftware.Steam`; on a Mac, `~/Library/Application Support/Steam`. Flatpak's Steam also needs to
be allowed to see the port's folder: the launcher then shows the `flatpak override` command for it.

**Steam's Flatpak.** The Flatpak of Steam starts the game inside its own sandbox, where the user data folder is
`~/.var/app/com.valvesoftware.Steam/data/b3port/native` instead of `~/.local/share/b3port/native`: started from that
Steam, the launcher and the game would have settings, saves and mods of their own (the launcher says so the first
time). To use the same data inside and outside Steam, let Steam's Flatpak see your data folder once, in a terminal:

```
flatpak override --user --filesystem=~/.local/share/b3port com.valvesoftware.Steam
```

From then on, started from Steam, the launcher and the game use `~/.local/share/b3port/native` as they do outside
Steam. Settings the sandbox's folder got on the first run (before the command) stay there, unused; the launcher says
so once. Two exceptions keep the sandbox's own folder: a read-only grant (`:ro`; saves could not be written), and a
sandbox folder that already holds a save (saves are never left behind: when both folders hold data the launcher says
so once). To move over, copy what you want to keep from `~/.var/app/com.valvesoftware.Steam/data/b3port/native` into
`~/.local/share/b3port/native`, then delete the former.

### Starting the game without the launcher

Always start the game with the launcher. If you do not need its pages every time, turn on **Start the game directly
next time (skip this launcher)** on the **Play** page. From then on, starting the launcher shows "Starting Burnout
3..." for a second and starts the game with your settings, saves, mods and music, as START GAME does.

To get the launcher back:

- **Once:** hold **Shift**, or **Back / Select** on a controller, while you start the launcher (or while "Starting
  Burnout 3..." shows).
- **For good:** in the game, turn **SETTINGS > GAME > STARTING AND LOADING > OPEN THE LAUNCHER AT START** back on (or the switch on the
  Play page, once the launcher shows). It takes effect the next time you start.

The launcher also shows by itself when something needs you: no game data (or it is missing), the game program is not
beside it, or the last run did not end cleanly. The Play page then says why it opened. Starting it with `--launcher`
(for example `./b3launcher --launcher`) always shows it.

## 5. Controls

You can use the keyboard, the mouse in the menus, and any gamepad your system knows (Xbox, PlayStation, Switch Pro,
the Steam Deck's, and others). The game's button prompts change to match whatever you used last: PlayStation,
PS4 / PS5, Xbox, Nintendo, a generic pad, or keyboard keys. To fix one style, go to SETTINGS > GAME > INTERFACE > BUTTON
PROMPTS.

### Keyboard (defaults)

The same key can do one thing while you drive and another in the menus.

| Key | While driving | In the menus |
|---|---|---|
| W or Up | accelerate | move up |
| S or Down | brake / reverse | move down |
| A / D or Left / Right | steer | move left / right |
| Space | boost (hold it as you crash for Impact Time and Aftertouch) | confirm |
| Left Shift or R | boost | |
| Enter, keypad Enter or Z | accelerate | confirm |
| Escape | pause | Start (and resume); at the title screen Enter and Space start too |
| Backspace or C | change camera | back |
| Q | look back | |
| E or 3 | Crashbreaker | |
| X or H | horn | |
| 1 | skip the music track | |
| V | | car colour, change names |
| Tab | Select | Select |

While you crash, the steering and up / down keys steer the wreck (Aftertouch).

The **mouse** works in the game's menus. Point at a row to select it, left-click to choose it, right-click to go
back, and use the wheel to scroll. You can also click the prompts at the bottom of the screen. On pages of options
(SELECT OPTIONS, the game's own SETTINGS), click the small arrows beside a value to change it. In a race the mouse
does nothing. On the profile name screen you can **type** the name with your keyboard.

### Gamepad (defaults)

Each controller gets the layout of its own console: a PlayStation controller (PS3, PS4, PS5) the PS2 game's, and
every other controller (Xbox, Switch, the Steam Deck, generic pads) the original Xbox game's. This is **CONTROLLER
LAYOUT: Auto**, and it picks again when you change controllers; two players with different controllers each get
their own. The CONTROLS settings show which one is in use ("Auto: Xbox controller").

| | PlayStation layout | Xbox layout | Nintendo layout (chosen only) |
|---|---|---|---|
| Accelerate | Cross or R2 (analog), or the right stick up | right trigger (analog) | ZR (analog where the pad has it) |
| Brake / reverse | Square or L2 (analog), or the right stick down | left trigger (analog) | ZL |
| Steer (and Aftertouch in a crash) | left stick or D-pad | left stick or D-pad | left stick or D-pad |
| Boost (hold it as you crash for Impact Time) | R1 | A (RB too) | A (R too) |
| Crashbreaker | press the right stick (R3) | B | B |
| Look back | L1 | X (LB too) | X (L too) |
| Change camera | Triangle | Y | Y |
| Skip the music track | press the left stick (L3) | View / Back | - |
| Horn | Circle | press the left stick | press the left stick |
| Pause | Start / Options | Start / Menu | + |
| Menus: move | left stick or D-pad | left stick or D-pad | left stick or D-pad |
| Menus: confirm | Cross | A | A |
| Menus: back | Triangle | B | B |
| Menus: car colour, change names | Square | X | X |

On the Xbox layout A and B do one thing while you drive and another in the menus, as in the original Xbox game. In a
crash A (Impact Time, Aftertouch) and B (the Crashbreaker) both work. The triggers are the pedals in the menus too, so
you can rev on the grid, and they work gradually, like real pedals: light pressure, light throttle (SETTINGS >
CONTROLS > DRIVING > ANALOG TRIGGERS, on by default; off makes a trigger act as a button). Both triggers together still
powerslide. **STICK DEAD ZONE** (the same section, 0-50 %, 24 % by default) sets how far a stick moves from the centre
before the game sees it while you drive; a smaller zone steers at smaller stick angles, and the stick still reaches
full lock. The menus keep the original zone. The PlayStation layout is the PS2's with the triggers as the pedals too (R2 accelerates and L2 brakes, as
well as Cross and Square), so the PS2's R2 (Crashbreaker) and L2 (music track skip) are on the stick clicks, R3 and
L3; the game's button prompts show R3 and L3 for them. The right stick is the game's own analog throttle and brake.

On **Auto** a Nintendo controller gets the Xbox layout **by position**: its bottom button (B on a Switch controller)
boosts and confirms, and its right button (A) is the Crashbreaker and goes back. Choose **CONTROLLER LAYOUT: Nintendo**
for the Xbox layout **by label** instead (the table's last column): A (the right button) confirms and boosts, B (the
bottom one) goes back and is the Crashbreaker, and X / Y swap the same way. The button prompts follow the layout.

**CONTROLLER LAYOUT** (SETTINGS > CONTROLS > BINDINGS with DEVICE: Controller, or the launcher's Controllers page),
per player:

- **Auto** (the default): the layout of the controller's console, as above.
- **Xbox** or **PlayStation**: that layout on any controller.
- **Nintendo**: the Xbox layout by label (above), on any controller. Auto never picks it.
- **Custom**: your own bindings. Changing any controller binding switches to Custom (starting from the layout you
  were on); choosing Auto, Xbox, PlayStation or Nintendo again keeps your Custom bindings for later.

Controls you changed in an earlier version stay exactly as they were (Custom). If you never changed a controller
binding, you get Auto. Before 1.2.1 every controller had one layout: the PlayStation layout above without the right
stick; Custom without changes is still that layout. The keyboard is not
affected by any of this.

### Looking around the car in the garage

On the pages that show your car on its turntable (SELECT CAR, and YOUR GARAGE in Driver Details), the **right stick**
turns the view around the car: left / right to go round it, down to look from a little higher (up brings it back; as
in the launcher's Showroom). With the mouse, **drag** on the car with the left button; a click without a drag still chooses
the car. While you turn the view the car stops spinning, and a second after you let go it starts spinning again from
where you left it (a stick held still part-way, or one that rests a little off centre, lets the spin come back after a
second too; push it further or move it to turn the view again). The distance stays the game's (there is no zoom) and the height is limited, so the camera never
goes into the car, the cones or the ceiling. This works with every controller layout: the game's menus never use the right stick (on the PlayStation layout
it is still the throttle while you drive). To turn it off: SETTINGS > CAR > GARAGE > GARAGE CAMERA.

### The car viewer (YOUR GARAGE)

The game has a car viewer its menus never open. With SETTINGS > EXTRAS > **CAR VIEWER** on (off by default), in DRIVER
DETAILS > REWARDS > GARAGE (YOUR GARAGE) press **Select**
(Tab on the keyboard) or **L2 + R2 + Square** to look at the car on show on its own. There:

| Button | Does |
|---|---|
| D-pad up | open and close the doors, bonnet and boot |
| D-pad down, R3 | crumple the car |
| D-pad right | the car back in one piece |
| D-pad left | the next background colour |
| L1, R1, Cross, Square, Triangle, Circle | the car's lights |
| L2 / R2 | turn the wheels backward / forward |
| Start | the car's next colour |
| L3 | the game's debug drawing |
| Select | back to the menus |

It changes nothing in your save.

### Looking around the car in a race

In a race the **right stick** turns the chase camera around your car: point it left or right to look to that side, or
down to look behind you (pushing up keeps the normal view). The view follows the stick smoothly, stays a moment after
you let go, then eases back behind the car. Looking back from in front of the car, the view zooms in a little. With the
mouse, hold the **right button** and move the mouse. The camera stops short of walls, pillars and signs instead of
going through them (it may still stand behind a low barrier and look over it). Only the chase cameras turn (not the
bumper or in-car views, nor the takedown and crash cameras), and the game's look-back button works as before. In a
2-player race each player turns their own view with their own controller. On the PlayStation controller layout the
right stick is the throttle and brake, so it stays that: there only the mouse turns the view. If you prefer the stick
to swing the view round while you hold it (and tilt it up or down), choose SETTINGS > DISPLAY > CAMERA > ORBIT STYLE >
Swing. To have the view come back behind the car as soon as you let go of the stick, choose ORBIT RETURN > Quick (it
swings straight back) or Instant (it is there at once); Eased, the default, waits a moment first. To turn it off:
SETTINGS > DISPLAY > CAMERA > ORBIT CAMERA.

### Car stats, turn signals and loose parts in Road Rage

- SETTINGS > CAR > GARAGE > CAR STATS: the car select page shows GRIP and ACCELERATION next to TOP SPEED and WEIGHT,
  worked out from each car's handling (on by default; **Game** shows the original two).
- SETTINGS > CAR > CAR LOOK > TURN SIGNALS: the other racers' indicators blink before a bend, on every track (off by
  default; their lights only).
- SETTINGS > CAR > CAR LOOK > HEADLIGHT DAMAGE: your headlights flicker as your car takes damage, then one goes out,
  then both (off by default; drawn only). It follows the game's own health, which the game keeps in Road Rage (and in
  races a mod gives Road Rage's damage); in the other modes your car is mended at every crash, so the lights stay whole.
- SETTINGS > EXTRAS > GAMEPLAY > ROAD RAGE PARTS > **All loose**: in a single-event Road Rage every loose part can come
  off a damaged car, not only the ones the game lets go. Loose parts are physical, so those races' records are kept
  apart (off by default; World Tour's Road Rage stays the original).

### Other keys in the game

These are the defaults. Each one can be moved to any key, and most to a controller button too (next section).

| Key | What it does |
|---|---|
| F11 or Alt+Enter | switch between fullscreen and a window |
| F12 | take a screenshot (section 6 says where it goes) |
| F3 | change the FPS counter's view: minimal, standard, detailed, off |
| F4 | switch the HD textures off and on at once, to compare them with the original ones (only when an HD texture pack is in use; a note at the top of the screen says HD TEXTURES ON or OFF). It lasts until the game closes: the HD TEXTURES setting stays as you set it |
| F10 | make a bug report (section 9) |
| F9 | the tuning overlay in a race, only when **DEVELOPER MODS** is on (section 7); not online |
| P (gamepad: L3 + R3) | photo mode, while the game is paused (the PHOTO MODE row in the pause menu does the same; section 7) |
| P on SELECT CAR (gamepad: Circle, or the button labelled Y on the Xbox and Nintendo layouts) | the car paint panel (section 7) |
| Tab in DRIVER DETAILS > REWARDS > GARAGE (gamepad: Select, or L2 + R2 + Square) | the car viewer (section 7) |
| F5 (gamepad: Select + Start) | restart the event, only when **INSTANT RESTART** is on (section 7) |
| Page Up / Page Down (gamepad: the right stick up / down) | the previous / next section of a long tab in the settings (the prompt bar at the page's foot shows the buttons for the device in use) |
| Enter, Space or Escape (gamepad: Cross / A or Start) | skip the video that is playing |

### Changing the controls

Go to **SETTINGS > CONTROLS > BINDINGS** in the game, or the launcher's **Controllers** page. Both edit the same
`controls.ini` file in your user data folder (section 6). Every control can be moved to any key or button you like.

- Choose the **PLAYER** (1 or 2, or **Shortcuts**) and the **DEVICE** (keyboard or controller). For a controller,
  choose its **CONTROLLER LAYOUT** (above). Then choose whether you are changing the keys or buttons for **Driving**
  or for **Menus**. **Shortcuts** lists the keys above
  (restart, fullscreen, screenshot, bug report, the tuning overlay, the settings sections), photo mode's controls and
  the controller buttons for them. A controller shortcut is every input of it held at once, like Select + Start:
  Confirm sets the first one, and Right adds another to hold with it.
- Pick a control, then press the new key (any key: letters, function keys, the keypad, Shift, Ctrl, Alt) or, for a
  controller, a button, or a stick or trigger pushed past half way. Escape, or waiting 6 seconds, cancels, so Escape is
  the one key a control cannot be moved to (it still pauses, closes pages and leaves photo mode).
- In the launcher, **Right** on a control adds one more input to it and **Left** removes the last one. With the
  mouse, right-click the control for the same choices.
- If the key is already in use, you can **swap** the two, **clear** the old one, or **keep both**. This includes the
  shortcuts: a key that restarts the event cannot also be asked to do something else without the question.
- To put one control back to its original key or button: **Delete** (or X / Square on a controller) in the launcher,
  **Square** in the game. **RESET TO DEFAULTS** brings back the original layout for that player and device (or for
  the shortcuts of that device), and **RESET ALL CONTROLS** everything (it asks first).
- The button prompts in the game follow your new bindings.
- Alt+Enter always switches fullscreen as well, whatever the FULLSCREEN key is, and the launcher's own menus are
  always moved with the arrow keys, Enter, Escape and Tab (and the D-pad, A and B), so that the page that changes the
  controls can always be reached. The in-game page follows your bindings (it reads the same buttons the game does),
  and the mouse works in it too, so clear a control freely: RESET ALL CONTROLS undoes it.

### Gyro steering

On a controller with motion sensors (a DualSense, a DualShock 4, a Switch Pro Controller, a Steam Deck), you can steer
by moving the controller. The rows are in SETTINGS > CONTROLS > BINDINGS with that player's controller chosen as the
device, and on the launcher's Controllers page (with a live readout of the pad), each player on their own:

- **GYRO STEERING**: **Off** (the default), **Mix** (the controller's movement adds to the left stick's steering) or
  **Replace** (it steers instead of the stick). Only while you drive: menus, the pause menu and the D-pad are unchanged.
  It changes your input, so it is off until you turn it on; replays play it back exactly.
- **GYRO AXIS**: **Tilt** (the default: lean the controller like a steering wheel; level is straight) or **Turn** (turn
  it left and right; straight is where you start driving).
- **GYRO SENSITIVITY** (100 % by default): how far to move for full lock: 100 % is 40 degrees of tilt (30 of turn), 200 %
  half that.
- **GYRO DEAD ZONE** (2 degrees by default): how far the controller moves from straight before it steers.
- **GYRO RECENTRE** (the touchpad press by default): the button that makes the controller's present position straight.
  It still does what it is bound to as well.

### Two players

A second gamepad is **player 2**, for the game's local multiplayer (the split-screen races and the other two-player
modes). The first gamepad connected is player 1 (together with the keyboard and the mouse), and the second one is
player 2. With one gamepad or none, nothing changes. Unplugging a player's pad pauses the game, which says that the
controller is disconnected: plug it back in to carry on. Player 2 can also play on the keyboard: give player 2 some keys in the
controls settings (they have none at first).
**SPLIT SCREEN** (SETTINGS > DISPLAY > LAYOUT) puts the two players' views top / bottom (the game's own, the default) or side by side.

### Playing online

**ONLINE** on the main menu takes you straight to the ONLINE page. There is nothing to sign up for: up to six players
race between their own PCs, over the internet or on your own network; a small games list of the port's (on Cloudflare)
only helps find open games (see Privacy, below). First set a **player
name** on the launcher's **Online** page (without one, ONLINE tells you to). Other players see your name with a number
(`Max#0427`) only when two players share a name.
Players on the US, European, Japanese and Korean discs play together in the same games; each sees their own disc's
language and art.

- **QUICK MATCH** puts you in an open game; if there isn't one, it offers to create one for others to join.
- **CREATE GAME** makes your own game: mode, track, laps and cars, how many players (2 to 6) and who can join (anyone,
  or friends only). Race, Road Rage and Party Crash take up to six players; Team Crush and Double Impact are games for
  two, as in the original. In a Race the host also chooses **TAKEDOWNS**: Original (the game's rule) or Easier, where a
  slammed player crashes as easily as in Road Rage; the waiting room shows it before you ready up. QUICK MATCH games
  use Original.
- **FIND GAMES** lists the open games: **ALL** (on the internet), **NEARBY** (on your own network) and **FRIENDS**;
  switch between them with L1 and R1 (Q and R on a keyboard). Square refreshes the list and Circle sets the highest
  ping to show. A game you can't join is greyed: full, another version, or other mods.
- **JOIN WITH CODE** takes you to a game from its host's code (eight letters and numbers, like `NP83-GTDE`); the keypad
  can paste one. It also takes a **long code** pasted whole (LONG CODE in the waiting room's options, below): it holds
  the host's address, so it works without the internet lookup the short code needs, for example when more than one
  player answers a short code.
- **FRIENDS**: your friends, and whether each is online, in a game or hosting one; Cross invites a friend, or joins the
  game a friend hosts. The list says *Checking...* at first and changes by itself while it's open, within about half a
  minute to a minute. Square opens its **OPTIONS**: **ADD FROM RECENT PLAYERS**, **ADD BY CODE** (your friend's code
  from their MY CODE), **REMOVE A FRIEND** and **MY CODE**. You see that a friend is online only after one game
  together: until then their row says **PLAY TOGETHER ONCE**, and that first game is joined with the room's code.
- **YOUR ONLINE RACES** (RECORDS) shows your own races against each player: how many, and who finished ahead.
- **In the waiting room**: R1 (T on a keyboard) opens the chat, Enter sends. Square (V) copies the game's code for the
  host, and marks you READY or NOT READY when you joined. Each player's ping shows beside their name. The host starts
  the race with Start (Space); if someone isn't ready, the game asks "Start anyway?". Circle (X) opens the room's
  options (change car, copy the code, LONG CODE, which puts the game's long code into the chat (on the clipboard in
  STREAMER MODE), invite a friend; for the host, the game's settings and who can join), and Cross
  (Enter) on another player opens their card (add or remove a friend, mute; for the host, kick).
- **Road Rage teams**: a player who joins goes to the smaller team (BLUE when they're even); each player's team shows
  beside their car, and **SWITCH TEAMS** in the room's options changes yours. A rematch keeps the teams. The race starts
  only with someone on each team; the room says which team needs more players.
- **Before and after the race**: a GET READY band shows who has loaded. On RESULTS, places and times come in as
  players finish, with the others' laps and distance while they're still racing, and the chat. **To the room** takes
  everyone back to the waiting room for a rematch with the same players. You can leave from the room, from GET READY
  and from RESULTS. If the host leaves, the game ends for everyone: the others are told "*name* left, so the game
  ended" and go back to the ONLINE page. A player who leaves the race is shown as left, and the race goes on. A
  connection that drops during a race comes back into it (in our tests, cuts of up to 40 seconds for a player and 20
  seconds for the host): the race goes on and everyone gets the same RESULTS; while it is cut, the other cars stand
  still on your screen, then jump to where they are. If the connection can't come back (for example while a race is
  loading), it says **CONNECTION LOST**; CONNECTION CHECK in the ONLINE page's options tells you what is in the way.
- **Options** (Circle on the ONLINE page): **MY CODE**, to send to friends; **STREAMER MODE**, which keeps your code
  (and codes typed into the chat) off the screen; **INVITES**, to turn friends' invites off; **ROUTER PORT**;
  **CONNECTION CHECK**, which says whether players on the internet can join your games, and what to do if they can't;
  **CHANGE NUMBER**, **GET A NEW CODE**, and **SHOW ME ONLINE TO FRIENDS** (On: your friends see when you are in
  ONLINE; Off: nobody does).

**TWO-PLAYER MODES** (the last row on the ONLINE page) plays the game's own two-player modes with a friend on another
PC, each of you on your own full screen:

- One of you chooses **HOST**. The screen shows a code for this game: twelve letters and numbers, like
  `NP83-GTDE-4K7Q` (your own code and four new ones each time you host). Give it to your friend; **COPY CODE** puts it
  on the clipboard.
- The other chooses **JOIN WITH CODE** and types it. The host is asked "*name* wants to join your two-player game" and
  answers **Yes** or **No**.
- After Yes, both games restart together (as after APPLY AND RESTART) and land where the host's START AT setting puts
  them. From there it's the game's own two-player play: the host is player 1 and picks the mode on the main menu, each
  of you plays with your own controller, and each PC shows only its own player's view. You hear both players' sounds,
  as on a shared screen.
- The two-player game uses **the host's save, on a temporary copy** on both PCs. Nothing from it is written to either
  player's own save, and the temporary copy is deleted when the game ends.
- Both games need the same version of the port (if they differ, you're told before anything restarts). Each of you
  keeps your own language and voices. A US, European, Japanese or Korean disc play together: the European release
  tuned the cars' crash damage slightly differently, so for the two-player game both PCs use the host's disc's (each
  still shows its own disc's text, art and cars).
- **To stop:** player 1 chooses ONLINE on the main menu and answers Yes to "Leave the two-player game and go online?",
  or either player quits the game. The other player's game says the two-player game ended and goes back to the ONLINE
  page, on your own save as before. If one game stops answering, the other waits up to 30 seconds first: after a few
  seconds it says WAITING FOR A FRIEND, and Back (Esc) leaves. When your friend's PC keeps falling behind (the game
  running slowly there for a while), yours shows THE OTHER PLAYER'S GAME IS RUNNING SLOWLY.

Everyone in a game needs the same version of the port and the same gameplay mods: FIND GAMES greys a game of another
version or with other mods, and joining one with other mods says which. If the host plays without mods, it names yours:
turn them off on the launcher's Mods page and start the game again.

**Hosting for players on the internet.** Your router has to let them in. ROUTER PORT (Auto) asks the router to open
the game's ports; if it can't, forward UDP ports 47100-47101 to your PC, or play with friends who can host. If Windows
asks whether to let the game through its firewall, allow it. If that question was closed or answered Block, the
ONLINE page says so when you open it ("Windows Firewall blocks this game on this network ...", with the kind of
network: Public, Private or Domain): allow `native_play.exe` in Windows Security > Firewall & network protection >
Allow an app through firewall, ticking it in that network's column, then run CONNECTION CHECK again.

**Privacy.** Each player has a key made on their own PC. A game's messages are sealed, so nobody in between can read
or change them, and nobody can pretend to be you. The game sends nothing for online play until you choose ONLINE.
Then:

- **The other players in a game** get, directly from your PC: your player name and number, your public key (the
  player key itself never leaves your PC), your internet address and port, your car and settings, the room's chat and
  the race. STREAMER MODE hides your code on screen, not your address.
- **Friends** get your invites, and when they ask, whether you are online or in a game and where. They find you
  through the DHT (below) under an id only your friends have; its nodes see an address under that id, not your name.
  Your friend list stays on your PC. With SHOW ME ONLINE TO FRIENDS Off nothing is announced, and friends who ask get
  no answer, so you show as offline.
- **Listed publicly**, only while you host an Anyone game (QUICK MATCH's too) that waits for players: its address and
  port, your player name, number and public key, the seats and players, whether it's open or full, and a fingerprint
  of its mods. The listing goes into the public BitTorrent DHT and the port's games list (hosted by Cloudflare, with no
  logs of its own); the list drops a game about two and a half minutes after its last announcement, and the DHT's
  entries expire by themselves. A Friends only game is never listed. There is no other switch for the public listing:
  WHO CAN JOIN Friends only is the way to keep a game off it.
- **Services** the game asks while you are in ONLINE: the DHT's public start nodes, then other DHT nodes; public STUN
  servers (two of Google's, one of Cloudflare's) for your internet address; and your own router (UPnP, NAT-PMP or
  PCP) for that address and, while you host, to open the game's ports for at most an hour, closed again at the end.
  ROUTER PORT Off in the options stops both router questions.

## 6. Saves

The port does not need a memory card. Each **save file** works like its own memory card, and holds the game's
**three profiles**. There are up to five save files: `profile-1.sav` to `profile-5.sav`. The game saves by itself, as
on the PS2, and without the memory card messages. After a race it does not show the **AUTOSAVE** page either (the
game goes straight on to the next page): in the game, SETTINGS > GAME > STARTING AND LOADING > **SAVE SCREENS** is **Hide** by default;
**Show** brings the page back as on the PS2. Your save is the same either way.

### Where your files are

Everything the port writes goes into your **user data folder**:

| System | User data folder |
|---|---|
| Windows | `%APPDATA%\b3port\native\` (paste this into Explorer's address bar) |
| Linux | `~/.local/share/b3port/native/` (or `$XDG_DATA_HOME/b3port/native/` if you set `XDG_DATA_HOME`). It is a hidden folder: Ctrl+H shows hidden folders in most file managers. |
| Mac | `~/Library/Application Support/b3port/native/` |

In **portable mode** (Windows and Linux, below) it is instead the `appdata\native\` folder beside the launcher. The
launcher's Play page shows which folder is in use ("Data folder").

Inside it:

| File or folder | What it holds |
|---|---|
| `saves/` | your save files (`profile-1.sav` ...), `backups/` with older copies (unless you chose another save folder, below) |
| `pc_settings.ini` | the port's settings |
| `controls.ini` | your key and button bindings |
| `car_look.ini` | only if you tuned the car reflection look with DEVELOPER MODS on (docs/car-look.md) |
| `launcher.ini` | the launcher's choices (your game data, the save folder if you chose one, where the HD pack is installed if you changed it, the update check and its last answer, the version it last opened as) |
| `run_state.ini` | whether the last runs ended cleanly (after two in a row that did not, the game starts in safe mode) |
| `logs/` | a log and a controls recording for each of your last 10 runs |
| `screenshots/` | the pictures F12 takes |
| `replays/` | recorded sessions, when RECORD REPLAYS is on |
| `ghosts/` | your best Time Attack laps, when GHOST is on (`modded-<set>/`: made with gameplay-changing mods, section 8; `options-…/`: races with SELECT OPTIONS' or GAMEPLAY's options, e.g. `options-mirror/`; with many options on, the folder's name is shortened to its first options and a code, and its `options.txt` lists them all) |
| `speedrun/` | your best times, when SPEEDRUN TIMER is on (`modded-<set>/` likewise) |
| `cache/` | what the game converted once and reads back: `hd/` the HD pack's textures (up to 2 GB; **Clear cache** on the launcher's HD Textures page), `traffic/` the TRAFFIC series' cars |
| `mods/` | installed mods |
| `mods.ini` | which mods are on, and their order |
| `updates/` | an update's download while the launcher checks and installs it |

`portable-move.ini` appears after a portable mode move (it names the old copy kept), `hd-pack/` after the HD Textures
page's Download and install, `xbox-textures/` after an Xbox texture import, `languages/` after IMPORT LANGUAGES, and `warm_cache.txt` once an HD pack has been used.

### Portable mode (a USB stick)

**PORTABLE MODE** on the **LAUNCHER** tab of the launcher's **Settings** page keeps everything in the list above in a
folder called `appdata` beside the launcher instead, so the whole game (program, data and saves) can be carried on a
USB stick or kept in one folder. Windows and Linux only: a Mac app is never written into, and an AppImage or a Flatpak
cannot be, so the row is not shown there. When the install folder cannot be written by you (Program Files, `/opt`),
the row is shown greyed out with the reason: move the game to a folder of your own first.

Turning it on or off moves your data, once you say yes:

- everything is **copied** first (to `appdata.partial`, or `native.partial`), every file is **checked** against the
  original, and only then put in place. If anything fails, or you press Cancel, nothing changes and your data stays
  where it was. A move cut short (a crash, the power) leaves only the `.partial` folder, removed at the next start;
- the folder your data came from is **kept**, renamed with the date (`native.moved-<date>` or `appdata.moved-<date>`).
  Once the game has started from the new folder and ended normally, the launcher offers to remove it (or remove it
  yourself later with **Remove the old copy...** on the same tab);
- turning it off when this computer's user folder already holds data from an earlier time: you choose which to keep;
  the other is set aside under a dated name (`native.aside-<date>` or `appdata.moved-<date>`). The two are never mixed;
- a save folder you chose elsewhere (on the Saves page, a cloud folder say) is not moved: it stays where it is.
- the game must not run during a move: the launcher holds the save folder's lock meanwhile (a game started from Steam
  is told the launcher is moving your data), and if anything writes to your data while it is copied the move stops and
  nothing changes. Close the game and try again;
- on Windows a path longer than 259 characters cannot be written: if a file would end up with one (a deep mod folder
  in a deep install folder), the launcher names it and moves nothing; move the game to a shorter folder first.

Folders you chose inside the game's folder (the game data, an HD pack, a music folder, a save folder) are remembered
relative to it, so the stick still works when Windows gives it another drive letter (E: on one computer, F: on the
next), or when you move the whole game folder. Folders elsewhere are remembered as they are.

The list of code mods you have allowed is in the data folder too, so it travels with the stick: on another computer
they are still allowed. Only use a stick (or a copy of someone's game folder) you trust.

The game's own SETTINGS > GAME > STARTING AND LOADING has the same **PORTABLE MODE** row: there it asks the launcher
to move your data the next time the launcher starts (the launcher asks you first). Close the game before a move.

The folder is the switch: a folder called `appdata` beside the launcher makes the install portable, and deleting or
renaming it (with your data in it) makes it use this computer's user folder again. Two copies of the game each with
their own `appdata` folder are fully separate; a copy without one uses this computer's user folder. An update installed
with **Install update** keeps the `appdata` folder as it is.

On a write-protected stick, or one pulled out while playing, the game still runs but cannot keep your settings or
saves: the save failure is shown in the game (SAVE FAILED), and a copy of the save that could not be written goes to
`unsaved/` in this computer's user folder, so your progress is not lost. **Add to Steam** and the run logs name the
game's folder: after moving the game folder somewhere else, press **Add to Steam** again.

### Choosing a save file

On the launcher's **Saves** page, or in the game at SETTINGS > SAVES > SAVE FILE AT START, choose which file the game
uses. The change applies from the next start. More files mean more profiles. To take your progress to another
computer, copy the `profile-N.sav` file.

### Choosing a save folder (sharing saves between computers)

On the launcher's **Saves** page, **Choose save folder...** keeps your saves in a folder of your choice instead, for
example a OneDrive, Google Drive or Dropbox folder, or a folder on a NAS. Choose the same folder on each computer (a
PC and a Mac, say) and they play from the same saves. If the folder you choose has no saves yet, the launcher offers
to copy your current ones into it; it never deletes or replaces a save file, and the old folder keeps its files.
**Use the default folder** goes back. The choice applies from the next start and is kept in `launcher.ini`.

Play on one computer at a time, and let the folder finish syncing before you start the game on the other: the game
writes its save file each time it saves. If the chosen folder is not there when the game starts (a network drive not
connected, say), the game tells you and runs without saving.

### Importing your PS2 saves

You can bring your own progress over from a PS2 memory card or from PCSX2:

- a PS2 save exported as **`.psu`**, **`.max`**, **`.xps`** or **`.sps`** (the formats PS2 save tools make);
- a PCSX2 memory card file (**`.ps2`**), or a PCSX2 **folder** memory card. The card in PCSX2's first slot is
  usually **`Mcd001.ps2`**, in PCSX2's `memcards` folder: `Documents\PCSX2\memcards` on Windows,
  `~/.config/PCSX2/memcards` on Linux (`~/.var/app/net.pcsx2.PCSX2/config/PCSX2/memcards` for the Flatpak),
  `~/Library/Application Support/PCSX2/memcards` on a Mac. When that folder is there, the import starts in it;
- a `.sav` exported from this port.

Saves from the **European** (PAL), **Japanese** and **Korean** releases work too: the save is the same in every release, so the
import takes it as this game's save as it is (the launcher says where it came from and which profiles it holds).

**Xbox saves** and **Takedawn saves** work too. The Xbox game keeps each of its three profiles as a file of its own:
**`Profile 1`** (to `Profile 3`) in an Xbox save folder (`UDATA\4541005b\<save>\`, as an Xbox save manager or a
hard disk copy gives it); Takedawn keeps the same files as **`Profile_1`**, **`Profile_2`** and so on. Import a profile
file, the Xbox save folder (or `UDATA`, or the `4541005b` folder: every profile in it), or a **`.zip`** of it. Up to
three profiles go into one file here, in their Profile 1, 2, 3 order, with the records and settings of the one played
last. The Xbox's signature is not needed (it can only be checked on an Xbox). When Takedawn's own save folder is on this
computer (`%APPDATA%\Takedawn\UDATA\4541005b` on Windows; on Linux and macOS inside a Wine or Steam Proton prefix), the
Saves page says **Takedawn saves found**, with their profiles' names, and imports them with one button. Takedawn's folder
is only read: nothing there is changed.

On the launcher's **Saves** page, press **Import into file N...** (for a file), or **Import a folder card...** (for a
PCSX2 folder card, or an Xbox save folder). The launcher asks before it replaces the file in use, and keeps the old one as
`profile-N.sav.bak`. In the game, SETTINGS > SAVES > IMPORT SAVE does the same, and it applies at the next start.
**Export file N...** writes a copy of the file in use wherever you like.

When a save of another profile replaces a file, that file's records and achievements are put aside with the old save,
and they come back if you import that save again (the Saves page shows how much is kept, and can remove it). After an
import in the game, the races you play in the rest of that session keep no records; start the game again first. A
`.max` save holds no dates, so importing the same `.max` again also puts the file's progress aside (it comes back if you
import the previous save again).

### Backups

Every time the game saves, the file it replaces is kept first in `saves/backups/` as
`profile-N-<date-time>.sav`. The newest 8 copies of each file are kept, plus the first copy of each of the last 3 days; a save that fails to write never adds a copy. To go back to one, import it as above.

### When a save goes wrong

The game tells you about its saves in a small one-line bubble in the top right corner, for a few seconds: **SAVED** (green)
each time it has written your save file, and a red or amber bubble when something is wrong. It never shows the game's
own save screens for this.

- **SAVE FAILED - YOUR LAST SAVE IS KEPT - RETRYING**: the save folder did not take the save (a full disk, a folder
  gone offline). The game tries again every 10 seconds and says **SAVED AGAIN** once it works; your last good save
  stays as it was meanwhile.
- **NOT SAVED - CAN'T READ profile-N.sav**: the file is damaged, or holds a save the game itself would call corrupt.
  The game plays without saving in that session (it never writes over the file) and keeps a copy of it as
  `profile-N-unreadable-<date-time>.sav`. On the launcher's **Saves** page the file says **Can't be played**, and
  **Set aside file N and start fresh...** renames it to `profile-N-set-aside-<date-time>.sav` (kept, not deleted) so
  that the game starts the file empty. A damaged save is also refused when you import it.
- **NOT SAVED - profile-N.sav CHANGED OUTSIDE THE GAME**: the file changed on the disk while the game was running (an
  import with `save_tool`, another computer through a synced save folder). The game never writes over it: its saves
  for the rest of that session go beside it as `profile-N-unsaved-<date-time>.sav`. The same happens after IMPORT SAVE
  in the game, until the next start. The launcher's **Saves** page then shows that progress under the file: **Use it**
  makes it the file's save (the current one is kept as `profile-N.sav.bak` and in `backups/`), **Leave it** hides the
  line (the file stays).
- **SAVE WARNING - ANOTHER GAME ON THIS COMPUTER USES THIS SAVE FOLDER**: two games are running from the same save
  folder; play one at a time. The game marks the folder it plays from with a small `game.lock` file, removed when it
  closes; one left behind by a crash, or one from another computer sharing the folder, is ignored. The launcher's Set
  aside waits until the game is closed.

The port never deletes the `-unreadable-`, `-set-aside-` and `-unsaved-` files, and never reads them as profiles:
delete them yourself when you no longer need them.

## 7. Settings worth knowing

The port's settings are on the **SETTINGS** page. You can reach it from the game's main menu (the row above QUIT
GAME), from the pause menu during a race, or from the launcher's **Settings** page. Changes apply at once, unless the
row says "next start". The game's own options (volumes, the DJ, the controller layout, vibration) stay where the game
keeps them, in **DRIVER DETAILS > SETTINGS**.

When you leave the page in the game with a "next start" row changed (the graphics API, anti-aliasing, the language,
the HD textures and a few more), a small box asks what to do with it: **Keep** (the default: it applies the next time
the game starts), **Apply and restart** (the game closes and starts again at the title screen with the change; a race
in progress ends, and what the game has not saved yet is lost, as with QUIT GAME) or **Revert** (the old values back).
A row changed but not yet in use shows a `*` after its value until the game starts again.

On the game's own settings pages (DRIVER DETAILS > SETTINGS: GAMEPLAY, AUDIO, VIDEO, CONTROLLERS), what you change
stays whether you leave the page with **confirm** (Enter, Space or Z; Cross or A on a controller) or **Back** (Backspace
or C; Triangle or B). On the PS2, Back put the old values back and only confirm kept a change: choose **SETTINGS BACK
BUTTON: Cancel** (SETTINGS > GAME > INTERFACE) to have that again. So GAMEPLAY's **CRASH MODE IMPACT TIME: Automatic**
(slow motion at the start of every Crash mode crash, without holding boost) sticks however you leave the page.

**With every setting at its default, the game plays exactly like the PS2 original.** Nothing here changes physics,
AI or gameplay, except the few settings marked **opt-in** below and the **EXTRAS** page. Those are off until you turn
them on.

### Extras (SETTINGS > EXTRAS)

Everything the port adds to the game itself (modes, rows, series, gameplay changes) is on the **EXTRAS** page, each
with its own On / Off, and **all of it is off** on a new install but ELIMINATOR: the front end and the races are the
game's, with SELECT MODE's fifth mode. Turn on what you want:

- **PROGRESS**: **RECORDS WITH EXTRAS** (Own boards by default; it was EXTRAS COUNT FOR PROGRESS). A race with an extra
  that changes gameplay (the SELECT OPTIONS rows, MORE RIVALS, HEAVYWEIGHTS, MIRROR MODE, TRAFFIC CHECK, DEFORMATION, a
  gameplay-changing mod, ...) always counts towards your profile's totals and unlocks; only the PARTY MODES do not (unless
  PARTY MODES PROGRESS, below, is on).
  **Own boards**: its records are kept apart -- not on your save's records but on a records board of their own (a file
  beside your save, in `records/<save>/`, one for each set of options), its ghosts and best times in a folder of their
  own. DRIVER DETAILS > RECORDS shows each board: press **RECORDS BOARD** (F7; Square on a PlayStation controller, X on
  an Xbox one; the page's prompt bar shows it as **Boards** once you have a board) to go from your records to each
  board in turn -- its name is shown under the table -- and back; after
  such a race its results page tags the new records of its board. **Your records**: its records count like the game's
  own, with your ghosts and best times in the usual folders, and the PARTY MODES count towards your totals and unlocks.
  A race in a custom, BETA or traffic car still keeps its records, ghosts and best times apart (your save cannot name
  such a car). A replay remembers the setting it was recorded with, and a replay made before progress always counted
  plays as it was recorded.
  **PARTY MODES PROGRESS** (Off by default): On, a race with any of the PARTY MODES counts towards your profile's totals
  and unlocks and for the achievements, like any other race; its records stay on a board of their own. Off: such a race
  counts for neither, as before. Applies from the next race; a replay plays as it was recorded.
  **UNLOCK EVERYTHING** (Off by default): every car, event and track is open, in World Tour, Single Event and two-player
  games. Races while it is on count for nothing (no medals, unlocks, totals or achievements) and keep their records on a
  board of their own; your save is never changed by it, and turning it off brings your own unlocks back.
  **ACHIEVEMENT POPUPS** (On by default): the port's achievements (the launcher's STATS > ACHIEVEMENTS lists them) are
  judged after each race and kept beside your save (`achievements/`); when one is unlocked, "ACHIEVEMENT UNLOCKED" and its
  name show for a few seconds on the results page. Off: no popup, the achievements are still kept. A replay never
  unlocks one; the PARTY MODES give none of the Base ones (unless PARTY MODES PROGRESS is on). The achievements' names
  and descriptions are in the language of the menus (SETTINGS > GAME > LANGUAGE), with the game's own words for its
  terms (Takedown, Crashbreaker, Road Rage, ...).
- **SINGLE EVENT**: ELIMINATOR (a fifth mode on SELECT MODE; on by default), MORE RIVALS (RACE's RIVALS up to 7).
- **SELECT OPTIONS**: each extra row of the page on its own (TRAFFIC, LAPS, ROAD RAGE RIVALS, TIMED ELIMINATION,
  TRANSMISSION, START with the BOOST START, RIVAL STYLE, BURNOUT POINTS, TIME LIMIT, TRAFFIC PATTERN, RIVALS' CARS,
  TRAFFIC CHECK). With none on, SELECT OPTIONS is the game's page; with a few, they fit on one page.
- **SELECT CAR**: HEAVYWEIGHTS in every mode (the game: Crash only), the TRAFFIC series, your CUSTOM CARS, the BETA
  CARS (these two apply at the next start; importing cars in the launcher turns them on), **EXTRA CARS IN WORLD TOUR**
  (shown with CUSTOM or BETA on: those cars in World Tour too, below), **RIVALS USE CUSTOM CARS** (shown with CUSTOM or
  BETA on: those cars as rivals too, below), **CUSTOM CARS IN THEIR SERIES** (shown with CUSTOM on: those cars among
  the game's, below), the CAR VIEWER in YOUR GARAGE, and **TRACK
  SHOWROOM** (off by default; drawn only): in a Single Event and in World Tour, SELECT CAR shows your car on the chosen
  track, standing on the road at the race's start, under the track's sky and light, instead of in the garage. The
  garage shows while the track loads; two-player and online races keep it. With it, pressing Select no longer shows the
  loading screen: your car pulls away from where it stands while the camera swings round, in one move, to its place
  behind the car in time for GO.
- **WORLD TOUR**: **TRAFFIC IN WORLD TOUR** (Off, Light, Normal: the game's, Busy, Heavy, Extreme, Bumper to bumper) and **TRAFFIC CHECK IN
  WORLD TOUR** (Off, Revenge, Extreme), as SELECT OPTIONS' TRAFFIC and TRAFFIC CHECK rows, for World Tour's race events,
  Face-Offs included (each taken as the event starts, a Grand Prix's for all its races; not in Crash events or in events
  that give you a car, such as the Special Events). Unlike the other gameplay extras, your World Tour progress and
  records count as usual with them. **RIVAL COLOURS IN WORLD TOUR** (Game by default, Chosen, Rainbow) paints World
  Tour's rivals: Chosen in the paints you set in SETTINGS > CAR > RIVAL 1 PAINT to RIVAL 5 PAINT, Rainbow each rival in
  a colour its car doesn't have yet in the event, so a race of one car model is a rainbow. Only the paint changes.
- **GAMEPLAY**: MIRROR MODE, CRASHBREAKER IN EVERY MODE, TRAFFIC CHECK (2 PLAYERS), DEFORMATION, ROAD RAGE PARTS, and
  **NO IDLE PAUSE** / **NO EVENT TIME LIMIT** (the game pauses a race after 5 minutes without input and ends an event
  still running after 25 to 40 minutes; these turn that off).
- **PARTY MODES** and **RACE REPLAY**.
- **NIGHT AND RAIN**: **NIGHT** gives SELECT OPTIONS a **TIME OF DAY** row (Day / Night) and **RAIN** a **WEATHER** row
  (Clear / Rain); with both on, Night and Rain together make a race in the rain at night. They also show MOON and ROAD ARROWS
  AT NIGHT (GRAPHICS > LIGHTING: Glow, the default, lights the flashing arrow and cross boards that close off lanes; As by
  day leaves them dark until your headlights reach them), WINDOW LIGHT COLOUR (GRAPHICS > LIGHTING: the lit windows' colour;
  As set, the default, keeps each building's own; Warm, Neutral or Cool makes every lit window that colour; Mixed spreads the three over the town, a building mostly one) and RAIN VOLUME (AUDIO).
  With them, **NIGHT IN WORLD TOUR** and **RAIN IN WORLD TOUR** (Off / Always / Random, each event as it starts) take
  World Tour into the dark or the rain. With RAIN on, **RAIN STRENGTH** (Light / Normal / Heavy, Normal by default) sets
  how hard it rains (the falling rain, the spray, the drops on the lens, how wet the road and the cars look, the sound).
  In the rain the cars look wet: the paint
  darker and glossier, beads of water that stretch and run back at speed, a film with rivulets on the windows, darker
  tyres; after a long tunnel the beads thin out and come back outside. Night and rain only change what you see, so your
  progress and records count as usual. They stay off until you turn them on.

A race with a gameplay extra keeps its results apart from your records, as before. A replay plays with the extras it was
recorded with, whatever the page says now. The small conveniences stay on by default: the car series on L1 / R1, the
video skip hint, button prompts, fast loading, the photo mode row, the quick PRESS START, the settings Back button,
car stats, the garage and orbit cameras.

### Picture and speed

- **QUALITY PRESET** (SETTINGS > GRAPHICS, the first row): PS2 ORIGINAL, LOW, MEDIUM, HIGH (the default) or ULTRA. This sets every quality and
  effects row at once. PS2 ORIGINAL also draws the game's full BOOST BLUR (100%; the other presets 50%).
- **BLOOM** (SETTINGS > EFFECTS): Off, Soft (the default) or Standard. Standard is the game's own glow around bright lights, which
  is strong on bright tracks (a white sky or a lit sign can wash out). Soft keeps the same glow at about 60% of its
  strength and blends it in so the highlights never clip into white blobs. The PS2 ORIGINAL preset uses Standard.
- **SPARKS** and **CRASH DEBRIS** (SETTINGS > EFFECTS): Off, Low, Medium or High (the default). High draws all of them, as the
  game does. Medium draws half, and Low a quarter (a little larger, so a crash still sparks brightly). A crash with
  thousands of sparks is the heaviest picture the game draws, so these are the rows to lower on a weak PC, a handheld
  or a laptop. It is drawn only: the crash itself is the same. The same particles stay on screen from one frame to the
  next, so nothing flickers. The QUALITY PRESET sets them: LOW is Low, MEDIUM is Medium, the others High.
- **EXTRA PARTICLES** (SETTINGS > EFFECTS, off by default): more sparks, crash debris, smoke, dust, glass and fire than the
  game makes, and a fireball when a car is wrecked, in every mode (the game shows one only where its own gameplay blows a
  car up, as Crash mode's Crashbreaker does). It is drawn only: the crash itself is the same. Big crashes cost more to
  draw, so leave it off on a weak PC; battery saver and the LOW and PS2 ORIGINAL presets turn it off.
- **RENDER SCALE** (SETTINGS > GRAPHICS): 200%, 150%, 125%, 100% (the default), 85%, 75%, 67% or 50%. Below 100% the 3D picture is
  drawn at that share of the window and scaled up, which a weak graphics chip draws faster; the HUD and menus stay sharp.
  LOW uses 75%. Above 100% it is drawn larger and scaled down (supersampling): smoother edges, less shimmer on thin wires
  and fences, at a large cost for the graphics card (200% draws four times the pixels); 150% and 200% want a card with
  plenty of memory. In a very large window it is held to what the graphics card can take.
- **HDR** (SETTINGS > DISPLAY > HDR, off by default): the picture in HDR on an HDR display. Turn HDR on in the system's
  display settings first (Windows: Settings > System > Display > Use HDR; running the Windows HDR Calibration app helps).
  Colours, menus and the HUD stay as without HDR; only the brightest parts the game draws (lamps, the sun, sparks,
  explosions) go brighter. **PAPER WHITE** is how bright white is (Auto: Windows' "SDR content brightness"), **PEAK
  BRIGHTNESS** the brightest the highlights go (Auto: what the display reports; set it to your display's peak), and
  **HIGHLIGHTS** Classic keeps them at white as without HDR. Screenshots and photos stay normal pictures. On Linux, HDR
  needs a Wayland desktop with HDR support.
- **BATTERY SAVER** (SETTINGS > DISPLAY > WINDOW, off by default): while the PC runs on battery, the frame rate is held to 60 and the
  sparks and crash debris are drawn at Medium at most. Plugged in again, your settings are back. Nothing is changed in
  the game or your saved settings.
- **For a weak PC, a Steam Deck or a laptop on battery:** choose the LOW preset (no anti-aliasing, no full-screen blur
  or bloom, a quarter of the sparks, the 3D picture at 75%), a FRAME RATE LIMIT of 60 (or 30), and a smaller window. If
  it is still slow, lower RENDER SCALE or set DRAW DISTANCE to PS2.
- **FRAME RATE LIMIT** (SETTINGS > DISPLAY): Auto (the default: 60 on a processor with 4 threads or fewer, so the game
  itself keeps up; no limit on others), Unlimited (no limit at all, for fast processors), 30, 60, 120, 144, 165 or 240. The game itself always runs at its own speed. If the game falls behind (an
  older processor in a busy race), the frame rate is held to 60 until it keeps up, so the game gets more of the processor. Those two limits
  of the port's own follow your display: on a 144 Hz screen they are 72, on 165 Hz 55, so every frame is shown for the same time. **FRAME INTERPOLATION** draws smooth frames in between the game's own; turn it off to see the
  PS2's 60 / 30 steps. **VSYNC** is off by default.
- **FULLSCREEN** (SETTINGS > DISPLAY): borderless fullscreen. F11 also switches it.
- **FAST LOADING** (SETTINGS > GAME > STARTING AND LOADING, on by default): loading screens go as fast as your PC can. The game is the same; only
  the wait is shorter.
- **ANTI-ALIASING** up to MSAA 8x and **TEXTURE FILTERING** up to anisotropic 16x (SETTINGS > GRAPHICS > IMAGE), **CAR DETAIL**
  (SETTINGS > CAR > CAR LOOK), shadows, lights and the other effects (SETTINGS > GRAPHICS and SETTINGS > EFFECTS).
- **GRAPHICS API** (Windows; SETTINGS > GRAPHICS > IMAGE, last): Auto (the default) draws with Vulkan, and with Direct3D 12
  when no working Vulkan device can be created on your PC; Vulkan or D3D12 picks one (if it cannot start, the other is
  used). If the picture
  shows faults with your graphics card, try D3D12. Applies at the next start; the FPS counter's Detailed view shows the
  one in use.
- **CAR REFLECTIONS** (SETTINGS > CAR > CAR LOOK): Enhanced (the default) gives the paint and the glass of the cars in a race (yours, the
  other racers, and a little on traffic) a glossy reflection of the track's sky, the horizon and the sun, strongest at
  the edges of the body. In both Enhanced and Original the cars mirror the track around them as on the PS2: in a tunnel
  you see the tunnel and its lights, not the sky. Original is the game's own faint reflection, and Off draws none. The QUALITY PRESET PS2
  ORIGINAL and LOW use Original. It is drawn only: the game itself is unchanged.
- **REFLECTION DISTANCE**, **REFLECTION DETAIL**, **REFLECTION UPDATE** and **REFLECTION RESOLUTION** (SETTINGS > CAR > CAR
  LOOK) set what the cars mirror. DISTANCE: Game (100 m, as the original), 200 m or 300 m of the track around the car.
  DETAIL: the Track alone, Track and props (barriers, signs, cones, lamp posts), or Track, props and cars (the other cars
  nearby too). UPDATE: Every frame, or Every 2nd frame for slower graphics cards. RESOLUTION: Standard (as the original)
  or High (sharper, drawn at twice the size). The ULTRA preset sets 200 m, Track, props and cars, and High: that is about
  twice the reflection work of Game (on a fast graphics card well under a millisecond a frame; if the frame rate drops on
  ULTRA, try REFLECTION UPDATE Every 2nd frame first). The other presets keep Game, Track and Standard.
- **CAR PAINT** (the CAR tab): Custom draws your car in your own colour (a ready **COLOUR**, or PAINT RED / GREEN / BLUE,
  with a swatch of the colour beside them), DECALS Off takes its logos, numbers and stripes away, and **FINISH** gives both
  players' paint a Metallic look (a stronger reflection in the paint's colour, with flakes that sparkle in the sun), a
  Pearl one (the colour shifts as the car turns) or Chrome (a mirror finish with a little of the paint's colour). **DECAL COLOUR**, **WHEEL COLOUR** and **BOOST GLOW COLOUR** colour
  those parts (Game, or a ready colour; any colour in the paint panel below). **PLAYER 2 CAR PAINT** has the same rows
  for player 2's car in the split screen. All of it is drawn only: the game, replays and saves keep the paint picked in the car select. The
  launcher's Showroom shows your custom paint and finish.
- **RIVAL PAINT** (the CAR tab, RIVALS): Schemes paints the other racers' cars in liveries from a list of colour schemes
  (a body colour with its decals and wheels in matching colours), a different one for each car in a race. On a track they
  get the same schemes every time, in the race, its replay and photo mode alike. **Per car** gives each car model its
  own livery for good: wherever it races, the same car wears the same scheme, so you know it again. Game (the default)
  keeps the paint the game gives them. Drawn only.
- **RIVAL EXTRA PAINTS** (the CAR tab, RIVALS; **All cars** by default, Modded cars, Off): the game paints a rival with one
  of its car's first three colours; with this, a rival with the game's paint can wear any of the colours SELECT CAR offers
  for that car, so two rivals in the same model still differ. The same race looks the same every time, replays and
  photo mode too. Modded cars does it only for cars from a mod and your custom and BETA cars. Drawn only.
- **EIGHT COLOURS** (the CAR tab, RIVALS; Off by default): most cars have two more paints, 7 and 8, the team colours the
  game keeps for its online team races. With this on they join the choice: on SELECT CAR, Square (Color) goes on past
  paint 6 to 7 and 8, then back to 1, and your car races in it (kept for each car from one start to the next); RIVAL EXTRA PAINTS draws the rivals in any
  of their car's eight paints, picked anew every race (the same in its replay), and RIVAL 1 PAINT to RIVAL 5 PAINT go
  up to 8. Drawn only: in an online race the others see the game's own paint (6 at most), and in online team races
  the game's team colours are always kept.
- **NEMESIS** (the CAR tab, RIVALS; Off by default): the rival car that takes you down most becomes your nemesis. When it
  races against you it wears its own black and red livery, its label reads NEMESIS, and the race starts with YOUR
  NEMESIS IS HERE. Take it down three times to dethrone it; the next rival in line takes over. It is counted for each
  profile of each save file (in `nemesis.txt` in the save folder). Your races and records are not changed. To have it
  come after you as well, turn on NEMESIS AGGRESSION (EXTRAS > GAMEPLAY).
- **The paint panel on SELECT CAR**: the page shows one more prompt, **Paint**. Press it (Circle on a PlayStation
  controller; the button labelled Y on the Xbox and Nintendo layouts -- the top one on an Xbox pad, the left one on a
  Nintendo pad; the P key on the keyboard) to open a small panel over the page. **LAYER**
  chooses what the colour rows below it paint: the **Body**, its **Decals** (logos, numbers and stripes), the
  **Wheels** (the rims; the tyres stay dark) or the **Boost glow** (the glow at the exhausts while boosting). For each,
  **COLOUR** is Game (the game's own), a ready colour or Custom, and **COLOUR PICKER** opens a colour square and a hue
  bar: the D-pad (or the left stick) sets how strong and how bright the colour is, L1 / R1 turn its hue, Square
  slows the steps down (FINE), Cross keeps the colour and Back puts the one before back; the mouse can click or drag
  in the square and the bar. RED / GREEN / BLUE give the exact values, FINISH and DECALS are as in Settings, and
  **FACTORY COLOURS** puts every layer back to the game's colours (and the decals on). Changes show on the car at
  once, and the small cars of the carousel are drawn in your colours too; Back (or the Paint button again)
  closes the panel and saves, as in Settings. In multiplayer, player 2's SELECT
  CAR (G2) opens player 2's paint. The game's own **Color** choice on SELECT CAR puts your car back on the game's paint
  (CAR PAINT: Game), so the small car and the big one always match; your custom colour is kept until then, and is used
  in every race until you change the colour on SELECT CAR again (a car with a single livery has no colour choice, so
  it keeps it). Only the body goes back: your decal, wheel and flame colours stay until you change them. There is one
  set of colours for all your cars (the CAR PAINT rows of Settings), not one per car: the panel shows and changes that
  set, whichever car is on show. All of it is drawn only, as the custom paint. The keyboard key is **CAR PAINT PANEL** in SETTINGS >
  CONTROLS > BINDINGS (PLAYER: Shortcuts); a controller uses its menus' Circle, so a Custom controller layout with nothing on Circle in the menus has
  no button for the panel (P on the keyboard still opens it).

- **SURFACE DETAIL** (SETTINGS > GRAPHICS, section LIGHTING, off by default): relief and a sheen on the road, kerbs and walls from
  their textures, lit by the sun. (AMBIENT OCCLUSION is held back in this version while it is being fixed.)
- **SUN SHADOWS** (SETTINGS > GRAPHICS, section LIGHTING, off by default): real shadows of the cars on the road, cast by
  the sun; none in tunnels and under bridges. Sharper with ANTI-ALIASING at 4x or more. **PROP SHADOWS** (under it, with
  SUN SHADOWS on): the lamp posts, signs, barriers and other roadside props cast shadows too. Each draws its shadow casters
  once more, seen from the sun, every frame, so they cost some frame rate (PROP SHADOWS the more). Drawn only.
- **TUNNEL LIGHTS** (SETTINGS > GRAPHICS, section LIGHTING): the light fittings of tunnels and underpasses. **Glow** (the
  default) makes them glow by day with small halos; **Xbox** draws their lit parts as the Xbox version does, glowing
  through the bloom; **Game** is the PS2's plain textures (the PS2 ORIGINAL preset sets it). A small cost, only where
  the fittings are on screen. Drawn only.
- **DRAW DISTANCE** (SETTINGS > GRAPHICS): Whole track (the default) draws the whole course with no pop-in in the distance, and
  PS2 keeps the original's view.
- **FPS COUNTER** (SETTINGS > GAME > INTERFACE): a frame-rate readout in a corner (**FPS COUNTER POSITION** picks which; top left by
  default). Minimal is a small plate with just the number. Standard adds the 1 % low under it (the rate of your slowest 1 %
  of frames over the last 8 seconds). Both stay small, at most about 8 % of the window's width, so they cover little of
  a menu's title. Detailed is the big plate (about 12 % of the window's width at most on a large window): it adds a graph of frame times over the last 8 seconds with a dashed line at
  the target (the frame rate limit's frame time or 60 Hz's), and shows the average, the current and the worst frame time, the latency, the resolution, anti-aliasing and
  quality preset, and your graphics card. The number is green at the target, amber below it and red far below it, and
  its three small cells say the same without colour. **F3** switches between the views (and off) while you play. It is
  never in a screenshot, and in photo mode it sits at the top left.
- **PHOTO MODE IN PAUSE MENU** (SETTINGS > GAME > INTERFACE): On (the default) adds a PHOTO MODE row to a race's pause menu, after
  SETTINGS. Off leaves the pause menu as the game made it; P and L3 + R3 still open photo mode.
- **SETTINGS BACK BUTTON** (SETTINGS > GAME > INTERFACE): what Back does on the game's own settings pages (DRIVER DETAILS >
  SETTINGS: GAMEPLAY, AUDIO, VIDEO, CONTROLLERS). Keep changes (the default): what you changed there stays when you
  leave with Back. Cancel: Back puts the old values back, as the PS2 does; only confirm keeps a change.
- **SPEED UNITS** (SETTINGS > GAME > LANGUAGE AND UNITS): MPH (the default, as the US game) or KM/H. The speedometer, the distance messages,
  records and stats then use kilometres and metres. The speedometer changes from the next race.

### More settings

| Setting | Default | What it does |
|---|---|---|
| **CAMERA HEIGHT** (DISPLAY > CAMERA) | Game | Raises the chase camera above the game's height: +0.25 m to +1 m. |
| **LATENCY MODE** (DISPLAY > SMOOTHNESS) | Auto | How the picture follows the game's 60 steps a second. **Low**: the least input delay; **Smooth**: the steadiest motion; **Newest**: the newest step, no blending. Auto picks Low in a window. From the next start. |
| **PREDICTION** (DISPLAY > SMOOTHNESS) | Auto | How far Low mode looks past the newest game step (0 to 100 % of a step). From the next start. |
| **DISTANT TEXTURES** (GRAPHICS > IMAGE) | PC | **PS2**: the track's textures soften with distance as on the PS2, at the same distances whatever your resolution. **PC**: as sharp as the screen allows. PS2 ORIGINAL sets PS2. |
| **DITHER** (GRAPHICS > IMAGE) | Off | A fine pattern that hides the steps in smooth gradients such as the sky. |
| **SKID MARKS**, **SUN AND LENS FLARE**, **CAR AND TRAFFIC LIGHTS** (GRAPHICS > WORLD) | On | The tyre marks on the road; the sun's glow and its lens flare; the glow of head, tail and traffic lights and of the boost flame. |
| **POST QUALITY** (EFFECTS > POST) | PC | **PC** draws the blur and the bloom at your window's resolution; **PS2** at the console's own buffer sizes. The PS2 ORIGINAL, LOW and MEDIUM presets set PS2. |
| **GLASS DAMAGE** (EFFECTS > CRASHES) | On | Cracked and broken car glass; Off draws the glass intact. |
| **REFLECTION MAP** (CAR > CAR LOOK) | PC | **PS2**: the reflections of the game's own pass come from a small round map, as on the PS2: softer and smoother over the body. **PC**: sharp. PS2 ORIGINAL sets PS2. |
| **PAUSE WHEN UNFOCUSED** (GAME > STARTING AND LOADING) | On | The game holds while its window is in the background (never while you are online: the other players' games go on). |

All of them change only what you see: the game plays the same.

### Widescreen and field of view

- The port fills any window shape, ultrawide included. **RACE HUD LAYOUT** (SETTINGS > DISPLAY) puts the race HUD at the screen's
  edges (Wide, the default) or keeps the PS2's 4:3 layout. **HUD FILTER** keeps the HUD's text and icons crisp (Sharp, the
  default) or scales them up smoothly as the PS2 does (Game; the PS2 ORIGINAL preset sets it). **MENU LAYOUT** chooses how the menus fit a wide screen.
  **MENU MOVIE SIDES** fills the sides of the 4:3 menu videos with black or with a blurred copy of the video.
- **FIELD OF VIEW** (SETTINGS > DISPLAY > CAMERA): from 60 to 120, where 90 is the game's own. **FOV CORRECTION** keeps your car the same
  size on screen.

### Camera roll

SETTINGS > DISPLAY > CAMERA > CAMERA ROLL makes the chase camera lean into corners, the way the camera tilts in some
later racing games: **Subtle** leans up to 4 degrees, **Strong** up to 8. The lean builds up over about a second through
a bend and eases off on the straight. Only the chase cameras lean (not the bumper or in-car views, nor the takedown and
crash cameras); in a 2-player race each view leans with its own car. It changes only the picture. Off by default.

### Finish camera

SETTINGS > DISPLAY > CAMERA > FINISH CAMERA > **Set pieces**: after you cross the finish line the camera cycles
through 12 set pieces of angles around the finish line, 5 seconds each: cameras that watch your car cross the line and
drive away, then the line itself as the others finish, instead of the game's single shot. The angles come from the game's own data on your
disc, left over from an early version of the game. One player only (not the split screen); the results and everything
else are as before. **Game** (the default) keeps the game's shot.

### Bonnet camera and rear-view mirror

SETTINGS > DISPLAY > CAMERA > **BONNET CAMERA** turns the game's bumper view (the camera button) into a view from just
above your car's bonnet, with the bonnet in the bottom of the picture. **REAR-VIEW MIRROR** adds a mirror at the top of
the picture showing the road behind you: **Bonnet camera** with the bonnet camera only, **All views** in the chase and
bumper views too. The HUD's position and lap counters sit level with the mirror. Neither is used in split screen,
replays, photo mode or the look-back view. Both are off by default and change only the picture.

### Photo mode

Pause a race (also during a crash or a Takedown cam), then choose **PHOTO MODE** in the pause menu (it follows
SETTINGS), or press **P**, or **L3 + R3** on a gamepad. The HUD goes away and you get a free camera. Photo mode is for
one-player races: in the two-player split screen there is no row, and P and L3 + R3 do nothing. The **PHOTO MODE IN
PAUSE MENU** setting (SETTINGS > GAME > INTERFACE, on by default) can hide the row; P and L3 + R3 work either way:

- **Keyboard:** WASD move, E / Q up / down, Shift fast, Alt slow, the mouse or the arrow keys look, the mouse wheel
  or the `-` / `=` keys zoom, Z / C tilt, R back to the game's view, **F12 takes the picture**.
  The mouse looks and zooms, and Escape also leaves; every other key and every gamepad control here can be changed in
  SETTINGS > CONTROLS > BINDINGS (PLAYER: Shortcuts; the controls strip at the bottom of the screen shows what you set).
- **Gamepad:** left stick move, right stick look, RT / LT up / down, LB / RB tilt, D-pad up / down zoom.
- **Depth of field:** F (gamepad: Back) turns it on. V / B (Start) sets the blur, N / M (D-pad left / right) moves
  the focus, and G (L3) chooses between focusing on your car or on the screen centre.
- **Motion blur:** J (gamepad: a quick click of R3 on its own) cycles Off, Tracking, Panning and Static. K / L (R3 + D-pad left /
  right) set the shutter from 1/500 to 1/15 s (1/60 at first). The streak is the speed times the shutter, as in a real
  photo, so a slow car hardly blurs. Tracking: the camera travels with your car (it stays sharp, nearby things streak
  most, the far skyline stays sharp). Panning: the camera stands and turns to follow your car (it stays sharp, the
  background streaks); this looks best from the side. Static: the camera holds still (the scenery is sharp, the cars
  streak). Cars move as fast as they were going when you paused. The picture builds up over about a quarter of a
  second; F12 always saves the finished one.
- Zoom, tilt and focus speed up the longer you hold the key; Shift (gamepad: A / Cross) makes them faster, Alt finer.
- P, Escape, or B / Circle leaves photo mode, and the race stays paused.
- **On-screen display:** a plate at the top right shows the mode and live gauges (field of view, tilt, depth of field
  and its focus, motion blur and shutter); a strip at the bottom lists the controls as key caps, or as the buttons of the pad in use (the
  BUTTON PROMPTS setting). **H** (gamepad: Y / Triangle) cycles it: everything, the gauges alone, nothing. It scales
  with HUD SIZE, sits at the screen edges at every aspect ratio, and is never part of a screenshot.

### Accessibility (SETTINGS > GAME > ACCESSIBILITY)

- **SCREEN FLASHES Reduced** tones down full-screen white flashes and the flicker of camera changes.
- **HUD COLOUR FILTER**: Deuteranopia, Protanopia or Tritanopia. This shifts the HUD's and menus' colours for
  colour-blind players. The race itself is not changed.
- **HUD SIZE** 115 %, 130 % or 150 % draws the race HUD larger (position, lap, score, boost, speed and the race's
  messages), each part growing from its own corner. The menus keep their size.
- **BOOST Toggle** (*opt-in*): press boost once to keep boosting, and again to stop. This changes the input the game
  gets, so Hold, the original behaviour, is the default.

### Music (SETTINGS > AUDIO > MUSIC, or the launcher's Music page)

Choose a **MUSIC FOLDER** of MP3, FLAC, Ogg Vorbis or WAV files (subfolders count too), then the **PLAYLIST**: EA
Trax only (the original and the default), Custom only, or Mixed. Your songs play through the game's own radio, with
its volume, shuffle and the EA TRAX popup showing each song's title, artist and album. Your songs are also listed
after the game's 44 on the game's own EA TRAX page (DRIVER DETAILS > SETTINGS > EA GAMES TRAX; the first 2000 of the
folder), where each one is set to ALL, RACE ONLY, MENU ONLY or OFF like the game's songs; Custom only plays
only yours. Changes apply from the next song. **CUSTOM MUSIC VOLUME** (0% to 200% in steps of 10, default 100%) sets
how loud your songs play, on top of the game's RADIO VOLUME: your songs follow RADIO VOLUME (DRIVER DETAILS > SETTINGS >
AUDIO) and the radio's fades exactly like the game's songs, and at 100% a song plays as loud as the game plays its own.
Up to twice as loud. A limiter keeps loud songs from clipping; the game's songs and the DJ do not change. It applies at
once. **CUSTOM MUSIC LOUDNESS** (Even out by default, or Off) evens out a folder of songs from different sources: each
song is measured once (EBU R128 loudness, in the background from the start, a few hundred milliseconds of work per song,
kept in music_loudness.txt next to pc_settings.ini so it is done once; a changed file is measured again; the songs' names
are kept the same way in music_tags.txt, so a large folder opens quickly after its first time) and played at
the level of the game's own songs, a quiet file raised and a loud one turned down. A quiet song with loud peaks (a
dynamic, older master) is raised only as far as it stays clean. Off plays each file at its own level. It applies at
once. **OTHER MUSIC APPS** (Windows and Linux, off by default) shows the song Spotify, a browser or any other player is
playing in the same popup. While that app plays, the game's own music is silent, and the game's music skip button (L2 on
a PlayStation 2 layout, View / Back on Xbox, L3 on PlayStation) skips to that app's next song instead. The music itself
still plays from its own app. The game has no "previous song" button, so going back is done in the app.

**SPLIT SCREEN MUSIC** (SETTINGS > AUDIO > RACE SOUNDS, off by default): the game plays no music in a two-player race. On,
the radio keeps playing there, with the same song list as in a single player race. The DJ stays silent. The pause menu's
AUDIO page then has the music's volume in split screen too. Player 1's music skip button works there.

In a race the song starts when you drive off. With **INTRO MUSIC** (the row below, off by default) it already starts in the
intro before the race, for one player and, with SPLIT SCREEN MUSIC on, in split screen. In World Tour the DJ, if on, speaks
first. Crash events have no music, as in the game.

### Eliminator in Single Event

With **SETTINGS > EXTRAS > ELIMINATOR** on (the default), SINGLE EVENT > SELECT MODE has **ELIMINATOR** between ROAD RAGE and CRASH: World Tour's Eliminator on any race track,
with the game's own rules (the last car at the end of each lap is out; the race runs one lap for each rival). SELECT
OPTIONS is the race's (REGION, TRACK, RIVALS; at least one rival: 0 counts as 1). The results page is World Tour's
Eliminator page. An Eliminator in Single Event is kept out of your progress: the game has no Eliminator records (its
track records are the races'), and it adds no Burnout points, totals or unlocks to your driver. With the SPEEDRUN TIMER
or ghosts on, its times are kept apart from the races' (a folder of their own). Replays recorded before this version
play with the four modes they were recorded with. SELECT OPTIONS' TRAFFIC row (Race options, below) works for it too; LAPS is not shown (an
Eliminator's laps are its cars less one). **TIMED ELIMINATION** (its row on in SETTINGS > EXTRAS > SELECT OPTIONS; Off by default) puts the last car out every 24 seconds
of race time instead of at each lap, with a countdown on screen in the lettering of the race's own captions (its warning colours in the last seconds). Like
the other race options it keeps its ghosts and best times apart.

### Race options (Single Event)

SINGLE EVENT's **SELECT OPTIONS** page has more rows under the game's REGION, TRACK and RIVALS, each one with its row on
in **SETTINGS > EXTRAS > SELECT OPTIONS** (all off by default). Move to them with Up / Down and change them with Left /
Right, as the game's own rows:

- **TRAFFIC** (Race, Time Attack, Road Rage): Off, Light, Normal (the game's), Busy, Heavy, Extreme (one and a half,
  two and five times the game's traffic) or **Bumper to bumper**: as much traffic as the game can hold, about 250
  vehicles around you (four times Extreme on some tracks), every lane filled. It is heavy on the PC: about half the
  frame rate of Extreme on a fast graphics card, so a slower PC may need lower graphics settings for it. The game can
  also use about 4 GB of memory in such a race (about 3 GB at Extreme), so close other big programs on a PC with 8 GB.
- **TRAFFIC PATTERN** (Race, Time Attack, Road Rage): Fixed (the game's: the same traffic in every race on a track) or
  Varied (a new pattern each race).
- **LAPS** (Race): 1 to 8. The track's own count is marked "(Default)". Point-to-point tracks keep their one lap.
- **RIVALS** (Road Rage): 1 to 5 (3 is the game's). Race already has its own RIVALS row.
- **RIVALS** (Race, the game's own row): goes up to **7** with SETTINGS > EXTRAS > **MORE RIVALS** on: 8 cars on the grid. The game's own field is
  5 rivals; the 6th and 7th drive the same cars as two of the others, in another paint, and drive like them. The two extra cars start
  behind the grid (or ahead of it where a wall is behind).
- **RIVALS' CARS** (Race, Road Rage): Your class (the game's: rivals from your car's series), one series for all of
  them (Compact, Muscle, Coupe, Sports, Super, Heavyweights), Same as yours (every rival in your car, in other
  colours), or Mixed (each rival from a different series, picked at random: Compact, Muscle, Coupe, Sports and Super,
  and Heavyweights once you have unlocked one; a series you have no car in yet still races its cars; with SETTINGS >
  EXTRAS > **TRAFFIC IN MIXED** on, the TRAFFIC and TRAFFIC SPECIAL series too, so a rival can race in a car, van, bus
  or big rig from the traffic, its records kept apart), or **Chosen**
  (Race only): each rival in the car and paint you pick in SETTINGS > CAR > **RIVAL 1** to **RIVAL 5** (shown with
  RIVALS' CARS on): any car you have unlocked, or Random for the game's own pick; its paint 1 to 6, or 1 to 8 with
  EIGHT COLOURS (five rivals in one car, each in another paint, make a rainbow). With MORE RIVALS, rivals 6 and 7 are
  the game's pick.
- **START** (Race, Time Attack, Road Rage): Rolling (the game's) or Standing. With a standing start, press Continue
  again when the cars are lined up. A standing start has the game's own **BOOST START**: hold the brake and the
  accelerator through the countdown, let go of the accelerator in the last half second before GO, then floor it before
  GO. You launch with boost and full throttle for three seconds, and score 50.
- **RIVAL STYLE** (Race): Race (the game's) or Road Rage: the rivals drive as they do in Road Rage, out to wreck you.
- **TIME LIMIT** (Road Rage): Off (the game's: the event ends when your car is wrecked) or 1, 2, 3 or 5 minutes, with
  the time left on the HUD.
- **BURNOUT POINTS** (Road Rage): Takedowns (the game's: boost from takedowns only) or All (boost from driving as in
  a race too).

The page has room for nine rows, so with many rows on, Race and Road Rage show their options on two pages: the last
row, **MORE** (1 / 2), shows the other page's rows when you press Left or Right on it. The rows each mode shows with
every row on, top to bottom (with fewer on, the rows that are on keep this order and close up, on one page when they
fit):

- **Race**: REGION, TRACK, RIVALS, then TRAFFIC, LAPS, TRANSMISSION, START, RIVALS' CARS, MORE; page 2: TRAFFIC CHECK,
  RIVAL STYLE, TRAFFIC PATTERN, MORE.
- **Eliminator**: as Race, with TIMED ELIMINATION in place of LAPS.
- **Time Attack** (one page): REGION, TRACK, TRAFFIC, TRANSMISSION, TRAFFIC PATTERN, START, TRAFFIC CHECK.
- **Road Rage**: REGION, TRACK, RIVALS, TRAFFIC, TRANSMISSION, TIME LIMIT, BURNOUT POINTS, START, MORE; page 2: RIVALS'
  CARS, TRAFFIC PATTERN, TRAFFIC CHECK, MORE.

What you set on either page counts, whichever page shows when you continue. The page opens on page 1 each time.
With NIGHT on (EXTRAS > NIGHT AND RAIN), a **TIME OF DAY** row (Day or Night) joins the last page (in Time Attack, after
TRANSMISSION), and with RAIN on a **WEATHER** row (Clear or Rain) after it. Day and Clear are the game's. They only
change the picture and sound, so these races count as any. A choice whose switch you turn off goes back to Day or Clear.

The options last until you leave SINGLE EVENT. With the defaults the race is exactly the game's. A race with any other
value in these rows, or more than 5 Race rivals, changes gameplay, so it keeps no game records (unless RECORDS WITH EXTRAS is
Your records); it still counts towards your profile's totals and unlocks. Your ghosts and best times from it go to a folder of their own
(`ghosts/options-.../`, `speedrun/options-.../`), so normal play never sees them. Crash mode has no option rows and is
not affected.

### SELECT CAR's extra series

In SINGLE EVENT, SELECT CAR's series run in this order: the game's own series, then **HEAVYWEIGHTS** (only once your
profile has unlocked a heavyweight), **TRAFFIC** and **TRAFFIC SPECIAL**, **CUSTOM** and **BETA**, each with its row on in
SETTINGS > EXTRAS > SELECT CAR (all off by default; importing cars in the launcher turns CUSTOM or BETA on). Right goes to the next series
and Left back; SELECT CAR still opens on the first. The shoulder buttons (L1 / R1, LB / RB, or their keys) change the
series too (SETTINGS > CAR > GARAGE > **CAR SERIES ON L1 / R1**, on by default; Off gives the game's own controls). The sections below say what each one is.

### Heavyweights in Single Event races

In SINGLE EVENT's **RACE**, **TIME ATTACK**, **ROAD RAGE** and **ELIMINATOR**, SELECT CAR has one more series after
the others (with SETTINGS > EXTRAS > **HEAVYWEIGHTS** on): **HEAVYWEIGHTS**, the buses, trucks and pick-ups the game otherwise offers only in Crash mode. Press Right
past the last series to reach it. SELECT CAR still opens on the first series, as it always did. The series is there
only once your profile has unlocked a heavyweight, and a locked one stays locked, as in every series. You don't have
to use it: the other series are unchanged.

The heavyweight drives as it does in Crash mode, and your rivals are heavyweights too. A heavyweight is not a race
car, so a race with one keeps no game records (unless RECORDS WITH EXTRAS is Your records); it still counts towards your
profile's totals and unlocks. Your
ghosts and best times from it go to a folder of their own (`ghosts/options-heavyweights/`,
`speedrun/options-heavyweights/`; with race options or Eliminator as well, one folder for both, e.g.
`options-heavyweights-traffic-off`), so normal play never sees them. World Tour, Crash mode and Multiplayer are not
affected. Replays record and play back the choice.

### Manual gears (TRANSMISSION)

SELECT OPTIONS in SINGLE EVENT (Race, Time Attack, Road Rage, Eliminator) has **TRANSMISSION** (with its row on in SETTINGS >
EXTRAS > SELECT OPTIONS): Automatic (the game's)
or **Manual**, the game's own manual gearbox, which the game itself never switches on. With Manual you change gear
yourself: **SHIFT UP** (the U key, or a controller's right paddle) and **SHIFT DOWN** (the Y key, or the left paddle), both
under SETTINGS > CONTROLS > BINDINGS (PLAYER: Shortcuts) (a controller without paddles: bind them to free buttons there, such as the right stick's click on
the Xbox and Nintendo layouts). Only these two change gear: the Crashbreaker and the music skip stay what they are. First
and reverse
still come by themselves from neutral, the game picks the gear when your car is put back on the road, and the engine
drops to neutral when it slows right down off the throttle. The gear shows above the speedometer. Manual races keep
their ghosts and best times apart and add nothing to your driver's records.
### Traffic checking (Single Event and two-player races)

SINGLE EVENT's **SELECT OPTIONS** has a **TRAFFIC CHECK** row (Race, Time Attack, Road Rage and Eliminator; Off by
default) with its row on in SETTINGS > EXTRAS > SELECT OPTIONS; two-player races take SETTINGS > EXTRAS > GAMEPLAY >
**TRAFFIC CHECK (2 PLAYERS)** (it applies from the next race). **Revenge** plays traffic
as Burnout Revenge does: ram a car, van or lorry going your way, or one standing still, at any speed and it is launched
ahead instead of wrecking you, a hard hit or a shunt alike (a nudge at walking pace just pushes it). Big rigs, buses,
trams, oncoming and crossing traffic still crash you; the vehicles you can't check blink their hazard lights. **Extreme**:
any traffic hit that would crash you shoves the traffic aside instead, oncoming and big rigs too (walls still crash
you). In both, the car you checked never crashes you, nor does anything it wrecks on down the line. Each check gives 30 boost (half a near miss) and 50 points and builds a chain, shown as TRAFFIC
CHECK with stars by the boost bar, with GOOD / GREAT / EXTREME CHECKING as it grows. A car you checked that wrecks an
oncoming car scores TRICK SHOT, a truck or bus SKILL SHOT, an oncoming truck or bus EXTREME SHOT, each with extra boost.
Five seconds without a new one ends the chain and its total shows on the big sign; crashing loses it. A car you
checked that hits a rival in the next ten seconds takes the rival out, and the takedown is yours. It changes gameplay,
so these races keep no game records (unless RECORDS WITH EXTRAS is Your records), though they count towards your profile's totals and unlocks; their ghosts and best times go to a folder
with the race's options (`options-trafficcheck`, `options-trafficcheck-extreme`). World Tour, Crash party, Crash mode
and online play are the game's.

### Traffic vehicles in Single Event

In every SINGLE EVENT mode, with SETTINGS > EXTRAS > **TRAFFIC SERIES** on, SELECT CAR has two more series after the last one: **TRAFFIC** (the cars, taxis, the tuk
tuk, pickups, vans and the minibus you meet on the road) and **TRAFFIC SPECIAL** (the buses, the big rigs, the gritting
truck and the motorhome). Press Right past the last series to reach them. SELECT CAR still opens on the first series,
as it always did. The trailers and the trams are not offered: they are not built to be driven.

A traffic vehicle drives with the engine, handling, sound and chase camera of a race car of the same kind and size
(a bus uses the City Bus's, a big rig the Tractor Cab's, a van the B-Team Van's, a car a compact's), and keeps its own
ride height; its chase camera is kept behind it and above its roof (the taxi's sign, a big rig's stacks), so a vehicle
bigger than the one whose camera it uses (the motorhome) is seen from outside at any FIELD OF VIEW, and the road ahead
stays in view when you boost. The heavyweights' camera sits above their roof too. Its small picture in the list is drawn from its own model (the game has no pictures of traffic vehicles),
and its name is the game's own. Your CAR PAINT colours apply to it as to a race car, on SELECT CAR and in the race (a
vehicle with a single livery, such as the taxis, keeps it). Your rivals are race cars of that kind. A race with a traffic vehicle keeps no game records
(whatever RECORDS WITH EXTRAS says) but counts towards your profile's totals and unlocks; your ghosts and best times from it go to
`ghosts/options-trafficcars/` and `speedrun/options-trafficcars/` (one folder with any race options). The first time you pick a traffic vehicle the port makes its race file from your
disc's files and keeps it in your data folder (`cache/traffic`). World Tour and Multiplayer are not affected. Replays
record and play back the choice.

### Your car mods as extra cars

The launcher's Game Data page has **Custom cars**: **Import from folder...** copies a car mod's cars into the `cars/custom`
folder of your data folder (or put them there yourself: **Open**), and SINGLE EVENT's SELECT CAR shows them in a
**CUSTOM** series after the traffic series, beside the game's cars: a custom car never replaces one. Cars imported in
Game Data's **Beta / Prototype cars** come after them as the **BETA** series, the same way. Keep each car file in a
folder named after its class and named after the car it was made to replace, as car mods come (`COMP/CAR7.BGV`, with
its `.HWD` / `.LWD` beside it if it has its own engine sound). For a car with a name of its own, give it a folder with
a `car.ini`:

```
name = My GT
donor = COMP/CAR7
```

A car file in a folder of its own without a `car.ini` (as some packs ship their extra cars: `My GT/CAR1.bgv`), or loose
in the cars folder, is listed with **Set up**: the launcher picks the game's car closest to it (by its engine sound, then
its body) as the car it replaces, asks, and writes that `car.ini` (moving a loose file into a folder of its own). Change
its `donor` line if the car was made to replace another one.

A custom car drives with the handling and engine sound of the car it replaces (its donor) and keeps its own model; its
name is its `car.ini`'s, or its donor's with MOD. A car file taken from another car (a prototype disc's, another game's)
brings that car's engine sound, which the donor's sound files lack: without its own `.HWD` / `.LWD` (`hwd =` / `lwd =`
in its `car.ini`) it gets its donor's engine sound instead. Your rivals are cars of the donor's class. A race with a
custom car counts towards your profile (totals and unlocks) but keeps no game records; ghosts and best times go to
`options-extracars`, and nothing of the car is stored in your save. The
series shows with SETTINGS > EXTRAS > **CUSTOM CARS** on (BETA: **BETA CARS**), from the next start; importing cars
turns it on. The launcher lists each car with **Remove**, and each file it leaves out with the
reason; its **Showroom** shows them (and the traffic vehicles) after the game's cars. Multiplayer and online play are
not affected. A replay made with custom cars plays back only with the same cars in the folder.

**In World Tour.** With SETTINGS > EXTRAS > **EXTRA CARS IN WORLD TOUR** on (off by default), the CUSTOM and BETA cars
(whichever of the two are on) are offered in World Tour too: each one on the SELECT CAR of an event of its donor's
class, after that class's own cars (a Compact-based mod car in the Compact events, and so on), always available, whatever
you have unlocked. Events that give you a car (Special Events and the like) and Crash junctions, which give you their own car,
are as the game has them; World Tour's car lists have no heavyweights, so heavyweight-based cars are not offered
there. Your World Tour progress counts as usual (medals, unlocks, totals); its records and your ghosts and best times are kept apart, as in SINGLE EVENT, and nothing of the car is
stored in your save. SELECT CAR can hold about 20 extra cars at once: in a class with more, the first ones in folder
order are offered (the log says how many were left out), so keep fewer custom cars per class if you want them all.

**As rivals.** With SETTINGS > EXTRAS > **RIVALS USE CUSTOM CARS** on (off by default), the CUSTOM and BETA cars race
against you too: each rival may be one of them in place of a car of its donor's class (a Compact-based mod car among the
Compacts, and so on, in a Mixed field too), and whenever one fits the field at least one of them is there. A custom car
is in at most two places of a race. It works in SINGLE EVENT (not with RIVALS' CARS: Same as yours, which gives every
rival your car) and, with EXTRA CARS IN WORLD TOUR on, in World Tour (not in a Face-Off, whose rival's car is the prize;
a Grand Prix keeps the same rivals in every race). Each drives as its donor; as its car file may differ from the
donor's, the race keeps its records apart, like other gameplay extras.

**In their series.** With SETTINGS > EXTRAS > **CUSTOM CARS IN THEIR SERIES** on (off by default), SINGLE EVENT's
SELECT CAR lists each CUSTOM car in the series of its donor's class, after the game's own cars (a Compact-based mod car
in COMPACT SERIES, and so on), and no longer in CUSTOM. A series page holds 20 cars: a class with more custom cars than
fit goes on in **<CLASS> SERIES 2** (then 3, ...) right after it. CUSTOM is left with only the cars whose class
SELECT CAR doesn't show in that mode (heavyweight-based cars where HEAVYWEIGHTS isn't offered, for example), and isn't
there at all when none are left. BETA stays as it is. SELECT CAR opens on the car you last chose, wherever it is
listed. The cars drive, race and keep their records just as they do from CUSTOM.

**Car packs.** A pack made to replace the game's cars (files like `PVEH/COMP/CAR7.BGV`, as a .zip or a folder) can be
added with **Import car pack...** in the same place: the cars it changes become cars of their own, never in place of
the game's. Before anything is written the launcher shows what the pack has, by group (cut cars, new models, early
versions of the game's cars, new paint), each group switched on or off; files your disc already has, cut cars you
already have in the BETA series and cars imported before are left out, and the launcher says so. Cut cars of the BETA
series go into BETA. A pack's handling and camera changes are not used. Packs are listed one line each, with
**Remove**. CUSTOM shows 19 cars a page (CUSTOM, CUSTOM 2, ...: press Right for the next page), up to 2000 cars (106 pages).
If your game data has more vehicles installed than the disc (a community pack's vehicle list), the custom cars make
room for themselves while they are shown or raced (Game Data says how full the game's list is). A car that still finds
no room shows **(NO ROOM)** after its name on SELECT CAR; in a race it would drive as the car it replaces. A file the
game can't race with is not imported, and Game Data says why after its name, in your language: too short for a
vehicle file or cut short, too large for the game's room for a car, a part of the car missing, its header giving
the wrong size, or its sound bank unreadable, broken or the wrong size. A car file from a prototype disc is pointed
to Beta / Prototype cars.

### Prototype cars (the BETA series)

Some cars were cut from the game before it came out. Two early versions have them on their disc: the **June 8, 2004
PS2 prototype** ("Pre-Alpha") and the **June 21, 2004 PS2 demo**. If you have your own disc image of either (an `.iso`,
a raw `.bin` or a `.chd`), the launcher can add their cars to your game:

1. Choose your game's own data first (the **Game Data** page).
2. On the same page, under **Beta / Prototype cars**:
   - **Import from disc...**: choose the prototype's disc image;
   - **Import from folder...**: a folder holding its car files (`.BGV`, `.BTV`; its folders are searched too, e.g. a copy
     of the disc's `VEHICLES` folder);
   - **Import files...**: one or more of those car files.
   The cars are converted on your computer in a few seconds, into your data folder (`cars/beta`, one folder per car).
   Nothing is downloaded or shared, and your files are not changed.

A car file of the two discs' cut cars is known by its contents, whatever its name. Another prototype car file takes the
engine and handling of the game car its folder and name point to (`HEVY/CAR4.BGV`: Heavyweight car 4) and is named
"Heavy 4 (prototype)"; when its name does not say (a renamed file), the launcher asks which car it is. A car file of
the game's own layout is a normal mod car: it belongs in the CUSTOM series (`cars/custom`), and the import says so.

From the next start, the cars are the **BETA** series on SELECT CAR in SINGLE EVENT. The June 21 demo gives nine: an
SUV, a van, a garbage truck, an early fire truck, a delivery van and four race cars. The June 8 prototype gives two
race cars; one of them is also on the June 21 disc, and the later version is kept. The discs only have placeholder
names for these cars, so the port names them by what they are.

Each car keeps its own body, wheels and collision shape. It takes the engine sound, the handling and the Crashbreaker
of the game car that had the same place in the car list (the delivery van takes the B-Team Van's). Races with them keep
their results apart from your records, as other races that change the game do. **Remove** on the same page deletes
the converted cars.

Other discs are refused with the reason: the July 2004 prototypes and the final game have only the game's own cars,
the April and May 2004 demos have three of the game's cars, and the Xbox discs' cars are Xbox models that the PS2
game cannot use.

### Watching a race again (RACE REPLAY)

With SETTINGS > EXTRAS > REPLAYS > **RACE REPLAY** on, the results page of a race shows one more prompt, **Replay** (F6 on
the keyboard, Square on a PlayStation controller, X on an Xbox or Nintendo one; SETTINGS > CONTROLS can move it to
another key or button). Press it to watch the race you have
just driven again: the game's own replay, which runs the whole race once more from its start, your car driven exactly
as you drove it and the other cars as they raced you. Slow motion for takedowns and Aftertouch comes back as it
happened. Press the same button again to go back to the results page, or let the replay run: three seconds after the
race ends it goes back by itself. A replay watched to the end can be watched again as often as you like; after leaving a replay
early, it can't be watched again. Time spent watching a replay isn't counted as play time, as with the pause menu.

It works for every offline race with a results page: Single Event and World Tour races, Road Rage, Eliminator and
Time Attack (after END SESSION), on any of its results pages until you choose Continue or Retry there. Two-player split-screen races don't offer it.
Crash mode has its own replay and keeps it. Watching a replay changes nothing: your results, records, progress and
unlocks stay as the race left them, and your ghosts and best times ignore it. A race in which you used PARTY MODES'
buttons (MOON JUMP, CRASH, AI DRIVER) offers no replay, because those buttons are not part of the game's recording.
A race with START Standing replays its start too, BOOST START included.
The setting applies from the next start of the game. With it off, the results pages and the game are exactly as
before.

**Cameras in the replay.** While a replay plays you can pick your own camera and the car it watches:

| Action | Keyboard | Controller |
|---|---|---|
| Next / previous camera | `]` / `[` | D-pad up / down |
| Next / previous car | `.` / `,` | D-pad right / left |
| Free camera (and back) | `I` | Start |

On your car the cameras are **Game** (the game's own replay camera, as the replay starts), **Chase**, **Far chase**,
**Bumper**, **Orbit** (a slow turn round the car) and **TV** (trackside, watching the car go by). On a rival's car:
Chase, TV and Bumper. A small line at the top right shows the camera and the driver for a few seconds after each change.
The free camera is photo mode's (its controls move it: see Photo mode), with the replay running on; press the same key
or button again to leave it (photo mode's own ways out work too). When a car crashes, the game's crash camera still cuts in, as in the original; set
SETTINGS > DISPLAY > CAMERA > **REPLAY CAMERA CUTS** to Stay to keep your camera instead. The keys are in SETTINGS >
CONTROLS and can be changed; they do something only while a replay plays (the game takes no input then), so they
never get in the way of driving.

### Opt-in features (off by default)

| Setting | What it does |
|---|---|
| **RUMBLE** (SETTINGS > CONTROLS > FEEDBACK) | The game's own vibration on your gamepads, for both players, with **RUMBLE STRENGTH** and **TRIGGER RUMBLE** (the trigger motors of Xbox One and Series pads). On Windows, TRIGGER RUMBLE makes the game read controllers through Windows' raw input (with XInput alongside), the way that reaches an Xbox pad's trigger motors; turning it on or off opens the controllers again at once, each staying with its player. With it off, controllers are read as before. The game's VIBRATION option in Driver Details still applies. |
| **GHOST: Best lap** (SETTINGS > GAME > MODES) | In Time Attack, your best lap on the track races with you as a see-through car. It is only drawn: the other cars and the game never know it is there. |
| **MIRROR MODE** (SETTINGS > EXTRAS > GAMEPLAY) | Single Event and two-player races on mirrored tracks: the world is drawn reversed left to right and the steering follows, so left still steers left on the screen. The game's sound is swapped left and right with the picture (a car passing on the left of the screen is heard on the left), the game's own music included (your own songs are not); the swap is made while the race loads. The HUD is not mirrored; the writing on signs is. These races keep their results apart (no game records; ghosts and best times in an `options-mirror` folder); they count towards your profile's totals and unlocks. Applies from the next race. |
| **DEFORMATION** (SETTINGS > EXTRAS > GAMEPLAY) | How much the cars' bodies crumple when they hit something, in Single Event and two-player races (World Tour and online stay as the game): None, 50%, 100% (the game's), 150% or 200%. Any other amount changes the race after the first hard hit, so these races keep their results apart (an `options-deformation-…` folder). Applies from the next race. |
| **CRASHBREAKER IN EVERY MODE** (SETTINGS > EXTRAS > GAMEPLAY) | After a crash in a Single Event or two-player Race, Time Attack or Road Rage, the Crashbreaker button blows your wreck up as in Crash mode, wrecking the traffic around it (with Traffic only, rivals are not taken down by it). These races keep their results apart (an `options-crashbreaker` folder). Applies from the next race. **CRASHBREAKER AFTER** (shown under it) sets how many vehicles your crash must hit first: 0 ready at once, 1 (the default) as soon as your crash involves a vehicle (the one you crash into counts), up to 3. **Full** also wrecks the rivals and the other player caught in the blast, each counted as your Aftertouch Takedown. While your crash has the Crashbreaker ready, the race HUD shows Crash mode's CRASHBREAKER prompt. |
| **WRECK CONTACT** (SETTINGS > EXTRAS > GAMEPLAY) | What touching a wreck does to you in Single Event and two-player races. **Original** (the default): hit a crashed car, or crashed traffic, hard and you crash too, as the game always did. **Revenge**: as in Burnout Revenge, a wreck never crashes you; pushing it slows you down (not the traffic you checked yourself with TRAFFIC CHECK). Your own wreck still takes rivals down with Aftertouch, and the rivals still crash on wrecks. These races keep their results apart (an `options-wreck-contact` folder). Applies from the next race. |
| **CRASHING MASS** (SETTINGS > EXTRAS > GAMEPLAY) | How heavy a crashed vehicle is in Single Event and two-player races. **Original** (the default): as heavy as when it drove. **Revenge**: as in Burnout Revenge, a wreck is heavier (cars by half again, vans twice, lorries and buses three times), so it ploughs through the traffic it hits. These races keep their results apart (an `options-crashing-mass` folder). Applies from the next race. |
| **TRAFFIC EXPLOSIONS** (SETTINGS > EXTRAS > GAMEPLAY) | Wrecks that blow up when they hit something, in Single Event and two-player races, wrecking the traffic around them. **Checked cars**: a car you check (TRAFFIC CHECK) explodes when it hits another vehicle. **Hard hits**: any wreck explodes in a big enough hit. **Both**: the two. The harder the hit, the bigger the blast. **BLAST CATCHES RIVALS** (shown under it): **As Crashbreaker** (the default: only with CRASHBREAKER IN EVERY MODE on Full), **Always** or **Never**; a rival wrecked by a car you checked counts as your takedown, and your own car is never caught. Off by default. These races keep their results apart (an `options-traffic-explosions` folder). Applies from the next race. |
| **CRASHBREAKER TIERS** (SETTINGS > EXTRAS > GAMEPLAY) | The more vehicles your crash has hit when you press CRASHBREAKER, the bigger the blast: your car's own up to 2 vehicles, a bigger one from 3, the biggest from 6. In Crash mode and with CRASHBREAKER IN EVERY MODE. Off by default. These races keep their results apart (an `options-crashbreaker-tiers` folder). Applies from the next race. |
| **NEMESIS AGGRESSION** (SETTINGS > EXTRAS > GAMEPLAY) | With **NEMESIS** on (the CAR tab, RIVALS), your nemesis hunts you: it drives as the rivals in Road Rage do, at the highest aggression the game gives a rival, so it keeps up with you, comes back after every attack and tries to take you down. The other rivals drive as the game made them, and nothing about the cars' handling changes. Off by default. These races keep their results apart (an `options-nemesis-aggression` folder). Applies from the next race. |
| **CATCH-UP** (SETTINGS > EXTRAS > GAMEPLAY) | The rivals' catch-up in Single Event and two-player races. **Game's** (the default): a rival behind you gets a burst of speed to come back at you, and later in the race a rival near you holds back to just below your speed. **Off**: every rival drives its own race, so one you leave behind stays behind and one ahead of you does not wait for you. Road Rage's rivals are the game's. These races keep their records apart. |
| **RIVAL AGGRESSION** (SETTINGS > EXTRAS > GAMEPLAY) | How hard the rivals go after you in Single Event and two-player races. **Off**: they never attack you, they only race. **Low**: they attack less often and give up sooner. **Game's** (the default). **High**: they attack more often, from further away, and keep at it. Road Rage's rivals and a NEMESIS AGGRESSION nemesis are the game's. These races keep their records apart. |
| **RIVAL FIGHTS** (SETTINGS > EXTRAS > GAMEPLAY) | Whether the rivals fight each other in Single Event and two-player races. **Off**: never. **Game's** (the default): a rival attacking you turns on another rival it rubs against. **More**: rivals also pick fights with rivals near them. These races keep their records apart. |
| **TRAFFIC MANNERS** (SETTINGS > EXTRAS > GAMEPLAY) | How the traffic reacts to you in Single Event and two-player races. **Off**: it never moves aside for you. **Game's** (the default): a vehicle you are about to clip edges aside, further when you sound the horn. **Polite**: it moves aside earlier and further, as if you always sounded the horn. **Polite, no lane changes**: and no vehicle near you changes lane in front of you. Fewer near misses, so less boost. Not with KAMIKAZE TRAFFIC. These races keep their records apart. |
| **PARTY MODES** (SETTINGS > EXTRAS > PARTY MODES) | For fun, in Single Event and two-player races. **CRAZY AI PHYSICS**: the rivals' physics go haywire (Basic, Local Wildlife: they tumble without crashing, Mayhem: a rival that flips over blows up). **MOON JUMP**: hold the 4 key to lift your car into the air. **CRASH ON DEMAND**: the 5 key crashes your car. **AI DRIVER BUTTON**: the 6 key hands your car to the game's AI driver and back. **KAMIKAZE TRAFFIC**: traffic throws itself at the race cars (lots of wrecks). **TUK-TUKS**: in Single Event (Crash events too) you and every rival drive the tuk-tuk from the city traffic (its races go with the traffic vehicles' results, `options-trafficcars`). A controller button for each (or other keys) is set in SETTINGS > CONTROLS > BINDINGS (PLAYER: Shortcuts). Races with these keep their results apart (an `options-party` folder). Applies from the next race. |
| **INSTANT RESTART** (SETTINGS > CONTROLS > DRIVING) | F5, or Select + Start on a gamepad, restarts the event while you drive. It goes through the game's own pause menu (RESTART, YES), so the game gets menu presses you did not make. |
| **BOOST Toggle** (SETTINGS > CONTROLS > DRIVING) | See Accessibility above. |
| **DEVELOPER MODS** (SETTINGS > MODS > DEVELOPER) | A tuning console for the game's own values (a DEVELOPER tab and F9 in a race). Edits change gameplay. Meant for mod makers. Its CHANGED tab lists what you changed; R (Square) puts a value back, Ctrl+R (Select) puts back everything after asking. What each value does: [tuning options](modding/tuning-options.md). |

These do not change the game (all off by default but CRASH CAMERA, which is on as in the game):

- **SPEEDRUN TIMER** shows the event's time in game time, with your bests and lap splits (a lap timer in Race and
  Road Rage too).
- **DRIVER LABELS** (SETTINGS > GAME > INTERFACE) shows each rival driver's name, the distance to them, or both, over their cars
  in a race.
- **CRASH CAMERA** (SETTINGS > DISPLAY > CAMERA) is on, as the game; turned off, the view stays behind your car when you crash
  instead of cutting to the crash camera. The crash itself is the game's.
- **RECORD REPLAYS** keeps each session as a small replay file that plays back exactly (the launcher's Replays page),
  in the version of the port that recorded it: the Replays page marks a replay from another version **CANNOT PLAY**
  and says which version made it.
  Watching a replay never changes your own ghosts or best times.
  The newest 20 are kept.
- **RPM METER** (SETTINGS > DISPLAY > RACE HUD) draws a thin bar of the engine revs under the speedometer, red near the rev limit.
- **BOOST BAR SHAKE** (SETTINGS > DISPLAY > RACE HUD) makes the boost bar shake while you boost, as in the game's 2004 preview.
- **BOOST MESSAGES** (SETTINGS > DISPLAY > RACE HUD) set to **Hidden** leaves out the messages over the boost bar (DRIFT,
  NEAR MISS, ONCOMING ...), which can cover your car with a raised camera. You earn the same boost.
- **POP-UPS** (SETTINGS > DISPLAY > RACE HUD) set to **Hidden** leaves out the big messages in the middle of the screen
  (TAKEDOWN!, NUDGE!, SLAM! ...) with their score. An Eliminator's "6th PLACE ELIMINATED!" still shows. You earn the same
  boost and score.
- **DJ IN SINGLE EVENT** (SETTINGS > AUDIO > DJ) lets the Crash FM DJ talk in Single Event races too (the game has him in
  World Tour only), not in Crash events.
- **DJ TALKS** (SETTINGS > AUDIO > DJ): **Any time** is the game's way, where the DJ also breaks into a song now and then;
  **Between songs** keeps him to the start of a race and the gaps between songs; **Never** silences him (the same as the
  game's own DJ option in DRIVER DETAILS > SETTINGS > AUDIO, which this row follows).
- **TAKEDOWN STREAK PITCH** (SETTINGS > AUDIO > RACE SOUNDS): outside World Tour, each takedown after your 10th since your last
  crash sounds higher, as World Tour's takedown targets do. A crash starts the count again.
- **BOOST MUSIC** (SETTINGS > AUDIO > RACE SOUNDS; off by default): while you boost, the music gets fuller, its bass and
  instruments coming up, as in Burnout 2; the game's songs and your own alike. Never in the menus or while paused.
- **SOUND OUTPUT** (SETTINGS > AUDIO > OUTPUT): **Clean** (the default) turns the loudest moments (a crash over the
  engines and the music) down for an instant instead of clipping them. **Original** is the game's own output, which
  crackles when it clips. **Enhanced** is Clean with every sound resampled more finely than the original did, for
  clearer high notes. Sound only.
- **START AT** (SETTINGS > GAME > STARTING AND LOADING): skip the intro films and start on the title screen, or go straight to the
  main menu with profile 1, 2 or 3 loaded.

The speedometer's units (mph or km/h) are GAME > LANGUAGE AND UNITS > SPEED UNITS.

These are off by default (the game keeps its own limits); turning them on changes the game a little:

- **NO IDLE PAUSE** (SETTINGS > EXTRAS > GAMEPLAY): a race never pauses itself after 5 minutes without input.
- **NO EVENT TIME LIMIT** (SETTINGS > EXTRAS > GAMEPLAY): an event still running after 25 to 40 minutes is not ended for
  every car; an event kept going past that limit keeps no records.

## 8. Mods

Mods change what the game loads from your disc without touching the disc. With no mods on, you play the game exactly
as it is on your disc.

**Getting a mod from the port's list:** the launcher's **Get Mods** page lists mods the port's maintainer has checked.
Press **Install** on one: the launcher downloads it from GitHub, checks that the file is exactly the one that was
checked (its SHA-256; a file that differs is refused and nothing is written), and installs it into the mods folder,
off. A mod that contains code is asked about before it is installed. **Update** appears when a newer version is
listed. Then turn it on on the **Mods** page (step 3 below). Opening Get Mods asks GitHub for the current list and
sends nothing else; **Online list: Off** on that page stops it (the list that came with your version is shown).

**Installing a mod:**

1. In the launcher, open the **Mods** page.
2. Press **Add mod...** and choose the mod's **`.b3mod`** or **`.zip`** file. The launcher checks it and unpacks it
   into its own folder. A damaged or unsafe archive is refused, and nothing is written.
   - A mod that comes as a **folder**: press **Add folder...** and choose it (it is copied into the mods folder), or
     press **Open mods folder** and copy the folder in yourself, so that `mods/<the mod's folder>/mod.ini` exists,
     then press **Look again**.
   - A **pack of replacement files without a `mod.ini`** (a folder or zip holding the game's own folders, such as
     `PVEH`, `TRACKS` or `DATA`): the launcher asks whether to install it as a file-replacement mod named after the
     folder or zip, and writes its `mod.ini` for you. Such a mod has no code, so nothing in it runs. Anything else
     without a `mod.ini` is refused, with a note on what a `mod.ini` is.
3. Press **Turn on** on the mod's card. New mods are off.
4. If you use several mods, order them with **Move up / Move down**. When two mods change the same file, the one
   higher in the list wins, and the page shows these conflicts.
5. Start the game. The changes apply from the next start.

**Removing a mod:** press **Uninstall** on its card on the **Mods** page (any mod, however it was installed), or on
its card on **Get Mods**. The launcher asks first, then deletes the mod's folder from the mods folder and drops it from
the list. Only that folder is deleted, nothing outside the mods folder. To turn a mod off but keep it, use **Turn off**
instead. Quit the game before uninstalling: while it runs, the launcher refuses, and on Windows a mod whose files are
in use cannot be deleted (it is then left as it was).

**Mods that contain code.** Some mods carry a program library ("Contains code" on their card). When you turn one on,
the launcher asks: **"Allow this mod's code to run?"** Such code runs as a program on your PC with your user's rights,
like any program you install. **Allow code only from people you trust**, ideally with its source. You are asked again
when any of its code changes (a new version of the mod, or a library inside it). Lua script mods run inside the game
and can only do what the script interface offers, so they do not need this permission, except a script that says it is
unsafe (its card says "Unsafe script": it may write the game's memory and call its functions), which is asked about in
the same way.

A card that says **"Changes gameplay"** marks a mod whose times and replays are kept apart from normal play (unless
SETTINGS > EXTRAS > RECORDS WITH EXTRAS is Your records): while
such a mod is on, your ghosts and best times go to folders of that mod set (`ghosts/modded-<set>/`,
`speedrun/modded-<set>/`, named by the gameplay-changing mods only, so turning a texture or sound mod on or off
keeps them), and normal play never sees them; a replay made with it plays only with the same mods. Safe mode
(section 9) always starts without mods.

**Races with gameplay mods keep their own records.** A card that says **"Races with this mod keep their own records"**
(and why) marks a mod that changes how the game plays: a tuning preset, code or a script that changes the game, or a
game file the game's rules read that is not the one on the disc you play -- `DATA/VDB.XML` (the tuning values: the
cars' handling, the AI, boost), a track's `GAMEDATA.BGD` (its AI lanes), the race and car lists, or a track whose
collision differs from the disc's. What is only seen or heard counts as usual: car mods (whatever their shape), texture
packs, skies, a track's new looks that keep its collision, sounds, music, movies and texts, and any file your disc
does not have (a readme in the mod's folder). A race played with a
gameplay mod on, or with the tuning console's values changed (from the first change, its car page's FREEZE DAMAGE,
INFINITE BOOST and boost rate included; after RESET ALL the next event counts again), keeps its records on a board of
its own, as the GAMEPLAY options do (DRIVER DETAILS > RECORDS, RECORDS BOARD), unlocks no achievements, and counts
towards your totals and unlocks as those options' races do; RECORDS WITH EXTRAS does not change that. (Takedowns made
only in such races do not fill FULL GARAGE BRAWLER or TOUR GUIDE: those need a normal race's takedown in each series or
track.) The game starts such a race with the line "GAMEPLAY MODS ON: RACES KEEP THEIR OWN RECORDS", once per start.
Races already in your records stay as they are.

### PCSX2 texture mods (HD packs, car paints)

Texture mods and HD packs made for PCSX2 work as they are: the port reads PCSX2's replacement files (`.dds` and
`.png`, named after the texture as PCSX2 names it) and puts them where PCSX2 would.

1. Choose the folder on the launcher's **HD Textures** page, or in the game at SETTINGS > GRAPHICS > TEXTURES >
   HD TEXTURE PACK. Any of these works: PCSX2's own `textures` folder, the game's `SLUS-21050` folder in it (on a
   European disc `SLES-52584` or `SLES-52585`, which are read first), its `replacements` folder, or a mod's folder.
   Only replacements are read: the `dumps` folder PCSX2 writes beside them holds the game's own textures, and is left
   out. From PCSX2's `textures` folder, only this game's folders are read.
2. Start the game. HD TEXTURES (the same tab) must be on; F4 switches the textures off and on at once, to compare.

**Several mods at once:** copy their files into one `replacements` folder, as for PCSX2. When two have a file of the
same name, the first in name order is used. A mod installed on the launcher's **Mods** page with a `[textures]`
folder (see the [modding guide](modding/README.md)) comes before your HD pack.

**Car paint mods:** in PCSX2 each colour of a car is a texture of its own (the file name includes the colour's
palette), and the port uses the same file for the same colour: pick that colour on SELECT CAR. The port's own
**CAR PAINT** (Custom) and the paint panel's colours are drawn over any car texture, a mod's too: leave CAR PAINT on
Game to see a mod's paint as it was made.

**Not read yet:** PCSX2's "region" files (a name with a part such as `-r1a2b3c4-`); the log counts them when a folder
has some. Mip-level files (`-mip1`, `-mip2` ...) are not needed: the port makes the smaller levels from each file.

**For modders:** start the game with the environment variable `B3_HD_KEYLOG=1` set, and its log (section 9) lists
every texture as it is looked up: the texture's name in the game, the file name a replacement needs, and the file it
found or "not in the pack". On Windows: `set B3_HD_KEYLOG=1` in a command prompt, then start `Burnout3Launcher.exe`
from the same prompt and the game from it; on Linux and Mac: `B3_HD_KEYLOG=1 ./b3launcher` from a terminal.

Want to make mods? Start with the [modding guide](modding/README.md).

## 9. Troubleshooting and bug reports

### Safe mode

If the game crashes or does not start, the launcher's Play page says so the next time you open it.

- **START IN SAFE MODE** starts the game once with low settings: a window, the LOW preset, no anti-aliasing, no HD
  textures, vsync, and no mods. It also turns off the guest memory guards (see "guest memory overrun" under Common
  problems). Your own settings file stays as it is.
- After **two starts in a row that did not end cleanly**, the game picks safe mode by itself. The window title says
  SAFE MODE. This automatic safe mode keeps the guest memory guards on, unless the run before it ended with a "guest
  memory overrun". Once a run ends cleanly, the next start uses your own settings and mods again. On the Play page,
  **Clear the crash count** stops safe mode from being chosen for you.

### Logs

Every game run leaves a log and a recording of your controls in the `logs` folder of your user data folder (section
6): `run-<date-time>.log` and `run-<date-time>.pads.txt`. The last 10 runs are kept. With the recording, a developer
can replay exactly what happened.

On Linux you can also start `./b3launcher` or `./native_play` from a terminal to see their messages directly. On a
Mac, the same from Terminal: `"/Applications/Burnout 3 Native.app/Contents/MacOS/b3launcher"`.

### Sending a bug report

1. Note what happened and roughly when (which mode, track or menu).
2. Make a report:
   - **in the game, press F10**: a banner says "BUG REPORT SAVED" and where it went;
   - **or in the launcher**: Play page, **Bug report...**, then **Make report** (or **With my save**). Its folder
     opens afterwards.
3. You get one file, `bug-report-<date-time>.zip`, on your Desktop (or in Documents; on Linux, in your user data
   folder if you have neither). Attach it to a [bug report](../../../issues/new/choose) with your note.

If the game crashed, just make the report afterwards: the crashed run's log is in it.

The zip holds the logs and controls recordings of your last 5 runs, your settings files, the port's version, and a
short description of your system (the OS, CPU, memory, graphics card and driver, and display). It holds **no game
data** and **no save file**, unless you choose **With my save** when you make it on the launcher's Play page (which helps
when the problem depends on your progress). Your user name is taken out of the folder paths in it (they read `C:\Users\<user>\...` or `~/...`). For online
play, your player name is in it (the launcher's settings and the logs), but not your key or the last join code you
typed in the launcher; the logs show a short tag in place of any game's code, short or long. Nothing is ever sent
anywhere by itself: you send the report yourself.

### Common problems

| Problem | What to do |
|---|---|
| **The game window closes at once, or there is no picture.** | Most often, the graphics driver has no Vulkan. **Windows:** install the newest driver from your graphics card maker's own website. **Linux:** check with `vulkaninfo --summary` (from the `vulkan-tools` package). To install the loader and the open drivers, use `sudo apt install libvulkan1 mesa-vulkan-drivers` (Ubuntu, Debian, Mint), `sudo dnf install vulkan-loader mesa-vulkan-drivers` (Fedora), or `sudo pacman -S vulkan-icd-loader vulkan-radeon` (Arch; `vulkan-intel` for Intel, `nvidia-utils` for NVIDIA). NVIDIA cards need NVIDIA's own driver: the open "nouveau" driver is too slow or has no Vulkan. Then make a bug report from the launcher. |
| **"SLUS_210.50 is not the US Burnout 3: Takedown program"** | Your disc is another region or version (or the copy is damaged). The port runs the US disc, SLUS-21050, and the European SLES-52584 and SLES-52585. A copy of its program patched for a community online server is accepted too: the port runs the same game with it (online play is not in the port). |
| **A box at the start says the game's text in a language can't be used** | That language's text file is damaged (an import that was cut short, or a damaged disc image). The game shows another language instead (English from the US disc; a European or Japanese disc's own default). Import the language again (SETTINGS > GAME > LANGUAGE AND UNITS > IMPORT LANGUAGES); if it comes from the disc you play from, make the disc image again. The run log names the file and what is wrong in it. Fan translations of the European discs work. |
| **"The disc image is incomplete (it ends inside ...)"** | The image is cut short (a copy or dump that was interrupted). The port refuses it with a message instead of crashing: make the image again (section 2). |
| **"Not the game's folder: no ..." or "Not a disc image"** | The launcher did not find the game's files where you pointed it. Choose the folder that directly holds `SLUS_210.50`, `DATA`, `TRACKS` and the rest, or the `.iso` file itself. If the game is one folder further down, the launcher says where. |
| **"The disc image is incomplete"** | The image was cut short. Make it again (section 2). |
| **Windows: "The renderer ... b3render.dll was found, but Windows could not start it (error 1114)"** | Another program's DLL failed to start inside the game: most often an overlay, recorder, performance monitor or security tool that puts itself into games, or a `.dll` file added to the game folder. Close such programs (or exclude `native_play.exe` from them), keep only the files from the download in the game folder, and try again. The run log (Logs, above) lists the DLLs involved: attach the bug report. |
| **START GAME is greyed out** | Either the game data is not set (Game Data page), or the game program is not beside the launcher. Keep all the files from the download in one folder. |
| **Linux: `version 'GLIBC_2.35' not found`** | Your distribution is older than the build supports (section 1). |
| **Linux: "Permission denied"** | The archive was unpacked without the programs' execute permission: run `chmod +x b3launcher native_play add-to-menu.sh` in the folder. |
| **Linux: the controller also clicks or types on the desktop (windows open while you play)** | On Linux a game cannot take a controller for itself: other programs see the same presses. Most often it is Steam: with Steam running, its **desktop layout** turns the controller into a mouse and keyboard for everything that Steam does not know as a game. Start the port from Steam (add `b3launcher` as a non-Steam game, or use **Add to Steam** on the launcher's Settings page), or turn the desktop layout off in Steam's Controller settings, or close Steam while you play. Other controller-to-keyboard tools (AntiMicroX and the like) do the same. |
| **Linux: no file picker opens** | Install `xdg-desktop-portal` (with your desktop's portal) or `zenity`. You can also use **Type a path...** in the launcher. |
| **The game closes and the log or crash report says "guest memory overrun"** | The game tried to read or write past the end of the console's memory, and the port stopped it there before it could do any harm. Please send a bug report from the launcher (Make a bug report on the Play page): it has what we need to fix it. Until a fix is out, **START IN SAFE MODE** runs without this check (so does the safe mode the game picks by itself after such a crash), or set the environment variable `B3_GUEST_GUARDS=0` to turn it off with your own settings. The game may then still crash or misbehave at that point. |
| **The race falls behind or the sound stutters** | Lower the QUALITY PRESET, set a FRAME RATE LIMIT, or try safe mode. If that helps, please send a bug report: it tells us what your PC needed. |
| **Cars look see-through, or the picture looks wrong in places** | Most often an old graphics driver: update it from your graphics card maker's site (the launcher's Play page says when yours is old and opens the right page). Turning ANTI-ALIASING off may help until then. |
| **Races run in slow motion although the frame rate is high** | The game itself needs more of the processor than it gets (an older processor, 4 threads or fewer). Set FRAME RATE LIMIT to 60 (Auto does on such a processor), turn ANTI-ALIASING off, use Windows' High performance power plan and close other programs. To show us where the time goes, start the game once with the environment variable `B3_SAMPLE` set to a file (e.g. `%USERPROFILE%\b3sample.txt`), race a lap, quit, and attach that file to a bug report. |

## 10. Known issues

These are the problems we know about in the current build. Please report them anyway when you run into them, with a
bug report.

- **Online: strict routers.** Some networks share one internet address in a way that can't be reached from outside
  (phone hotspots, some workplaces and some internet providers). If both your network and the host's are like that, or
  one is and the other only lets in replies, JOIN WITH CODE can't reach the game (some router pairings can't connect).
  Ask the other player to host, or forward UDP 47100-47101 on one side. Once players are in a game, the host passes on
  the traffic of any two who can't reach each other directly.
- **Online: finding games.** ALL and QUICK MATCH find games across the internet through the port's games list and the
  public DHT, which can take a few seconds; a game made a moment ago may not be listed yet. NEARBY finds games on your own network at once.
- **Online and IPv6.** Two players who both have IPv6 connect over it (the game prefers it: there's no router mapping in
  the way). A join code carries an IPv4 address, so JOIN WITH CODE needs IPv4.
- **Online: not in it yet:** voice chat and online leaderboards. YOUR ONLINE RACES shows your own races.
- **Distant traffic** can still appear on the road ahead where the game starts it, close by; it fades in over a short
  moment. TRAFFIC DISTANCE Far (the default) draws the traffic out to about 500 m.
- **Some thin menu text** (for example the takedown checklist under Driver Details > Trophies) can be hard to read at
  some window sizes.
- **The game's own profile list holds three profiles per save file.** Use more save files (section 6) for more
  profiles.
- **The Crashbreaker explosion** is drawn in part: its brief full-screen orange flash is (SCREEN FLASHES Reduced limits it),
  So are the smoke, dust, glass and fire particles (at a lighter share than the SPARKS and CRASH DEBRIS levels: High draws half of them). The flying debris pieces of a crash (the game's debris array) are
  not drawn yet.
- **Replays:** a session that ended in a crash of the game (or was killed) is kept up to its last 10 seconds: the
  replay is saved every 10 seconds of play while it records. The Replays list shows the date and length, but not the track. A replay plays only in the version of the port that
  recorded it (one from an earlier release doesn't play in a newer one): play it in that version. A replay made with your own music plays back only with the same music settings and
  folder. A replay recorded from the US (or Korean) disc does not play the same from a European disc, nor the other
  way: the European release tuned the cars' crash damage, so its crashes fall differently. A replay recorded from the
  Japanese disc plays from the Japanese disc (its text and voices are its own).
- **Mac:** the Mac app has been played less than the Windows build, and photo mode's depth of field has never run on
  a Mac (if it fails, it simply turns itself off). The app is not notarized, so its first start needs **Open Anyway**
  (section 3). If the frame rate in the game is low, try SETTINGS > DISPLAY > FRAMES IN
  FLIGHT 2 (it applies at the next start).
- **Linux:** the package has passed its automatic tests but has not yet been played on a range of real distributions
  and the Steam Deck. Reports from Linux players are very welcome.
