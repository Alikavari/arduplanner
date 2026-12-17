import QtQuick

Rectangle {
    width: 520
    height: 520
    color: "#182331"

    Image {
        anchors.top: parent.top
        anchors.topMargin: parent.height * 0.04
        anchors.horizontalCenter: parent.horizontalCenter
        width: parent.width * 0.86
        height: parent.height * 0.86
        source: "assets/startup_logo.png"
        fillMode: Image.PreserveAspectFit
        smooth: true
        mipmap: true
    }

    Text {
        anchors.bottom: parent.bottom
        anchors.bottomMargin: parent.height * 0.035
        anchors.horizontalCenter: parent.horizontalCenter
        text: qsTr("Welcome to ArduPlanner — Loading…")
        color: "#edf4fc"
        font.pixelSize: Math.max(8, Math.round(parent.width * 0.032))
    }
}
