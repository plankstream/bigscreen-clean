// SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
// SPDX-License-Identifier: GPL-2.0-or-later

pragma Singleton

import QtQuick

import io.github.plankstream.bigscreenclean

// Every choice on the pages, what the computer has now, and making the changes (and undoing them).
//
// Settings for the TV only go in ~/.config/plasma-bigscreen, which only the Bigscreen session reads, with
// each key locked ([$i]) so the desktop session's own settings don't win there. System changes go through
// the helper in one password prompt. What each change replaced is kept in a record, so Undo can put it back.
QtObject {
    id: root

    // Screen and sleep
    // Minutes of no input before the screen turns off; 0 for never
    property int screenOffMinutes: 60
    property bool noScreenLock: true
    property bool noSleepOnPower: true
    property bool onlyPlasmaOnIdle: true
    // Laptops with a TV plugged in: closing the lid doesn't put it to sleep, and the laptop's own screen goes off
    readonly property bool hasLid: System.hasLid
    // Closing the lid: 0 keeps running while a TV is plugged in, 1 always keeps running, 2 puts it to sleep
    property int lidMode: 0
    property bool laptopScreenWithTv: false

    // Only one app plays at a time: one starting to play pauses the others
    property bool onePlayerAtATime: true

    // Common formats the media players can't play (by name), and whether to add them, with the profile's command
    property var codecsMissing: []
    property bool codecsOn: true
    readonly property bool codecsPossible: (System.profile.codecs?.command ?? []).length > 0
    readonly property bool codecsToInstall: codecsOn && codecsPossible && codecsMissing.length > 0

    // Sound through the TV: its HDMI output chosen, and kept awake so the start of a sound isn't lost while
    // the TV picks it up. Found by load(): { card, profile, port, current, defaultSink, sinkOn } or null with no TV
    property var tvSound: null
    property bool tvSoundOn: true
    // Already so: the HDMI output in use and kept awake
    readonly property bool tvSoundDone: tvSound !== null && tvSound.profile === tvSound.current && tvSound.sinkOn
                                        && System.readText(tvSoundConf) !== null
    readonly property string tvSoundConf: "config/wireplumber/wireplumber.conf.d/51-bigscreen-clean-hdmi.conf"

    // Batteries that can stop charging at a limit do so at 80%, as a TV computer stays plugged in
    property var battery: ({ supported: false, limit: 0, kept: false })
    property bool batteryLimitOn: true
    readonly property bool batteryLimitDone: battery.supported && battery.kept && battery.limit === 80
    readonly property bool batteryLimitToSet: batteryLimitOn && battery.supported && !batteryLimitDone && System.helperAvailable

    // Couch
    property bool autologin: false
    property bool bluetoothAtStart: true

    // KDE's on-screen keyboard, for typing with the remote: the profile's package, turned on in KWin
    readonly property var keyboard: System.profile.keyboard ?? null
    property bool keyboardInstalled: false
    property bool keyboardEnabled: false
    property bool keyboardOn: true
    readonly property bool keyboardDone: keyboardInstalled && keyboardEnabled
    readonly property bool keyboardToSet: keyboardOn && keyboard !== null && !keyboardDone && (keyboardInstalled || System.helperAvailable)

    // KDE's wallet with no password, so it never asks on the TV: { enabled, exists, unlocked }
    property var wallet: ({ enabled: false, exists: false, unlocked: false })
    property bool walletOpenOn: false
    readonly property bool walletDone: (record?.wallet ?? null) !== null
    readonly property bool walletToMake: walletOpenOn && wallet.enabled && !walletDone
    // Why the last change to the wallet didn't work, or empty
    property string walletError: ""

    // Services and performance: service id → turn it off
    property var serviceChoices: ({})
    property bool fileIndexingOff: true
    property bool performanceProfile: true

    // Apps: app id → hidden from the TV launcher
    property var hiddenChoices: ({})
    property bool uninstallHidden: false

    // Apps for the TV to install, from the profile: [{ id, title, description, icon, recommended, installed, available }]
    property var tvAppInstalls: []
    // id → install it
    property var installChoices: ({})

    // Streaming services from the profile, each a tile opening its website full screen in a browser:
    // [{ id, title, on }], on when its tile is there now
    property var streamingServices: []
    // id → have a tile
    property var streamingChoices: ({})
    // The profile's TV app entry for the browser the services open in, or null
    readonly property var streamingBrowser: {
        const install = System.profile.streamingBrowser?.install;
        return tvAppInstalls.find(app => app.id === install) ?? null;
    }
    // Whether the TV apps and streaming tiles switched on go on the home screen's Favorites row
    property bool addToFavorites: true
    // Whether the remote's arrows move between the buttons on the streaming websites (Chrome's spatial navigation)
    property bool remoteArrowsOn: true
    // Whether the streaming tiles open in Aura Browser, with Widevine borrowed from Chrome, rather than in Chrome
    property bool streamingInAura: false
    // The profile's TV app entry for Aura, or null
    readonly property var auraApp: tvAppInstalls.find(app => app.id === "aura-browser") ?? null
    // Whether Aura is there, or can be installed, for the tiles to open in
    readonly property bool auraPossible: auraApp !== null && (auraApp.installed || (System.helperAvailable && auraApp.available))
    // What the tiles are written with
    readonly property bool tilesInAura: streamingInAura && auraPossible

    // Themes from the theme folders: [{ id, title, description, preview, swatches, parts }]
    property var themes: []
    // The theme put on by BigScreen-Clean and still in use, by id, or "" for none
    readonly property string themeNow: record?.theme?.current ?? ""
    // The theme to use: themeNow keeps the look as it is
    property string themeChoice: ""
    function themeTitle(id: string): string {
        return themes.find(theme => theme.id === id)?.title ?? id;
    }

    // Whether tiles can be added: the browser is there, or can be installed
    readonly property bool streamingPossible: streamingBrowser !== null
        && (streamingBrowser.installed || (System.helperAvailable && streamingBrowser.available))

    // What the computer has now, filled in by load()
    // [{ id, title, description, recommended, units: [enabled unit names] }], only services that are on
    property var services: []
    // [{ id, name, comment, icon, path, tvApp }]
    property var apps: []
    property bool fileIndexingOn: false
    property bool bluetoothOn: false
    property int revision: 0
    readonly property bool loaded: __pending === 0 && __tvPending === 0 && __started

    // The record of the last changes, or null
    property var record: null
    readonly property bool canUndo: record !== null

    property int __pending: 0
    // The TV app checks, counted apart, as each part runs its own step once its checks are done
    property int __tvPending: 0
    property bool __started: false

    readonly property string bigscreenSession: "plasma-bigscreen-wayland"
    readonly property var overlayFiles: ["powerdevilrc", "kscreenlockerrc"]

    function load(): void {
        // Not loaded until every check below is started, so nothing reads half a picture
        __started = false;
        record = JSON.parse(System.readText("state/changes.json") ?? "null");

        // Services the profile knows of that are on now
        const profileServices = System.profile.services ?? [];
        const found = [];
        for (const service of profileServices) {
            const entry = { id: service.id, title: __profileText(service.title), description: __profileText(service.description),
                            recommended: service.recommended, units: [] };
            found.push(entry);
            for (const unit of service.units) {
                __pending++;
                System.run("systemctl", ["is-enabled", unit], (code, output) => {
                    if (output.trim() === "enabled") {
                        entry.units.push(unit);
                    }
                    __done(() => {
                        root.services = found.filter(s => s.units.length > 0);
                        const choices = {};
                        for (const s of root.services) {
                            choices[s.id] = root.serviceChoices[s.id] ?? s.recommended;
                        }
                        root.serviceChoices = choices;
                    });
                });
            }
        }

        loadTvAppInstalls();
        loadTvSound();
        battery = System.batteryLimit();
        wallet = System.walletState();
        // On when nothing is left behind: there's no wallet yet, or it's open, so what's in it moves over
        walletOpenOn = !wallet.exists || wallet.unlocked;

        // One file each in the streaming folders; a tile whose file was taken away shows too, to remove it
        streamingServices = System.streamingServices().map(service => ({
            id: service.id, title: service.title, icon: service.icon ?? "", on: service.on === true, missing: service.missing === true,
            arrows: service.arrows === true, aura: service.aura === true
        }));
        // As the tiles there have it; on when there are none yet
        const tilesThere = streamingServices.filter(service => service.on && !service.missing);
        remoteArrowsOn = tilesThere.length === 0 || tilesThere.some(service => service.arrows);
        streamingInAura = tilesThere.some(service => service.aura);

        themes = System.themes();
        themeChoice = themeNow;
        const streaming = {};
        for (const service of streamingServices) {
            streaming[service.id] = service.on;
        }
        streamingChoices = streaming;

        // As set before by BigScreen-Clean: its Bigscreen settings, read straight from its files, so this
        // works outside the Bigscreen session too. The first time, the recommended choices stay.
        const lidAction = __overlayValue("powerdevilrc", "AC][SuspendAndShutdown", "LidAction");
        const lidInhibit = __overlayValue("powerdevilrc", "AC][SuspendAndShutdown", "InhibitLidActionWhenExternalMonitorPresent");
        lidMode = lidAction === "0" ? 1 : lidInhibit === "false" ? 2 : 0;
        if (record !== null) {
            const off = __overlayValue("powerdevilrc", "AC][Display", "TurnOffDisplayWhenIdle");
            if (off === "false") {
                screenOffMinutes = 0;
            } else if (off === "true") {
                screenOffMinutes = Math.round(Number(__overlayValue("powerdevilrc", "AC][Display", "TurnOffDisplayIdleTimeoutSec") ?? 3600) / 60);
            }
            noScreenLock = __overlayValue("kscreenlockerrc", "Daemon", "Autolock") === "false";
            noSleepOnPower = __overlayValue("powerdevilrc", "AC][SuspendAndShutdown", "AutoSuspendAction") === "0";
            performanceProfile = __overlayValue("powerdevilrc", "AC][Performance", "PowerProfile") === "performance";
            onlyPlasmaOnIdle = record.logind === true;
            autologin = record.autologin === true;
        }
        laptopScreenWithTv = System.readConfig("bigscreencleanrc", ["Displays"], "LaptopScreenWithTv", false);
        onePlayerAtATime = System.readConfig("bigscreencleanrc", ["Media"], "OnePlayerAtATime", true);
        codecsMissing = System.missingCodecs();

        fileIndexingOn = System.readConfig("baloofilerc", ["Basic Settings"], "Indexing-Enabled", true);
        fileIndexingOff = fileIndexingOn;
        bluetoothOn = System.readConfig("bluedevilglobalrc", ["Global"], "launchState", "remember") === "enable";
        bluetoothAtStart = true;

        if (keyboard !== null) {
            keyboardEnabled = System.readConfig("kwinrc", ["Wayland"], "InputMethod", "") === keyboard.inputMethod
                && System.readConfig("kwinrc", ["Wayland"], "VirtualKeyboardEnabled", false) === true;
            __pending++;
            System.run("test", ["-e", keyboard.inputMethod], code => {
                root.keyboardInstalled = code === 0;
                __done(() => {});
            });
        }

        // Apps, with what the launcher hides now
        const hidden = currentBlocklist();
        const tvPatterns = (System.profile.tvApps ?? []).map(p => new RegExp("^" + p.replace(/[.+]/g, "\\$&").replace(/\*/g, ".*") + "$"));
        // TV apps first, then the rest, each by name as listed
        const all = System.applications().map(app => Object.assign({}, app, { tvApp: tvPatterns.some(p => p.test(app.id)) }));
        apps = all.filter(app => app.tvApp).concat(all.filter(app => !app.tvApp));
        const choices = {};
        for (const app of apps) {
            // Already hidden stays hidden; otherwise TV apps show and the rest are hidden
            choices[app.id] = hidden.includes(app.id) || !app.tvApp;
        }
        hiddenChoices = choices;
        revision++;
        __started = true;
    }

    // A value BigScreen-Clean wrote to one of its Bigscreen settings files, or null; group as in the file
    // between the outer brackets, such as "AC][Display"
    function __overlayValue(file: string, group: string, key: string): var {
        const text = System.readText("config/plasma-bigscreen/" + file);
        if (text === null || text === undefined) {
            return null;
        }
        let current = "";
        for (const line of String(text).split("\n")) {
            const header = line.match(/^\[(.*)\]\s*$/);
            if (header) {
                current = header[1];
                continue;
            }
            const entry = line.match(/^([^=\[]+)(\[\$i\])?=(.*)$/);
            if (entry && current === group && entry[1].trim() === key) {
                return entry[3].trim();
            }
        }
        return null;
    }

    // A sound card with a TV (or another screen with sound) on one of its HDMI outputs, and the profile that
    // plays there: stereo, keeping the microphone input the card has now
    function loadTvSound(): void {
        __pending++;
        System.run("pactl", ["-f", "json", "list", "cards"], (code, output) => {
            let found = null;
            try {
                for (const card of (code === 0 ? JSON.parse(output) : [])) {
                    const input = (card.active_profile.match(/\+(input:.*)$/) ?? card.active_profile.match(/^(input:.*)$/) ?? [])[1] ?? "";
                    for (const [portName, port] of Object.entries(card.ports ?? {})) {
                        if (port.type !== "HDMI" || port.availability !== "available") {
                            continue;
                        }
                        const stereo = port.profiles.filter(name => /^output:hdmi-stereo(-extra\d+)?(\+|$)/.test(name) && card.profiles[name]?.available);
                        const profile = stereo.find(name => input.length > 0 && name.endsWith("+" + input))
                                     ?? stereo.find(name => name.includes("+input:"))
                                     ?? stereo[0];
                        if (profile && !found) {
                            found = { card: card.name, profile: profile, port: portName, current: card.active_profile, defaultSink: "", sinkOn: false };
                        }
                    }
                }
            } catch (error) {
                console.warn("Sound cards couldn't be read:", error);
            }
            if (!found) {
                root.tvSound = null;
                __done(() => {});
                return;
            }
            // Whether the default output is the TV's already
            System.run("pactl", ["get-default-sink"], (code, sinkName) => {
                found.defaultSink = code === 0 ? sinkName.trim() : "";
                root.__tvSink(found.card, found.port, sink => {
                    found.sinkOn = sink !== "" && sink === found.defaultSink;
                    root.tvSound = found;
                    __done(() => {});
                });
            });
        });
    }

    // The output for a card's port, once its profile is in use: callback(name, or "")
    function __tvSink(card: string, port: string, callback: var): void {
        System.run("pactl", ["-f", "json", "list", "sinks"], (code, output) => {
            let name = "";
            try {
                for (const sink of (code === 0 ? JSON.parse(output) : [])) {
                    if (sink.properties?.["device.name"] === card && (sink.ports ?? []).some(p => p.name === port)) {
                        name = sink.name;
                    }
                }
            } catch (error) {
                console.warn("Sound outputs couldn't be read:", error);
            }
            callback(name);
        });
    }

    // Uses a card's profile and makes its output for the port the default; the sound server remembers both.
    // The session manager starts again first, to read the setting that keeps HDMI awake.
    function __useSound(card: string, profile: string, port: string, sink: string): void {
        System.run("systemctl", ["--user", "restart", "wireplumber"], () => {
            System.run("sleep", ["3"], () => {
                System.run("pactl", ["set-card-profile", card, profile], () => {
                    const setDefault = name => {
                        if (name.length > 0) System.run("pactl", ["set-default-sink", name], () => {});
                    };
                    if (sink.length > 0) {
                        setDefault(sink);
                    } else {
                        root.__tvSink(card, port, setDefault);
                    }
                });
            });
        });
    }

    function tvSoundText(): string {
        return [
            "# Written by BigScreen-Clean: HDMI sound stays ready. A TV takes a moment to pick up sound after",
            "# the output wakes, which cuts off short sounds and the start of longer ones.",
            "monitor.alsa.rules = [",
            "  {",
            "    matches = [ { node.name = \"~alsa_output.*hdmi.*\" } ]",
            "    actions = { update-props = { session.suspend-timeout-seconds = 0 } }",
            "  }",
            "]",
            ""
        ].join("\n");
    }

    // Text from the distribution profile in the chosen language; po/update.sh puts it in the template
    function __profileText(text: var): string {
        return text ? i18nc("@info from the distribution profile", text) : "";
    }

    // Which of the profile's TV apps are installed, and which the software sources have
    function loadTvAppInstalls(): void {
        const entries = (System.profile.tvAppInstalls ?? []).map(entry => ({
            id: entry.id, title: entry.title, description: __profileText(entry.description), icon: entry.icon ?? "", desktopId: entry.desktopId ?? "",
            kind: entry.kind, recommended: entry.recommended === true, hidden: entry.hidden === true,
            installed: false, available: entry.kind === "flatpak"
        }));
        const finish = () => {
            root.tvAppInstalls = entries;
            const choices = {};
            for (const app of entries) {
                choices[app.id] = !app.installed && app.available && (root.installChoices[app.id] ?? app.recommended);
            }
            root.installChoices = choices;
            root.revision++;
        };
        const profileApps = System.profile.tvAppInstalls ?? [];
        const packages = profileApps.filter(entry => entry.kind === "package").map(entry => entry.package);
        const done = () => {
            // The results are in place before the count reaches 0, as that says loading is over
            if (root.__tvPending === 1) {
                finish();
            }
            root.__tvPending--;
        };
        const installedQuery = System.profile.packageManager?.installedQuery ?? [];
        const availableQuery = System.profile.packageManager?.availableQuery ?? [];
        if (installedQuery.length > 0 && availableQuery.length > 0) {
            // Two lists of names, one name a line: the installed ones, and the ones the repositories have
            const names = output => output.split("\n").map(line => line.trim());
            __tvPending++;
            System.run(installedQuery[0], installedQuery.slice(1).concat(["--"], packages), (code, installedOutput) => {
                const installed = names(installedOutput);
                System.run(availableQuery[0], availableQuery.slice(1).concat(["--"], packages), (code, availableOutput) => {
                    const available = names(availableOutput);
                    for (const entry of profileApps.filter(e => e.kind === "package")) {
                        const app = entries.find(a => a.id === entry.id);
                        app.installed = installed.includes(entry.package);
                        app.available = app.installed || available.includes(entry.package);
                    }
                    done();
                });
            });
        } else {
            __tvPending++;
            // One search for every package: installed ones say so, available ones are listed too
            System.run("zypper", ["--no-refresh", "--non-interactive", "--xmlout", "search", "--match-exact", "--type", "package", "--"].concat(packages), (code, output) => {
                for (const entry of profileApps.filter(e => e.kind === "package")) {
                    const app = entries.find(a => a.id === entry.id);
                    const match = new RegExp(`<solvable status="([a-z-]+)" name="${entry.package.replace(/[.+]/g, "\\$&")}"`).exec(output);
                    app.available = match !== null;
                    app.installed = match !== null && match[1] === "installed";
                }
                done();
            });
        }
        for (const entry of profileApps.filter(e => e.kind === "flatpak")) {
            __tvPending++;
            System.run("flatpak", ["info", entry.app], code => {
                entries.find(a => a.id === entry.id).installed = code === 0;
                done();
            });
        }
    }

    function setInstall(id: string, install: bool): void {
        const choices = Object.assign({}, installChoices);
        choices[id] = install;
        installChoices = choices;
    }

    function appsToInstall(): var {
        // The browser comes along when a streaming service needs it
        const browserNeeded = streamingBrowser !== null && streamingToAdd().length > 0;
        // and Aura, when the tiles open in it
        const auraNeeded = tilesInAura && streamingServices.some(service => streamingChoices[service.id] && !service.missing);
        return tvAppInstalls.filter(app => (installChoices[app.id] || (browserNeeded && app === streamingBrowser) || (auraNeeded && app === auraApp))
                                           && !app.installed && app.available);
    }

    function setStreaming(id: string, on: bool): void {
        const choices = Object.assign({}, streamingChoices);
        choices[id] = on;
        streamingChoices = choices;
    }

    // The theme to put on, or null when the look stays as it is
    function themeToApply(): var {
        return themeChoice !== themeNow && themeChoice.length > 0 ? themes.find(theme => theme.id === themeChoice) ?? null : null;
    }

    function streamingToAdd(): var {
        return streamingServices.filter(service => streamingChoices[service.id] && !service.on);
    }

    // What goes on the Favorites row: the TV apps switched on (installed or to install), then the streaming tiles
    function favoritesToAdd(): var {
        if (!addToFavorites) {
            return [];
        }
        const apps = tvAppInstalls.filter(app => !app.hidden && app.desktopId.length > 0 && app.available
                                                 && (app.installed || installChoices[app.id]))
                                  .map(app => app.desktopId);
        const tiles = streamingServices.filter(service => streamingChoices[service.id])
                                       .map(service => "io.github.plankstream.BigscreenClean.stream-" + service.id);
        const there = System.favorites();
        return apps.concat(tiles).filter(id => !there.includes(id));
    }

    // Adds to the Favorites row, keeping what was added in the record for Undo
    function __addFavorites(ids: var): void {
        const added = System.addFavorites(ids);
        if (added.length > 0) {
            const after = JSON.parse(JSON.stringify(record));
            after.favorites = [...new Set((after.favorites ?? []).concat(added))];
            __saveRecord(after);
        }
    }

    function streamingToRemove(): var {
        return streamingServices.filter(service => !streamingChoices[service.id] && service.on);
    }

    function __done(then: var): void {
        __pending--;
        if (__pending === 0) {
            then();
            revision++;
        }
    }

    // The launcher's list of hidden apps, as the session sees it (Bigscreen's own defaults included)
    function currentBlocklist(): var {
        const text = String(System.readConfig("applications-blacklistrc", ["Applications"], "blacklist", ""));
        return text.split(",").map(s => s.trim()).filter(s => s.length > 0);
    }

    function setService(id: string, off: bool): void {
        const choices = Object.assign({}, serviceChoices);
        choices[id] = off;
        serviceChoices = choices;
    }

    function setHidden(id: string, hidden: bool): void {
        const choices = Object.assign({}, hiddenChoices);
        choices[id] = hidden;
        hiddenChoices = choices;
    }

    function hiddenApps(): var {
        return apps.filter(app => hiddenChoices[app.id]);
    }

    // Units to turn off, from the services chosen
    function unitsToDisable(): var {
        return services.filter(s => serviceChoices[s.id]).reduce((all, s) => all.concat(s.units), []);
    }

    function screenOffText(minutes: int): string {
        if (minutes === 0) {
            return i18nc("@item:inlistbox screen turns off", "Never");
        }
        return minutes < 60 ? i18ncp("@item:inlistbox screen turns off after", "After %1 minute", "After %1 minutes", minutes)
                            : i18ncp("@item:inlistbox screen turns off after", "After %1 hour", "After %1 hours", minutes / 60);
    }

    // The choices that can be made, by name, as setChoices() takes them
    readonly property var choiceNames: ["screenOffMinutes", "noScreenLock", "noSleepOnPower", "onlyPlasmaOnIdle", "lidMode",
        "laptopScreenWithTv", "onePlayerAtATime", "codecsOn", "tvSoundOn", "batteryLimitOn", "autologin", "bluetoothAtStart", "keyboardOn", "walletOpenOn", "serviceChoices", "fileIndexingOff",
        "performanceProfile", "hiddenChoices", "installChoices", "streamingChoices", "remoteArrowsOn", "streamingInAura", "addToFavorites", "themeChoice"]

    // Sets choices from an object such as status().choices gives; names it doesn't know are left out
    function setChoices(choices: var): void {
        for (const name of choiceNames) {
            if (choices[name] === undefined) {
                continue;
            }
            const value = choices[name];
            if (typeof root[name] === "object" && root[name] !== null) {
                // Lists of switches: only the ids there now
                const merged = Object.assign({}, root[name]);
                for (const id in value) {
                    if (id in merged) merged[id] = value[id] === true;
                }
                root[name] = merged;
            } else if (typeof root[name] === "number") {
                root[name] = Number(value);
            } else if (typeof root[name] === "string") {
                root[name] = String(value);
            } else {
                root[name] = value === true;
            }
        }
        revision++;
    }

    // Everything, for the command line and other front ends such as a Cockpit page
    function status(): var {
        const choices = {};
        for (const name of choiceNames) {
            choices[name] = root[name];
        }
        return {
            version: 1,
            user: System.userName,
            helperAvailable: System.helperAvailable,
            helperPath: System.helperPath,
            bigscreenSession: System.bigscreenSession,
            hasLid: hasLid,
            canUndo: canUndo,
            appliedAt: record?.date ?? null,
            choices: choices,
            computer: {
                services: services,
                apps: apps.map(app => ({ id: app.id, name: app.name, comment: app.comment, icon: app.icon, tvApp: app.tvApp })),
                tvApps: tvAppInstalls,
                streamingServices: streamingServices,
                streamingPossible: streamingPossible,
                auraPossible: auraPossible,
                streamingFolder: System.streamingFolder(),
                themes: themes,
                themeNow: themeNow,
                themesFolder: System.themesFolder(),
                fileIndexingOn: fileIndexingOn,
                bluetoothOn: bluetoothOn,
                keyboardPossible: keyboard !== null,
                keyboardInstalled: keyboardInstalled,
                keyboardDone: keyboardDone,
                tvSound: tvSound,
                tvSoundDone: tvSoundDone,
                battery: battery,
                batteryLimitDone: batteryLimitDone,
                wallet: wallet,
                walletDone: walletDone,
                codecsMissing: codecsMissing,
                codecsPossible: codecsPossible,
                codecsSource: System.profile.codecs?.source ?? ""
            },
            summary: summary(),
            systemActions: systemActions()
        };
    }

    // Plain sentences for the review page
    function summary(): var {
        const lines = [];
        lines.push(screenOffMinutes === 0
            ? i18n("The screen stays on. Plasma Bigscreen keeps the computer awake.")
            : screenOffMinutes < 60
                ? i18np("The screen dims, then turns off after %1 minute without input. Video players keep it on while playing.",
                        "The screen dims, then turns off after %1 minutes without input. Video players keep it on while playing.", screenOffMinutes)
                : i18np("The screen dims, then turns off after %1 hour without input. Video players keep it on while playing.",
                        "The screen dims, then turns off after %1 hours without input. Video players keep it on while playing.", screenOffMinutes / 60));
        if (noScreenLock) lines.push(i18n("The screen doesn't lock, so no password is typed on the TV."));
        if (noSleepOnPower) lines.push(i18n("The computer doesn't go to sleep by itself while plugged in."));
        if (hasLid) {
            lines.push(lidMode === 1 ? i18n("Closing the laptop's lid never puts it to sleep.")
                     : lidMode === 0 ? i18n("With a TV plugged in, closing the laptop's lid doesn't put it to sleep.")
                                     : i18n("Closing the laptop's lid puts it to sleep, even with a TV plugged in."));
            if (!laptopScreenWithTv) lines.push(i18n("The laptop's own screen turns off while a TV is plugged in."));
        }
        if (performanceProfile) lines.push(i18n("Full performance while plugged in."));
        if (onlyPlasmaOnIdle) lines.push(i18n("Only Plasma acts when the computer is idle (from the next start)."));
        if (autologin) lines.push(i18n("The computer starts straight into Plasma Bigscreen as %1 (from the next start).", System.userName));
        if (walletToMake) {
            lines.push(!wallet.exists ? i18n("Saved passwords open without asking: KDE's wallet is made with no password.")
                     : wallet.unlocked ? i18n("Saved passwords open without asking: KDE's wallet is made again with no password, with the passwords in it now. The old one is kept, and Undo brings it back.")
                                       : i18n("Saved passwords open without asking: KDE's wallet is made again with no password. The passwords in the old one stay there, as it's locked; it's kept, and Undo brings it back."));
        }
        if (batteryLimitToSet) lines.push(i18n("The battery stops charging at 80%, which slows its wear while the computer stays plugged in."));
        if (tvSoundOn && tvSound !== null && !tvSoundDone) lines.push(i18n("Sound plays through the TV, and stays ready so short sounds aren't cut off."));
        if (codecsToInstall) lines.push(i18n("%1 are added from %2, so all videos play. Undo leaves them.", codecsMissing.join(", "), System.profile.codecs?.source ?? ""));
        if (onePlayerAtATime) lines.push(i18n("Only one app plays at a time: starting to play in one pauses the others."));
        if (bluetoothAtStart && !bluetoothOn) lines.push(i18n("Bluetooth turns on at start-up, so remotes and controllers reconnect."));
        if (keyboardToSet) lines.push(keyboardInstalled ? i18n("The on-screen keyboard is turned on, for typing with the remote.")
                                                        : i18n("KDE's on-screen keyboard is installed and turned on, for typing with the remote. Undo turns it off and leaves it installed."));
        for (const s of services.filter(s => serviceChoices[s.id])) {
            lines.push(i18nc("@info service name", "Turn off: %1", s.title));
        }
        if (fileIndexingOff && fileIndexingOn) lines.push(i18n("Turn off file indexing (search inside files)."));
        const blocklist = currentBlocklist();
        const hidden = hiddenApps().filter(app => !blocklist.includes(app.id));
        if (hidden.length > 0) {
            lines.push(i18np("Hide %1 app from the TV launcher: %2", "Hide %1 apps from the TV launcher: %2", hidden.length, __names(hidden)));
        }
        const shown = apps.filter(app => !hiddenChoices[app.id] && blocklist.includes(app.id));
        if (shown.length > 0) {
            lines.push(i18np("Show %1 app in the TV launcher again: %2", "Show %1 apps in the TV launcher again: %2", shown.length, __names(shown)));
        }
        const installing = appsToInstall();
        if (installing.length > 0) {
            lines.push(i18np("Install %2 (this can take several minutes).", "Install %1 apps: %2 (this can take several minutes).",
                             installing.length, installing.map(app => app.title).join(", ")));
        }
        const adding = streamingToAdd();
        if (adding.length > 0) {
            const names = adding.map(service => service.title).join(", ");
            lines.push(tilesInAura ? i18n("Add tiles for %1. They open in Aura Browser, with Google Chrome's Widevine for protected video.", names)
                                   : i18n("Add tiles for %1. They open in Google Chrome.", names));
        }
        const removing = streamingToRemove();
        if (removing.length > 0) {
            lines.push(i18n("Remove the tiles for %1.", removing.map(service => service.title).join(", ")));
        }
        const changing = streamingServices.filter(service => service.on && !service.missing && streamingChoices[service.id]
                                                             && service.arrows !== remoteArrowsOn);
        if (changing.length > 0) {
            const names = changing.map(service => service.title).join(", ");
            lines.push(remoteArrowsOn ? i18n("The remote's arrows move between the buttons on %1. Close Google Chrome if it's open, so it starts again with this.", names)
                                      : i18n("The remote's arrows no longer move between the buttons on %1. Close Google Chrome if it's open, so it starts again with this.", names));
        }
        const moving = streamingServices.filter(service => service.on && !service.missing && streamingChoices[service.id]
                                                            && service.aura !== tilesInAura);
        if (moving.length > 0) {
            const names = moving.map(service => service.title).join(", ");
            lines.push(tilesInAura ? i18n("Open %1 in Aura Browser, with Google Chrome's Widevine for protected video.", names)
                                   : i18n("Open %1 in Google Chrome again.", names));
        }
        if (favoritesToAdd().length > 0) {
            lines.push(i18n("Put these apps on the home screen's Favorites row. They show there the next time you log in."));
        }
        if (themeToApply()) {
            lines.push(i18n("Use the %1 theme. Its wallpaper changes at once in Plasma Bigscreen, otherwise the next time it starts; its sounds from the next sign-in.", themeTitle(themeChoice)));
        }
        if (uninstallHidden && hiddenApps().length > 0) lines.push(i18n("Uninstall the hidden apps' packages (you'll see the list first)."));
        return lines;
    }

    // A few names, and how many more
    function __names(list: var): string {
        const first = list.slice(0, 5).map(a => a.name).join(", ");
        return list.length > 5 ? i18nc("@info some app names, and a count of the rest", "%1 and %2 more", first, list.length - 5) : first;
    }

    // The locked Bigscreen-only settings files
    function overlayText(file: string): var {
        const lines = ["# Written by BigScreen-Clean. Only Plasma Bigscreen reads this folder; [$i] keeps these values in it."];
        const entry = (key, value) => `${key}[$i]=${value}`;
        if (file === "powerdevilrc") {
            lines.push("[AC][Display]");
            const off = screenOffMinutes * 60;
            lines.push(entry("TurnOffDisplayWhenIdle", off > 0));
            lines.push(entry("DimDisplayWhenIdle", off > 0));
            if (off > 0) {
                lines.push(entry("TurnOffDisplayIdleTimeoutSec", off));
                lines.push(entry("DimDisplayIdleTimeoutSec", Math.max(60, off - 60)));
            }
            if (noScreenLock) lines.push(entry("LockBeforeTurnOffDisplay", false));
            // Closing the lid does nothing while another screen is plugged in, on power or battery
            for (const profile of ["AC", "Battery", "LowBattery"]) {
                const suspend = [];
                if (profile === "AC" && noSleepOnPower) suspend.push(entry("AutoSuspendAction", 0));
                if (hasLid) {
                    suspend.push(entry("InhibitLidActionWhenExternalMonitorPresent", lidMode !== 2));
                    // 0: do nothing, with or without a TV
                    if (lidMode === 1) suspend.push(entry("LidAction", 0));
                }
                if (suspend.length > 0) lines.push("", `[${profile}][SuspendAndShutdown]`, ...suspend);
            }
            if (performanceProfile) {
                lines.push("", "[AC][Performance]", entry("PowerProfile", "performance"));
            }
        } else if (file === "kscreenlockerrc") {
            if (!noScreenLock) {
                return null;
            }
            lines.push("[Daemon]", entry("Autolock", false), entry("LockOnResume", false));
        }
        return lines.join("\n") + "\n";
    }

    // Settings in the user's own files; each change keeps what it replaced
    function configChanges(): var {
        const changes = [];
        // Plasma Bigscreen's own "Power inhibition": on keeps the screen on, off lets the timer above work
        changes.push({ file: "plasmabigscreenrc", groups: ["General"], key: "pmInhibitionEnabled", value: screenOffMinutes === 0 });
        if (hasLid) {
            // Read by the part that turns the laptop's screen off: true keeps it on
            changes.push({ file: "bigscreencleanrc", groups: ["Displays"], key: "LaptopScreenWithTv", value: laptopScreenWithTv });
        }
        // Read by the part that pauses other apps: true lets only one play
        changes.push({ file: "bigscreencleanrc", groups: ["Media"], key: "OnePlayerAtATime", value: onePlayerAtATime });
        if (bluetoothAtStart) {
            changes.push({ file: "bluedevilglobalrc", groups: ["Global"], key: "launchState", value: "enable" });
        }
        // Once installed; one still to install is turned on after, in systemDone()
        if (keyboardToSet && keyboardInstalled) {
            changes.push(...keyboardChanges());
        }
        // The launcher's hidden apps: Bigscreen's defaults, plus the apps chosen, minus the ones shown again
        const list = currentBlocklist().filter(id => !(id in hiddenChoices) || hiddenChoices[id]);
        for (const app of hiddenApps()) {
            if (!list.includes(app.id)) list.push(app.id);
        }
        const value = list.join(",");
        // Plasma 6.8 reads "blacklist"; later versions read "blocklist" from their own file
        changes.push({ file: "applications-blacklistrc", groups: ["Applications"], key: "blacklist", value: value });
        changes.push({ file: "applications-blocklistrc", groups: ["Applications"], key: "blocklist", value: value });
        return changes;
    }

    // KWin starts the keyboard as its input method; Bigscreen's home overlay then offers it
    function keyboardChanges(): var {
        return [
            { file: "kwinrc", groups: ["Wayland"], key: "InputMethod", value: keyboard.inputMethod },
            { file: "kwinrc", groups: ["Wayland"], key: "VirtualKeyboardEnabled", value: true }
        ];
    }

    function systemActions(): var {
        const actions = [];
        const units = unitsToDisable();
        if (units.length > 0) actions.push("service-disable:" + units.join(","));
        if (onlyPlasmaOnIdle) actions.push("logind-idle:on");
        if (autologin) actions.push("autologin:" + bigscreenSession);
        const installing = appsToInstall();
        if (installing.length > 0) actions.push("install-tv-apps:" + installing.map(app => app.id).join(","));
        if (batteryLimitToSet) actions.push("battery-limit:80");
        if (codecsToInstall) actions.push("codecs:install");
        if (keyboardToSet && !keyboardInstalled) actions.push("keyboard:install");
        return actions;
    }

    // Packages that own the hidden apps, for uninstalling; callback(packages)
    function packagesFor(apps: var, callback: var): void {
        const owner = System.profile.packageManager?.owner ?? [];
        if (owner.length === 0 || apps.length === 0) {
            callback([]);
            return;
        }
        System.run(owner[0], owner.slice(1).concat(apps.map(a => a.path)), (code, output) => {
            const protectedPatterns = (System.profile.protectedPackages ?? []).map(p => new RegExp(p));
            const names = output.split("\n").map(s => s.trim())
                .filter(s => /^[A-Za-z0-9][A-Za-z0-9+._-]*$/.test(s))
                .filter(s => !protectedPatterns.some(p => p.test(s)));
            callback([...new Set(names)]);
        });
    }

    function __saveRecord(next: var): void {
        record = next;
        System.writeText("state/changes.json", JSON.stringify(next, null, 2));
    }

    // Makes the user's changes, then the system ones; callback(error, output)
    function apply(callback: var): void {
        const actions = applyUser();
        // A wallet that couldn't be made is told of with whatever else happens
        const withWallet = error => [walletError, error].filter(e => e.length > 0).join("\n");
        if (actions.length === 0) {
            callback(withWallet(""), "");
            return;
        }
        if (!System.helperAvailable) {
            callback(withWallet(i18n("The system part of BigScreen-Clean isn't installed, so services and start-up weren't changed.")), "");
            return;
        }
        System.runPrivileged(actions, (code, output) => {
            if (code !== 0) {
                callback(withWallet(code === 126 || code === 127 ? i18n("The password wasn't given, so services and start-up weren't changed.")
                                                                  : i18n("Some system changes failed.")), output);
                return;
            }
            root.systemDone(actions);
            callback(withWallet(""), output);
        });
    }

    // Notes system actions that succeeded in the record, so Undo puts them back, and does what follows them
    function systemDone(actions: var): void {
        const after = JSON.parse(JSON.stringify(record ?? { version: 1, overlays: {}, config: [], units: [], logind: false, autologin: false, packages: [], fileIndexing: null, installedApps: [] }));
        for (const action of actions) {
            const verb = action.split(":")[0];
            const args = action.includes(":") ? action.slice(action.indexOf(":") + 1).split(",").filter(a => a.length > 0) : [];
            if (verb === "service-disable") after.units = [...new Set(after.units.concat(args))];
            else if (verb === "logind-idle" && args[0] === "on") after.logind = true;
            else if (verb === "autologin" && args[0] !== "off") after.autologin = true;
            else if (verb === "install-tv-apps") after.installedApps = [...new Set((after.installedApps ?? []).concat(args))];
            else if (verb === "battery-limit" && args[0] !== "off") after.batteryLimit = true;
            else if (verb === "packages-remove") after.packages = [...new Set(after.packages.concat(args))];
            else if (verb === "keyboard") {
                // Turned on now it's there; KWin starts it at once
                for (const change of keyboardChanges()) {
                    __writeChange(after, change);
                }
                keyboardInstalled = true;
                keyboardEnabled = true;
            }
        }
        __saveRecord(after);
        // Apps just installed go on the Favorites row
        if (actions.some(action => action.startsWith("install-tv-apps:"))) {
            __addFavorites(__favoritesWanted);
        }
    }

    // Writes a setting, keeping in the record what it replaced the first time, for Undo
    function __writeChange(next: var, change: var): void {
        const sentinel = "\u0001absent";
        if (!next.config.some(c => c.file === change.file && c.key === change.key && c.groups.join("/") === change.groups.join("/"))) {
            const previous = System.readConfig(change.file, change.groups, change.key, sentinel);
            next.config.push({ file: change.file, groups: change.groups, key: change.key, previous: previous === sentinel ? null : previous });
        }
        System.writeConfig(change.file, change.groups, change.key, change.value);
    }

    // What favoritesToAdd() gave when the changes were made, for apps installed after
    property var __favoritesWanted: []

    // Makes the changes to the user's own settings, and returns the system actions still to do
    function applyUser(): var {
        // Keep what was there before the first run, so Undo goes back to the computer as it was
        const next = record ? JSON.parse(JSON.stringify(record)) : { version: 1, overlays: {}, config: [], units: [], logind: false, autologin: false, packages: [], fileIndexing: null, installedApps: [] };
        next.date = new Date().toISOString();

        for (const file of overlayFiles) {
            const path = "config/plasma-bigscreen/" + file;
            if (!(file in next.overlays)) {
                next.overlays[file] = System.readText(path);
            }
            const text = overlayText(file);
            System.writeText(path, text === null ? next.overlays[file] : text);
        }

        for (const change of configChanges()) {
            __writeChange(next, change);
        }

        // Tiles added here are taken away again by Undo
        const tiles = new Set(next.streamingTiles ?? []);
        for (const service of streamingToAdd()) {
            if (System.setStreamingTile(service.id, true, remoteArrowsOn, tilesInAura)) tiles.add(service.id);
        }
        // Tiles kept are written again, for a new name or picture
        for (const service of streamingServices.filter(service => service.on && streamingChoices[service.id])) {
            System.setStreamingTile(service.id, true, remoteArrowsOn, tilesInAura);
        }
        for (const service of streamingToRemove()) {
            if (System.setStreamingTile(service.id, false)) tiles.delete(service.id);
        }
        next.streamingTiles = [...tiles];
        // Tiles taken away leave the Favorites row too
        const removedTiles = streamingToRemove().map(service => "io.github.plankstream.BigscreenClean.stream-" + service.id);
        if (removedTiles.length > 0) {
            System.removeFavorites(removedTiles);
            next.favorites = (next.favorites ?? []).filter(id => !removedTiles.includes(id));
        }

        // A theme: the look before the first one is kept for Undo, with everything copied for any of them
        if (themeToApply()) {
            if (!next.theme) {
                next.theme = { before: System.currentLook(), schemes: [], wallpapers: [], soundsKept: false };
            }
            const applied = System.applyTheme(themeChoice);
            if (applied.ok) {
                next.theme.current = themeChoice;
                next.theme.schemes = [...new Set(next.theme.schemes.concat(applied.schemes))];
                next.theme.wallpapers = [...new Set(next.theme.wallpapers.concat(applied.wallpapers))];
                next.theme.soundsKept = next.theme.soundsKept || applied.soundsKept;
            }
        }

        // Sound through the TV: what it was is kept the first time
        if (tvSoundOn && tvSound !== null && !tvSoundDone) {
            if (!next.sound) {
                next.sound = { card: tvSound.card, profile: tvSound.current, sink: tvSound.defaultSink, conf: System.readText(tvSoundConf) };
            }
            System.writeText(tvSoundConf, tvSoundText());
            __useSound(tvSound.card, tvSound.profile, tvSound.port, "");
        }

        // The wallet with no password; Undo puts the old one back from where it was kept
        walletError = "";
        if (walletToMake) {
            const made = System.makeOpenWallet();
            if (made.backup.length > 0) next.wallet = { backup: made.backup };
            walletError = made.error;
        }

        if (fileIndexingOff && fileIndexingOn) {
            if (next.fileIndexing === null) next.fileIndexing = true;
            System.run("balooctl6", ["disable"], () => {});
        }

        System.reloadPowerSettings();
        if (hasLid) System.startDisplayWatcher();
        // From Cockpit it starts at the next sign-in to Plasma Bigscreen
        if (onePlayerAtATime && System.bigscreenSession) System.startMediaWatcher();
        __saveRecord(next);
        // Apps there now go on the Favorites row at once; ones being installed once they are (missing ones are skipped)
        __favoritesWanted = favoritesToAdd();
        __addFavorites(__favoritesWanted);

        return systemActions();
    }

    // What uninstalling would remove, as the package manager says; callback(error, output, packages)
    function previewUninstall(callback: var): void {
        packagesFor(hiddenApps(), packages => {
            if (packages.length === 0) {
                callback(i18n("None of the hidden apps can be uninstalled: they're part of Plasma or the system."), "", []);
                return;
            }
            System.runPrivileged(["packages-preview:" + packages.join(",")], (code, output) => {
                callback(code === 0 ? "" : i18n("The list couldn't be made."), output, packages);
            });
        });
    }

    function uninstall(packages: var, callback: var): void {
        const actions = ["packages-remove:" + packages.join(",")];
        System.runPrivileged(actions, (code, output) => {
            if (code === 0) {
                root.systemDone(actions);
            }
            callback(code === 0 ? "" : i18n("Uninstalling failed."), output);
        });
    }

    // Puts everything in the record back; callback(error, output)
    function undo(callback: var): void {
        if (!record) {
            callback("", "");
            return;
        }
        const actions = undoUser();
        if (actions.length === 0) {
            undoDone();
            callback("", "");
            return;
        }
        System.runPrivileged(actions, (code, output) => {
            if (code === 0) {
                root.undoDone();
            }
            callback(code === 0 ? "" : i18n("The system changes couldn't be undone."), output);
        });
    }

    // The record is done with: forget it, and read the computer again
    function undoDone(): void {
        System.writeText("state/changes.json", null);
        record = null;
        load();
    }

    // Puts the user's own settings in the record back, and returns the system actions still to do
    function undoUser(): var {
        if (!record) {
            return [];
        }
        for (const file in record.overlays) {
            System.writeText("config/plasma-bigscreen/" + file, record.overlays[file]);
        }
        for (const change of record.config) {
            if (change.previous === null) {
                System.deleteConfig(change.file, change.groups, change.key);
            } else {
                System.writeConfig(change.file, change.groups, change.key, change.previous);
            }
        }
        if (record.fileIndexing === true) {
            System.run("balooctl6", ["enable"], () => {});
        }
        System.reloadPowerSettings();
        if (record.sound) {
            System.writeText(tvSoundConf, record.sound.conf);
            __useSound(record.sound.card, record.sound.profile, "", record.sound.sink);
        }
        for (const id of record.streamingTiles ?? []) {
            System.setStreamingTile(id, false);
        }
        System.removeFavorites(record.favorites ?? []);
        if (record.wallet) {
            System.restoreWallet(record.wallet.backup);
        }
        if (record.theme) {
            System.restoreLook(record.theme.before, record.theme);
        }

        const actions = [];
        if (record.units.length > 0) actions.push("service-enable:" + record.units.join(","));
        if (record.logind) actions.push("logind-idle:off");
        if (record.autologin) actions.push("autologin:off");
        if (record.packages.length > 0) actions.push("packages-restore:" + record.packages.join(","));
        if ((record.installedApps ?? []).length > 0) actions.push("uninstall-tv-apps:" + record.installedApps.join(","));
        if (record.batteryLimit) actions.push("battery-limit:off");
        return actions;
    }
}
