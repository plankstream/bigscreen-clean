// SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// The Cockpit page: a front end to `bigscreen-clean --status` and `--apply`, which do the work for the
// signed-in user exactly as the setup on the TV does. System-wide changes are left to this page, which
// runs BigScreen-Clean's helper with Cockpit's administrative access, then notes them for Undo.

"use strict";

const $ = selector => document.querySelector(selector);

let status = null;      // the last --status
let choices = null;     // the choices being made here
let reviewTimer = null;
let busy = false;
let tvOnly = false;

// Light or dark, as Cockpit's own setting says
function applyTheme() {
    const style = localStorage.getItem("shell:style") || "auto";
    const dark = style === "dark" ||
        (style === "auto" && window.matchMedia("(prefers-color-scheme: dark)").matches);
    document.documentElement.classList.toggle("dark", dark);
}
applyTheme();
window.addEventListener("storage", event => { if (event.key === "shell:style") applyTheme(); });
window.matchMedia("(prefers-color-scheme: dark)").addEventListener("change", applyTheme);

// --- Running BigScreen-Clean ---------------------------------------------------------------------

let userEnviron = [];

// The user's session, as the TV has it: its sound server, D-Bus and the menus KDE shows
async function prepareEnviron() {
    const user = await cockpit.user();
    const runtime = `/run/user/${user.id}`;
    userEnviron = [
        `XDG_RUNTIME_DIR=${runtime}`,
        `DBUS_SESSION_BUS_ADDRESS=unix:path=${runtime}/bus`,
        "XDG_CURRENT_DESKTOP=KDE",
        "QT_QPA_PLATFORM=offscreen",
    ];
    return user;
}

// bigscreen-clean with these arguments, as the signed-in user; its JSON answer
async function bigscreenClean(args, input = null) {
    const process = cockpit.spawn(["bigscreen-clean", ...args], { err: "message", environ: userEnviron });
    if (input !== null) process.input(input);
    // It answers in JSON even when it fails, on standard output, which Cockpit gives a failure as its second argument
    const out = await new Promise((resolve, reject) => {
        process.then(resolve).catch((ex, data) => (data && data.trim().startsWith("{") ? resolve(data) : reject(ex)));
    });
    return JSON.parse(out);
}

// The privileged helper, with Cockpit's administrative access
async function helper(actions) {
    return cockpit.spawn([status.helperPath, `--user=${status.user}`, ...actions],
                         { err: "out", superuser: "require" });
}

function errorText(ex) {
    if (!ex) return "Something went wrong.";
    if (ex.problem === "access-denied" || ex.problem === "not-authorized")
        return "Administrative access is needed for the system changes. Turn it on with the button at the top of Cockpit, then apply again.";
    if (ex.problem === "not-found")
        return "BigScreen-Clean isn't installed on this computer.";
    return String(ex.message || ex.problem || ex);
}

function showAlert(text, kind = "danger") {
    $("#alert-text").textContent = text;
    $("#alert").className = `alert ${kind}`;
    $("#alert").hidden = false;
}

// --- Reading -------------------------------------------------------------------------------------

async function load() {
    $("#loading").hidden = false;
    $("#content").hidden = true;
    try {
        status = await bigscreenClean(["--status"]);
        if (status.error) throw new Error(status.error);
        choices = structuredClone(status.choices);
        render();
        $("#content").hidden = false;
    } catch (ex) {
        showAlert(errorText(ex));
    } finally {
        $("#loading").hidden = true;
    }
}

// What applying the choices made here would do, as BigScreen-Clean says
function scheduleReview() {
    clearTimeout(reviewTimer);
    reviewTimer = setTimeout(async () => {
        try {
            const review = await bigscreenClean(["--status", "--choices", "-"], JSON.stringify(choices));
            renderSummary(review.summary, review.systemActions);
        } catch (ex) {
            showAlert(errorText(ex));
        }
    }, 300);
}

// --- Showing -------------------------------------------------------------------------------------

