// SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
// SPDX-License-Identifier: GPL-2.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

import org.kde.kirigami as Kirigami
import org.kde.bigscreen.ui as BigscreenUI

import io.github.plankstream.bigscreenclean

StepPage {
    id: root

    // "review", "working", "uninstall" (the list is shown), "done"
    property string stage: "review"
    property string error: ""
    property string details: ""
    property var packages: []

    step: 7
    heading: stage === "done" ? i18n("All set") : i18n("Check and apply")
    explanation: {
        switch (stage) {
        case "working": return i18n("Making the changes…");
        case "uninstall": return i18n("Uninstalling removes these packages, as the package manager lists them:");
        case "done": return root.error.length > 0 ? root.error : i18n("Restart the computer to finish: the launcher, start-up and idle settings take effect then.");
        default: return System.helperAvailable && Plan.systemActions().length > 0
                 ? i18n("These changes will be made. The system ones ask for the administrator password once.")
                 : i18n("These changes will be made.");
        }
    }
    nextText: {
        switch (stage) {
        case "uninstall": return i18n("Uninstall");
        case "done": return i18n("Restart now");
        default: return i18n("Apply");
        }
    }
    nextIcon: stage === "done" ? "system-reboot" : stage === "uninstall" ? "edit-delete" : "dialog-ok-apply"
    nextEnabled: stage !== "working"

    BigscreenUI.BackHandler.enabled: visible && stage !== "working"

    T.StackView.onActivated: nextButton.forceActiveFocus()

    onNext: {
        switch (stage) {
        case "review":
            stage = "working";
            Plan.apply((error, output) => {
                root.error = error;
                root.details = output;
                if (error.length === 0 && Plan.uninstallHidden && Plan.hiddenApps().length > 0) {
                    Plan.previewUninstall((previewError, preview, packages) => {
                        if (previewError.length > 0) {
                            root.error = previewError;
                            root.stage = "done";
                            return;
                        }
                        root.details = preview;
                        root.packages = packages;
                        root.stage = "uninstall";
                        root.nextButton.forceActiveFocus();
                    });
                    return;
                }
                root.stage = "done";
                root.nextButton.forceActiveFocus();
            });
            break;
        case "uninstall":
            stage = "working";
            Plan.uninstall(packages, (error, output) => {
                root.error = error;
                root.details = output;
                root.stage = "done";
                root.nextButton.forceActiveFocus();
            });
            break;
        case "done":
            System.run("systemctl", ["reboot"], () => {});
            break;
        }
    }

    Repeater {
        model: root.stage === "review" ? Plan.summary() : []

        BigscreenUI.TextDelegate {
            smallDescription: false
            required property string modelData

            Layout.fillWidth: true
            icon.name: "checkmark"
            text: modelData
            textItem.wrapMode: Text.Wrap
            textItem.elide: Text.ElideNone
        }
    }

    BigscreenUI.BusyIndicator {
        visible: root.stage === "working"
        running: visible
    }

    // The package manager's list, or what went wrong
    BigscreenUI.Label {
        Layout.fillWidth: true
        visible: (root.stage === "uninstall" || root.error.length > 0) && root.details.length > 0
        text: root.details.trim()
        type: BigscreenUI.Label.Small
        font.family: "monospace"
        wrapMode: Text.Wrap
    }

    BigscreenUI.ButtonDelegate {
        smallDescription: false
        Layout.fillWidth: true
        visible: root.stage === "uninstall"
        icon.name: "go-next-skip"
        text: i18n("Skip uninstalling")
        description: i18n("Keep the apps installed; they stay hidden from the TV launcher")
        onClicked: {
            root.stage = "done";
            root.nextButton.forceActiveFocus();
        }
    }

    BigscreenUI.ButtonDelegate {
        smallDescription: false
        Layout.fillWidth: true
        visible: root.stage === "done"
        icon.name: "window-close"
        text: i18n("Close")
        description: i18n("Restart later")
        onClicked: Qt.quit()
    }
}
