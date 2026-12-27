pragma ComponentBehavior: Bound

import QtQuick
import Quickshell
import Quickshell.Wayland
import Caelestia.Config
import Caelestia.Services
import qs.components.misc
import qs.services
import Quickshell.Io

Scope {
    id: root

    // NOTE(fork): the one of the two that does the locking here. The other is never used
    readonly property QtObject lock: Hypr.onKWin ? kwinLock : sessionLock

    // Hyprland can remove a monitor before Qt drops its screen, and its temporary FALLBACK
    // output can disappear as soon as a real monitor returns. Capturing either of those makes
    // Hyprland drop the client on the next resume, so only screens both sides still agree on are
    // safe to capture
    readonly property list<ShellScreen> captureScreens: {
        const monitors = Hypr.monitors.values;
        return Quickshell.screens.filter(screen => {
            const name = screen.name;
            const lock = GlobalConfig.forScreen(name).lock;
            return name && name !== "FALLBACK" && monitors.some(monitor => monitor.name === name) && !lock.useWallpaper && (lock.wallpaper ?? "") === "";
        });
    }

    Component.onCompleted: Hypr.extras.batchRequest(["j/getoption misc:allow_session_lock_restore", "j/locked"], (allowRestore, locked) => {
        if (allowRestore.bool && locked.locked)
            SessionManager.lockRequested();
    })

    KWinLock {
        id: kwinLock

        // Screens there is still a picture to take of, before KDE locks and there is nothing to see
        property int uncaptured

        onLockedChanged: {
            SoundEffects.play(locked ? "screenLock" : "screenUnlock");
            uncaptured = locked ? Quickshell.screens.length : 0;
        }
        onSecureChanged: SessionManager.locked = secure
    }

    Variants {
        model: kwinLock.locked ? Quickshell.screens : []

        KWinLockSurface {
            required property ShellScreen modelData

            screen: modelData
            lock: kwinLock
            pam: pam
            // Locked by KDE already, so a picture would be of the locker
            captureScreen: !kwinLock.secure && root.captureScreens.includes(modelData) ? modelData : null
            onCaptured: {
                if (--kwinLock.uncaptured === 0)
                    kwinLock.hold();
            }
        }
    }

    WlSessionLock {
        id: sessionLock

        signal unlock

        onLockedChanged: SoundEffects.play(locked ? "screenLock" : "screenUnlock")
        onSecureChanged: SessionManager.locked = secure

        LockSurface {
            lock: sessionLock
            pam: pam
            captureScreen: root.captureScreens.includes(screen) ? screen : null
        }
    }

    // KDE's locker is still there if the shell dies, and the lock screen goes back over it by itself
    Recovery {
        lock: sessionLock
    }

    // NOTE(fork): published so anything outside the lock can tell the session is locked, e.g. the
    // notch's island, which must not claim a notification's popup while nothing of the notch shows
    Binding {
        target: ShellState
        property: "sessionLocked"
        value: root.lock.locked
    }

    Connections {
        function onLockRequested(): void {
            root.lock.locked = true;
        }

        target: ShellState
    }

    Pam {
        id: pam

        lock: root.lock
    }

    Connections {
        function onLockRequested(): void {
            root.lock.locked = true;
            Qt.callLater(() => SessionManager.locked = root.lock.locked);
        }

        function onUnlockRequested(): void {
            // KDE has to unlock before anything goes away
            if (Hypr.onKWin)
                kwinLock.release();
            else if (sessionLock.locked)
                sessionLock.unlock();
        }

        target: SessionManager
    }

    Loader {
        property bool primed: false

        asynchronous: true
        active: !Hypr.onKWin && !primed && !sessionLock.locked && root.captureScreens.length > 0
        onLoaded: primed = true

        // Force a load of a screencopy so the one in the lock works
        // My guess is the ICC backend loads async on first request, which if the lock is
        // the first request it fails to capture (because it's async and the compositor
        // refuses capture when locked)
        sourceComponent: ScreencopyView {
            captureSource: root.captureScreens[0] ?? null
        }
    }

    // qmllint disable unresolved-type
    CustomShortcut {
        // qmllint enable unresolved-type
        name: "lock"
        description: "Lock the current session"
        onPressed: SessionManager.lockRequested()
    }

    // qmllint disable unresolved-type
    CustomShortcut {
        // qmllint enable unresolved-type
        name: "unlock"
        description: "Unlock the current session"
        onPressed: SessionManager.unlockRequested()
    }

    InternalIpc.Handler {
        function lock(): void {
            SessionManager.lockRequested();
        }

        function unlock(): void {
            SessionManager.unlockRequested();
        }

        function isLocked(): bool {
            return SessionManager.locked;
        }

        target: "lock"
    }
}