function element(tag, attributes = {}, ...children) {
    const node = document.createElement(tag);
    for (const [key, value] of Object.entries(attributes)) {
        if (key === "class") node.className = value;
        else if (key.startsWith("on")) node.addEventListener(key.slice(2), value);
        else if (value === true) node.setAttribute(key, "");
        else if (value !== false && value !== null && value !== undefined) node.setAttribute(key, value);
    }
    for (const child of children.flat()) {
        if (child !== null && child !== undefined && child !== false)
            node.append(child instanceof Node ? child : document.createTextNode(String(child)));
    }
    return node;
}

// Puts these in a node in place of what's there, leaving out the ones that aren't (null, false)
function fill(node, ...items) {
    node.replaceChildren(...items.flat().filter(item => item !== null && item !== undefined && item !== false));
}

function set(name, value) {
    choices[name] = value;
    scheduleReview();
}

function setIn(name, id, value) {
    choices[name] = Object.assign({}, choices[name], { [id]: value });
    scheduleReview();
}

// A row with a switch: on (or off, with invert) sets the choice
function switchRow({ title, description = "", checked, disabled = false, onChange, badge = null }) {
    const input = element("input", { type: "checkbox", class: "switch", disabled });
    input.checked = checked;
    input.addEventListener("change", () => onChange(input.checked));
    return element("label", { class: `row${disabled ? " disabled" : ""}` },
        element("span", { class: "row-text" },
            element("span", { class: "row-title" }, title, badge ? element("span", { class: "badge ok" }, badge) : null),
            description ? element("span", { class: "muted small" }, description) : null),
        input);
}

function selectRow({ title, description = "", options, value, onChange }) {
    const select = element("select", { class: "filter narrow" },
        options.map(([optionValue, label]) => element("option", { value: optionValue, selected: optionValue === value }, label)));
    select.addEventListener("change", () => onChange(select.value));
    return element("div", { class: "row" },
        element("span", { class: "row-text" },
            element("span", { class: "row-title" }, title),
            description ? element("span", { class: "muted small" }, description) : null),
        select);
}

function stat(value, label, kind = "") {
    return element("div", { class: "stat" }, element("b", { class: `small-b ${kind}` }, value), element("span", {}, label));
}

