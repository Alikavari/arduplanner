import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "StatusSearch.js" as StatusSearch

Item {
    id: statusPage
    required property var telemetry
    required property bool linkConnected
    property var rawTelemetry: ({})
    property var rawKeys: []
    signal copyRequested(string key, string value)
    readonly property int columnCount: Math.max(1, Math.min(3, Math.floor(width / 290)))
    // Keep common fields visible even before the first packet. Extra instances appear as received.
    readonly property var commonKeys: ["armed","mode","system","component","system_status","vehicle_type","base_mode","custom_mode","link","roll","pitch","yaw","rollspeed","pitchspeed","yawspeed","heading","alt","altasl","lat","lon","speed","airspeed","climb","vx","vy","vz","throttle","fix","sats","gps_hdop","gps_vdop","gps_course","gps_speed","voltage","current","battery","battery1_consumed_mah","battery1_temperature","range","rangeDown","range_voltage","ekf","ekf3_source","ekf3_source_event","ekf_velocity_variance","ekf_pos_horiz_variance","ekf_pos_vert_variance","ekf_compass_variance","ekf_terrain_variance","cpu_load","drop_rate_comm","errors_comm","board_voltage","servo_voltage","power_flags","sensors_present","sensors_enabled","sensors_health","gyro_health","accel_health","compass_health","barometer_health","airspeed_health","gps_health","flow_health","vision_health","lidar_health","rc_health","ahrs_health","terrain_health","battery_health","prearm_health","imu_ax","imu_ay","imu_az","imu_gx","imu_gy","imu_gz","imu_mx","imu_my","imu_mz","ahrs2_roll","ahrs2_pitch","ahrs2_yaw","ahrs2_alt","ahrs2_lat","ahrs2_lng","vibe_x","vibe_y","vibe_z","clip0","clip1","clip2","rc_count","rc_rssi"]
    readonly property var diagnosticKeys: {
        var keys = ["gps2_fix","gps2_sats","gps2_hdop","gps2_vdop","gps2_lat","gps2_lon","gps2_alt","gps2_speed","gps2_course","pos_n","pos_e","pos_d","vel_n","vel_e","vel_d"]
        for (var i=1; i<=3; ++i) {
            var imu = i === 1 ? "imu_" : "imu" + i + "_"
            if (i > 1) ["ax","ay","az","gx","gy","gz","mx","my","mz"].forEach(function(k) { keys.push(imu+k) })
            keys.push(imu+"temperature")
            var baroFields = ["pressure","diff_pressure","temperature"]
            baroFields.forEach(function(k) { keys.push("baro"+i+"_"+k) })
        }
        for (var e=1; e<=16; ++e)
            ["rpm","voltage","current","temperature","consumed_mah"].forEach(function(k) { keys.push("esc"+e+"_"+k) })
        return keys
    }
    // Separate key signatures prevent a change of numeric value from rebuilding delegates.
    readonly property string availableSignature: Object.keys(telemetry).concat(Object.keys(rawTelemetry)).filter(function(k) {
        var v = k.indexOf(".") >= 0 ? rawTelemetry[k] : telemetry[k]
        return v !== undefined && v !== null
    }).sort().join("|")
    readonly property string catalogSignature: commonKeys.concat(diagnosticKeys, Array.from(rawKeys)).sort().join("|")
    readonly property var fields: {
        var live = availableSignature ? availableSignature.split("|") : []
        var catalog = catalogSignature ? catalogSignature.split("|") : []
        var keys = availableOnly.checked ? live : catalog.concat(live.filter(function(k) { return catalog.indexOf(k) < 0 }))
        return StatusSearch.filter(keys, search.text, sourceFilter.currentIndex)
    }
    function reading(key) {
        var value = key.indexOf(".") >= 0 ? rawTelemetry[key] : telemetry[key]
        if (value === undefined || value === null) return "—"
        if (typeof value === "boolean") return value ? "True" : "False"
        if (typeof value !== "number") return String(value)
        if (!isFinite(value)) return "—"
        if (["lat","lon","ahrs2_lat","ahrs2_lng","gps2_lat","gps2_lon"].indexOf(key) >= 0) return value.toFixed(7)
        return Number.isInteger(value) ? String(value) : String(Number(value.toFixed(4)))
    }
    function unit(key) {
        if (key.indexOf(".") >= 0) return "" // Raw value already includes its wire unit.
        if (/^baro\d+_(diff_)?pressure$/.test(key)) return "hPa"
        if (/^esc\d+_rpm$/.test(key)) return "rpm"
        if (/^esc\d+_voltage$/.test(key)) return "V"
        if (/^pos_[ned]$/.test(key) || /^rangefinder\d+$/.test(key) || /^flow\d+_distance$/.test(key) || key === "gps2_alt") return "m"
        if (/^vel_[ned]$/.test(key) || /^flow\d+_v[xy]$/.test(key) || key === "gps2_speed") return "m/s"
        if (["gps2_lat", "gps2_lon", "gps2_course"].indexOf(key) >= 0) return "deg"
        if (["roll","pitch","yaw","heading","gps_course","ahrs2_roll","ahrs2_pitch","ahrs2_yaw"].indexOf(key)>=0) return "deg"
        if (["rollspeed","pitchspeed","yawspeed"].indexOf(key)>=0) return "deg/s"
        if (["alt","altasl","range","rangeDown","ahrs2_alt"].indexOf(key)>=0) return "m"
        if (["speed","airspeed","climb","vx","vy","vz","gps_speed"].indexOf(key)>=0) return "m/s"
        if (["voltage","board_voltage","servo_voltage","range_voltage"].indexOf(key)>=0 || key.indexOf("_voltage_slot")>=0) return "V"
        if (key === "current" || key.endsWith("_current")) return "A"
        if (["battery","cpu_load","drop_rate_comm","throttle","link"].indexOf(key)>=0 || key.endsWith("_remaining")) return "%"
        if (key.endsWith("_consumed_mah")) return "mAh"
        if (key.endsWith("_temperature")) return "°C"
        if (/^rc\d+$/.test(key) || /^servo_p\d+_\d+$/.test(key)) return "µs"
        if (/^imu\d*_[a][xyz]$/.test(key)) return "mG"
        if (/^imu\d*_[g][xyz]$/.test(key)) return "mrad/s"
        if (/^imu\d*_[m][xyz]$/.test(key)) return "mGauss"
        if (/^vibe_[xyz]$/.test(key)) return "m/s²"
        return ""
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: 3
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 29
            TextField {
                id: search
                Layout.fillWidth: true
                placeholderText: "Search status (supports *)…"
                placeholderTextColor: Theme.muted
                font.pixelSize: 11
                color: Theme.foreground
                background: Rectangle { color: Theme.base; border.color: Theme.mid; radius: 2 }
            }
            Button { text: "Clear"; font.pixelSize: 10; enabled: search.text.length > 0; onClicked: search.clear() }
        }
        RowLayout {
            Layout.fillWidth: true
            ComboBox {
                id: sourceFilter
                Layout.fillWidth: true
                model: ["All status", "Normalized", "MAVLink raw"]
                font.pixelSize: 11
            }
            CheckBox {
                id: availableOnly
                text: "Received only"
                font.pixelSize: 11
                checked: true
            }
        }
        Text {
            Layout.fillWidth: true
            text: (statusPage.linkConnected ? "CONNECTED" : "OFFLINE") + "  •  " + statusPage.fields.length + " shown  •  " + (statusPage.availableSignature ? statusPage.availableSignature.split("|").length : 0) + " received"
            color: statusPage.linkConnected ? "#d0c9c4" : "#e58888"
            font.pixelSize: 11
            elide: Text.ElideRight
        }
        Text {
            Layout.fillWidth: true
            visible: sourceFilter.currentIndex !== 1
            text: "Raw fields use MAVLink wire units/sentinels; version, home and origin are last received. — unavailable."
            color: "#c2bbb4"
            font.pixelSize: 10
            wrapMode: Text.WordWrap
        }
        Label {
            visible: statusPage.fields.length === 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.WordWrap
            text: search.text.trim().length ? "No matching fields. Try another search." : "No telemetry fields received yet."
            color: Theme.muted
        }
        ListView {
            id: statusList
            visible: statusPage.fields.length > 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: Math.ceil(statusPage.fields.length / statusPage.columnCount)
            reuseItems: true
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
            delegate: Row {
                id: statusRow
                required property int index
                width: statusList.width - 12
                height: 24
                spacing: 4
                Repeater {
                    model: statusPage.columnCount
                    delegate: Rectangle {
                        id: statusCell
                        required property int index
                        readonly property int fieldIndex: statusRow.index * statusPage.columnCount + index
                        readonly property string key: statusPage.fields[fieldIndex] || ""
                        readonly property string currentReading: statusPage.reading(key)
                        visible: key.length > 0
                        width: (statusRow.width - (statusPage.columnCount - 1) * statusRow.spacing) / statusPage.columnCount
                        height: statusRow.height - 1
                        color: statusRow.index % 2 === 0 ? Theme.row : "#282523"
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 4
                            anchors.rightMargin: 4
                            spacing: 4
                            Text {
                                Layout.fillWidth: true
                                Layout.preferredWidth: 185
                                Layout.minimumWidth: 0
                                text: statusCell.key
                                color: "#ddd5ce"
                                font.pixelSize: 11
                                elide: Text.ElideRight
                            }
                            Text {
                                Layout.fillWidth: true
                                Layout.preferredWidth: 105
                                Layout.minimumWidth: 0
                                text: statusCell.currentReading
                                color: text === "Fault" ? "#ef8b8b" : text === "—" ? "#a69b94" : Theme.foreground
                                font.pixelSize: 11
                                elide: Text.ElideRight
                            }
                        }
                        HoverHandler { id: cellHover }
                        ToolTip.visible: cellHover.hovered
                        ToolTip.delay: 400
                        ToolTip.text: statusCell.key + ": " + statusCell.currentReading + (statusPage.unit(statusCell.key) ? " " + statusPage.unit(statusCell.key) : "") + "\nDouble-click to copy"
                        TapHandler {
                            onDoubleTapped: statusPage.copyRequested(statusCell.key, statusCell.currentReading + (statusPage.unit(statusCell.key) ? " " + statusPage.unit(statusCell.key) : ""))
                        }
                    }
                }
            }
        }
    }
}
