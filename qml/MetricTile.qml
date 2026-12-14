import QtQuick
Rectangle {
    property string label: ""
    property string reading: "—"
    property string detail: "No data"
    color: "#20252c"; border.color: "#343b45"; radius: 7
    implicitWidth: 120; implicitHeight: 82
    clip: true
    Column {
        anchors.fill: parent; anchors.margins: 10; spacing: 4
        Text { width: parent.width; text: label; color: "#9ba6b3"; font.pixelSize: 10; font.bold: true; elide: Text.ElideRight }
        Text { width: parent.width; text: reading; color: reading === "—" ? "#e57878" : "#e9edf2"; font.pixelSize: 20; font.bold: true; elide: Text.ElideRight }
        Text { width: parent.width; text: detail; color: "#9ba6b3"; font.pixelSize: 10; elide: Text.ElideRight }
    }
}
