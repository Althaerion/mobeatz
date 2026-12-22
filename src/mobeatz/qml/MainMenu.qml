import QtQuick 2.15
import "."

// The main menu, at most seven entries. An entry of a function that is off is not shown (AppFunctions, menu)
Rectangle {
    id: menu
    objectName: "mainMenu"
    property QtObject app // MobeatzApp
    property real insetLeft: 0
    property real insetRight: 0
    property real insetTop: 0
    property real insetBottom: 0
    signal closeRequested()
    signal pageRequested(string source)

    // One line per page, only finished ones. Kept free, in this order: trainer (07) before history
    readonly property var entries: [
        { id: "history", name: "Trainings", source: "TrainingsPage.qml" },
        { id: "targets", name: "Vorgaben", source: "PlansPage.qml" },
        { id: "healthConnect", name: "Health Connect", source: "HealthConnectPage.qml" },
        { id: "zones", name: "Pulszonen", source: "HeartZonesPage.qml" },
        { id: "views", name: "Ansichten", source: "ViewsPage.qml" },
        { id: "rawRecordings", name: "Rohdaten", source: "RawRecordings.qml" },
        { id: "settings", name: "Einstellungen", source: "SettingsPage.qml" }
    ]

    color: "#c0100a12"
    MouseArea { anchors.fill: parent; hoverEnabled: true; onClicked: menu.closeRequested(); onWheel: wheel.accepted = true }

    Rectangle {
        anchors { left: parent.left; bottom: parent.bottom; leftMargin: menu.insetLeft + 12; bottomMargin: menu.insetBottom + 12 }
        width: Math.min(parent.width - menu.insetLeft - menu.insetRight - 24, 340)
        height: Math.min(list.height + 24, parent.height - menu.insetTop - menu.insetBottom - 24)
        radius: 24
        color: Style.card
        MouseArea { anchors.fill: parent }
        Flickable {
            anchors { fill: parent; margins: 12 }
            contentHeight: list.height
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            Column {
                id: list
                width: parent.width
                Repeater {
                    model: menu.entries
                    FrameButton {
                        objectName: "menu_" + modelData.id
                        width: list.width
                        visible: {
                            menu.app && menu.app.functions.list // again when it changes
                            return menu.app !== null && menu.app.functions.isMenuVisible(modelData.id)
                        }
                        text: modelData.name
                        fill: "transparent"; ink: Style.text
                        onClicked: menu.pageRequested(modelData.source)
                    }
                }
            }
        }
    }
}