function render() {
    const computer = status.computer;
    $("#user").textContent = status.user;
    $("#undo").disabled = !status.canUndo;

    // At a glance
    const battery = computer.battery;
    fill($("#stats"), 
        stat(status.appliedAt ? new Date(status.appliedAt).toLocaleString() : "Not yet", "Last applied"),
        stat(computer.tvSound === null ? "No TV on HDMI" : computer.tvSoundDone ? "TV over HDMI" : "Not the TV", "Sound",
             computer.tvSound !== null && !computer.tvSoundDone ? "warn-text" : ""),
        battery.supported ? stat(`Charges to ${battery.limit}%`, battery.kept ? "Battery, kept at start-up" : "Battery",
                                 battery.limit > 80 ? "warn-text" : "ok-text") : null,
        stat(computer.services.length === 0 ? "None" : `${computer.services.length}`, "Unneeded services on"),
        stat(status.helperAvailable ? "Installed" : "Missing", "System helper", status.helperAvailable ? "" : "warn-text"));

    // Screen and sleep
    const minutes = [15, 30, 60, 120, 0];
    fill($("#screen"), 
        selectRow({
            title: "Turn the screen off",
            options: minutes.map(m => [String(m), m === 0 ? "Never" : m < 60 ? `After ${m} minutes` : `After ${m / 60} hour${m > 60 ? "s" : ""}`]),
            value: String(choices.screenOffMinutes),
            onChange: value => set("screenOffMinutes", Number(value)),
        }),
        switchRow({ title: "Lock the screen", description: "A locked screen needs a password typed on the TV, so it's off",
                    checked: !choices.noScreenLock, onChange: on => set("noScreenLock", !on) }),
        switchRow({ title: "Sleep while plugged in", description: "Most remotes can't wake a sleeping computer, so it's off",
                    checked: !choices.noSleepOnPower, onChange: on => set("noSleepOnPower", !on) }),
        status.hasLid ? selectRow({
            title: "Closing the lid",
            options: [["0", "Keeps running while a TV is plugged in"], ["1", "Always keeps running"], ["2", "Puts it to sleep"]],
            value: String(choices.lidMode),
            onChange: value => set("lidMode", Number(value)),
        }) : null,
        status.hasLid ? switchRow({ title: "Laptop screen with a TV plugged in",
                                    description: "Off turns the laptop's own screen off while a TV is plugged in",
                                    checked: choices.laptopScreenWithTv, onChange: on => set("laptopScreenWithTv", on) }) : null,
        battery.supported ? switchRow({
            title: "Battery: stop charging at 80%",
            description: computer.batteryLimitDone ? "Already so" : `Plugged in all the time, a battery kept full wears out fastest. Now it charges to ${battery.limit}%.`,
            checked: choices.batteryLimitOn || computer.batteryLimitDone, disabled: computer.batteryLimitDone,
            onChange: on => set("batteryLimitOn", on),
        }) : null,
        switchRow({
            title: "Sound through the TV",
            description: computer.tvSound === null ? "No TV with sound is plugged into HDMI now"
                : computer.tvSoundDone ? "Already so"
                : "Plays sound on the TV over HDMI, and keeps it ready so short sounds and the start of videos aren't cut off",
            checked: computer.tvSound !== null && (choices.tvSoundOn || computer.tvSoundDone),
            disabled: computer.tvSound === null || computer.tvSoundDone,
            onChange: on => set("tvSoundOn", on),
        }),
        switchRow({ title: "Only one app plays at a time",
                    description: "Starting a video or music in one app pauses the others. From the next sign-in when set here.",
                    checked: choices.onePlayerAtATime, onChange: on => set("onePlayerAtATime", on) }),
        switchRow({ title: "Only Plasma acts on idle", description: "Stops the system's own idle timer from acting behind Plasma's back. From the next start.",
                    checked: choices.onlyPlasmaOnIdle, disabled: !status.helperAvailable, onChange: on => set("onlyPlasmaOnIdle", on) }));

    // From the couch
    fill($("#couch"), 
        switchRow({ title: "Start straight into Plasma Bigscreen",
                    description: `No sign-in screen at start-up. Anyone who turns it on is signed in as ${status.user}.`,
                    checked: choices.autologin, disabled: !status.helperAvailable, onChange: on => set("autologin", on) }),
        computer.wallet?.enabled ? switchRow({
            title: "Open saved passwords without asking",
            description: computer.walletDone ? "Already so"
                : "KDE's wallet keeps Wi-Fi and app passwords. With no password it never asks for one on the TV, but anyone using this computer can see them."
                  + (!computer.wallet.exists ? ""
                     : computer.wallet.unlocked ? " The passwords in it now move over. The old wallet is kept, and Undo brings it back."
                     : " It's locked now, so the passwords in it stay behind: open it on the TV first to move them. The old wallet is kept, and Undo brings it back."),
            checked: choices.walletOpenOn || computer.walletDone, disabled: computer.walletDone,
            onChange: on => set("walletOpenOn", on),
        }) : null,
        switchRow({ title: "Turn Bluetooth on at start-up",
                    description: computer.bluetoothOn ? "Already on" : "So Bluetooth remotes and controllers reconnect by themselves",
                    checked: choices.bluetoothAtStart, onChange: on => set("bluetoothAtStart", on) }),
        computer.keyboardPossible ? switchRow({
            title: "On-screen keyboard",
            description: computer.keyboardDone ? "Already on: the home overlay's On-screen Keyboard button opens it, and Home closes it"
                : "For typing with the remote: the home overlay's On-screen Keyboard button opens it, and Home closes it."
                  + (computer.keyboardInstalled ? "" : " KDE's Plasma Keyboard is installed for it."),
            checked: choices.keyboardOn || computer.keyboardDone,
            disabled: computer.keyboardDone || (!computer.keyboardInstalled && !status.helperAvailable),
            onChange: on => set("keyboardOn", on),
        }) : null);

    // Services and performance
    fill($("#services"), 
        ...computer.services.map(service => switchRow({
            title: `Turn off ${service.title}`, description: service.description,
            checked: choices.serviceChoices[service.id] === true, disabled: !status.helperAvailable,
            onChange: on => setIn("serviceChoices", service.id, on),
        })),
        computer.services.length === 0 ? element("p", { class: "muted small" }, "None of the services this tool knows of are on.") : null,
        computer.fileIndexingOn ? switchRow({ title: "Turn off file indexing", description: "Search inside files, which a TV doesn't need",
                                              checked: choices.fileIndexingOff, onChange: on => set("fileIndexingOff", on) }) : null,
        switchRow({ title: "Full performance while plugged in", checked: choices.performanceProfile,
                    onChange: on => set("performanceProfile", on) }));

    // Apps for the TV
    fill($("#tvapps"), 
        computer.codecsPossible ? switchRow({
            title: "Video codecs",
            description: computer.codecsMissing.length === 0 ? "Installed"
                : `Adds ${computer.codecsMissing.join(", ")} from ${computer.codecsSource}, which many videos and the media server need. Undo leaves them.`,
            badge: computer.codecsMissing.length === 0 ? "Installed" : null,
            checked: computer.codecsMissing.length === 0 || choices.codecsOn,
            disabled: computer.codecsMissing.length === 0 || !status.helperAvailable,
            onChange: on => set("codecsOn", on),
        }) : null,
        ...computer.tvApps.filter(app => !app.hidden).map(app => switchRow({
            title: app.title, description: app.description,
            badge: app.installed ? "Installed" : null,
            checked: app.installed || choices.installChoices[app.id] === true,
            disabled: app.installed || !app.available || !status.helperAvailable,
            onChange: on => setIn("installChoices", app.id, on),
        })),
        switchRow({ title: "Put them on the home screen's Favorites row", description: "The apps and services switched on here, from the next login",
                    checked: choices.addToFavorites, onChange: on => set("addToFavorites", on) }));
    fill($("#streaming"), 
        ...computer.streamingServices.map(service => switchRow({
            title: service.title, badge: service.missing ? "File taken away" : service.on ? "Tile there" : null,
            description: service.missing ? "Switch off to remove the tile." : null,
            checked: choices.streamingChoices[service.id] === true,
            disabled: service.missing ? !service.on : !computer.streamingPossible && !service.on,
            onChange: on => setIn("streamingChoices", service.id, on),
        })),
        computer.streamingServices.length > 0 ? switchRow({
            title: "Move with the remote's arrows on the websites",
            description: "The arrows move a highlight between each website's buttons and tiles, and OK clicks it (Chrome's spatial navigation). Close Chrome after a change, so it starts again with it.",
            checked: choices.remoteArrowsOn !== false,
            onChange: on => set("remoteArrowsOn", on),
        }) : null,
        computer.streamingServices.length > 0 && computer.auraPossible !== undefined ? switchRow({
            title: "Open streaming services in Aura Browser",
            description: computer.auraPossible
                ? "Aura is made for the remote. Protected video plays with Widevine from Google Chrome, which stays installed for it; without it, the tiles open in Chrome. Aura is installed if needed."
                : "Aura Browser can't be installed on this computer.",
            checked: choices.streamingInAura === true,
            disabled: !computer.auraPossible,
            onChange: on => set("streamingInAura", on),
        }) : null,
        computer.streamingServices.length > 0 && !computer.streamingPossible
            ? element("p", { class: "muted small" }, "The browser the tiles open in can't be installed here.") : null,
        element("p", { class: "muted small" }, `To add another service, put a file for it in ${computer.streamingFolder}, as BigScreen-Clean's README describes, and reload this page.`));

    const themes = computer.themes ?? [];
    const themeNow = computer.themeNow ?? "";
    const parts = { colors: "colours", wallpaper: "wallpaper", movingWallpaper: "moving wallpaper", sounds: "navigation sounds", icons: "icons" };
    const chosen = themes.find(theme => theme.id === choices.themeChoice);
    fill($("#look"),
        themes.length > 0 ? selectRow({
            title: "Theme",
            options: [[themeNow, themeNow ? `Keep ${themes.find(theme => theme.id === themeNow)?.title ?? themeNow} (in use)` : "Keep the look as it is"],
                      ...themes.filter(theme => theme.id !== themeNow).map(theme => [theme.id, theme.title])],
            value: choices.themeChoice ?? themeNow,
            onChange: value => set("themeChoice", value),
        }) : null,
        chosen && chosen.id !== themeNow ? element("p", { class: "muted small" },
            [chosen.description, `Changes the ${chosen.parts.map(part => parts[part] ?? part).join(", ")}.`].filter(Boolean).join(" ")) : null,
        element("p", { class: "muted small" }, `The wallpaper changes at once while Plasma Bigscreen runs, otherwise the next time it starts; the sounds from the next sign-in. To add a theme, put its folder in ${computer.themesFolder}, as BigScreen-Clean's README describes, and reload this page.`));

    renderApps();
    renderSummary(status.summary, status.systemActions);
}

