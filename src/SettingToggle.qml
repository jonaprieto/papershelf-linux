import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

SettingLine {
    id: toggle
    property string key: ""
    Switch {
        objectName: "toggle-" + toggle.key
        implicitHeight: 30
        focusPolicy: Qt.NoFocus
        Accessible.name: toggle.text
        checked: backend.settings[toggle.key]
        onToggled: backend.settings[toggle.key] = checked
    }
}
