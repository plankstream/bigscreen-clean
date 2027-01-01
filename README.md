# BigScreen-Clean

A first-run guide that gets a computer ready for [Plasma Bigscreen](https://plasma-bigscreen.org), used with just a TV remote. It opens once, the first time Plasma Bigscreen starts, and stays in the app launcher for later.

It isn't made by KDE.

## What it does

Seven short steps. Nothing changes until the last one, which lists every change first. On every page, a switch that's on means that thing stays on.

1. **Screen and sleep.** Plasma Bigscreen decides when the screen turns off, not the computer's own timers: dim, then off after 15 minutes to 2 hours, or never. No screen lock (a password is hard to type on a TV) and no sleeping while plugged in. On a laptop, closing the lid can keep it running while a TV is plugged in (the default), always keep it running (for a TV that counts as unplugged while off), or put it to sleep, and the laptop's own screen can turn off while the TV is connected (a small background part, `bigscreen-clean --displays`, does this with `kscreen-doctor`, and turns it back on in the desktop session). On a laptop whose battery supports it, charging stops at 80%, as a battery kept full while always plugged in wears out fastest; a udev rule sets the limit again at each start-up, as some laptops (LG's among them) forget it. With a TV plugged into HDMI, sound plays through the TV, and the HDMI output is kept ready (a WirePlumber setting in `~/.config/wireplumber/wireplumber.conf.d/`), as a TV takes about a second to pick up sound after the output wakes, cutting off short sounds and the start of videos. Only one app plays at a time (on by default): when one starts playing, a small background part, `bigscreen-clean --media`, pauses the others through the desktop's media controls (MPRIS), so a video doesn't play over music left running in another app. Apps without media controls, and players on a phone through KDE Connect, are left alone.
2. **From the couch.** Optionally start straight into Plasma Bigscreen with no sign-in screen, turn Bluetooth on at start-up so remotes reconnect, turn on an on-screen keyboard for typing with the remote (KDE's Plasma Keyboard, installed if need be; the home overlay's On-screen Keyboard button opens it), and a shortcut to Bigscreen's remote and controller settings. Saved passwords can open without asking: KDE's wallet, which keeps Wi-Fi and app passwords, otherwise asks for its password on the TV when nobody signed in with one. See [Saved passwords](#saved-passwords).
3. **Services and speed.** Turn off services a TV doesn't need, such as printing, mobile modems and waiting for the network at start-up, plus file indexing. Full performance while plugged in.
4. **Apps on the TV.** Hide apps that need a mouse and keyboard from the Bigscreen launcher. They stay installed and still show in the desktop session. Uninstalling them is a separate choice, off by default, and shows the package manager's list before anything is removed.
5. **Apps for the TV.** When the computer's FFmpeg can't play H.264, HEVC or Dolby Digital Plus (openSUSE's own leaves them out), a switch, on by default, adds them with the profile's command (`opi -n codecs` on openSUSE, from Packman; on Kalpa, the same codecs in a new snapshot); Undo leaves them. Install apps made for the remote: Plank Stream, Aura Browser, VacuumTube (YouTube's TV screen, from Flathub) and PlankSecurity (the doorbell camera, for Home Assistant). The first three are switched on; apps already installed show as installed. Streaming services (Netflix, Prime Video, Disney+, Hulu, HBO Max, Peacock, Apple TV, Angel Studios, UP Faith & Family and Great American Pure Flix come with it, and you can [add your own](#your-own-streaming-services)) can each get a tile, a picture with the service's name, that opens the service's website full screen in Google Chrome from Flathub, which is installed when needed. A switch, on by default, lets the remote's arrows move a highlight between the website's buttons and tiles (Chrome's spatial navigation), and OK click the one highlighted; changing it rewrites the tiles there, and takes effect once Chrome starts again. Another switch, off by default, opens the tiles in Aura Browser instead, which is made for the remote (the arrows move a pointer, and OK clicks): the copy protection the services need (Widevine) is borrowed from Google Chrome, which stays installed for it and is looked up at each start, as its folder changes with Chrome's updates (`bigscreen-clean-aura-stream`). An Aura already open without it is closed and started again with it, and without Chrome or Aura the tiles open in Chrome. Netflix plays this way on openSUSE Kalpa; a service that refuses Aura can be switched back. A mouse, air mouse or KDE Connect still helps where a website doesn't go along. The services limit the picture in a browser on Linux, often to 720p and sometimes lower, as they keep higher quality for devices with hardware copy protection (Widevine L1), which no Linux browser has; nothing on the computer can change that. YouTube (VacuumTube) and your own media in Plank Stream aren't limited. A switch, on by default, puts the apps and services switched on there on the home screen's Favorites row; they show there the next time you log in. Undo removes the apps, tiles and favorites it added.
6. **Look.** Pick a theme: colours, wallpaper, navigation sounds and icons that go together. Bigscreen Standard (Plasma Bigscreen's own look), Midnight, Theater and Daylight come with it, and with a wallpaper that moves gently, Daylight Breeze, Starry Night, Northern Lights and Theater Spotlight, and you can [add your own](#your-own-themes). Colours change at once; the wallpaper changes at once while Plasma Bigscreen is running, otherwise the next time it starts; the sounds from the next sign-in. Sounds of your own in `~/.local/share/sounds/plasma-bigscreen/` are kept aside, and Undo puts them and the look from before back.
7. **Check and apply.** System changes ask for the administrator password once.

**Undo all changes** on the first page puts everything back as it was.

## From another computer: the Cockpit page and the command line

The same choices can be made in a browser, from a phone or another computer, with [Cockpit](https://cockpit-project.org): install `cockpit-bigscreen-clean` and open **Tools → BigScreen-Clean** at `https://<tv computer>:9090`, signed in as the user the TV uses. The page shows the sound output, the battery's charge limit and what was applied last; system-wide changes use Cockpit's administrative access instead of the TV's password prompt.

Underneath, both use BigScreen-Clean's command line, which runs the setup's own plan without a window and answers in JSON:

| Command | |
|---|---|
| `bigscreen-clean --status [--choices FILE]` | The choices, what the computer has now, and what applying would do (with the choices in FILE, `-` for standard input) |
| `bigscreen-clean --apply FILE` | Applies the choices in FILE, asking for the password for system changes |
| `bigscreen-clean --apply FILE --defer-system` | Makes only the user's changes, and prints the system actions for the caller to run with `bigscreen-clean-helper` as root (with `--user=NAME`), then report with `--system-done FILE` |
| `bigscreen-clean --undo [--defer-system]`, `--undo-done` | Undo all changes, the same way |

## Installing on openSUSE

Packages are built on the [openSUSE Build Service](https://build.opensuse.org/project/show/home:nhaas1234:PlankStream), next to Plank Stream. On Tumbleweed:

```
sudo zypper ar -f https://download.opensuse.org/repositories/home:nhaas1234:PlankStream/openSUSE_Tumbleweed/ plank-stream
sudo zypper in plasma6-bigscreen bigscreen-clean
```

On Slowroll, use `openSUSE_Slowroll` in the address instead. `plasma6-bigscreen` is the Plasma Bigscreen session itself; it is listed because BigScreen-Clean doesn't install it. zypper asks once to trust the repository's signing key. Sign in to Plasma Bigscreen afterwards and it opens by itself.

### On Kalpa

Kalpa's system is read-only, so packages go in with `transactional-update` and take effect after a restart. Plasma Bigscreen isn't there at first, so it goes in too:

```
sudo zypper ar -f https://download.opensuse.org/repositories/home:nhaas1234:PlankStream/openSUSE_Tumbleweed/ plank-stream
sudo transactional-update --continue pkg install plasma6-bigscreen bigscreen-clean
sudo reboot
```

Or do all of that, plus Plank Stream, PlankSecurity, PlankNotify and PlankSaver, in one line:

```
curl -fsSL https://raw.githubusercontent.com/plankstream/bigscreen-clean/main/install-kalpa.sh | sudo sh
```

To get Cockpit too, with the BigScreen-Clean, PlankNotify, PlankSaver and PlankSecurity pages, end the line with `sudo sh -s -- --cockpit` instead. Cockpit then answers at `https://<the computer's address>:9090`.

`--continue` builds on the newest snapshot, so an update Kalpa has installed but not yet started isn't lost. Choose **Plasma Bigscreen** on the login screen afterwards and it opens by itself. On Kalpa it installs and removes apps with `transactional-update` too, so what it changes takes effect at the restart it asks for at the end.

## How it keeps the TV and the desktop apart

The Bigscreen session reads settings from `~/.config/plasma-bigscreen` before the usual ones, and the desktop session doesn't. Screen, sleep and lock settings are written there, locked with `[$i]` so the desktop's own values don't win in the TV session. Hidden apps use the Bigscreen launcher's own list (`applications-blacklistrc`), the same one its "hide" option uses.

System changes are made by a small helper started through polkit (`pkexec`). It only does the actions in the distribution profile and checks every argument against it: services it lists, a logind drop-in that leaves idle to Plasma, an SDDM drop-in (or one for Plasma Login Manager, which Kalpa uses) for signing in at start-up, a udev rule for the battery's charge limit, and removing packages that own a menu entry and aren't protected (Plasma, KDE Frameworks, Qt, the package manager and a few more are never removed). Removed packages are locked so updates don't bring them back; Undo unlocks and reinstalls them.

What each change replaced is kept in `~/.local/state/bigscreen-clean/changes.json`.

## Distributions

openSUSE Tumbleweed, Slowroll and Kalpa. Everything distribution-specific (services, package commands, protected packages, apps known to work on a TV) is in one file per distribution: [`data/profiles/opensuse.json`](data/profiles/opensuse.json), and [`data/profiles/opensuse-transactional.json`](data/profiles/opensuse-transactional.json) for Kalpa's read-only system, which uses `transactional-update`. A profile for another distribution can be added beside them.

## Building

Needs Qt 6, KDE Frameworks 6 (Config, CoreAddons, I18n, Kirigami, Service) and [bigscreen-ui](https://invent.kde.org/libraries/bigscreen-ui).

```
cmake -B build -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build
sudo cmake --install build
```

## Languages

BigScreen-Clean comes in English, Spanish, German, French and Brazilian Portuguese. The Spanish, German, French and Brazilian Portuguese translations were written as starters, to be checked by native speakers; corrections are welcome.

On the first page, **Language** chooses the language, or follows the system's. It changes after a restart, which the setting offers.

### Adding or correcting a language

No building needed:

1. Copy the template, [`po/bigscreen-clean.pot`](po/bigscreen-clean.pot), and name it for the language: `nl.po`, `it.po`, `pt_PT.po` and so on. A translation tool such as Lokalize or Poedit can start one from the template too.
2. Translate what you like. Lines left empty show in English.
3. Put the file in `~/.local/share/bigscreen-clean/translations/` (for everyone on the computer: `/usr/share/bigscreen-clean/translations/`).
4. Restart BigScreen-Clean. The language is in the list; choose it.

BigScreen-Clean compiles the file itself at start-up, so gettext's tools aren't needed. A file there also replaces an installed translation of the same language, so it works for fixing one. Compiled `.mo` files work as well.

To share a translation, send the `.po` file or open a pull request adding it as `po/LANG/bigscreen-clean.po`. When the text changes, `po/update.sh` refreshes the template and every translation from the source.

The Cockpit page stays in English for now, as Cockpit pages use Cockpit's own translations. Services' names and descriptions come from the distribution profile and are in the template too.

## Saved passwords

When the computer starts with no sign-in screen, nothing unlocks KDE's wallet, so its password box comes up on the TV the first time a Wi-Fi network or an app needs a saved password, often hidden behind a full-screen app. KDE's wallet opens a wallet with no password without asking, so the switch **Open saved passwords without asking** puts a new wallet with no password in place of yours. Anyone using the computer can then read the passwords in it, so only use it on a computer kept for the TV.

No KDE program sets a wallet's password without asking for it on the screen, so BigScreen-Clean makes the new wallet the way the sign-in screen opens one: it starts the wallet service (`ksecretd`) once, hands it the key for an empty password, and the service makes the wallet.

- The old wallet's files (`kdewallet.kwl` and `kdewallet.salt`) move to a folder beside them, `~/.local/share/kwalletd/bigscreen-clean-DATE`. Nothing is deleted.
- When the old wallet is open, the passwords in it are copied to the new one. When it's locked, they stay in the old one: the **Open the wallet** button asks for its password once, so they can move over. The switch is on by default only when nothing would be left behind.
- **Undo** puts the old wallet back, and keeps the one with no password in that folder's `no-password` folder.

## Your own streaming services

Each streaming service is a small file, so adding one needs no programming and no new version of BigScreen-Clean:

1. Make a text file named for the service, in small letters, digits and `-`, ending in `.yaml`: `tubi.yaml`, `pluto-tv.yaml`.
2. Write the service's name and web address in it:

   ```yaml
   name: Tubi
   url: https://tubitv.com/
   ```

3. Put it in `~/.local/share/bigscreen-clean/streaming/` (for everyone on the computer: `/usr/share/bigscreen-clean/streaming/`).
4. Open BigScreen-Clean again. The service is on the TV apps page (and on the Cockpit page); switch it on and apply.

Without a picture, BigScreen-Clean draws the tile: the name in white on dark grey. These change it:

| Line | What it does |
| --- | --- |
| `name:` | The name on the tile and in the list. Needed; up to 60 characters. |
| `url:` | The website the tile opens, full screen. Needed; must start with `https://`. |
| `icon:` | A picture for the tile: an `.svg` or `.png` file in the same folder (`icon: tubi.svg`), or the name of an installed icon. A square picture looks best. |
| `background:` | The drawn tile's background colour, as `"#RRGGBB"` (in quotes, because of the `#`). |
| `color:` | The drawn tile's text colour, the same way. |
| `hidden:` | `true` hides a service installed for everyone, from a file of the same name in your own folder. |

Lines starting with `#` are notes and are skipped. A file of yours with the same name as an installed one replaces it, so you can change one's address or picture. A file that's wrong (no name, or an address without `https://`) is skipped. If you take a file away after its tile was made, the service stays in the list, marked, so you can switch it off and remove the tile.

The services that come with BigScreen-Clean are in [`data/streaming/`](data/streaming/), as examples. To share one, open a pull request adding its file there, with a picture you made yourself rather than the service's logo.

## Your own themes

A theme is a folder with a small file in it, so making one needs no programming:

1. Make a folder named for the theme, in small letters, digits and `-`: `forest`, `retro-arcade`.
2. Put a text file named `theme.yaml` in it:

   ```yaml
   name: "Forest"
   description: "Deep greens with a misty pine wallpaper."
   colors: Forest.colors
   wallpaper: pines.jpg
   ```

3. Put the files it names beside it, and the folder in `~/.local/share/bigscreen-clean/themes/` (for everyone on the computer: `/usr/share/bigscreen-clean/themes/`).
4. Open BigScreen-Clean again. The theme is on the Look page (and on the Cockpit page); pick it and apply.

Each part is optional: a part the theme leaves out stays as it is.

| Line | What it does |
| --- | --- |
| `name:` | The theme's name in the list. Needed; up to 40 characters. |
| `description:` | A sentence under the name. |
| `colors:` | A KDE colour scheme: a `.colors` file in the folder, or the name of an installed one (`BreezeDark`, `BreezeLight`). To make one, set up the colours in the desktop's System Settings, Colours, save it, and copy its file from `~/.local/share/color-schemes/`. |
| `wallpaper:` | A picture in the folder (`.jpg`, `.png`, `.webp` or `.svg`), or `standard` for Plasma Bigscreen's slideshow. 3840×2160 or 1920×1080 looks best. |
| `layers:` | A wallpaper that moves gently, in place of `wallpaper:`. See [Moving wallpapers](#moving-wallpapers). |
| `sounds:` | Navigation sounds: put `moving.wav` (the highlight moving) and `clicked.wav` (OK) in the folder; no line is needed. `standard` brings back Plasma Bigscreen's own. Keep them short, a tenth of a second or so. |
| `icons:` | The name of an installed icon theme (`breeze`, `breeze-dark`). |
| `preview:` | A picture for the list, if not the wallpaper. |
| `order:` | A number for its place in the list; smaller comes first. The ones that come with it use 0 to 30. |
| `hidden:` | `true` hides a theme installed for everyone, from a folder of the same name in your own. |

Lines starting with `#` are notes and are skipped. A folder of yours with the same name as an installed theme replaces it. A theme that's wrong (no name, or a folder name with capitals or spaces) is skipped.

### Moving wallpapers

A moving wallpaper is a picture in layers, back to front, each moving in its own way. Make each layer a picture of the whole screen, transparent where the layers behind should show (an `.svg`, or a `.png` with transparency), and list them, with how each moves, separated by commas:

```yaml
layers: sky.svg, sun.svg glow, clouds.svg across, hills-far.svg drift, hills-near.svg drift
```

| Movement | What it does |
| --- | --- |
| `still` | Doesn't move (the same as leaving it out). Good for the sky at the back. |
| `drift` | Sways slowly. Layers further forward sway further, which gives the picture depth. Keep anything important away from the edges, as a little of them is cut off. |
| `across` | Slides slowly sideways and comes round again, for clouds or mist. Its left and right edges should match. |
| `twinkle` | Fades a little and back, for stars. Two star layers twinkle out of step. |
| `glow` | Brightens and grows a touch and back, for the sun or a spotlight. |

BigScreen-Clean's own wallpaper, Moving Picture, draws them; it comes with BigScreen-Clean. Each layer is drawn once and only moved, a few times a second, and it holds still while an app is in front of the home screen. On a computer without a graphics chip (or a virtual machine), drawing it still keeps the processor busy while the home screen shows, so pick a still theme there. Nothing moves when Plasma's animations are turned off (Animation speed set to Instant in System Settings). If movement bothers you, pick one of the still themes. Give such a theme a `preview:` picture of all the layers together, for the list.

The themes that come with BigScreen-Clean are in [`data/themes/`](data/themes/), as examples. To share one, open a pull request adding its folder there, with pictures and sounds you made yourself.

## Licence

GPL-2.0-or-later. Data files are CC0-1.0.
