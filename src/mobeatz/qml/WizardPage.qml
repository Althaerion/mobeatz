import QtQuick 2.15
import "."

// Chooses the functions of the app in four steps. Nothing changes before the end
MobeatzPage {
    id: page
    objectName: "wizardPage"
    property bool firstStart: app !== null && app.functions.firstStart
    property int step: 0
    property var chosen: ({}) // id: true
    property var restart: []  // names of functions that wait for the next start of the app
    readonly property bool done: restart.length > 0

    readonly property var steps: [
        { group: "devices", title: "Geräte", text: "Worauf trainierst du?" },
        { group: "sensors", title: "Sensoren", text: "Was trägst oder nutzt du dazu?" },
        { group: "services", title: "Dienste", text: "Wohin sollen deine Trainings und Werte?" },
        { group: "extras", title: "Extras", text: "Was soll Mobeatz sonst noch können?" }
    ]

    title: done ? "Gespeichert" : steps[step].title
    closeText: firstStart ? "Überspringen" : "Abbrechen"
    closeButton.objectName: "cancelButton"
    closeButton.visible: !done
    closeButton.fill: Style.card
    closeButton.ink: Style.text

    function functionsOf(group) {
        return app ? app.functions.list.filter(function (entry) { return entry.group === group }) : []
    }
    function choose(id, on) {
        var next = Object.assign({}, chosen)
        next[id] = on
        chosen = next
    }
    function goBack() {
        if (done || step === 0)
            return false
        step--
        return true
    }
    function next() {
        if (done) {
            closeRequested()
        } else if (step < steps.length - 1) {
            step++
        } else {
            restart = app.functions.select(Object.keys(chosen).filter(function (id) { return chosen[id] }))
            if (!done)
                closeRequested()
        }
    }
    onStepChanged: list.contentY = 0

    Component.onCompleted: {
        var now = {}
        var functions = app ? app.functions.list : []
        for (var i = 0; i < functions.length; i++)
            now[functions[i].id] = functions[i].on
        chosen = now
    }

    Text {
        id: question
        width: parent.width
        text: page.done ? "" : page.steps[page.step].text
        color: Style.dimText
        wrapMode: Text.WordWrap
        font { family: Style.textFont; pixelSize: 17 }
    }

    Flickable {
        id: list
        visible: !page.done
        anchors { left: parent.left; right: parent.right; top: question.bottom; bottom: buttons.top; topMargin: 12; bottomMargin: 12 }
        contentHeight: rows.height
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        Grid {
            id: rows
            width: parent.width
            columns: page.landscape ? 2 : 1
            spacing: 8
            Repeater {
                model: page.functionsOf(page.steps[page.step].group)
                FunctionRow {
                    objectName: "function_" + modelData.id
                    width: (rows.width - (rows.columns - 1) * rows.spacing) / rows.columns
                    text: modelData.name
                    note: modelData.text
                    checked: page.chosen[modelData.id] === true
                    onClicked: page.choose(modelData.id, checked)
                }
            }
        }
    }

    Text {
        objectName: "restartText"
        visible: page.done
        width: Math.min(parent.width, 560)
        text: "Deine Auswahl gilt. " + page.restart.join(", ") + (page.restart.length === 1 ? " folgt" : " folgen")
              + " vollständig, sobald du die App schließt und neu öffnest."
        color: Style.text
        wrapMode: Text.WordWrap
        lineHeight: 1.2
        font { family: Style.textFont; pixelSize: 18 }
    }

    Item {
        id: buttons
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 48
        FrameButton {
            objectName: "previousButton"
            visible: page.step > 0 && !page.done
            text: "Zurück"
            fill: Style.card; ink: Style.text
            onClicked: page.goBack()
        }
        Text {
            anchors.centerIn: parent
            visible: !page.done
            text: (page.step + 1) + " von " + page.steps.length
            color: Style.dimText
            font { family: Style.textFont; pixelSize: 15 }
        }
        FrameButton {
            objectName: "nextButton"
            anchors.right: parent.right
            text: page.done || page.step === page.steps.length - 1 ? "Fertig" : "Weiter"
            fill: Style.accent; ink: Style.ink
            onClicked: page.next()
        }
    }
}
