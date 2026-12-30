import QtQuick 2.5

Rectangle {
    id: slide
    color: "#FAF6EE"
    property bool active: false
    function onActivate() { active = true }
    function onLeave() { active = false }
    Column {
        anchors.centerIn: parent
        width: parent.width * 0.84
        spacing: 16
        Rectangle {
            width: 132; height: 132; radius: 14
            color: "#FFFFFF"
            border.color: "#E3DAC8"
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
            color: "#262019"
            font.pixelSize: 28
            font.bold: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
        }
        Text {
            width: parent.width
            text: "Dexora v1.0.0 telefon istemcisi · Android ve Cardputer ekosistemi\nRaspberry Pi ve PC desteği · Rıfkı kurulumda sakin kalır"
            color: "#57503F"
            font.pixelSize: 15
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
        }
        Text {
            width: parent.width
            text: "Diskini ve gücü bağlı tut. Gerçek ilerlemeyi kurucudan izle;\nkurulum bittiğinde açık bir sonuç ekranı göreceksin."
            color: "#8A8171"
            font.pixelSize: 13
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
        }
        Rectangle {
            width: 64; height: 3
            color: "#C8102E"
            anchors.horizontalCenter: parent.horizontalCenter
        }
    }
}
