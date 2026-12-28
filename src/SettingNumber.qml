import QtQuick

SettingLine {
    id: number
    property string key: ""
    property int step: 1
    IconBtn {
        glyph: "minus"
        size: 14
        tip: qsTr("Less")
        onClicked: backend.settings[number.key] = backend.settings[number.key] - number.step
    }
    Field {
        width: 78
        horizontalAlignment: Text.AlignHCenter
        text: backend.settings[number.key]
        validator: IntValidator {}
        onEditingFinished: {
            backend.settings[number.key] = parseInt(text) || 0;
            text = Qt.binding(() => backend.settings[number.key]);
        }
    }
    IconBtn {
        glyph: "plus"
        size: 14
        tip: qsTr("More")
        onClicked: backend.settings[number.key] = backend.settings[number.key] + number.step
    }
}
