// Stand-in for the xochitl-helpers xovi extension's Inspector, which describes
// xochitl's C++ types on the tablet.
pragma Singleton
import QtQuick

QtObject {
    function describe(object) { return "Inspector is only available on the tablet, with the xochitl-helpers extension" }
    function describeValue(value) { return describe(value) }
}
