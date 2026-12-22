import QtQuick 2.15
import "."

// Page with all metrics, sorted into groups, with a search
Rectangle {
    id: picker
    property QtObject live
    property string current // id of the metric to mark
    property real insetLeft: 0
    property real insetRight: 0
    property real insetTop: 0
    property real insetBottom: 0
    signal chosen(string metricId)
    signal canceled()

    readonly property bool landscape: width > height
    readonly property real marginLeft: Math.max(20, insetLeft + 12)
    readonly property real marginRight: Math.max(20, insetRight + 12)

    // The only place that decides what is offered: [{name, metrics}]
    readonly property var groups: {
        var wanted = (search.text + search.preeditText).trim().toLowerCase()
        var all = [], metrics = live ? live.metrics : []
        for (var i = 0; i < metrics.length; i++) {
            var metric = metrics[i]
            if (!metric.offered) continue
            if ((metric.name + "\n" + metric.label + "\n" + metric.group).toLowerCase().indexOf(wanted) < 0) continue
            if (all.length === 0 || all[all.length - 1].name !== metric.group) all.push({ name: metric.group, metrics: [] })
            all[all.length - 1].metrics.push(metric)
        }
        return all
    }

    color: Style.ground
    MouseArea { anchors.fill: parent; onWheel: wheel.accepted = true } // nothing reaches the view below

    Text {
        id: title
        x: picker.marginLeft
        y: Math.max(12, picker.insetTop)
        height: 48
        verticalAlignment: Text.AlignVCenter
        text: "Messwert wählen"
        color: Style.text
        font { family: Style.numberFont; pixelSize: 22 }
    }
    FrameButton {
        id: cancel
        objectName: "cancelButton"
        anchors { right: parent.right; rightMargin: picker.marginRight; top: title.top }
        text: "Abbrechen"
        fill: Style.card
        onClicked: picker.canceled()
    }
    Rectangle {
        id: searchBox
        x: picker.landscape ? title.x + title.width + 24 : picker.marginLeft
        y: picker.landscape ? title.y : title.y + title.height + 8
        width: (picker.landscape ? cancel.x - 16 : picker.width - picker.marginRight) - x
        height: 48; radius: 24
        color: Style.card
        border { width: search.activeFocus ? 2 : 0; color: Style.accent }
        MouseArea { anchors.fill: parent; onClicked: { search.forceActiveFocus(); Qt.inputMethod.show() } }
        TextInput {
            id: search
            objectName: "searchText"
            anchors { fill: parent; leftMargin: 20; rightMargin: 20 }
            verticalAlignment: TextInput.AlignVCenter
            clip: true
            color: Style.text
            selectionColor: Style.accent
            selectedTextColor: Style.ink
            inputMethodHints: Qt.ImhNoPredictiveText
            Accessible.role: Accessible.EditableText
            Accessible.name: "Messwert suchen"
            onAccepted: Qt.inputMethod.hide()
            font { family: Style.textFont; pixelSize: 18 }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                visible: search.text === "" && search.preeditText === ""
                text: "Suchen"
                color: Style.dimText
                font: search.font
            }
        }
    }

    Text {
        objectName: "nothingFound"
        visible: picker.groups.length === 0
        x: picker.marginLeft; y: list.y + 16
        text: "Kein Messwert gefunden"
        color: Style.dimText
        font { family: Style.textFont; pixelSize: 18 }
    }

    Flickable {
        id: list
        objectName: "choices"
        x: picker.marginLeft
        y: searchBox.y + searchBox.height + 12
        width: picker.width - x - picker.marginRight
        height: picker.height - y
        clip: true
        contentHeight: column.height + Math.max(20, picker.insetBottom + 12)
        boundsBehavior: Flickable.StopAtBounds
        onContentHeightChanged: returnToBounds()

        Column {
            id: column
            width: parent.width
            spacing: 8
            Repeater {
                model: picker.groups
                Column {
                    id: group
                    objectName: "group_" + modelData.name
                    readonly property var metrics: modelData.metrics
                    width: column.width
                    spacing: 8
                    Text {
                        height: 34
                        verticalAlignment: Text.AlignBottom
                        text: modelData.name
                        color: Style.accent
                        Accessible.role: Accessible.Heading
                        Accessible.name: text
                        font { family: Style.boldFont; bold: true; pixelSize: 17 }
                    }
                    Grid {
                        id: grid
                        columns: Math.max(1, Math.floor(group.width / 280))
                        spacing: 8
                        Repeater {
                            model: group.metrics
                            Rectangle {
                                id: choice
                                objectName: "choice_" + modelData.id
                                readonly property bool marked: modelData.id === picker.current
                                width: (group.width - (grid.columns - 1) * grid.spacing) / grid.columns
                                height: 54; radius: 14
                                color: touch.pressed ? Qt.darker(Style.card, 1.3) : Style.card
                                border { width: marked ? 3 : 0; color: Style.accent }
                                Accessible.role: Accessible.Button
                                Accessible.name: modelData.name + (marked ? ", ausgewählt" : "")
                                Accessible.onPressAction: picker.chosen(modelData.id)
                                Text {
                                    anchors { left: parent.left; leftMargin: 16; right: now.left; rightMargin: 10; verticalCenter: parent.verticalCenter }
                                    text: modelData.name
                                    color: Style.text
                                    wrapMode: Text.WordWrap
                                    maximumLineCount: 2
                                    elide: Text.ElideRight
                                    font { family: Style.textFont; pixelSize: 17 }
                                }
                                Text {
                                    id: now
                                    anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
                                    text: modelData.available && modelData.unit !== "" ? modelData.text + " " + modelData.unit : modelData.text
                                    color: Style.dimText
                                    font { family: Style.textFont; pixelSize: 17 }
                                }
                                MouseArea { id: touch; anchors.fill: parent; onClicked: picker.chosen(modelData.id) }
                            }
                        }
                    }
                }
            }
        }
    }
}
