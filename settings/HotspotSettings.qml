import QtQuick 2.0
import Sailfish.Silica 1.0

Page {
    id: page
    objectName: "vpnSpotSettings"
    property var backend
    property bool passwordEdited: false
    property string passwordHint: ""
    Component.onCompleted: {
        ssid.text = backend.snapshot.settings.ssid
        subnet.text = backend.snapshot.settings.subnet
        backend.readPassword(function(value) {
            if (!page.passwordEdited) {
                password.text = value
                page.passwordEdited = false
            }
            if (!value && backend.snapshot.settings.hasPassword)
                page.passwordHint = qsTr("Only the key was saved by the earlier version. Enter the password once to make it viewable.")
        }, function() {
            page.passwordHint = qsTr("Could not read the saved password. You can enter a replacement.")
        })
    }
    SilicaFlickable {
        anchors.fill: parent
        contentHeight: content.height + Theme.paddingLarge
        Column {
            id: content
            width: parent.width
            PageHeader { title: qsTr("Hotspot settings") }
            TextField {
                id: ssid
                width: parent.width
                enabled: backend.editable
                label: qsTr("Hotspot name")
                placeholderText: label
            }
            TextField {
                id: subnet
                width: parent.width
                enabled: backend.editable
                label: qsTr("Private IPv4 network (/24)")
                placeholderText: "172.27.43.0/24"
                inputMethodHints: Qt.ImhNoPredictiveText
            }
            PasswordField {
                id: password
                width: parent.width
                readOnly: !backend.connected || backend.pending
                labelVisible: false
                placeholderText: ""
                onTextChanged: page.passwordEdited = true
                showEchoModeToggle: true
                passwordEchoMode: TextInput.Password
                inputMethodHints: Qt.ImhHiddenText | Qt.ImhNoPredictiveText
            }
            Label {
                x: password.textLeftMargin
                width: parent.width - 2*x
                text: qsTr("Hotspot password")
                color: Theme.secondaryColor
                font.pixelSize: Theme.fontSizeExtraSmall
            }
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2*x
                text: page.passwordHint
                wrapMode: Text.Wrap
                visible: text.length > 0 && !page.passwordEdited
                font.pixelSize: Theme.fontSizeSmall
            }
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2*x
                visible: backend.connected && !backend.editable && page.passwordEdited
                text: qsTr("The new password applies the next time VPNspot starts.")
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeSmall
            }
            TextSwitch {
                text: qsTr("Kill switch")
                description: qsTr("Always on. Sharing stops if the selected VPN is lost.")
                checked: true
                enabled: false
            }
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2*x
                wrapMode: Text.Wrap
                text: backend.errorText
                visible: text.length > 0
            }
            Button {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("Save")
                enabled: backend.editable || (backend.connected && !backend.pending &&
                                              backend.snapshot.state === "running" && page.passwordEdited)
                onClicked: {
                    var changes = backend.editable ? {ssid: ssid.text, subnet: subnet.text} : {}
                    if (page.passwordEdited) changes.password = password.text
                    backend.configure(changes, function() { password.text = ""; pageStack.pop() })
                }
            }
            ValueButton {
                label: qsTr("Application log")
                value: qsTr("View")
                onClicked: pageStack.push(logPage)
            }
        }
        VerticalScrollDecorator {}
    }
    Component {
        id: logPage
        Page {
            SilicaFlickable {
                anchors.fill: parent
                contentHeight: logContent.height
                Column {
                    id: logContent
                    width: parent.width
                    PageHeader { title: qsTr("Hotspot log") }
                    Label {
                        x: Theme.horizontalPageMargin
                        width: parent.width - 2*x
                        wrapMode: Text.WrapAnywhere
                        textFormat: Text.PlainText
                        font.pixelSize: Theme.fontSizeSmall
                        text: backend.snapshot.log.join("\n") || qsTr("No events yet.")
                    }
                }
                VerticalScrollDecorator {}
            }
        }
    }
}
