pragma Singleton
import QtQuick 2.15

// Fonts and colors of all pages of Mobeatz. Use in a file of this folder: import "."
QtObject {
    id: style

    // Fonts of the prototype (OFL, licenses in src/mobeatz/fonts). Numbers and headlines, texts, bold texts
    // (with font.bold: true)
    readonly property string numberFont: numberLoader.name
    readonly property string textFont: textLoader.name
    readonly property string boldFont: boldLoader.name
    readonly property string posterFont: posterLoader.name // narrow and very bold, only for the view Plakat

    readonly property FontLoader posterLoader: FontLoader { source: "../fonts/Anton-Regular.ttf" }
    readonly property FontLoader numberLoader: FontLoader { source: "../fonts/Lexend-ExtraBold.ttf" }
    readonly property FontLoader textLoader: FontLoader { source: "../fonts/FamiljenGrotesk-Medium.ttf" }
    readonly property FontLoader boldLoader: FontLoader { source: "../fonts/FamiljenGrotesk-Bold.ttf" }

    // Pages without a view: background, card, text, main button
    readonly property color ground: "#1d1420"
    readonly property color card: "#33263a"
    readonly property color text: "#fff6ea"
    readonly property color dimText: "#cdbfce"
    readonly property color accent: "#f3b25e"
    readonly property color ink: "#1d1420"

    // Zones 1 to 5 on pages without a view
    readonly property var zoneColors: ["#9fd0cf", "#7cc3a8", "#f3b25e", "#ea6f4c", "#b32650"]

    // Up to four trainings in one chart, checked for color blindness. Always with the line style and the letters A to D
    readonly property var seriesColors: ["#d08f14", "#4a7fe0", "#c0427a", "#38aa9c"]
    readonly property var seriesDashes: [[1, 0], [5, 2], [1.5, 1.5], [6, 1.5, 1.5, 1.5]] // the first is drawn solid

    // k = 0: a, k = 1: b
    function mix(a, b, k) {
        a = Qt.lighter(a, 1); b = Qt.lighter(b, 1) // names and hex strings become colors
        return Qt.rgba(a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k, 1)
    }

    // Color of the pulse out of a palette of a view: palette[0] without a pulse, palette[1..5] for the zones.
    // Changes softly in the first 4 bpm of a zone. limits: LiveState.zoneLimits
    function zoneColor(palette, zone, heart, limits) {
        if (zone < 2)
            return palette[zone]
        return mix(palette[zone - 1], palette[zone], Math.max(0, Math.min(1, (heart - limits[zone - 1] + 1) / 4)))
    }

    // How far the pulse is within zone 5: 0 at its limit, 1 at the maximum heart rate. limits: LiveState.zoneLimits
    function withinZone5(heart, limits) {
        return Math.max(0, Math.min(1, (heart - limits[4]) / Math.max(1, limits[5] - limits[4])))
    }

    function luminance(c) {
        function part(v) { return v <= 0.03928 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4) }
        c = Qt.lighter(c, 1)
        return 0.2126 * part(c.r) + 0.7152 * part(c.g) + 0.0722 * part(c.b)
    }

    // Dark or white text, whichever has the higher contrast on this color
    function inkOn(c) {
        var l = luminance(c) + 0.05
        return l / (luminance(ink) + 0.05) >= 1.05 / l ? ink : Qt.rgba(1, 1, 1, 1)
    }
}