function renderApps() {
    const filter = $("#app-filter").value.trim().toLowerCase();
    const apps = status.computer.apps.filter(app => (!tvOnly || app.tvApp)
        && (filter === "" || `${app.name} ${app.id} ${app.comment}`.toLowerCase().includes(filter)));
    fill($("#apps"), ...apps.map(app => switchRow({
        title: app.name, description: app.comment, badge: app.tvApp ? "For the TV" : null,
        checked: choices.hiddenChoices[app.id] === true,
        onChange: on => setIn("hiddenChoices", app.id, on),
    })));
    $("#apps-tv").textContent = tvOnly ? "Show all apps" : "Show only TV apps";
}

function renderSummary(lines, systemActions) {
    fill($("#summary"), ...lines.map(line => element("li", {}, line)));
    $("#admin-note").hidden = systemActions.length === 0;
    $("#apply").disabled = busy;
}

// --- Applying and undoing ------------------------------------------------------------------------

// The user's part through bigscreen-clean, then the system actions it leaves through the helper
async function run(firstArgs, input, doneArgs) {
    busy = true;
    $("#apply").disabled = true;
    $("#undo").disabled = true;
    $("#output").hidden = true;
    $("#alert").hidden = true;
    try {
        const result = await bigscreenClean(firstArgs, input);
        if (result.error) throw new Error(result.error);
        const actions = result.systemActions ?? [];
        if (actions.length > 0) {
            let output = "";
            try {
                output = await helper(actions);
            } catch (ex) {
                $("#output").textContent = ex.message ?? "";
                $("#output").hidden = !ex.message;
                showAlert(ex.problem ? errorText(ex) : "Some system changes failed. The changes for the user were made.", "warning");
                return;
            }
            $("#output").textContent = output.trim();
            $("#output").hidden = output.trim() === "";
            await bigscreenClean(doneArgs, JSON.stringify(actions));
        }
        showAlert("Done. Restart the computer to finish: the launcher, start-up and idle settings take effect then.", "success");
    } catch (ex) {
        showAlert(errorText(ex));
    } finally {
        busy = false;
        await load();
    }
}

$("#apply").addEventListener("click", () => run(["--apply", "-", "--defer-system"], JSON.stringify(choices), ["--system-done", "-"]));
$("#undo").addEventListener("click", () => {
    if (confirm("Put everything BigScreen-Clean changed back as it was?"))
        run(["--undo", "--defer-system"], null, ["--undo-done"]);
});
$("#reload").addEventListener("click", () => { $("#alert").hidden = true; load(); });
$("#alert-close").addEventListener("click", () => { $("#alert").hidden = true; });
$("#app-filter").addEventListener("input", renderApps);
$("#apps-tv").addEventListener("click", () => { tvOnly = !tvOnly; renderApps(); });

cockpit.transport.wait(async () => {
    $("#host").textContent = cockpit.transport.host === "localhost"
        ? (window.location.hostname || "this computer") : cockpit.transport.host;
    cockpit.file("/etc/hostname").read().then(name => { if (name?.trim()) $("#host").textContent = name.trim(); }).catch(() => {});
    await prepareEnviron();
    load();
});
