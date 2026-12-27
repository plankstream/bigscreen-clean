// SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
// SPDX-License-Identifier: GPL-2.0-or-later

import QtQuick

import io.github.plankstream.bigscreenclean

// The command line: the same plan as the pages, without a window, for scripts and other front ends such
// as a Cockpit page. Prints one JSON object and leaves once every command it started has finished.
QtObject {
    id: root

    // "status", "apply", "system-done", "undo", "undo-done"
    required property string mode
    // JSON: choices for status and apply, a list of actions for system-done
    required property string input
    // Leave the system actions to the caller, printing them, rather than asking for the password here
    required property bool deferSystem

    property bool __started: false
    property var __result: null

    function start(): void {
        if (__started || !Plan.loaded) {
            return;
        }
        __started = true;
        let input = null;
        try {
            input = root.input.length > 0 ? JSON.parse(root.input) : null;
        } catch (error) {
            finish({ error: "The input isn't JSON: " + error });
            return;
        }

        switch (mode) {
        case "status":
            if (input) Plan.setChoices(input);
            finish(Plan.status());
            return;
        case "apply": {
            if (input) Plan.setChoices(input);
            const actions = Plan.applyUser();
            runSystem(actions, () => Plan.systemDone(actions));
            return;
        }
        case "system-done":
            if (!Array.isArray(input)) {
                finish({ error: "Give the actions that were done, as a JSON list." });
                return;
            }
            Plan.systemDone(input);
            finish({ error: "" });
            return;
        case "undo": {
            if (!Plan.canUndo) {
                finish({ error: "", systemActions: [] });
                return;
            }
            const actions = Plan.undoUser();
            if (actions.length === 0) {
                Plan.undoDone();
            }
            runSystem(actions, () => Plan.undoDone());
            return;
        }
        case "undo-done":
            Plan.undoDone();
            finish({ error: "" });
            return;
        }
        finish({ error: "Unknown mode " + mode });
    }

    // The system actions: printed for the caller to do, or done here through the password prompt
    function runSystem(actions: var, done: var): void {
        if (actions.length === 0 || deferSystem) {
            finish({ error: "", systemActions: actions });
            return;
        }
        if (!System.helperAvailable) {
            finish({ error: "The system part of BigScreen-Clean isn't installed.", systemActions: actions });
            return;
        }
        System.runPrivileged(actions, (code, output) => {
            if (code === 0) {
                done();
            }
            finish({ error: code === 0 ? "" : "The system changes failed.", output: output, systemActions: [] });
        });
    }

    function finish(result: var): void {
        // A wallet that couldn't be made is told of with the rest
        if (mode === "apply" && Plan.walletError.length > 0) {
            result.error = [Plan.walletError, result.error ?? ""].filter(e => e.length > 0).join("\n");
        }
        __result = result;
        leaveWhenIdle();
    }

    // Commands started along the way, such as restarting the sound service, finish first
    function leaveWhenIdle(): void {
        if (__result === null || System.running > 0) {
            return;
        }
        System.print(JSON.stringify(__result, null, 2));
        Qt.exit(__result.error && __result.error.length > 0 ? 1 : 0);
        __result = null;
    }

    property Connections plan: Connections {
        target: Plan
        function onLoadedChanged(): void {
            root.start();
        }
    }
    property Connections system: Connections {
        target: System
        function onRunningChanged(): void {
            root.leaveWhenIdle();
        }
    }

    Component.onCompleted: {
        Plan.load();
        start();
    }
}
