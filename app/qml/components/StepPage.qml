// SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
// SPDX-License-Identifier: GPL-2.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

import org.kde.kirigami as Kirigami
import org.kde.bigscreen.ui as BigscreenUI

// One step of the guide: its number, a title and explanation, the choices, and a Next button.
// The remote's Back button goes to the step before.
BigscreenUI.ScrollablePage {
    id: root

    readonly property T.ApplicationWindow window: T.ApplicationWindow.window

    property int step: 0
    property int steps: 5
    property string heading
    property string explanation
    property alias nextText: nextButton.text
    property alias nextIcon: nextButton.icon.name
    property bool nextEnabled: true
    property alias nextButton: nextButton
    // The choices, between the explanation and the Next button
    default property alias content: body.data

    signal next()

    background: BigscreenUI.AmbientBackground {}

    BigscreenUI.BackHandler.enabled: visible && T.StackView.index > 0
    BigscreenUI.BackHandler.onActivated: T.StackView.view.pop()

    ColumnLayout {
        spacing: Kirigami.Units.smallSpacing

        BigscreenUI.KeyNavigationGroup.orientation: Qt.Vertical

        BigscreenUI.Label {
            Layout.fillWidth: true
            visible: root.step > 0
            text: i18nc("@info step of the guide", "Step %1 of %2", root.step, root.steps)
            color: Kirigami.Theme.disabledTextColor
        }
        BigscreenUI.Label {
            Layout.fillWidth: true
            text: root.heading
            type: BigscreenUI.Label.Section
            wrapMode: Text.Wrap
        }
        BigscreenUI.Label {
            Layout.fillWidth: true
            Layout.bottomMargin: Kirigami.Units.largeSpacing
            visible: text.length > 0
            text: root.explanation
            color: Kirigami.Theme.disabledTextColor
            wrapMode: Text.Wrap
        }

        ColumnLayout {
            id: body

            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
        }

        BigscreenUI.Button {
            id: nextButton

            Layout.topMargin: Kirigami.Units.gridUnit
            text: i18n("Next")
            icon.name: "go-next"
            enabled: root.nextEnabled
            onClicked: root.next()
        }
        BigscreenUI.Label {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.smallSpacing
            visible: root.T.StackView.index > 0
            text: i18n("Press Back on the remote for the step before.")
            type: BigscreenUI.Label.Small
            color: Kirigami.Theme.disabledTextColor
        }
    }
}
