import QtQuick
import Quickshell.Wayland

WlSessionLockSurface {
    id: root

    required property WlSessionLock lock
    required property Pam pam
    // Null when this screen's output has gone away on Hyprland's side, in which case capturing it
    // is what makes the compositor drop us
    required property QtObject captureScreen

    color: "transparent"

    LockContent {
        anchors.fill: parent
        screen: root.screen
        lock: root.lock
        pam: root.pam
        captureScreen: root.captureScreen
    }
}
