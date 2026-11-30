// Probes xochitl's library import and export from an AppLoad app: whether
// DocumentImporter (xofm.libs.library) and PlatformHelpers (com.remarkable)
// are reachable, importing /home/root/probe-import.pdf, and exporting the
// document whose id is in /home/root/probe-export-id.txt.
import QtQuick

Rectangle {
    id: root
    anchors.fill: parent
    color: "white"

    property var importer: null
    property var helpers: null
    property string status: ""

    function log(message) {
        console.log("library-probe:", message)
        status = message + "\n" + status
    }

    function describe(object) {
        const names = []
        for (const key in object) {
            names.push(key + ":" + typeof object[key])
        }
        return names.join(", ")
    }

    Component.onCompleted: {
        try {
            const holder = Qt.createQmlObject("import QtQml; import xofm.libs.library; QtObject { property var value: DocumentImporter }", root)
            importer = holder.value
            log("DocumentImporter: " + importer + " { " + describe(importer) + " }")
            importer.imported.connect((document, parent) => log("imported: " + document + " in " + parent))
            importer.failed.connect(url => log("import failed: " + url))
            importer.finished.connect(() => log("import finished"))
        } catch (error) {
            log("DocumentImporter unavailable: " + error)
        }
        try {
            const holder = Qt.createQmlObject("import QtQml; import com.remarkable; QtObject { property var value: PlatformHelpers }", root)
            helpers = holder.value
            log("PlatformHelpers: " + helpers + " { " + describe(helpers) + " }")
        } catch (error) {
            log("PlatformHelpers unavailable: " + error)
        }
    }

    Column {
        anchors.fill: parent
        anchors.margins: 40
        spacing: 30

        Rectangle {
            width: 400; height: 100; border.width: 3
            Text { anchors.centerIn: parent; text: "Import"; font.pixelSize: 40 }
            MouseArea {
                anchors.fill: parent
                onClicked: {
                    try {
                        root.importer.importFromUrls(["file:///home/root/probe-import.pdf"], "")
                        root.log("importFromUrls called")
                    } catch (error) {
                        root.log("importFromUrls threw: " + error)
                    }
                }
            }
        }
        Rectangle {
            width: 400; height: 100; border.width: 3
            Text { anchors.centerIn: parent; text: "Export"; font.pixelSize: 40 }
            MouseArea {
                anchors.fill: parent
                onClicked: {
                    const request = new XMLHttpRequest()
                    request.open("GET", "file:///home/root/probe-export-id.txt", false)
                    request.send()
                    const id = request.responseText.trim()
                    try {
                        // ExportType: ExportPdf is the first value
                        const result = root.helpers.exportFile("/home/root/probe-export.pdf", id, 0, "", false, [])
                        root.log("exportFile(" + id + ") returned " + result)
                    } catch (error) {
                        root.log("exportFile threw: " + error)
                    }
                }
            }
        }
        Text {
            width: parent.width
            wrapMode: Text.WrapAnywhere
            font.pixelSize: 22
            text: root.status
        }
    }
}
