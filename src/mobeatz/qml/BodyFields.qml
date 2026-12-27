import QtQuick 2.15
import "."

// Weight, height, FTP and sex, on the page of the heart rate zones and in the wizard. Nothing is stored before save()
Column {
    id: fields
    property QtObject body // BodyData
    property string sex: body ? body.sex : ""
    signal accepted()
    spacing: 8

    // Why it is refused, else an empty text
    function save() { return body.save(weightField.text, heightField.text, sex, ftpField.text) }

    NumberField {
        id: weightField
        objectName: "weightField"
        width: parent.width
        label: "Gewicht"
        hint: fields.body && fields.body.weight === "" ? "fehlt, Mobeatz rechnet mit 75 kg" : "in kg"
        decimal: true
        text: fields.body ? fields.body.weight : ""
        onAccepted: fields.accepted()
    }
    NumberField {
        id: heightField
        objectName: "heightField"
        width: parent.width
        label: "Größe"
        hint: fields.body && fields.body.height === "" ? "fehlt, Mobeatz rechnet mit 175 cm" : "in cm"
        text: fields.body ? fields.body.height : ""
        onAccepted: fields.accepted()
    }
    NumberField {
        id: ftpField
        objectName: "ftpField"
        width: parent.width
        label: "FTP"
        hint: (fields.body && fields.body.ftp === "" ? "fehlt, " : "") + "in Watt, für die Farben am Rad"
        text: fields.body ? fields.body.ftp : ""
        onAccepted: fields.accepted()
    }
    Text {
        topPadding: 4
        text: "Geschlecht"
        color: Style.text
        font { family: Style.boldFont; bold: true; pixelSize: 17 }
    }
    Text {
        width: parent.width
        text: "Freiwillig, für deinen Verbrauch in Ruhe und damit die aktiven Kalorien. Die Formel kennt nur diese zwei und nimmt ohne Angabe „Männlich“."
        color: Style.dimText
        wrapMode: Text.WordWrap
        font { family: Style.textFont; pixelSize: 13 }
    }
    Row {
        spacing: 8
        Repeater {
            model: [{ id: "Female", text: "Weiblich" }, { id: "Male", text: "Männlich" }]
            Choice {
                objectName: "sex" + modelData.id
                text: modelData.text
                selected: fields.sex === modelData.id
                onClicked: fields.sex = selected ? "" : modelData.id
            }
        }
    }
}
