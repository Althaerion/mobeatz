import QtQuick 2.15
import "."
import "trainingtext.js" as Texts

// The time of a training in the five zones, the hardest on top, as on a scale
Column {
    id: zones
    property var seconds: []  // zone 1 to 5
    property var limits: []   // lower limits in bpm
    readonly property int longest: Math.max.apply(null, [1].concat(seconds))
    readonly property int total: seconds.reduce(function (a, b) { return a + b }, 0)
    spacing: 8

    component Note: Text {
        color: Style.dimText
        font { family: Style.textFont; pixelSize: 15 }
    }

    Repeater {
        model: zones.seconds.length
        Item {
            id: zoneRow
            readonly property int zone: 5 - index
            readonly property int time: zones.seconds[zone - 1] || 0
            width: parent.width
            height: 34
            Column {
                width: 104
                anchors.verticalCenter: parent.verticalCenter
                Text {
                    text: zoneRow.zone + " " + Texts.zoneNames[zoneRow.zone - 1]
                    color: Style.text
                    font { family: Style.textFont; pixelSize: 15 }
                }
                Note { text: "ab " + (zones.limits[zoneRow.zone - 1] || 0) + " bpm"; font.pixelSize: 12 }
            }
            Rectangle {
                x: 108
                anchors.verticalCenter: parent.verticalCenter
                width: zoneRow.time > 0 ? Math.max(3, (parent.width - 108 - 104) * zoneRow.time / zones.longest) : 0
                height: 18
                radius: 4
                color: Style.zoneColors[zoneRow.zone - 1]
            }
            Text {
                objectName: "zoneTime" + zoneRow.zone
                anchors { right: percent.left; rightMargin: 6; verticalCenter: parent.verticalCenter }
                text: Texts.duration(zoneRow.time)
                color: Style.text
                font { family: Style.boldFont; bold: true; pixelSize: 15 }
            }
            Note {
                id: percent
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                width: 40
                horizontalAlignment: Text.AlignRight
                text: Math.round(100 * zoneRow.time / Math.max(1, zones.total)) + " %"
            }
        }
    }
}
