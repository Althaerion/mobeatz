import QtQuick 2.15
import "."

// The section of the plan: target, remaining time, what comes next and who sets the resistance. For any view, the view
// gives it place and width. wide: two columns side by side, less high
Rectangle {
    id: panel
    objectName: "planPanel"
    property QtObject plan // LiveState.plan
    property bool wide: false
    readonly property bool active: plan !== null && plan.active
    readonly property color dim: "#e0ffffff"

    visible: active || (plan !== null && plan.finished)
    height: visible ? content.height + 18 : 0
    radius: 14
    color: "#8c000000"

    Accessible.role: Accessible.StaticText
    Accessible.name: !active ? "Vorgabe geschafft" : title.text + ": " + target.text + ", " + rest.text + ", " + next.text
                               + (hint.text !== "" ? ", " + hint.text : "")

    function duration(seconds) {
        var s = seconds % 60, m = Math.floor(seconds / 60)
        return (m < 60 ? m : Math.floor(m / 60) + ":" + ("0" + m % 60).slice(-2)) + ":" + ("0" + s).slice(-2)
    }

    component Line: Text {
        width: parent.width
        color: panel.dim
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: 9
        elide: Text.ElideRight
        font { family: Style.textFont; pixelSize: 15 }
    }

    Grid {
        id: content
        x: 12; y: 8
        width: parent.width - 24
        columns: panel.wide && panel.active ? 2 : 1
        columnSpacing: 12
        readonly property real columnWidth: columns === 2 ? (width - columnSpacing) / 2 : width

        Column {
            width: content.columnWidth
            Line {
                id: title
                objectName: "planTitle"
                text: panel.active ? "Abschnitt " + (panel.plan.index + 1) + " von " + panel.plan.count : "Vorgabe geschafft"
            }
            Line {
                id: target
                objectName: "planTargetText"
                visible: panel.active
                text: panel.active ? panel.plan.target : ""
                color: "#ffffff"
                font { family: Style.numberFont; pixelSize: 24 }
            }
            Line {
                id: hint
                objectName: "planHint"
                visible: text !== ""
                text: panel.active ? panel.plan.resistanceText : ""
                font.pixelSize: 14
            }
        }
        Column {
            width: content.columnWidth
            visible: panel.active
            Line {
                id: rest
                objectName: "planRest"
                text: panel.active ? "noch " + panel.duration(panel.plan.remaining) : ""
                color: "#ffffff"
                font { family: Style.boldFont; bold: true; pixelSize: 20 }
            }
            Item {
                width: parent.width; height: 10
                Rectangle {
                    y: 3
                    width: parent.width; height: 4; radius: 2
                    color: "#4dffffff"
                    Rectangle {
                        objectName: "planProgress"
                        width: parent.width * (panel.active ? panel.plan.progress : 0); height: 4; radius: 2
                    }
                }
            }
            Line {
                id: next
                objectName: "planNextText"
                text: panel.active ? "danach " + panel.plan.nextTarget : ""
            }
        }
    }
}
