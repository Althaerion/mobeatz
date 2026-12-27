import QtQuick 2.15
import "."

// Chooses the functions of the app in five steps (the last of them the untried ones), then asks for weight and height. Nothing changes before the end.
// The first start leaves the untried ones out
MobeatzPage {
    id: page
    objectName: "wizardPage"
    property bool firstStart: app !== null && app.functions.firstStart
    property string only: "" // the group of the one step to show, see BetaPage.qml
    property bool withBeta: true
    property int step: 0
    property var chosen: ({}) // id: true
    property var restart: []  // names of functions that wait for the next start of the app
    readonly property bool done: restart.length > 0
    readonly property bool atBody: steps[step].group === ""

    readonly property var allSteps: [
        { group: "devices", title: "Geräte", text: "Worauf trainierst du?" },
        { group: "sensors", title: "Sensoren", text: "Was trägst oder nutzt du dazu?" },
        { group: "services", title: "Dienste", text: "Wohin sollen deine Trainings und Werte?" },
        { group: "extras", title: "Extras", text: "Was soll Mobeatz sonst noch können?" },
        { group: "beta", title: "Beta", text: "Noch unerprobt. Schalte ein, was du testen willst." },
        { group: "", title: "Körper", text: "Damit deine Kalorien stimmen. Du kannst es auch später unter „Pulszonen“ eintragen." }
    ]
    readonly property var steps: allSteps.filter(function (entry) {
        return only !== "" ? entry.group === only : withBeta || entry.group !== "beta"
    })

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
    function chooseAll(group, on) {
        var next = Object.assign({}, chosen)
        functionsOf(group).forEach(function (entry) { next[entry.id] = on })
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
            if (atBody) {
                Qt.inputMethod.commit() // what is still being typed
                bodyError.text = bodyFields.save()
                if (bodyError.text !== "")
                    return
                Qt.inputMethod.hide()
            }
            restart = app.functions.select(Object.keys(chosen).filter(function (id) { return chosen[id] }))
            if (!done)
                closeRequested()
        }
    }
    onStepChanged: list.contentY = 0

    Component.onCompleted: {
        withBeta = !firstStart // once: the end of the wizard ends the first start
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
        contentHeight: page.atBody ? body.height : choices.height
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        Column {
            id: choices
            width: parent.width
            visible: !page.atBody
            spacing: 8
            Row {
                visible: page.steps[page.step].group === "beta"
                spacing: 8
                FrameButton {
                    objectName: "allOnButton"
                    text: "Alle einschalten"
                    fill: Style.card; ink: Style.text
                    onClicked: page.chooseAll("beta", true)
                }
                FrameButton {
                    objectName: "allOffButton"
                    text: "Alle ausschalten"
                    fill: Style.card; ink: Style.text
                    onClicked: page.chooseAll("beta", false)
                }
            }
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
        Column {
            id: body
            visible: page.atBody // keeps what was typed
            width: Math.min(parent.width, 560)
            spacing: 8
            Text {
                id: bodyError
                objectName: "bodyError"
                width: parent.width
                visible: text !== ""
                color: "#ff9a8a"
                wrapMode: Text.WordWrap
                font { family: Style.boldFont; bold: true; pixelSize: 15 }
                Accessible.role: Accessible.AlertMessage
                Accessible.name: text
            }
            BodyFields {
                id: bodyFields
                width: parent.width
                body: page.app ? page.app.body : null
                onAccepted: Qt.inputMethod.hide()
            }
        }
    }

    Text {
        objectName: "restartText"
        visible: page.done
        width: Math.min(parent.width, 560)
        text: "Deine Auswahl ist gespeichert. Schließe die App und öffne sie neu, damit sie überall wirkt.\n\nBetroffen: "
              + page.restart.join(", ")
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
            visible: !page.done && page.steps.length > 1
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
