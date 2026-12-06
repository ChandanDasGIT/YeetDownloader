pragma ComponentBehavior: Bound

import QtCore
import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import Qt.labs.folderlistmodel

// The app's own folder chooser, in the app's colours: places on the side,
// a clickable path bar, the folders of the current one, Cancel / "Use this folder".
// Click a folder to open it. Keys: arrows pick a row, Enter opens it (or, with
// none picked, uses the shown folder), Backspace goes up, Esc cancels.
Popup {
    id: root

    property string title: "Choose a folder"
    property string folder: ""                 // local path, "/" between folders
    property var drives: []                    // read each time it opens

    readonly property color hoverColor: Qt.alpha(Material.foreground, 0.07)
    readonly property var places: {
        const list = []
        const add = (name, location) => {
            const path = downloadPanel.localPath(StandardPaths.writableLocation(location))
            if (downloadPanel.isFolder(path) && !list.some((p) => p.path === path))
                list.push({ name: name, path: path })
        }
        add("Home", StandardPaths.HomeLocation)
        add("Downloads", StandardPaths.DownloadLocation)
        add("Videos", StandardPaths.MoviesLocation)
        add("Music", StandardPaths.MusicLocation)
        return list
    }

    signal picked(string path)

    function pick(startFolder) {
        folder = downloadPanel.isFolder(startFolder) ? startFolder : places.length > 0 ? places[0].path : "/"
        drives = downloadPanel.otherDrives()
        open()
        list.forceActiveFocus()
    }

    function goTo(path) {
        if (downloadPanel.isFolder(path))
            folder = path
    }

    function goUp() {
        if (!downloadPanel.isRootFolder(folder))
            folder = downloadPanel.parentFolder(folder)
    }

    function accept() {
        root.picked(folder)
        close()
    }

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(parent ? parent.width - 32 : 600, 600)
    height: Math.min(parent ? parent.height - 32 : 500, 500)
    modal: true
    focus: true
    padding: 0
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 150 }
        NumberAnimation { property: "scale"; from: 0.95; to: 1; duration: 150; easing.type: Easing.OutCubic }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; to: 0; duration: 100 }
    }

    background: Rectangle {
        color: root.Material.dialogColor
        radius: 12
        border.color: root.Material.dividerColor
    }

    FolderListModel {
        id: folders
        folder: downloadPanel.folderUrl(root.folder)
        showFiles: false
        showDirsFirst: true
        showDotAndDotDot: false
        showHidden: hiddenCheck.checked
        sortCaseSensitive: false
    }

    contentItem: ColumnLayout {
        spacing: 0

        // ---- Title
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 20
            Layout.rightMargin: 8
            Layout.topMargin: 8
            spacing: 10

            FolderIcon { color: root.Material.accent }

            Label {
                Layout.fillWidth: true
                text: root.title
                font.pixelSize: 16
                font.bold: true
                elide: Text.ElideRight
            }

            ToolButton {
                text: "✕"
                font.pixelSize: 14
                onClicked: root.close()
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 12
            Layout.rightMargin: 16
            spacing: 12

            // ---- Places
            ColumnLayout {
                Layout.preferredWidth: 140
                Layout.fillWidth: false
                Layout.fillHeight: true
                spacing: 2

                Repeater {
                    model: root.places
                    delegate: Place {
                        required property var modelData
                        label: modelData.name
                        target: modelData.path
                    }
                }

                Label {
                    Layout.topMargin: 10
                    Layout.leftMargin: 10
                    visible: root.drives.length > 0
                    text: "Drives"
                    color: root.Material.accent
                    font.pixelSize: 11
                    font.bold: true
                }

                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    spacing: 2
                    model: root.drives
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    delegate: Place {
                        required property var modelData
                        width: ListView.view.width
                        drive: true
                        label: modelData.name
                        target: modelData.path
                    }
                }

                CheckBox {
                    id: hiddenCheck
                    Layout.leftMargin: -4
                    text: "Hidden folders"
                    font.pixelSize: 12
                }
            }

            // ---- Current folder
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 8

                // Path bar: up, then each part of the path (click to go there)
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 4

                    ToolButton {
                        implicitWidth: 36
                        implicitHeight: 36
                        text: "↑"
                        font.pixelSize: 17
                        enabled: !downloadPanel.isRootFolder(root.folder)
                        ToolTip.visible: hovered
                        ToolTip.delay: 500
                        ToolTip.text: "Up one folder (Backspace)"
                        onClicked: root.goUp()
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 32
                        radius: height / 2
                        color: root.hoverColor
                        clip: true

                        ListView {
                            id: crumbs
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            orientation: ListView.Horizontal
                            boundsBehavior: Flickable.StopAtBounds
                            model: downloadPanel.pathParts(root.folder)
                            onCountChanged: positionViewAtEnd()
                            onWidthChanged: positionViewAtEnd()

                            delegate: Row {
                                id: crumb
                                required property var modelData
                                required property int index
                                readonly property bool last: index === crumbs.count - 1

                                height: crumbs.height

                                Label {
                                    // "/" is followed by "home" directly; "C:" gets a "›"
                                    visible: crumb.index > 1 || (crumb.index === 1 && crumbs.model[0].name !== "/")
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "›"
                                    opacity: 0.5
                                }

                                Label {
                                    anchors.verticalCenter: parent.verticalCenter
                                    leftPadding: 5
                                    rightPadding: 5
                                    text: crumb.modelData.name
                                    font.pixelSize: 13
                                    font.bold: crumb.last
                                    color: !crumb.last && crumbHover.hovered ? root.Material.accent : root.Material.foreground
                                    opacity: crumb.last || crumbHover.hovered ? 1 : 0.7

                                    HoverHandler { id: crumbHover; cursorShape: Qt.PointingHandCursor }
                                    TapHandler { onTapped: root.goTo(crumb.modelData.path) }
                                }
                            }
                        }
                    }
                }

                // The folders
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: 8
                    color: "transparent"
                    border.color: root.Material.dividerColor

                    ListView {
                        id: list
                        anchors.fill: parent
                        anchors.margins: 4
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        spacing: 1
                        model: folders
                        currentIndex: -1
                        keyNavigationEnabled: true
                        highlightMoveDuration: 0
                        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                        Keys.onReturnPressed: list.enterPressed()
                        Keys.onEnterPressed: list.enterPressed()
                        Keys.onPressed: (event) => {
                            if (event.key === Qt.Key_Backspace) {
                                root.goUp()
                                event.accepted = true
                            }
                        }

                        function enterPressed() {
                            if (currentIndex >= 0 && currentItem)
                                root.goTo(currentItem.filePath)
                            else
                                root.accept()
                        }

                        // A new folder starts at the top, nothing picked, and fades in
                        Connections {
                            target: folders
                            function onFolderChanged() {
                                list.currentIndex = -1
                                list.contentY = 0
                                listFade.restart()
                            }
                        }
                        NumberAnimation {
                            id: listFade
                            target: list
                            property: "opacity"
                            from: 0.3
                            to: 1
                            duration: 150
                        }

                        delegate: Rectangle {
                            id: row
                            required property string fileName
                            required property string filePath
                            required property int index
                            readonly property bool current: ListView.isCurrentItem

                            width: ListView.view.width
                            height: 36
                            radius: 6
                            color: current ? Qt.alpha(root.Material.accent, 0.18) : rowHover.hovered ? root.hoverColor : "transparent"

                            HoverHandler { id: rowHover; cursorShape: Qt.PointingHandCursor }
                            TapHandler { onTapped: root.goTo(row.filePath) }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 10

                                FolderIcon {
                                    color: rowHover.hovered || row.current ? root.Material.accent : root.Material.hintTextColor
                                }

                                Label {
                                    Layout.fillWidth: true
                                    text: row.fileName
                                    font.pixelSize: 13
                                    elide: Text.ElideRight
                                }

                                Label {
                                    text: "›"
                                    font.pixelSize: 16
                                    opacity: rowHover.hovered || row.current ? 0.6 : 0
                                }
                            }
                        }

                        Label {
                            anchors.centerIn: parent
                            visible: folders.status === FolderListModel.Ready && folders.count === 0
                            text: "No folders in here"
                            opacity: 0.6
                        }
                    }
                }
            }
        }

        // ---- The chosen folder and the buttons
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 20
            Layout.rightMargin: 16
            Layout.topMargin: 4
            Layout.bottomMargin: 8
            spacing: 4

            Label {
                Layout.fillWidth: true
                text: downloadPanel.displayPath(root.folder)
                font.pixelSize: 12
                opacity: 0.7
                elide: Text.ElideMiddle
            }

            Button {
                text: "Cancel"
                flat: true
                onClicked: root.close()
            }

            Button {
                text: "Use this folder"
                highlighted: true
                onClicked: root.accept()
            }
        }
    }

    // A folder drawn from two rectangles: the tab and the body.
    component FolderIcon: Item {
        id: icon
        property color color: root.Material.foreground
        implicitWidth: 16
        implicitHeight: 13

        Rectangle { width: 7; height: 5; radius: 1.5; color: icon.color }
        Rectangle { y: 2; width: 16; height: 11; radius: 2; color: icon.color }
    }

    // A drive: a flat box with a light.
    component DriveIcon: Item {
        id: driveIcon
        property color color: root.Material.foreground
        implicitWidth: 16
        implicitHeight: 13

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 16; height: 9; radius: 2
            color: driveIcon.color
            Rectangle {
                anchors.right: parent.right; anchors.rightMargin: 3
                anchors.verticalCenter: parent.verticalCenter
                width: 3; height: 3; radius: 1.5
                color: root.Material.dialogColor
            }
        }
    }

    // A shortcut in the side bar.
    component Place: Rectangle {
        id: place
        property string label
        property string target
        property bool drive: false
        readonly property bool current: root.folder === target

        Layout.fillWidth: true
        implicitHeight: 34
        radius: 6
        color: current ? Qt.alpha(root.Material.accent, 0.18) : placeHover.hovered ? root.hoverColor : "transparent"

        HoverHandler { id: placeHover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: root.goTo(place.target) }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.rightMargin: 8
            spacing: 10

            Loader {
                sourceComponent: place.drive ? driveComp : folderComp
                Component { id: folderComp; FolderIcon { color: place.current ? root.Material.accent : root.Material.hintTextColor } }
                Component { id: driveComp; DriveIcon { color: place.current ? root.Material.accent : root.Material.hintTextColor } }
            }

            Label {
                Layout.fillWidth: true
                text: place.label
                font.pixelSize: 13
                color: place.current ? root.Material.accent : root.Material.foreground
                elide: Text.ElideRight
            }
        }
    }
}
