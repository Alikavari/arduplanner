import "TerminalCompletion.js" as Completion
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: screen
    property var ftp
    property bool activePage: false
    property string backPage: "DATA"
    property string interactionHint: ""
    objectName: "ftpPage"
    readonly property bool compact: height < 620
    property bool terminalVisible: String(uiSettings.read("ftpTerminalVisible", true)) === "true"
    property var completion: null
    property int matchIndex: 0
    property string completionHint: ""
    function toggleTerminal() {
        terminalVisible = !terminalVisible
        uiSettings.write("ftpTerminalVisible", terminalVisible)
        uiSettings.sync()
        if (terminalVisible) terminalInput.forceActiveFocus()
        else terminalToggle.forceActiveFocus()
    }
    function resetCompletion() {
        completion = null
        completionHint = ""
    }
    function completeInput(backwards) {
        if (!completion) {
            completion = Completion.complete(terminalInput.text, terminalInput.cursorPosition, ftp)
            if (!completion) {
                completionHint = "No match in current listing"
                return
            }
            matchIndex = backwards ? completion.matches.length - 1 : 0
        } else {
            var n = completion.matches.length
            matchIndex = (matchIndex + (backwards ? n - 1 : 1)) % n
        }
        var result = completion
        var edit = Completion.applyMatch(result, matchIndex)
        terminalInput.text = edit.text
        terminalInput.cursorPosition = edit.cursor
        if (result.matches.length > 1) {
            completion = result
            completionHint = (matchIndex + 1) + "/" + result.matches.length + "   Tab / Shift+Tab"
        }
    }
    property var commandHistory: []
    property int historyIndex: 0
    function appendTerminal(line) {
        // Keep the output plain text; filenames can contain markup characters.
        terminalOutput.append(line)
        terminalOutput.cursorPosition = terminalOutput.length
    }
    function runCommand() {
        var line = terminalInput.text.trim()
        if (!line.length) return
        commandHistory = commandHistory.concat([line])
        historyIndex = commandHistory.length
        resetCompletion()
        terminalInput.clear()
        if (line.toLowerCase() === "clear") { terminalOutput.clear(); return }
        appendTerminal("ftp:" + ftp.remotePath + " $ " + line)
        ftp.terminalCommand(line)
    }
    readonly property bool modalOpen: resetDialog.visible || deleteDialog.visible || nameDialog.visible
    signal backRequested()
    readonly property color accent: Theme.accent
    readonly property color fg: Theme.foreground
    readonly property color muted: Theme.muted
    readonly property color borderInk: Theme.border
    readonly property bool ready: ftp && ftp.online && !ftp.busy && !ftp.blocked
    property bool attempted: false
    property var clipboardNames: []
    property bool clipboardRemote: false
    property string clipboardPath: ""
    function maybeList() {
        if (!ftp || !ftp.online) {
            attempted = false
            if (clipboardRemote) clipboardNames = []
            return
        }
        if (activePage && !attempted && !ftp.busy && !ftp.blocked) { attempted = true; ftp.refresh() }
    }
    onActivePageChanged: {
        if (!activePage) {
            attempted = false
            if (deleteDialog.visible) deleteDialog.reject()
            if (nameDialog.visible) nameDialog.reject()
            if (resetDialog.visible) resetDialog.reject()
        } else maybeList()
    }
    Connections {
        target: screen.ftp || null
        function onChanged() {
            screen.maybeList()
            if (!screen.ftp.writable) {
                if (deleteDialog.visible) deleteDialog.reject()
                if (nameDialog.visible) nameDialog.reject()
                if (resetDialog.visible) resetDialog.reject()
            }
        }
        function onRowsChanged() { screen.resetCompletion(); remotePane.reconcileSelection() }
        function onTerminalOutput(line) { screen.appendTerminal(line) }
        function onLocalChanged() { screen.resetCompletion(); localPane.reconcileSelection() }
    }
    function sizeText(n) {
        if (n === undefined || n === null) return "—"
        n=Number(n)
        if(n<1024) return n+" B"
        if(n<1048576) return (n/1024).toFixed(1)+" KiB"
        if(n<1073741824) return (n/1048576).toFixed(1)+" MiB"
        return (n/1073741824).toFixed(2)+" GiB"
    }
    function askDelete() { if (ready && ftp.listingComplete && ftp.writable && remotePane.selection.length) { deleteDialog.names=remotePane.selection.slice(); deleteDialog.originalPath=ftp.remotePath; deleteDialog.open() } }
    function askName(rename) {
        if(!ready || !ftp.listingComplete || !ftp.writable || (rename && remotePane.selection.length!==1)) return
        nameDialog.originalPath=ftp.remotePath
        nameDialog.renaming=rename
        nameDialog.oldName=rename?remotePane.selection[0]:""
        nameInput.text=nameDialog.oldName
        nameDialog.open()
    }
    function copySelection(pane) {
        if (!pane.selectedFiles.length) {
            interactionHint = "Select files to copy. Recursive folder transfers are not supported."
            return
        }
        clipboardNames = pane.selectedFiles.slice()
        clipboardRemote = pane.isRemote
        clipboardPath = pane.currentPath
        interactionHint = clipboardNames.length + " file(s) copied. Paste into the opposite pane to transfer."
    }
    function pasteProblem(pane) {
        if (!clipboardNames.length) return "Copy files from the opposite pane first."
        if (clipboardRemote === pane.isRemote) return "Paste into the opposite pane to transfer."
        if (!ftp.online) return "Connect to the flight controller first."
        if (!ftp.listingComplete) return "Complete the remote listing first."
        if (ftp.blocked) return "Wait for setup or parameter download to finish."
        if (ftp.busy) return "Wait for the current FTP operation to finish."
        if (pane.isRemote && !ftp.writable) return "Remote writes are unavailable while armed."
        var source = clipboardRemote ? remotePane : localPane
        if (source.currentPath !== clipboardPath) return "Return to the copied source folder before pasting."
        for (var i = 0; i < clipboardNames.length; ++i) {
            var found = false
            for (var j = 0; j < source.sourceRows.length; ++j) {
                var row = source.sourceRows[j]
                if (row.name === clipboardNames[i] && !row.directory) { found = true; break }
            }
            if (!found) return "Copied file no longer exists in the source listing. Copy again."
        }
        return ""
    }
    function pasteTo(pane) {
        var problem = pasteProblem(pane)
        if (problem.length) { interactionHint = problem; return }
        interactionHint = ""
        if (clipboardRemote) ftp.download(clipboardNames)
        else ftp.upload(clipboardNames)
    }
    function transferHint(pane) {
        if (!ftp.online) return "Connect to the flight controller to transfer files."
        if (!ftp.listingComplete) return "Complete the remote listing first."
        if (ftp.busy) return "A file operation is already running."
        if (!pane.isRemote && !ftp.writable) return "Remote writes are unavailable while armed."
        if (!pane.selection.length) return "Select files in the " + (pane.isRemote ? "remote" : "local") + " pane."
        if (!pane.selectedFiles.length) return "Folder transfers are not supported. Open a folder and select files."
        if (pane.selectedFiles.length !== pane.selection.length) return "Only files will be transferred; selected folders will be skipped."
        return pane.selectedFiles.length + " file(s) ready to transfer. Existing destinations will not be overwritten."
    }
    function transferSelected(pane) {
        if (!pane.selectedFiles.length || !ready || !ftp.listingComplete || (!pane.isRemote && !ftp.writable)) {
            interactionHint = transferHint(pane)
            return
        }
        interactionHint = pane.selection.length > pane.selectedFiles.length ? "Selected folders skipped; transferring files only." : ""
        if (pane.isRemote) ftp.download(pane.selectedFiles)
        else ftp.upload(pane.selectedFiles)
    }
    component FtpButton: Button {
        id: b
        implicitHeight: screen.compact ? 26 : 32
        padding: screen.compact ? 5 : 8
        font.pixelSize: 12
        font.bold: true
        background: Rectangle { radius: 3; color: b.down ? Theme.pressed : b.hovered ? Theme.light : Theme.button; border.color: b.activeFocus ? screen.accent : screen.borderInk }
        contentItem: Text { text: b.text; color: b.enabled ? screen.fg : Theme.muted; font: b.font; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
    }
    // Keep context-menu contrast independent of the platform theme.
    component FtpMenuItem: MenuItem {
        id: entry
        implicitHeight: 34
        padding: 8
        font.pixelSize: 13
        hoverEnabled: true
        background: Rectangle {
            radius: 3
            color: !entry.enabled ? "transparent" : entry.down ? Theme.highlight :
                   (entry.highlighted || entry.hovered || entry.visualFocus) ? Theme.light : "transparent"
            border.width: entry.enabled && entry.visualFocus ? 1 : 0
            border.color: screen.accent
        }
        contentItem: Text {
            text: entry.text
            font: entry.font
            color: entry.enabled ? screen.fg : Theme.disabled
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
    }
    component BrowserPane: Rectangle {
        id: pane
        property bool isRemote: false
        property var sourceRows: isRemote ? screen.ftp.remoteRows : screen.ftp.localRows
        property string currentPath: isRemote ? screen.ftp.remotePath : screen.ftp.localPath
        property var selection: []
        property int anchorIndex: -1
        property string selectionPath: ""
        readonly property var selectedFiles: {
            var names = []
            for (var i = 0; i < sourceRows.length; ++i) {
                if (!sourceRows[i].directory && selection.indexOf(sourceRows[i].name) >= 0)
                    names.push(sourceRows[i].name)
            }
            return names
        }
        property bool ascending: true
        property bool sortSize: false
        readonly property var visibleRows: makeRows(sourceRows, filter.text, ascending, sortSize)
        function makeRows(rows, query, asc, bySize) {
            var out=[]
            var q=query.toLowerCase()
            for(var i=0;i<rows.length;i++) if(String(rows[i].name).toLowerCase().indexOf(q)>=0) out.push(rows[i])
            out.sort(function(a,b){
                if(a.directory!==b.directory) return a.directory?-1:1
                var v=bySize && !a.directory ? Number(a.size||0)-Number(b.size||0) : String(a.name).localeCompare(String(b.name))
                return asc?v:-v
            })
            return out
        }
        function clearSelection() { selection=[]; anchorIndex=-1; selectionPath=currentPath; filesView.currentIndex=-1 }
        function reconcileSelection() {
            if (selectionPath !== currentPath) { clearSelection(); return }
            var keep = []
            for (var i = 0; i < sourceRows.length; ++i)
                if (selection.indexOf(sourceRows[i].name) >= 0) keep.push(sourceRows[i].name)
            selection = keep
            anchorIndex = -1
            filesView.currentIndex = -1
        }
        function moveSelection(step, mods, absoluteIndex) {
            if (!visibleRows.length) return
            var i = filesView.currentIndex
            var next = absoluteIndex !== undefined ? absoluteIndex : i < 0 ? (step > 0 ? 0 : visibleRows.length-1) : i + step
            next = Math.max(0, Math.min(visibleRows.length-1, next))
            choose(next, mods & Qt.ShiftModifier ? Qt.ShiftModifier : Qt.NoModifier)
            filesView.positionViewAtIndex(next, ListView.Contain)
        }
        function choose(i, mods) {
            if (i < 0 || i >= visibleRows.length) return
            selectionPath = currentPath
            filesView.currentIndex = i
            var n=visibleRows[i].name, next=selection.slice()
            if((mods & Qt.ShiftModifier) && anchorIndex>=0 && anchorIndex<visibleRows.length) {
                next=[]
                for(var j=Math.min(i,anchorIndex);j<=Math.max(i,anchorIndex);j++) next.push(visibleRows[j].name)
            } else if(mods & Qt.ControlModifier) {
                var k=next.indexOf(n)
                if(k>=0) next.splice(k,1); else next.push(n)
                anchorIndex=i
            } else { next=[n]; anchorIndex=i }
            selection=next
        }
        function selectAll() { var a=[]; for(var i=0;i<visibleRows.length;i++) a.push(visibleRows[i].name); selectionPath=currentPath; selection=a }
        function navigate(path) {
            screen.interactionHint = ""
            if (isRemote) screen.ftp.browse(path)
            else screen.ftp.browseLocal(path)
        }
        readonly property var selectedRow: findSelectedRow(selection, visibleRows)
        readonly property bool canOpen: selectedRow !== null && !screen.ftp.busy && (!isRemote || (screen.ready && screen.ftp.listingComplete))
        function findSelectedRow(names, rows) {
            if (names.length !== 1) return null
            for (var i = 0; i < rows.length; ++i)
                if (rows[i].name === names[0]) return rows[i]
            return null
        }
        function openRow(row) {
            if (!row || screen.ftp.busy || (isRemote && (!screen.ready || !screen.ftp.listingComplete))) return
            if (row.directory)
                navigate(currentPath+(currentPath.endsWith("/")?"":"/")+row.name)
            else
                screen.ftp.openInTextEditor(isRemote, row.name)
        }
        color: Theme.panel; border.color: dropZone.containsDrag ? screen.accent : screen.borderInk
        DropArea {
            id: dropZone
            anchors.fill: parent
            z: 2
            // No keys filter: accept OS text/uri-list drops as well as internal drags.
            function internalDrag(event) {
                return event.keys.indexOf("arduplanner-files") >= 0 && event.source &&
                       event.source.isRemote !== undefined
            }
            function eligible(event) {
                if (!screen.ready || !screen.ftp.listingComplete) return false
                if (pane.isRemote && !screen.ftp.writable) return false
                if (internalDrag(event)) return event.source.isRemote !== pane.isRemote &&
                                                event.source.selectedFiles.length > 0
                return pane.isRemote && event.hasUrls && event.urls.length > 0
            }
            onEntered: function(drag) { drag.accepted = eligible(drag) }
            onDropped: function(drop) {
                if (!eligible(drop)) { drop.accepted = false; return }
                if (internalDrag(drop)) screen.transferSelected(drop.source)
                else screen.ftp.uploadUrls(drop.urls)
                drop.accept(Qt.CopyAction)
            }
        }
        ColumnLayout {
            anchors.fill: parent; anchors.margins: screen.compact ? 4 : 7; spacing: screen.compact ? 3 : 5
            RowLayout {
                Layout.fillWidth: true
                Text { text: pane.isRemote?"FLIGHT CONTROLLER / SD CARD":"LOCAL COMPUTER"; color: screen.fg; font.bold: true; font.pixelSize: 14; Layout.fillWidth: true }
                Text { text: pane.isRemote?(screen.ftp.online?"ONLINE":"OFFLINE"):"LOCAL"; color: pane.isRemote&&!screen.ftp.online?"#e58888":screen.accent; font.pixelSize: 11; font.bold: true }
            }
            RowLayout {
                Layout.fillWidth: true; spacing: 3
                FtpButton { text: "↑ Up"; enabled: !screen.ftp.busy && (!pane.isRemote||screen.ready); onClicked: { if(pane.isRemote)screen.ftp.up();else screen.ftp.upLocal() } }
                FtpButton { text: "Refresh"; enabled: !screen.ftp.busy && (!pane.isRemote||screen.ready); onClicked: pane.navigate(pane.currentPath) }
                TextField {
                    id: pathBox
                    Layout.fillWidth: true; Layout.minimumWidth: 40; color: screen.fg; selectByMouse: true
                    text: pane.currentPath; enabled: !screen.ftp.busy && (!pane.isRemote||screen.ready)
                    background: Rectangle { color: Theme.base; border.color: screen.borderInk; radius: 2 }
                    onAccepted: { pane.navigate(text); focus=false }
                    Connections { target: screen.ftp; function onChanged() { if(!pathBox.activeFocus)pathBox.text=pane.currentPath } }
                }
                FtpButton { text: "Go"; enabled: pathBox.enabled; onClicked: pane.navigate(pathBox.text) }
            }
            RowLayout {
                Layout.fillWidth: true
                TextField {
                    id: filter
                    Layout.fillWidth: true
                    placeholderText: "Search files…"
                    color: screen.fg
                    placeholderTextColor: screen.muted
                    selectByMouse: true
                    background: Rectangle {
                        color: Theme.base
                        border.color: screen.borderInk
                    }
                    onTextChanged: pane.clearSelection()
                }
                FtpButton { text: "Open"; enabled: pane.canOpen; onClicked: pane.openRow(pane.selectedRow) }
                FtpButton { text: "All"; onClicked: pane.selectAll() }
                FtpButton { text: "Clear"; onClicked: { filter.clear();pane.clearSelection() } }
            }
            RowLayout {
                Layout.fillWidth: true; spacing: 2
                FtpButton { text: "Name"+(pane.sortSize?"":pane.ascending?" ↑":" ↓"); Layout.fillWidth: true; onClicked: { pane.ascending=pane.sortSize?true:!pane.ascending; pane.sortSize=false;pane.reconcileSelection() } }
                FtpButton { text: "Size"+(pane.sortSize?(pane.ascending?" ↑":" ↓"):""); Layout.preferredWidth: 96; onClicked: { pane.ascending=pane.sortSize?!pane.ascending:true;pane.sortSize=true;pane.reconcileSelection() } }
            }
            ListView {
                id: filesView
                Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 1
                model: pane.visibleRows
                keyNavigationEnabled: false
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                Keys.onPressed: function(event) {
                    if((event.modifiers & Qt.ControlModifier) && event.key===Qt.Key_A) {pane.selectAll();event.accepted=true}
                    else if((event.modifiers & Qt.ControlModifier) && event.key===Qt.Key_C) {screen.copySelection(pane);event.accepted=true}
                    else if((event.modifiers & Qt.ControlModifier) && event.key===Qt.Key_V) {screen.pasteTo(pane);event.accepted=true}
                    else if(event.key===Qt.Key_Return || event.key===Qt.Key_Enter) { if(pane.canOpen) pane.openRow(pane.selectedRow); event.accepted=true }
                    else if(event.key===Qt.Key_Delete && pane.isRemote) {screen.askDelete();event.accepted=true}
                    else if(event.key===Qt.Key_F2 && pane.isRemote) {screen.askName(true);event.accepted=true}
                    else if(event.key===Qt.Key_F5) { if (!screen.ftp.busy && (!pane.isRemote || screen.ready)) pane.navigate(pane.currentPath); event.accepted=true }
                    else if(event.key===Qt.Key_Up || event.key===Qt.Key_Down) { pane.moveSelection(event.key===Qt.Key_Up?-1:1,event.modifiers); event.accepted=true }
                    else if(event.key===Qt.Key_Home || event.key===Qt.Key_End) { pane.moveSelection(0,event.modifiers,event.key===Qt.Key_Home?0:pane.visibleRows.length-1); event.accepted=true }
                    else if(event.key===Qt.Key_Backspace) {
                        if (!screen.ftp.busy && (!pane.isRemote || screen.ready)) {
                            if (pane.isRemote) screen.ftp.up()
                            else screen.ftp.upLocal()
                        }
                        event.accepted=true
                    }
                }
                delegate: Rectangle {
                    id: fileRow
                    required property var modelData
                    required property int index
                    width: filesView.width-12; height: 34
                    border.width: filesView.activeFocus && filesView.currentIndex === index ? 1 : 0
                    border.color: screen.accent
                    color: pane.selection.indexOf(modelData.name)>=0?Theme.midlight:hover.containsMouse ? Theme.hover : index%2 ? Theme.row : Theme.base
                    RowLayout {
                        anchors.fill: parent; anchors.leftMargin: 7; anchors.rightMargin: 5; spacing: 8
                        Canvas {
                            Layout.preferredWidth: 19; Layout.preferredHeight: 18
                            readonly property bool navyTheme: Theme.navy
                            onNavyThemeChanged: requestPaint()
                            onPaint: {
                                var c=getContext("2d");c.clearRect(0,0,width,height)
                                c.fillStyle=fileRow.modelData.directory?"#e9b569":"#7ca8c6"
                                if(fileRow.modelData.directory){c.fillRect(1,5,17,12);c.fillRect(1,2,8,5)}
                                else {c.fillRect(3,1,13,16);c.fillStyle=Theme.panel;c.fillRect(6,6,7,1);c.fillRect(6,10,7,1)}
                            }
                        }
                        Text { Layout.fillWidth: true; text: fileRow.modelData.name; color: screen.fg; font.pixelSize: 13; elide: Text.ElideRight }
                        Text { Layout.preferredWidth: 90; horizontalAlignment: Text.AlignRight; text: fileRow.modelData.directory?"Folder":screen.sizeText(fileRow.modelData.size); color: screen.muted; font.pixelSize: 12 }
                    }
                    Item {
                        id: dragProxy
                        width: 1; height: 1
                        Drag.keys: ["arduplanner-files"]
                        Drag.source: pane
                        Drag.supportedActions: Qt.CopyAction
                        Drag.proposedAction: Qt.CopyAction
                        Drag.hotSpot.x: 0
                        Drag.hotSpot.y: 0
                    }
                    MouseArea {
                        id: hover; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.LeftButton | Qt.RightButton
                        preventStealing: true
                        property real pressX: 0
                        property real pressY: 0
                        onPressed: function(mouse) { pressX = mouse.x; pressY = mouse.y }
                        onPositionChanged: function(mouse) {
                            if (!(mouse.buttons & Qt.LeftButton)) return
                            if (!dragProxy.Drag.active && screen.ready && screen.ftp.listingComplete &&
                                ((mouse.x-pressX)*(mouse.x-pressX)+(mouse.y-pressY)*(mouse.y-pressY)) >= 144) {
                                if (pane.selection.indexOf(fileRow.modelData.name)<0) pane.choose(fileRow.index,0)
                                if (!pane.selectedFiles.length) return
                                dragProxy.x=mouse.x; dragProxy.y=mouse.y
                                dragProxy.Drag.active=true
                            }
                            if (dragProxy.Drag.active) { dragProxy.x=mouse.x; dragProxy.y=mouse.y }
                        }
                        onReleased: function(mouse) {
                            if(dragProxy.Drag.active) { dragProxy.x=mouse.x; dragProxy.y=mouse.y; dragProxy.Drag.drop() }
                            dragProxy.Drag.active=false; dragProxy.x=0; dragProxy.y=0
                        }
                        onCanceled: { if(dragProxy.Drag.active) dragProxy.Drag.cancel(); dragProxy.Drag.active=false; dragProxy.x=0; dragProxy.y=0 }
                        onClicked: function(mouse) {
                            filesView.forceActiveFocus()
                            if(mouse.button===Qt.RightButton) {
                                if(pane.selection.indexOf(fileRow.modelData.name)<0)pane.choose(fileRow.index,0)
                                paneMenu.popup()
                            } else pane.choose(fileRow.index,mouse.modifiers)
                        }
                        onDoubleClicked: function(mouse) { if(mouse.button===Qt.LeftButton) pane.openRow(fileRow.modelData) }
                    }
                }
                Text { anchors.centerIn: parent; visible: filesView.count===0; text: pane.isRemote&&!screen.ftp.online?"Connect to browse the SD card":pane.isRemote&&screen.ftp.busy?"Loading…":filter.text.length?"No matching files":"No entries"; color: screen.muted }
            }
            Text { Layout.fillWidth: true; text: pane.visibleRows.length+" / "+pane.sourceRows.length+" items"+(pane.isRemote&&!screen.ftp.listingComplete?" (listing incomplete)":"")+"  •  "+pane.selection.length+" selected  ("+pane.selectedFiles.length+" files)"; color: screen.muted; font.pixelSize: 11 }
        }
        Menu {
            id: paneMenu
            width: 252
            padding: 4
            margins: 4
            background: Rectangle {
                color: Theme.panel
                border.color: Theme.outline
                radius: 4
            }
            FtpMenuItem { text: "Open"; enabled: pane.canOpen; onTriggered: pane.openRow(pane.selectedRow) }
            FtpMenuItem {
                text: "Open with Text Editor"
                enabled: pane.canOpen && pane.selectedRow !== null && !pane.selectedRow.directory
                onTriggered: pane.openRow(pane.selectedRow)
            }
            MenuSeparator {}
            FtpMenuItem { text: pane.isRemote?"Download selected":"Upload selected"; enabled: screen.ready&&pane.selectedFiles.length>0&&(pane.isRemote||screen.ftp.writable); onTriggered: screen.transferSelected(pane) }
            FtpMenuItem { text: "Copy files   Ctrl+C"; enabled: pane.selectedFiles.length>0; onTriggered: screen.copySelection(pane) }
            FtpMenuItem { text: "Paste transfer   Ctrl+V"; enabled: screen.pasteProblem(pane).length === 0; onTriggered: screen.pasteTo(pane) }
            MenuSeparator {}
            FtpMenuItem { text: "Rename   F2"; visible: pane.isRemote; enabled: screen.ready&&screen.ftp.listingComplete&&screen.ftp.writable&&pane.selection.length===1; onTriggered: screen.askName(true) }
            FtpMenuItem { text: "Delete   Del"; visible: pane.isRemote; enabled: screen.ready&&screen.ftp.listingComplete&&screen.ftp.writable&&pane.selection.length>0; onTriggered: screen.askDelete() }
            FtpMenuItem { text: "Refresh   F5"; enabled: !screen.ftp.busy&&(!pane.isRemote||screen.ready); onTriggered: pane.navigate(pane.currentPath) }
        }
    }
    ColumnLayout {
        anchors.fill: parent; anchors.margins: screen.compact ? 4 : 7; spacing: screen.compact ? 4 : 7
        RowLayout {
            Layout.fillWidth: true
            FtpButton { text: "‹ " + screen.backPage; onClicked: screen.backRequested() }
            Text { text: "SD Card / MAVFTP"; color: screen.fg; font.pixelSize: 22; font.bold: true; Layout.fillWidth: true }
            FtpButton {
                id: terminalToggle
                objectName: "ftpTerminalToggle"
                text: (screen.terminalVisible ? "Hide terminal" : "Show terminal") + "   Ctrl+J"
                onClicked: screen.toggleTerminal()
            }
            Text {
                text: !screen.ftp.online ? "OFFLINE" : screen.ftp.writable ? "READ / WRITE" : "READ ONLY • ARMED"
                color: !screen.ftp.online ? screen.muted : screen.accent
                font.bold: true; font.pixelSize: 12
            }
        }
        RowLayout {
            Layout.fillWidth: true; spacing: 5
            FtpButton { text: "Remote root"; enabled: screen.ready; onClicked: screen.ftp.browse("/") }
            FtpButton { text: "Logs"; enabled: screen.ready; onClicked: screen.ftp.browse("@MAV_LOG") }
            FtpButton { text: "APM/LOGS"; enabled: screen.ready; onClicked: screen.ftp.browse("/APM/LOGS") }
            FtpButton { text: "@SYS"; enabled: screen.ready; onClicked: screen.ftp.browse("@SYS") }
            Item { Layout.fillWidth: true }
            FtpButton { text: "Reset FTP"; enabled: screen.ready&&screen.ftp.writable; onClicked: resetDialog.open() }
            FtpButton { text: "New folder"; enabled: screen.ready&&screen.ftp.listingComplete&&screen.ftp.writable; onClicked: screen.askName(false) }
            FtpButton { text: "Rename"; enabled: screen.ready&&screen.ftp.listingComplete&&screen.ftp.writable&&remotePane.selection.length===1; onClicked: screen.askName(true) }
            FtpButton { text: "Delete"; enabled: screen.ready&&screen.ftp.listingComplete&&screen.ftp.writable&&remotePane.selection.length>0; onClicked: screen.askDelete() }
        }
        SplitView {
            Layout.fillWidth: true; Layout.fillHeight: true; orientation: Qt.Vertical
            handle: Rectangle { implicitHeight: 7; color: SplitHandle.pressed ? screen.accent : screen.borderInk }
            SplitView {
                SplitView.fillHeight: true; SplitView.minimumHeight: screen.compact ? 166 : 208; orientation: Qt.Horizontal
                handle: Rectangle { implicitWidth: 7; color: SplitHandle.pressed ? screen.accent : screen.borderInk }
                BrowserPane { id: localPane; SplitView.preferredWidth: parent.width*0.49; SplitView.minimumWidth: 330 }
                BrowserPane { id: remotePane; isRemote: true; SplitView.fillWidth: true; SplitView.minimumWidth: 330 }
            }
            Rectangle {
                objectName: "ftpTerminalPanel"
                visible: screen.terminalVisible
                SplitView.preferredHeight: screen.compact ? 120 : 220; SplitView.minimumHeight: 110
                color: Theme.base; border.color: screen.borderInk
                ColumnLayout {
                    anchors.fill: parent; anchors.margins: 6; spacing: 4
                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: "MAVFTP TERMINAL  •  " + screen.ftp.remotePath; color: screen.fg; font.bold: true; Layout.fillWidth: true; elide: Text.ElideRight }
                        Text {
                            text: screen.completionHint || "Tab to complete"
                            color: screen.completionHint ? screen.accent : screen.muted
                            font.pixelSize: 12
                        }
                        FtpButton { text: "Help"; onClicked: screen.ftp.terminalCommand("help") }
                        FtpButton { text: "Clear"; onClicked: terminalOutput.clear() }
                        FtpButton {
                            objectName: "ftpTerminalHide"
                            text: "Hide"
                            onClicked: screen.toggleTerminal()
                        }
                    }
                    ScrollView {
                        Layout.fillWidth: true; Layout.fillHeight: true; clip: true
                        TextArea {
                            id: terminalOutput
                            objectName: "ftpTerminalOutput"
                            readOnly: true; selectByMouse: true; textFormat: TextEdit.PlainText
                            font.family: "monospace"; font.pixelSize: 12; color: screen.fg
                            wrapMode: TextEdit.WrapAnywhere
                            text: "MAVFTP file commands. Type help for available commands."
                            background: Rectangle { color: Theme.terminal }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: "ftp $"; color: screen.accent; font.family: "monospace" }
                        AppTextField {
                            id: terminalInput; objectName: "terminalInput"; Layout.fillWidth: true; font.family: "monospace"
                            placeholderText: "ls, cd .., pwd, get, put, help…"
                            onTextChanged: screen.resetCompletion()
                            onCursorPositionChanged: screen.resetCompletion()
                            onActiveFocusChanged: screen.resetCompletion()
                            Keys.priority: Keys.BeforeItem
                            Keys.onPressed: function(event) {
                                if (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab) {
                                    if (event.modifiers & Qt.ControlModifier) return
                                    screen.completeInput(event.key === Qt.Key_Backtab || !!(event.modifiers & Qt.ShiftModifier))
                                    event.accepted = true
                                }
                            }
                            onAccepted: screen.runCommand()
                            Keys.onUpPressed: function(event) {
                                if (screen.historyIndex > 0) --screen.historyIndex
                                if (screen.commandHistory.length) text=screen.commandHistory[screen.historyIndex]
                                cursorPosition = text.length
                                event.accepted=true
                            }
                            Keys.onDownPressed: function(event) {
                                if (screen.historyIndex < screen.commandHistory.length) ++screen.historyIndex
                                text=screen.historyIndex===screen.commandHistory.length?"":screen.commandHistory[screen.historyIndex]
                                cursorPosition = text.length
                                event.accepted=true
                            }
                        }
                        FtpButton { text: "Run"; onClicked: screen.runCommand() }
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            FtpButton { text: "← Download selected ("+remotePane.selectedFiles.length+")"; enabled: screen.ready&&screen.ftp.listingComplete&&remotePane.selectedFiles.length>0; onClicked: screen.transferSelected(remotePane) }
            FtpButton { text: "Upload selected ("+localPane.selectedFiles.length+") →"; enabled: screen.ready&&screen.ftp.listingComplete&&screen.ftp.writable&&localPane.selectedFiles.length>0; onClicked: screen.transferSelected(localPane) }
            Item { Layout.fillWidth: true }
            Text { text: "Queued: "+screen.ftp.queued; color: screen.muted }
            FtpButton { text: "Cancel"; enabled: screen.ftp.busy; onClicked: screen.ftp.cancel() }
        }
        Text {
            Layout.fillWidth: true
            text: screen.interactionHint.length ? screen.interactionHint : !screen.ftp.online ?
                "Connect to browse remote files. Local files can still be opened." : !screen.ftp.writable ?
                "Read-only while armed: remote uploads, deletion and renaming are disabled." :
                remotePane.selection.length ? screen.transferHint(remotePane) : localPane.selection.length ?
                screen.transferHint(localPane) : "Drag files between panels, or from your desktop into the remote panel. Folders are not transferred recursively."
            color: screen.muted
            font.pixelSize: 11
            wrapMode: Text.WordWrap
        }
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: screen.compact ? (screen.ftp.transfer ? 56 : 40) : 78; color: Theme.panel; border.color: screen.borderInk
            ColumnLayout {
                anchors.fill: parent; anchors.margins: 7; spacing: 3
                Text { Layout.fillWidth: true; text: screen.ftp.status; color: screen.fg; elide: Text.ElideRight; ToolTip.visible: statusHover.containsMouse; ToolTip.text: text; MouseArea { id: statusHover; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.NoButton } }
                ProgressBar { Layout.fillWidth: true; from: 0; to: 1; value: screen.ftp.progress; indeterminate: screen.ftp.busy&&screen.ftp.transfer==="" }
                Text { visible: !screen.compact || !!screen.ftp.transfer; Layout.fillWidth: true; text: screen.ftp.transfer || "Drag files between panels • Ctrl/Shift multi-select • Ctrl+C / Ctrl+V • F5 refresh"; color: screen.muted; font.pixelSize: 11; elide: Text.ElideRight }
            }
        }
    }
    AppDialog {
        id: resetDialog; anchors.centerIn: parent; modal: true; title: "Reset FTP sessions?"
        primaryText: "Reset sessions"
        secondaryText: "Cancel"
        onAccepted: screen.ftp.resetSessions()
        width: Math.min(460, screen.width-20)
        contentItem: Column {
            Text { width: parent.width; textFormat: Text.PlainText; color: screen.fg; wrapMode: Text.WordWrap; text: "Close all FTP sessions on the autopilot. This may interrupt other FTP clients; use only to recover a stuck session." }
        }
    }
    AppDialog {
        id: deleteDialog; anchors.centerIn: parent; modal: true; title: "Confirm remote deletion"
        property var names: []
        property string originalPath: ""
        primaryText: "Delete"
        secondaryText: "Cancel"
        onAccepted: {
            if (screen.ready && screen.ftp.writable && originalPath === screen.ftp.remotePath)
                screen.ftp.remove(names)
            else screen.interactionHint = "Deletion cancelled: connection or remote folder changed."
        }
        width: Math.min(460, screen.width-20)
        contentItem: Column {
            Text { width: parent.width; textFormat: Text.PlainText; color: screen.fg; wrapMode: Text.WordWrap; text: "Permanently delete "+deleteDialog.names.length+" selected item(s) from the flight controller? Only empty folders can be deleted.\n\n"+deleteDialog.names.slice(0,8).join("\n")+(deleteDialog.names.length>8?"\n…":"") }
        }
    }
    AppDialog {
        id: nameDialog; anchors.centerIn: parent; modal: true
        property bool renaming: false
        property string oldName: ""
        property string originalPath: ""
        title: renaming?"Rename remote item":"New remote folder"
        width: Math.min(420, screen.width-20)
        primaryText: renaming ? "Rename" : "Create folder"
        primaryEnabled: screen.ready && screen.ftp.writable && nameInput.text.trim().length > 0
        onOpened: { nameInput.forceActiveFocus();nameInput.selectAll() }
        onAccepted: {
            if (!screen.ready || !screen.ftp.writable || originalPath !== screen.ftp.remotePath) {
                screen.interactionHint = "Operation cancelled: connection or remote folder changed."
                return
            }
            if (renaming) screen.ftp.renameEntry(oldName,nameInput.text)
            else screen.ftp.makeDirectory(nameInput.text)
        }
        contentItem: AppTextField { id: nameInput; implicitWidth: 320; placeholderText: "Name"; selectByMouse: true; onAccepted: if (nameDialog.primaryEnabled) nameDialog.accept() }
    }
}
