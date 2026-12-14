import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ParameterGroups.js" as Groups

Item {
    id: config
    objectName: "configPage"
    signal ftpRequested()
    property var backend
    property bool activePage: false
    readonly property bool modalOpen: editDialog.visible || writeDialog.visible || fileDialog.visible
    readonly property var store: backend ? backend.parameters : null
    readonly property color accent: Theme.accent
    readonly property color panel: Theme.panel
    readonly property color borderColor: Theme.border
    readonly property color foreground: Theme.foreground
    readonly property color muted: Theme.muted
    property string selected: "Full Parameter List"
    property bool treeMode: selected === "Full Parameter Tree"
    property string editName: ""
    property string editOriginal: ""
    property bool loadingFile: false
    readonly property bool editable: backend && backend.canEditParameters
    property bool onlyChanged: false
    readonly property var selectedRows: browsing ? Groups.browse(catalog, currentCategory, currentSubgroup) : filtered
    function beginEdit(row) {
        if (!editable || !row.editable) return
        editName = row.name; editOriginal = row.value; editValue.text = row.newValue; editDialog.open()
    }
    function stageEdit() {
        if (editable && editValue.text.trim().length > 0 && store.stageReviewed(editName, editValue.text, editOriginal)) editDialog.close()
    }
    AppDialog {
        id: editDialog
        parent: config
        anchors.centerIn: parent
        width: Math.min(420, config.width-20)
        title: "Edit " + config.editName
        modal: true
        primaryText: "Stage value"
        primaryEnabled: config.editable && editValue.text.trim().length > 0
        primaryAction: function() { config.stageEdit() }
        contentItem: ColumnLayout {
            Label { Layout.fillWidth: true; text: "Current: " + config.editOriginal; color: config.foreground; wrapMode: Text.WordWrap }
            AppTextField { id: editValue; Layout.fillWidth: true; selectByMouse: true; onAccepted: config.stageEdit() }
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: config.store ? config.store.status : ""; color: config.muted }
        }
        onOpened: { editValue.forceActiveFocus(); editValue.selectAll() }
    }
    AppDialog {
        id: writeDialog
        parent: config
        anchors.centerIn: parent
        width: Math.min(540, config.width-20)
        title: "Confirm parameter writes"
        modal: true
        primaryText: "Write and verify"
        primaryEnabled: config.editable && config.store.pendingCount > 0
        primaryAction: function() { if (config.store.writePending(true)) writeDialog.close() }
        contentItem: ColumnLayout {
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: config.foreground; text: "Review all changes. Remove propellers and isolate motor power. Writes are sequential, not atomic; firmware may reject values or require a reboot." }
            ListView {
                Layout.fillWidth: true; Layout.preferredHeight: Math.min(240,Math.max(40,count*28)); clip: true
                model: config.snapshot.filter(function(row){return row.pending})
                ScrollBar.vertical: ScrollBar {}
                delegate: Label { required property var modelData; width: ListView.view.width; text: modelData.name+": "+modelData.value+" → "+modelData.newValue; color: "#ffd078"; elide: Text.ElideRight; height: 28 }
            }
        }
    }
    AppDialog {
        id: fileDialog
        parent: config
        anchors.centerIn: parent
        width: Math.min(520, config.width-20)
        title: config.loadingFile ? "Load / compare .param" : "Save confirmed parameters"
        modal: true
        primaryText: config.loadingFile ? "Compare file" : "Save file"
        primaryEnabled: config.store && !config.store.busy && config.store.complete && (!config.loadingFile || config.editable)
        primaryAction: function() {
            if (config.loadingFile ? config.store.loadFile(paramPath.text) : config.store.saveFile(paramPath.text)) {
                if (config.loadingFile) { search.clear(); config.onlyChanged = true }
                fileDialog.close()
            }
        }
        contentItem: ColumnLayout {
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: config.foreground; text: config.loadingFile ? "Enter a local file path. Loading replaces staged changes with differences only; nothing is sent to the controller." : "Enter a local file path. Existing file will be replaced; pending edits are excluded." }
            AppTextField { id: paramPath; Layout.fillWidth: true; selectByMouse: true; placeholderText: "/home/user/vehicle.param" }
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: config.store ? config.store.status : ""; color: config.muted }
        }
        onOpened: { paramPath.text = config.store.homePath + "/vehicle.param"; paramPath.forceActiveFocus(); paramPath.selectAll() }
    }
    property string preferredCategory: ""
    property string preferredSubgroup: "*"
    readonly property var snapshot: store ? store.rows : []
    readonly property string query: search.text.trim().toUpperCase()
    readonly property var filtered: Groups.search(snapshot, query)
    readonly property var catalog: Groups.catalog(treeMode ? snapshot : [])
    readonly property string currentCategory: Groups.activeCategory(catalog, preferredCategory)
    readonly property var subgroups: Groups.subgroups(catalog, currentCategory)
    readonly property string currentSubgroup: Groups.activeSubgroup(catalog, currentCategory,
                                                                    currentCategory === preferredCategory ? preferredSubgroup : "*")
    readonly property bool browsing: treeMode && query.length === 0
    readonly property var displayed: onlyChanged ? filtered.filter(function(row){return row.pending || row.writeState !== ""}) : selectedRows
    function selectCategory(key) {
        preferredCategory = key
        preferredSubgroup = "*"
        list.positionViewAtBeginning()
    }
    function selectSubgroup(key) {
        preferredCategory = currentCategory
        preferredSubgroup = key
        list.positionViewAtBeginning()
    }
    onQueryChanged: { if (list) list.positionViewAtBeginning() }
    onTreeModeChanged: { if (list) list.positionViewAtBeginning() }
    function closeDialogs() {
        if (editDialog) editDialog.close()
        if (writeDialog) writeDialog.close()
        if (fileDialog) fileDialog.close()
    }
    onActivePageChanged: if (!activePage) closeDialogs()
    Connections {
        target: config.backend || null
        function onChanged() {
            if (!config.backend.connected) { config.onlyChanged = false; config.closeDialogs() }
        }
    }
    component ConfigButton: Button {
        id: control
        implicitHeight: 34
        font.pixelSize: 12
        font.bold: true
        padding: 8
        background: Rectangle {
            radius: 3
            color: !control.enabled ? Theme.row : control.highlighted ? config.accent : control.down ? "#55463d" : control.hovered ? "#48403c" : Theme.button
            border.color: control.activeFocus ? config.accent : config.borderColor
        }
        contentItem: Text {
            text: control.text
            font: control.font
            color: !control.enabled ? Theme.muted : control.highlighted ? Theme.ink : config.foreground
            verticalAlignment: Text.AlignVCenter
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
        }
    }
    component CellText: Text {
        color: config.foreground
        font.pixelSize: 12
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        textFormat: Text.PlainText
    }
    // Two independently scrollable navigation columns; selected state is a key,
    // not a row number, so the preferred group survives a refresh.
    component GroupColumn: Rectangle {
        id: navigation
        property string heading: ""
        property var entries: []
        property string chosenKey: ""
        signal picked(string key)
        color: "#272423"
        border.color: config.borderColor
        clip: true
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 1
            spacing: 0
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 31
                color: Theme.selection
                CellText {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    text: navigation.heading
                    color: config.muted
                    font.bold: true
                }
            }
            ListView {
                id: groupList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: navigation.entries
                spacing: 2
                reuseItems: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                delegate: ConfigButton {
                    id: groupButton
                    required property var modelData
                    width: Math.max(0, ListView.view.width - 12)
                    height: 32
                    text: String(modelData.label) + "  (" + modelData.count + ")"
                    highlighted: navigation.chosenKey === modelData.key
                    onClicked: navigation.picked(modelData.key)
                    ToolTip.visible: hovered && groupLabel.truncated
                    ToolTip.text: text
                    contentItem: Text {
                        id: groupLabel
                        text: groupButton.text
                        font: groupButton.font
                        color: groupButton.highlighted ? Theme.ink : config.foreground
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                    }
                }
                Text {
                    anchors.centerIn: parent
                    visible: groupList.count === 0
                    text: "No groups"
                    color: config.muted
                    font.pixelSize: 11
                }
            }
        }
    }
    RowLayout {
        anchors.fill: parent
        spacing: 7
        Rectangle {
            Layout.preferredWidth: 212
            Layout.minimumWidth: 185
            Layout.fillHeight: true
            color: config.panel
            border.color: config.borderColor
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 10
                spacing: 5
                Text {
                    Layout.fillWidth: true
                    text: "CONFIG / TUNING"
                    color: config.muted
                    font.bold: true
                    font.pixelSize: 13
                    bottomPadding: 8
                }
                Repeater {
                    model: ["Basic Tuning", "Extended Tuning", "Full Parameter List", "Full Parameter Tree", "MAVFTP", "Appearance"]
                    delegate: ConfigButton {
                        required property string modelData
                        Layout.fillWidth: true
                        text: modelData
                        ToolTip.visible: hovered
                        ToolTip.text: enabled ? modelData : "Not yet available in the Qt edition"
                        enabled: modelData === "Full Parameter List" || modelData === "Full Parameter Tree" || modelData === "MAVFTP"
                        highlighted: config.selected === modelData
                        onClicked: { if (modelData === "MAVFTP") config.ftpRequested(); else config.selected = modelData }
                    }
                }
                Item { Layout.fillHeight: true }
                Text {
                    Layout.fillWidth: true
                    text: "READ ONLY"
                    color: config.muted
                    font.pixelSize: 11
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                }
            }
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: config.panel
            border.color: config.borderColor
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 8
                Text {
                    text: config.selected
                    color: config.foreground
                    font.pixelSize: 23
                    font.bold: true
                }
                Text {
                    Layout.fillWidth: true
                    text: config.treeMode ? "Browse by category and subcategory • stage edits before writing" : "Vehicle snapshot • staged edits shared between both views"
                    color: config.muted
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 5
                    ConfigButton {
                        text: "Refresh Params"
                        highlighted: true
                        enabled: config.backend && config.backend.canRefreshParameters && config.store
                        onClicked: config.backend.refreshParameters()
                    }
                    ConfigButton {
                        text: "Cancel"
                        enabled: config.store && config.store.busy
                        onClicked: config.store.cancel()
                    }
                    Item { Layout.fillWidth: true }
                    Text {
                        color: config.store && config.store.complete ? "#80caa3" : config.muted
                        font.bold: true
                        text: config.store ? config.store.received + " / " + (config.store.total || "?") : "0 / ?"
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 5
                    ConfigButton { text: "Write Params (" + (config.store ? config.store.pendingCount : 0) + ")"; highlighted: true; enabled: config.editable && config.store.pendingCount>0; onClicked: writeDialog.open() }
                    ConfigButton { text: "Discard"; enabled: config.store && !config.store.busy && config.store.pendingCount>0; onClicked: config.store.discard() }
                    ConfigButton { text: "Save to File"; enabled: config.store && config.store.complete && !config.store.busy; onClicked: {config.loadingFile=false;fileDialog.open()} }
                    ConfigButton { text: "Load / Compare"; enabled: config.editable; onClicked: {config.loadingFile=true;fileDialog.open()} }
                    CheckBox { text: "Changes only"; checked: config.onlyChanged; onToggled: config.onlyChanged=checked }
                }
                Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: config.muted; text: config.editable ? "Click a value to edit. Changes require explicit Write Params confirmation." : "Editing requires a fresh disarmed connection, complete snapshot and idle setup/FTP." }
                ProgressBar {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 7
                    from: 0
                    to: 1
                    value: config.store && config.store.total > 0 ? Math.min(1, config.store.received / config.store.total) : 0
                    indeterminate: config.store && config.store.busy && config.store.total === 0
                }
                Text {
                    Layout.fillWidth: true
                    text: config.store ? config.store.status : "Disconnected"
                    color: config.store && config.store.complete ? "#80caa3" : config.muted
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }
                RowLayout {
                    Layout.fillWidth: true
                    Text { text: "Search"; color: config.muted }
                    TextField {
                        id: search
                        Layout.fillWidth: true
                        Layout.preferredHeight: 34
                        placeholderText: "Search by name or wildcard * (e.g. EK3_SRC*_POSZ)"
                        selectByMouse: true
                        Keys.onEscapePressed: clear()
                        placeholderTextColor: "#958b85"
                        color: config.foreground
                        selectionColor: config.accent
                        selectedTextColor: Theme.ink
                        background: Rectangle {
                            color: "#36302d"
                            border.color: search.activeFocus ? config.accent : config.borderColor
                            radius: 2
                        }
                    }
                    ConfigButton { text: "Clear"; enabled: search.text.length > 0; onClicked: { search.clear(); search.forceActiveFocus() } }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 6
                    GroupColumn {
                        visible: config.browsing && !config.onlyChanged
                        Layout.preferredWidth: 122
                        Layout.fillWidth: false
                        Layout.minimumWidth: 100
                        Layout.fillHeight: true
                        heading: "Category"
                        entries: config.catalog.categories
                        chosenKey: config.currentCategory
                        onPicked: function(key) { config.selectCategory(key) }
                    }
                    GroupColumn {
                        visible: config.browsing && !config.onlyChanged
                        Layout.preferredWidth: 144
                        Layout.fillWidth: false
                        Layout.minimumWidth: 110
                        Layout.fillHeight: true
                        heading: "Subcategory"
                        entries: config.subgroups
                        chosenKey: config.currentSubgroup
                        onPicked: function(key) { config.selectSubgroup(key) }
                    }
                    Rectangle {
                        id: tableBox
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        color: "#272423"
                        border.color: config.borderColor
                        clip: true
                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 1
                            spacing: 0
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 31
                                color: Theme.selection
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 9
                                    anchors.rightMargin: 20
                                    spacing: 8
                                    CellText { Layout.fillWidth: true; Layout.preferredWidth: 44; text: "Parameter"; font.bold: true; color: config.muted }
                                    CellText { Layout.fillWidth: true; Layout.preferredWidth: 25; text: "Current"; font.bold: true; color: config.muted }
                                    CellText { Layout.fillWidth: true; Layout.preferredWidth: 27; text: "New / status"; font.bold: true; color: config.muted }
                                    CellText { Layout.fillWidth: true; Layout.preferredWidth: 19; text: "Type"; font.bold: true; color: config.muted }
                                    CellText { Layout.preferredWidth: 52; text: "Index"; font.bold: true; color: config.muted; horizontalAlignment: Text.AlignRight }
                                }
                            }
                            ListView {
                                id: list
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true
                                model: config.displayed
                                reuseItems: true
                                boundsBehavior: Flickable.StopAtBounds
                                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                                delegate: Rectangle {
                                    id: entry
                                    required property int index
                                    required property var modelData
                                    width: ListView.view.width
                                    height: 34
                                    color: index % 2 === 0 ? Theme.row : Theme.panel
                                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: config.borderColor }
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 9
                                        anchors.rightMargin: 20
                                        spacing: 8
                                        CellText {
                                            Layout.fillWidth: true
                                            Layout.preferredWidth: 44
                                            text: entry.modelData.name
                                        }
                                        CellText { Layout.fillWidth: true; Layout.preferredWidth: 25; text: entry.modelData.value; font.family: "Monospace" }
                                        ConfigButton {
                                            id: valueButton
                                            Layout.fillWidth: true; Layout.preferredWidth: 27; Layout.fillHeight: true
                                            text: entry.modelData.newValue + (entry.modelData.writeState === "verified" ? " ✓" : entry.modelData.writeState === "failed" ? " !" : "")
                                            enabled: config.editable && entry.modelData.editable
                                            onClicked: config.beginEdit(entry.modelData)
                                            contentItem: Text { text: valueButton.text; font.pixelSize: 12; font.family: "Monospace"; verticalAlignment: Text.AlignVCenter; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight; color: entry.modelData.writeState === "failed" ? "#ff7777" : entry.modelData.pending ? "#ffd078" : entry.modelData.writeState === "verified" ? "#80caa3" : config.foreground }
                                        }
                                        CellText { Layout.fillWidth: true; Layout.preferredWidth: 19; text: entry.modelData.type; color: config.muted }
                                        CellText { Layout.preferredWidth: 52; text: String(entry.modelData.index); color: config.muted; horizontalAlignment: Text.AlignRight }
                                    }
                                    HoverHandler { id: rowHover }
                                    ToolTip.visible: rowHover.hovered
                                    ToolTip.delay: 650
                                    ToolTip.text: entry.modelData.name + " = " + entry.modelData.value + "  (" + entry.modelData.type + ")"
                                }
                                Text {
                                    anchors.centerIn: parent
                                    width: Math.max(0, parent.width - 16)
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.WordWrap
                                    visible: list.count === 0
                                    text: !config.backend || !config.backend.connected ? "Connect to an ArduPilot vehicle first" : config.store && config.store.busy ? "Waiting for parameters…" : config.onlyChanged ? "No pending or verified changes" : config.query.length ? "No matching parameters" : "Click Refresh Params"
                                    color: config.muted
                                    font.pixelSize: 13
                                }
                            }
                        }
                    }
                }
                Text {
                    Layout.fillWidth: true
                    text: config.displayed.length + " / " + config.snapshot.length + " parameters  •  " + (config.browsing ? (config.currentCategory || "No category") + " / " + (config.currentSubgroup === "*" ? "All" : config.currentSubgroup || "General") : config.query.length ? "Search across all categories" : "Sorted by parameter name") + "  •  " + (config.store ? config.store.pendingCount : 0) + " pending"
                    color: config.muted
                    font.pixelSize: 11
                    elide: Text.ElideRight
                }
            }
        }
    }
}
