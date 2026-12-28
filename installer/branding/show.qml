import QtQuick 2.5

Rectangle {
    id: slide
    color: "#0B1220"
    property bool active: false
    function onActivate() { active = true }
    function onLeave() { active = false }
    Column {
        anchors.centerIn: parent
        width: parent.width * 0.84
        spacing: 16
        Rectangle {
            width: 132; height: 132; radius: 14
            color: "#111827"
            border.color: "#263244"
            border.width: 1
            anchors.horizontalCenter: parent.horizontalCenter
            Image {
                id: cat
                anchors.fill: parent
                anchors.margins: 6
                source: "file:///usr/share/oguzdows/rifki/idle.png"
                fillMode: Image.PreserveAspectFit
                sourceSize.width: 132
                sourceSize.height: 132
            }
        }
        Text {
            width: parent.width
            text: "OğuzDows 3.1 · Devrim"
            color: "#F8FAFC"
            font.pixelSize: 28
            font.bold: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
        }
        Text {
            width: parent.width
            text: "Dexora v1.0.0 telefon istemcisi · Android ve Cardputer ekosistemi\nRaspberry Pi ve PC desteği · Rıfkı kurulumda sakin kalır"
            color: "#CBD5E1"
            font.pixelSize: 15
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
        }
        Text {
            width: parent.width
            text: "Diskini ve gücü bağlı tut. Gerçek ilerlemeyi kurucudan izle;\nkurulum bittiğinde açık bir sonuç ekranı göreceksin."
            color: "#94A3B8"
            font.pixelSize: 13
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
        }
        Rectangle {
            width: 64; height: 3
            color: "#22D3EE"
            anchors.horizontalCenter: parent.horizontalCenter
        }
    }
}
