import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The update window: a newer version (with what's new), its download and
// install, and the answers to "Check for updates now". It opens itself when
// the updater has something to say (updater.showWindow).
Window {
    id: root

    property bool appBusy: false // a video is downloading: no install or restart now

    readonly property string state: updater.state
    readonly property bool working: state === "checking" || state === "downloading" || state === "installing"

    flags: Qt.Dialog
    modality: Qt.WindowModal
    title: "Update YeetDownloader"
    width: 480
    height: 400
    minimumWidth: 400
    minimumHeight: 260
    color: Material.dialogColor

    Connections {
        target: updater
        function onShowWindow() {
            root.show()
            root.requestActivate()
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 12
        focus: true

        Keys.onEscapePressed: root.close()

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 17
            font.bold: true
            text: {
                switch (root.state) {
                case "checking": return "Checking for updates…"
                case "latest": return "YeetDownloader is up to date"
                case "checkFailed": return "Couldn't check for updates"
                case "downloading": return "Downloading YeetDownloader " + updater.version + "…"
                case "installing": return "Installing YeetDownloader " + updater.version + "…"
                case "ready": return "YeetDownloader " + updater.version + " is ready"
                case "failed": return "The update didn't work"
                default: return updater.unfinished ? "The update to " + updater.version + " didn't finish"
                                                   : "YeetDownloader " + updater.version + " is out"
                }
            }
        }

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            opacity: root.state === "failed" || root.state === "checkFailed" ? 1 : 0.75
            color: root.state === "failed" || root.state === "checkFailed" ? Material.color(Material.Red, Material.Shade400)
                                                                         : Material.foreground
            visible: text !== ""
            text: {
                switch (root.state) {
                case "latest": return "You have the newest version, " + updater.currentVersion + "."
                case "checkFailed": return updater.error
                case "failed": return updater.error
                case "ready":
                    return Qt.platform.os === "windows"
                           ? "Restart now: the app closes, the installer runs, then the app starts again."
                           : "Restart the app to use it."
                case "available":
                    if (updater.unfinished)
                        return "You still have " + updater.currentVersion + ". Try it again, or get it from the release page."
                    if (!updater.canInstall)
                        return "You have " + updater.currentVersion + ". This copy can't update itself (it was built from "
                               + "source, or there's no file for it in the release): get the new version from its release page."
                    return "You have " + updater.currentVersion + "."
                default: return ""
                }
            }
        }

        // What's new
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: (root.state === "available" || root.state === "downloading") && updater.notes !== ""
            clip: true

            Label {
                width: root.width - 40
                wrapMode: Text.Wrap
                textFormat: Text.MarkdownText
                text: updater.notes
                onLinkActivated: (link) => Qt.openUrlExternally(link)
            }
        }

        Item {
            Layout.fillHeight: true
            visible: !((root.state === "available" || root.state === "downloading") && updater.notes !== "")
        }

        ProgressBar {
            Layout.fillWidth: true
            visible: root.working
            indeterminate: root.state !== "downloading"
            value: updater.progress
        }

        Label {
            Layout.fillWidth: true
            visible: root.appBusy && (root.state === "available" || root.state === "ready" || root.state === "failed")
            wrapMode: Text.Wrap
            font.pixelSize: 12
            opacity: 0.7
            text: "A video is downloading: the update waits until it's done."
        }

        // Buttons
        RowLayout {
            Layout.fillWidth: true
            spacing: 4

            Button {
                text: "Skip this version"
                flat: true
                visible: root.state === "available" && !updater.unfinished
                onClicked: {
                    updater.skipThisVersion()
                    root.close()
                }
            }

            Item { Layout.fillWidth: true }

            Button {
                text: "Release page"
                flat: true
                visible: (root.state === "available" && (!updater.canInstall || updater.unfinished)) || root.state === "failed"
                onClicked: updater.openReleasePage()
            }

            Button {
                text: root.state === "downloading" ? "Cancel" : root.state === "available" || root.state === "ready" ? "Later" : "Close"
                flat: true
                enabled: root.state !== "installing"
                onClicked: {
                    if (root.state === "downloading")
                        updater.cancel()
                    else
                        root.close()
                }
            }

            Button {
                text: root.state === "ready" ? "Restart now"
                      : root.state === "checkFailed" ? "Try again"
                      : root.state === "failed" || updater.unfinished ? "Try again" : "Update now"
                highlighted: true
                visible: root.state === "ready" || root.state === "checkFailed"
                         || ((root.state === "available" || root.state === "failed") && updater.canInstall)
                enabled: !root.appBusy || root.state === "checkFailed"
                onClicked: {
                    if (root.state === "ready")
                        updater.restartNow()
                    else if (root.state === "checkFailed")
                        updater.checkNow()
                    else
                        updater.startUpdate()
                }
            }
        }
    }
}
