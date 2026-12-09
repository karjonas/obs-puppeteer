// Copyright (C) 2026 Jonas Karlsson
// SPDX-License-Identifier: GPL-3.0-or-later

import QtCore
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import OBSPuppeteer

Item {
    id: root
    required property ObsClient obs

    // The last address that worked, taken from the client so command-line
    // connections are remembered too. Passwords are kept by PasswordStore, and
    // only for addresses connected to from this form with the box ticked.
    Settings {
        id: saved
        category: "connection"

        property string host: "localhost"
        property int port: 4455
        property bool remember: true
        property bool rememberPassword: false
        // Previous addresses, most recent first, as "host:port" strings.
        property var recent: []
    }

    // What is stored, exposed for the tests.
    readonly property string rememberedHost: saved.host
    readonly property int rememberedPort: saved.port
    readonly property var rememberedRecent: saved.recent || []

    readonly property int maxRecent: 6

    readonly property var recentConnections: (saved.recent || []).map(function (entry) {
        // Split on the last colon so IPv6 literals work.
        const separator = entry.lastIndexOf(":")
        return {
            host: separator < 0 ? entry : entry.substring(0, separator),
            port: separator < 0 ? 4455 : (parseInt(entry.substring(separator + 1), 10) || 4455)
        }
    })

    function forgetConnections() {
        saved.host = "localhost"
        saved.port = 4455
        saved.recent = []
        PasswordStore.removeAll()
    }

    // Removes one remembered address. If it's also the stored last address, that
    // goes back to the default too.
    function forgetConnection(host, port) {
        const entry = host + ":" + port
        saved.recent = (saved.recent || []).filter(function (existing) { return existing !== entry })
        PasswordStore.remove(host, port)
        if (saved.host === host && saved.port === port) {
            saved.host = "localhost"
            saved.port = 4455
        }
    }

    // Runs `change` without disturbing what the form shows: the fields follow the
    // stored address, but forgetting it shouldn't overwrite what's typed.
    function keepingFields(change) {
        const host = hostField.editText
        const port = portField.text
        change()
        hostField.editText = host
        portField.text = port
    }

    function rememberConnection(host, port) {
        const entry = host + ":" + port
        const kept = (saved.recent || []).filter(function (existing) { return existing !== entry })
        kept.unshift(entry)
        saved.recent = kept.slice(0, root.maxRecent)
    }

    // Marks which remembered addresses are reachable.
    ConnectionProbe {
        id: probe
    }

    function refreshReachability() {
        probe.check(root.recentConnections)
    }

    // What the last Connect press sent, so the password can be saved once OBS
    // accepts it. Null for command-line connections, whose password isn't saved.
    property var attempt: null

    // Fills the password field with the one saved for an address, if there is
    // one. Only into an empty field or one filled this way, never over typing.
    // The "host:port" it was filled in for, or empty when it wasn't.
    property string passwordFilledInFor: ""

    function formAddress() {
        return hostField.editText + ":" + (parseInt(portField.text, 10) || 4455)
    }

    // A filled-in password belongs to one address: once the form shows another,
    // it goes, so it is never sent to (or saved for) a different OBS.
    function dropFilledInPasswordIfMoved() {
        if (root.passwordFilledInFor !== "" && root.passwordFilledInFor !== root.formAddress()) {
            passwordField.text = ""
            root.passwordFilledInFor = ""
        }
    }

    function fillInPassword(host, port) {
        root.dropFilledInPasswordIfMoved()
        if (passwordField.text.length === 0 && PasswordStore.has(host, port))
            PasswordStore.load(host, port)
    }

    Connections {
        target: PasswordStore

        function onLoaded(host, port, password) {
            // The form may have moved on to another address meanwhile.
            if (host + ":" + port !== root.formAddress())
                return
            if (passwordField.text.length > 0 && root.passwordFilledInFor === "")
                return
            passwordField.text = password
            root.passwordFilledInFor = host + ":" + port
        }
    }

    // The password for the remembered address. Asks the keychain only if a
    // password was saved for it.
    Component.onCompleted: {
        root.refreshReachability()
        root.fillInPassword(saved.host, saved.port)
    }

    // Re-probe when the form comes back after a disconnect or failed attempt.
    onVisibleChanged: if (visible) root.refreshReachability()

    Connections {
        target: root.obs

        function onConnectionStateChanged() {
            if (root.obs.connectionState !== ObsClient.Authenticated)
                return

            // Unticked, nothing new is saved; what's already saved stays.
            if (saved.remember) {
                saved.host = root.obs.host
                saved.port = root.obs.port
                root.rememberConnection(root.obs.host, root.obs.port)
            }

            // The password, once OBS has accepted it. Reconnects after a drop
            // don't save it again. Connecting with the password box unticked, or
            // with no password, forgets any saved for that address.
            const attempt = root.attempt
            root.attempt = null
            if (saved.remember && attempt !== null
                    && attempt.host === root.obs.host && attempt.port === root.obs.port) {
                if (saved.rememberPassword && attempt.password.length > 0)
                    PasswordStore.save(attempt.host, attempt.port, attempt.password)
                else
                    PasswordStore.remove(attempt.host, attempt.port)
            }
        }
    }

    function tryConnect() {
        if (!connectButton.enabled)
            return
        const port = parseInt(portField.text, 10) || 4455
        root.attempt = { host: hostField.editText, port: port, password: passwordField.text }
        root.obs.connectToObs(hostField.editText, port, passwordField.text)
    }

    ColumnLayout {
        id: form
        anchors.centerIn: parent
        width: Math.min(parent.width - 48, 340)
        spacing: 16

        // The logo carries its own background in the window colour.
        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            spacing: Theme.spacingLarge

            Image {
                objectName: "logo"
                source: Icons.app
                sourceSize.width: 56
                sourceSize.height: 56
                Layout.alignment: Qt.AlignVCenter
            }

            Label {
                text: qsTr("OBS Puppeteer")
                font.pixelSize: 24
                font.bold: true
                Layout.alignment: Qt.AlignVCenter
            }
        }

        // The version, for bug reports, and the way into the About dialog.
        Label {
            objectName: "versionLabel"
            text: qsTr("version %1").arg(Qt.application.version)
                  + " · <a href=\"about\">" + qsTr("About") + "</a>"
            textFormat: Text.StyledText
            color: Theme.textMuted
            linkColor: Theme.primaryLighter
            font.pixelSize: Theme.fontSmall
            Layout.alignment: Qt.AlignHCenter
            Layout.bottomMargin: Theme.padding
            onLinkActivated: aboutDialog.open()

            HoverHandler {
                cursorShape: parent.hoveredLink !== "" ? Qt.PointingHandCursor : Qt.ArrowCursor
            }
        }

        ObsHostField {
            id: hostField
            objectName: "hostField"
            Layout.fillWidth: true
            model: root.recentConnections
            reachable: probe.reachable

            // A Binding, because the combo box rewrites editText when its model changes.
            Binding on editText {
                value: saved.host
            }

            // Picking a previous address restores its port and saved password too.
            onActivated: function (index) {
                const entry = root.recentConnections[index]
                portField.text = entry.port
                root.fillInPassword(entry.host, entry.port)
            }
            onAccepted: root.tryConnect()
            onEditTextChanged: root.dropFilledInPasswordIfMoved()
            onRemoveRequested: function (index) {
                const entry = root.recentConnections[index]
                root.keepingFields(function () { root.forgetConnection(entry.host, entry.port) })
            }
        }

        TextField {
            id: portField
            objectName: "portField"
            Layout.fillWidth: true
            placeholderText: qsTr("Port")
            text: saved.port
            inputMethodHints: Qt.ImhDigitsOnly
            onAccepted: root.tryConnect()
            onTextChanged: root.dropFilledInPasswordIfMoved()
        }

        TextField {
            id: passwordField
            objectName: "passwordField"
            Layout.fillWidth: true
            placeholderText: qsTr("Password (leave blank if disabled)")
            echoMode: TextInput.Password
            onAccepted: root.tryConnect()
            // Typed over, it's the user's own and stays.
            onTextEdited: root.passwordFilledInFor = ""
        }

        // Left-aligned in a centred column, so the two boxes line up.
        ColumnLayout {
            Layout.alignment: Qt.AlignHCenter
            spacing: 0

            CheckBox {
                objectName: "rememberCheckBox"
                text: qsTr("Remember this address")
                checked: saved.remember
                onToggled: saved.remember = checked
            }

            RowLayout {
                spacing: 0

                // Needs the address remembered: the password is filled in when
                // the address is picked again. Says so when there's no keychain,
                // since the password then goes in the settings file as it is.
                CheckBox {
                    id: rememberPasswordBox
                    objectName: "rememberPasswordCheckBox"
                    text: PasswordStore.secure ? qsTr("Remember password")
                                               : qsTr("Remember password (unencrypted)")
                    enabled: saved.remember
                    checked: saved.rememberPassword
                    onToggled: saved.rememberPassword = checked
                }

                // Where the password goes and when, for whoever wants to know:
                // most never will, so it waits behind an (i) rather than taking
                // a line. Hover to read it, or click to keep it open. Without a
                // keychain the warning under the form says it all instead.
                ToolButton {
                    id: keychainInfo
                    objectName: "keychainInfo"
                    visible: PasswordStore.secure
                    checkable: true
                    padding: 4
                    // Up against the label: the box's own right padding is
                    // gap enough.
                    Layout.leftMargin: -rememberPasswordBox.rightPadding
                    icon.source: Icons.info
                    icon.width: 14
                    icon.height: 14
                    icon.color: hovered || checked ? Theme.text : Theme.textMuted
                    readonly property string info: qsTr("Stored in %1, not in the settings file. It's saved once OBS accepts it and filled in when you pick this address again. Connecting with the box unticked, or forgetting the address, removes it.")
                                                   .arg(PasswordStore.keychainName)
                    Accessible.name: qsTr("Where the password is stored")
                    Accessible.description: info
                    onActiveFocusChanged: if (!activeFocus) checked = false
                    background: null

                    // Solid and in the panels' colours, unlike the stock tooltip,
                    // which is see-through and reads badly over the fields for
                    // anything longer than a word or two. Just above the (i),
                    // the width of the form and lined up with it.
                    ToolTip {
                        id: keychainInfoTip
                        objectName: "keychainInfoTip"
                        visible: keychainInfo.hovered || keychainInfo.checked
                        delay: keychainInfo.checked ? 0 : 300
                        width: form.width
                        y: -height - 4
                        onAboutToShow: x = keychainInfo.mapFromItem(form, 0, 0).x
                        padding: Theme.padding
                        contentItem: Label {
                            text: keychainInfo.info
                            wrapMode: Text.Wrap
                            color: Theme.text
                            font.pixelSize: Theme.fontSmall
                            lineHeight: 1.15
                        }
                        background: Rectangle {
                            color: Theme.bgBase
                            border.color: Theme.border
                            radius: Theme.radius
                        }
                    }
                }
            }
        }

        // Why it's unencrypted and how to fix that, under the box rather than in
        // a tooltip that's easy to miss. The full width of the form, since it's
        // long. Shown ticked or not, so ticking the box doesn't move the form.
        Label {
            objectName: "unencryptedNote"
            Layout.fillWidth: true
            Layout.topMargin: -8
            visible: !PasswordStore.secure
            text: qsTr("No system keyring was found, so the password would be saved as plain text in %1. Install and run GNOME Keyring, KWallet or another Secret Service keyring to keep it encrypted.")
                  .arg(PasswordStore.settingsLocation)
            color: Theme.warning
            font.pixelSize: Theme.fontSmall
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            opacity: rememberPasswordBox.enabled ? 1 : 0.5
        }

        ObsButton {
            id: connectButton
            Layout.fillWidth: true
            // Automatic retries don't count as connecting: the button stays
            // usable so another address can be tried meanwhile.
            readonly property bool connecting: root.obs.connectionState === ObsClient.Connecting
                                               && !root.obs.reconnecting
            text: connecting ? qsTr("Connecting…") : qsTr("Connect")
            enabled: !connecting && hostField.editText.length > 0
            onClicked: root.tryConnect()
        }
    }

    // Below the form rather than in it, so the error appearing or clearing (as it
    // does on each attempt) doesn't re-centre the form and make it jump.
    Label {
        objectName: "connectionError"
        anchors.top: form.bottom
        anchors.topMargin: 24
        anchors.horizontalCenter: form.horizontalCenter
        width: form.width
        visible: text.length > 0
        // A keychain error is shown only until the next attempt.
        text: root.obs.lastError.length > 0 ? root.obs.lastError : root.passwordError
        color: Theme.danger
        wrapMode: Text.WordWrap
        horizontalAlignment: Text.AlignHCenter
    }

    // Saving happens as the form hides, so the error waits here for when it's
    // next shown. Cleared by the next attempt.
    property string passwordError: ""

    Connections {
        target: PasswordStore

        function onFailed(message) {
            root.passwordError = message
        }
    }

    Connections {
        target: root.obs

        function onConnectionStateChanged() {
            if (root.obs.connectionState === ObsClient.Connecting)
                root.passwordError = ""
        }
    }

    AboutDialog {
        id: aboutDialog
    }
}
