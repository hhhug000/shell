import QtQuick
import Quickshell.Hyprland
import Caelestia.Services
import "../../utils/kdeKeys.js" as KdeKeys

// qmllint disable unresolved-type
GlobalShortcut {
    // qmllint enable unresolved-type
    id: root

    // NOTE(fork): the keys it starts with on KDE Plasma, where the shell registers them itself rather than
    // the compositor's config naming the shortcut. Without any it is not registered there
    property var kdeKeys: KdeKeys.defaults[root.name]

    appid: "caelestia"

    Component.onCompleted: {
        if (KWin.available && root.kdeKeys)
            KWinShortcuts.add(root, root.kdeKeys, KdeKeys.repeating.includes(root.name));
    }
}
