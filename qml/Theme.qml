pragma Singleton
import QtQuick

QtObject {
    property bool navy: false
    readonly property color window: navy ? "#0c131e" : "#1c1b1b"
    readonly property color panel: navy ? "#182331" : "#2c2928"
    readonly property color foreground: navy ? "#edf4fc" : "#f1eeeb"
    readonly property color base: navy ? "#101925" : "#211e1d"
    readonly property color alternate: navy ? "#223043" : "#35302e"
    readonly property color button: navy ? "#29394c" : "#393432"
    readonly property color light: navy ? "#374b63" : "#51443e"
    readonly property color midlight: navy ? "#265269" : "#694731"
    readonly property color mid: navy ? "#49617a" : "#655952"
    readonly property color outline: navy ? "#90a8be" : "#a0958c"
    readonly property color shadow: navy ? "#080f18" : "#100e0d"
    readonly property color highlight: navy ? "#155270" : "#814323"
    readonly property color muted: navy ? "#afc2d5" : "#b0a9a4"
    readonly property color accent: navy ? "#5bd9f4" : "#ef793b"
    readonly property color border: navy ? "#30445a" : "#48413e"
    readonly property color header: navy ? "#111a27" : "#242120"
    readonly property color pressed: navy ? "#364b63" : "#51463e"
    readonly property color hover: navy ? "#35495f" : "#49413d"
    readonly property color row: navy ? "#1e2c3e" : "#302b29"
    readonly property color selection: navy ? "#164459" : "#403632"
    readonly property color disabled: navy ? "#91a3b8" : "#a39a93"
    readonly property color ink: navy ? "#081721" : "#211d1a"
    readonly property color active: navy ? "#38b2ca" : "#c35a26"
    readonly property color focus: navy ? "#43576e" : "#655952"
    readonly property color buttonHover: navy ? "#89e9fa" : "#ff9154"
    readonly property color mapBackground: navy ? "#101b29" : "#35302e"
    readonly property color terminal: navy ? "#0b1420" : "#181615"
}
