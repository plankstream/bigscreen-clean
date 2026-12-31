/*
    SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

// The picture comes from a BigScreen-Clean theme; here it can only be kept still
Kirigami.FormLayout {
    id: root

    property alias cfg_Still: still.checked

    QQC2.Label {
        Kirigami.FormData.label: i18nd("bigscreen-clean", "Picture:")
        text: i18nd("bigscreen-clean", "Chosen with a theme in BigScreen-Clean")
    }

    QQC2.CheckBox {
        id: still
        text: i18nd("bigscreen-clean", "Keep the picture still")
    }
}
