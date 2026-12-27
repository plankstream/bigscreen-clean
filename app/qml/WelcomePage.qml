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

    heading: i18n("Get this computer ready for the TV")
    explanation: i18n("A few steps to let Plasma Bigscreen decide when the screen turns off, set things up for the couch, turn off what a TV doesn't need, tidy the app launcher and add apps made for the TV. Nothing changes until the last step, and everything can be undone.")
    nextText: i18n("Start")
    nextIcon: "go-next"
    nextEnabled: Plan.loaded

    onNext: root.window.nextStep(root.window.screenPageComponent)

    T.StackView.onActivated: nextButton.forceActiveFocus()
    Component.onCompleted: nextButton.forceActiveFocus()

    BigscreenUI.TextDelegate {
        smallDescription: false
        Layout.fillWidth: true
        visible: !System.bigscreenSession
        icon.name: "dialog-information"
        text: i18n("This is the desktop session")
        description: i18n("These settings are for Plasma Bigscreen and take effect there. Services and apps change for both.")
    }

    BigscreenUI.TextDelegate {
        smallDescription: false
        Layout.fillWidth: true
        visible: !System.helperAvailable
        icon.name: "dialog-warning"
        text: i18n("System changes aren't available")
        description: i18n("The system part isn't installed, so services and start-up can't be changed. The rest still works.")
    }

    BigscreenUI.ComboBoxDelegate {
        smallDescription: false
        id: languageDelegate

        // The system's language first, then each language there's a translation for
        readonly property var choices: [{ code: "", name: i18nc("@item:inlistbox language", "System language") }].concat(Translations.languages)

        Layout.fillWidth: true
        text: i18n("Language")
        icon.name: "preferences-desktop-locale"
        model: choices
        textRole: "name"
        valueRole: "code"
        currentIndex: Math.max(0, choices.findIndex(choice => choice.code === Translations.language))
        descriptionItem.text: i18n("To add a language, put its translation (such as de.po) in %1 and restart BigScreen-Clean.", Translations.folder)

        onActivated: index => Translations.language = choices[index].code
    }

    BigscreenUI.ButtonDelegate {
        smallDescription: false
        Layout.fillWidth: true
        visible: Translations.restartNeeded
        icon.name: "view-refresh"
        text: i18n("Restart to change the language")
        onClicked: Translations.restart()
    }

    BigscreenUI.ButtonDelegate {
        smallDescription: false
        id: undoDelegate

        Layout.fillWidth: true
        visible: Plan.canUndo
        icon.name: "edit-undo"
        text: i18n("Undo all changes")
        description: Plan.record ? i18n("Put back everything BigScreen-Clean changed on %1", new Date(Plan.record.date).toLocaleString(Qt.locale(), Locale.ShortFormat)) : ""
        onClicked: undoDialog.open()
    }

    BigscreenUI.ButtonDelegate {
        smallDescription: false
        Layout.fillWidth: true
        icon.name: "window-close"
        text: i18n("Not now")
        description: i18n("Close. BigScreen-Clean is in the app launcher whenever you want it.")
        onClicked: Qt.quit()
    }

    BigscreenUI.Dialog {
        id: undoDialog

        title: i18n("Undo all changes?")
        standardButtons: T.Dialog.Ok | T.Dialog.Cancel
        openFocusItem: standardButton(T.Dialog.Cancel)
        onAccepted: {
            undoStatus.text = i18n("Undoing…");
            Plan.undo((error, output) => {
                undoStatus.text = error.length > 0 ? error : i18n("Everything is back as it was. Restart the computer to finish.");
            });
        }
        onClosed: undoDelegate.forceActiveFocus()

        BigscreenUI.Label {
            width: parent.width
            text: i18n("Settings, services, start-up and apps go back to how they were. System changes ask for the password.")
            wrapMode: Text.Wrap
        }

        Component.onCompleted: standardButton(T.Dialog.Ok).text = i18n("Undo")
    }

    BigscreenUI.Label {
        id: undoStatus

        Layout.fillWidth: true
        visible: text.length > 0
        wrapMode: Text.Wrap
    }
}
