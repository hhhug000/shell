import QtQuick
import Quickshell
import Quickshell.Wayland
import Caelestia.Services
import qs.components.containers

// NOTE(fork): the lock screen of one monitor on KDE Plasma: a window that KWin shows over KDE's own locker
// (see kwinlock.hpp). The locker has the keyboard while the session is locked
StyledWindow {
    id: root

    required property KWinLock lock
    required property Pam pam
    required property QtObject captureScreen

    signal captured

    name: "lock"
    animType: StyledWindow.NoAnim
    WlrLayershell.exclusionMode: ExclusionMode.Ignore
    WlrLayershell.layer: WlrLayer.Overlay
    // Until the locker takes it over, so that nothing typed meanwhile ends up in a window
    WlrLayershell.keyboardFocus: root.lock.locked && !root.lock.secure && !content.unlocking ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None

    anchors.top: true
    anchors.bottom: true
    anchors.left: true
    anchors.right: true

    LockContent {
        id: content

        // There before the window is on screen, which is when KWin has to be told
        Window.onWindowChanged: {
            if (Window.window)
                root.lock.cover(Window.window);
        }

        anchors.fill: parent
        screen: root.screen
        lock: root.lock
        pam: root.pam
        captureScreen: root.captureScreen
        onCaptured: root.captured()
    }
}
