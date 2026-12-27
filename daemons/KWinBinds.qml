pragma ComponentBehavior: Bound

import QtQuick
import Quickshell
import Caelestia.Services
import qs.components.misc
import qs.services

// NOTE(fork): what the Hyprland config binds to Hyprland itself, on KDE Plasma: the workspaces by number
// and closing a window. Nothing on Hyprland
Scope {
    id: root

    Variants {
        model: Hypr.onKWin ? Array.from({
            length: 10
        }, (_, i) => i + 1) : []

        Scope {
            id: workspace

            required property int modelData
            // 10 is on the 0 key
            readonly property int key: modelData % 10

            // qmllint disable unresolved-type
            CustomShortcut {
                // qmllint enable unresolved-type
                name: `workspace${workspace.modelData}`
                description: `Go to workspace ${workspace.modelData}`
                kdeKeys: [`Meta+${workspace.key}`]
                onPressed: KWin.focusWorkspace(String(workspace.modelData))
            }

            // qmllint disable unresolved-type
            CustomShortcut {
                // qmllint enable unresolved-type
                name: `moveToWorkspace${workspace.modelData}`
                description: `Move window to workspace ${workspace.modelData}`
                kdeKeys: [`Meta+Alt+${workspace.key}`]
                onPressed: {
                    const address = Hypr.activeToplevel?.address ?? "";
                    if (address)
                        KWin.moveWindowToWorkspace(address, workspace.modelData, true);
                }
            }
        }
    }

    LazyLoader {
        active: Hypr.onKWin

        // qmllint disable unresolved-type
        CustomShortcut {
            // qmllint enable unresolved-type
            name: "closeWindow"
            description: "Close window"
            kdeKeys: ["Meta+Q"]
            onPressed: {
                const address = Hypr.activeToplevel?.address ?? "";
                if (address)
                    KWin.closeWindow(address);
            }
        }
    }
}
