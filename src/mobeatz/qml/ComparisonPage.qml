import QtQuick 2.15
import "."

// Trends over the weeks and trainings laid over each other, opened from the list of the trainings
MobeatzPage {
    id: page
    objectName: "comparisonPage"
    property QtObject trainings // TrainingStore
    readonly property QtObject comparison: trainings ? trainings.comparison : null
    property string tab: "trends"
    property alias chosen: comparePanel.chosen
    signal opened(string id)

    title: "Vergleich und Trends"

    // The back button of Android: first out of the comparison to the choice of trainings
    function goBack() { return tab === "compare" && comparePanel.goBack() }

    Component.onCompleted: if (comparison) comparison.open()
    Component.onDestruction: if (comparison) comparison.close()

    Row {
        id: tabs
        // In landscape beside the title, height is scarce there
        x: page.landscape ? parent.width - width - page.closeButton.width - 16 : 0
        y: page.landscape ? -height - 8 : 0
        spacing: 6
        Repeater {
            model: [{ id: "trends", name: "Trends" }, { id: "compare", name: "Vergleichen" }, { id: "rules", name: "Erklärung" }]
            Choice {
                objectName: "tab-" + modelData.id
                text: modelData.name
                selected: page.tab === modelData.id
                onClicked: page.tab = modelData.id
            }
        }
    }
    Text {
        id: progress
        objectName: "figuresProgress"
        y: page.landscape ? 0 : tabs.height + 4
        visible: page.comparison !== null && page.comparison.running
        text: visible ? "Kennzahlen werden berechnet: " + page.comparison.done + " von " + page.comparison.total : ""
        color: Style.accent
        font { family: Style.textFont; pixelSize: 15 }
    }

    Item {
        anchors { fill: parent; topMargin: (page.landscape ? 0 : tabs.height + 8) + (progress.visible ? progress.height + 4 : 0) }
        TrendsPanel {
            anchors.fill: parent
            visible: page.tab === "trends"
            comparison: page.comparison
            landscape: page.landscape
            onOpened: page.opened(id)
        }
        ComparePanel {
            id: comparePanel
            anchors.fill: parent
            visible: page.tab === "compare"
            comparison: page.comparison
            landscape: page.landscape
        }
        ComparisonRules {
            anchors.fill: parent
            visible: page.tab === "rules"
        }
    }
}
