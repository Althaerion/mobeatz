import QtQuick 2.15
import "."

// A plan as a picture: one bar per section, wide as its duration and high as its target
Row {
    id: bars
    property var sections: [] // of PlanStore.plans or LiveState.plan
    readonly property int seconds: {
        var sum = 0
        for (var i = 0; i < sections.length; i++) sum += sections[i].seconds
        return Math.max(1, sum)
    }
    readonly property var zoneColors: ["#9fd0cf", "#7cc3a8", "#f3b25e", "#ea6f4c", "#b32650"]
    height: 28
    clip: true

    // Levels, watts and rpm have the highest one of the plan as their scale
    function highest(kind) {
        var most = 1
        for (var i = 0; i < sections.length; i++)
            if (sections[i].kind === kind) most = Math.max(most, sections[i].value)
        return kind === "zone" ? 5 : most
    }

    Repeater {
        model: bars.sections
        Item {
            width: bars.width * modelData.seconds / bars.seconds
            height: bars.height
            Rectangle {
                anchors.bottom: parent.bottom
                width: Math.max(1, parent.width - 1.5)
                height: Math.max(4, parent.height * modelData.value / bars.highest(modelData.kind))
                radius: Math.min(3, width / 2)
                color: modelData.kind === "zone" ? bars.zoneColors[modelData.value - 1] : Style.accent
            }
        }
    }
}
