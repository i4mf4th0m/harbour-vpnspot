import QtQuick 2.0
import Sailfish.Silica 1.0

Page {
    id: page
    objectName: "vpnSpotMain"
    readonly property var controller: backend
    HotspotController { id: backend }
    Timer {
        interval: 3000
        repeat: true
        running: Qt.application.active
        triggeredOnStart: true
        onTriggered: backend.refresh()
    }

    readonly property var cfg: backend.snapshot.settings
    readonly property var selected: {
        var profiles = backend.snapshot.profiles
        for (var i = 0; i < profiles.length; i++)
            if (profiles[i].path === cfg.profile) return profiles[i]
        return null
    }
    readonly property bool sharing: ["starting", "running", "stopping"].indexOf(backend.snapshot.state) !== -1

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: content.height + Theme.paddingLarge
        PullDownMenu {
            MenuItem {
                text: qsTr("Settings")
                enabled: backend.connected
                onClicked: pageStack.push(Qt.resolvedUrl("HotspotSettings.qml"), {backend: backend})
            }
        }
        Column {
            id: content
            width: parent.width
            PageHeader { title: qsTr("VPN hotspot") }
            ValueButton {
                label: qsTr("Selected VPN")
                value: page.selected ? page.selected.name : qsTr("Select a VPN")
                enabled: backend.editable
                onClicked: pageStack.push(vpnPicker)
            }
            Slider {
                width: parent.width
                enabled: backend.editable
                minimumValue: 0
                maximumValue: 24
                stepSize: 1
                value: page.cfg.hours || 0
                valueText: sliderValue ? qsTr("%1 h").arg(sliderValue) : qsTr("No limit")
                label: qsTr("Hotspot time limit")
                onReleased: backend.configure({hours: Math.round(sliderValue)})
            }
            ComboBox {
                label: qsTr("Share via")
                enabled: backend.editable
                menu: ContextMenu {
                    MenuItem { text: qsTr("Wi-Fi") }
                    MenuItem { text: qsTr("Bluetooth"); enabled: false }
                    MenuItem { text: qsTr("Ethernet"); enabled: false }
                    MenuItem { text: qsTr("USB"); enabled: false }
                }
            }
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2*x
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: {
                    if (!backend.connected) return qsTr("Hotspot service unavailable.")
                    switch (backend.snapshot.state) {
                    case "running": return qsTr("VPNspot active on %1, %2").arg(page.cfg.ssid).arg(page.cfg.subnet)
                    case "starting": return qsTr("Starting…")
                    case "stopping": return qsTr("Stopping…")
                    case "error": return qsTr("Sharing failed. See Settings → Log.")
                    }
                    return qsTr("VPNspot inactive")
                }
            }
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2*x
                wrapMode: Text.Wrap
                visible: text.length > 0
                text: backend.errorText || backend.snapshot.warning ||
                      (backend.editable && !page.cfg.hasPassword ? qsTr("Set a hotspot password in Settings.") :
                       backend.editable && page.selected && !page.selected.ready ? qsTr("Connect this VPN in Sailfish settings first.") : "")
            }
            Button {
                anchors.horizontalCenter: parent.horizontalCenter
                text: page.sharing ? qsTr("Disable VPNspot") : qsTr("Enable VPNspot")
                enabled: backend.connected && !backend.pending && backend.snapshot.state !== "stopping" &&
                         (page.sharing || (page.selected !== null && page.selected.ready && page.cfg.hasPassword))
                onClicked: backend.request(page.sharing ? "Stop" : "Start", [])
            }
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2*x
                text: qsTr("Connected clients")
                color: Theme.highlightColor
            }
            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2*x
                text: backend.snapshot.clients.length ? qsTr("Client") : qsTr("None")
                color: Theme.secondaryColor
                font.pixelSize: Theme.fontSizeSmall
            }
            Repeater {
                model: backend.snapshot.clients
                delegate: Label {
                    x: Theme.horizontalPageMargin
                    width: parent.width - 2*x
                    text: modelData
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    font.pixelSize: Theme.fontSizeSmall
                }
            }
        }
        VerticalScrollDecorator {}
    }
    Component {
        id: vpnPicker
        Page {
            SilicaListView {
                anchors.fill: parent
                header: PageHeader { title: qsTr("Select a VPN") }
                model: backend.snapshot.profiles
                delegate: BackgroundItem {
                    width: ListView.view.width
                    enabled: backend.editable
                    Label {
                        x: Theme.horizontalPageMargin
                        width: parent.width - 2*x
                        anchors.verticalCenter: parent.verticalCenter
                        truncationMode: TruncationMode.Fade
                        text: modelData.name + (modelData.ready ? qsTr(" (connected)") : "")
                        color: modelData.path === page.cfg.profile ? Theme.highlightColor : Theme.primaryColor
                    }
                    onClicked: backend.configure({profile: modelData.path}, function() { pageStack.pop() })
                }
                ViewPlaceholder {
                    enabled: backend.snapshot.profiles.length === 0
                    text: backend.snapshot.warning || qsTr("No VPN profiles configured")
                }
                VerticalScrollDecorator {}
            }
        }
    }
}
