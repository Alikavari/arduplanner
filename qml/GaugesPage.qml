import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page
    required property var telemetry
    function number(key) {
        var value=telemetry[key]
        return value === undefined || value === null || !isFinite(Number(value)) ? NaN : Number(value)
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: 3
        RowLayout {
            Layout.fillWidth: true
            Layout.maximumHeight: 29
            ComboBox {
                id: speedSource
                model: ["Ground speed", "Airspeed"]
                Layout.preferredWidth: 130
                font.pixelSize: 11
            }
            Item { Layout.fillWidth: true }
            Text { text: "LIVE • SI"; color: Theme.muted; font.pixelSize: 10 }
        }
        ScrollView {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth
            contentHeight: gaugeGrid.implicitHeight
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            GridLayout {
                id: gaugeGrid
                width: scroll.availableWidth
                columns: 2
                columnSpacing: 4
                rowSpacing: 4
                // Display ranges, not aircraft safety limits. Numeric value remains unclamped.
                GaugeDial {
                    Layout.fillWidth: true; Layout.preferredWidth: 1; Layout.preferredHeight: Math.max(120, (scroll.availableHeight-4)/2)
                    label: speedSource.currentIndex === 0 ? "Ground speed" : "Airspeed"
                    unit: "m/s"; low: 0; high: 40; reading: page.number(speedSource.currentIndex === 0 ? "speed" : "airspeed")
                }
                GaugeDial {
                    Layout.fillWidth: true; Layout.preferredWidth: 1; Layout.preferredHeight: Math.max(120, (scroll.availableHeight-4)/2)
                    label: "Heading"; unit: "°"; low: 0; high: 360; decimals: 0; compass: true; reading: page.number("heading")
                }
                GaugeDial {
                    Layout.fillWidth: true; Layout.preferredWidth: 1; Layout.preferredHeight: Math.max(120, (scroll.availableHeight-4)/2)
                    label: "Relative altitude"; unit: "m"; low: -20; high: 120; reading: page.number("alt")
                }
                GaugeDial {
                    Layout.fillWidth: true; Layout.preferredWidth: 1; Layout.preferredHeight: Math.max(120, (scroll.availableHeight-4)/2)
                    label: "Vertical speed"; unit: "m/s"; low: -10; high: 10; reading: page.number("climb")
                }
            }
        }
    }
}
