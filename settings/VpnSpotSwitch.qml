import QtQuick 2.0
import Sailfish.Silica 1.0
import com.jolla.settings 1.0
import com.jolla.settings.system 1.0

SettingsToggle {
    name: qsTr("VPN hotspot")
    icon.source: "image://theme/icon-m-wlan"
    enabled: false
    checked: false
    active: false
}
