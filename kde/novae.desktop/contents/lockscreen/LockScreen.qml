pragma ComponentBehavior: Bound

import QtQuick

// Run by KDE's screen locker (kscreenlocker_greet), not by the shell, so nothing of Quickshell or the shell
// is here. KWin only lets the locker have the keyboard while the session is locked, so this is what takes
// the password and has KDE check it. The shell draws its own lock screen on top (modules/lock) from what
// is told over Link.qml. What is drawn here is only seen when the shell is not there to do that
Item {
    id: root

    // Set by the locker
    property bool locked
    property bool viewVisible
    property string notification

    // KDE's own object for checking the password, the same one for every screen
    readonly property var auth: authenticator // qmllint disable unqualified
    readonly property string userName: kscreenlocker_userName // qmllint disable unqualified

    // KDE is waiting for the password. Starting again while it is counts as a wrong one
    property bool prompted
    // Enter was pressed before KDE asked for it
    property bool waiting
    property bool checking
    property bool done
    property string message

    // One of the screens starts it off, or each would
    readonly property bool leads: Qt.application.screens.length === 0 || Qt.application.screens[0].name === Screen.name

    function start(): void {
        if (done || prompted || auth.busy || (auth.inPasswordDelay ?? false))
            return;
        auth.startAuthenticating();
    }

    function submit(): void {
        if (done || checking || password.text === "")
            return;
        message = "";
        checking = true;
        if (prompted) {
            answer();
        } else {
            waiting = true;
            start();
        }
    }

    function answer(): void {
        waiting = false;
        prompted = false;
        auth.respond(password.text);
        password.clear();
    }

    function notePrompt(): void {
        prompted = Boolean(auth.promptForSecret || auth.prompt) && !auth.busy;
        if (prompted && waiting)
            answer();
    }

    function report(): void {
        const state = {};
        // The one screen that is being typed on
        if (password.activeFocus) {
            state.typed = password.length;
            state.checking = checking;
        }
        // PamAuthenticator.Fingerprint
        if (leads)
            state.fingerprint = (auth.authenticatorTypes & 1) !== 0;
        link.item?.report(state); // qmllint disable missing-property
    }

    function tell(what: string, text: string): void {
        if (leads)
            link.item?.tell(what, text); // qmllint disable missing-property
    }

    onViewVisibleChanged: {
        password.forceActiveFocus();
        if (leads)
            start();
    }
    onCheckingChanged: report()
    Component.onCompleted: {
        password.forceActiveFocus();
        // One that came later, with a screen that was plugged in, finds it already asked
        if (auth.state === 1)
            notePrompt();
    }

    Loader {
        id: link

        source: "Link.qml"
        onLoaded: root.report()
    }

    Connections {
        function onSubmitRequested(): void {
            root.submit();
        }

        target: link.item
        ignoreUnknownSignals: true
    }

    Connections {
        // Told before KDE is ready for the answer, so it is only given after
        function onPromptForSecretChanged(): void {
            Qt.callLater(root.notePrompt);
        }

        function onPromptChanged(): void {
            Qt.callLater(root.notePrompt);
        }

        function onInfoMessageChanged(): void {
            if (root.auth.infoMessage) {
                root.message = root.auth.infoMessage;
                root.tell("message", root.message);
            }
        }

        function onErrorMessageChanged(): void {
            if (root.auth.errorMessage) {
                root.message = root.auth.errorMessage;
                root.tell("message", root.message);
            }
        }

        function onAuthenticatorTypesChanged(): void {
            root.report();
        }

        function onFailed(kind: int): void {
            if (kind !== 0) {
                root.tell("fingerprint", "");
                return;
            }
            root.prompted = false;
            root.checking = false;
            root.waiting = false;
            root.message = qsTr("Incorrect password");
            root.tell("password", "");
            if (root.leads)
                retry.restart();
        }

        function onSucceeded(): void {
            root.done = true;
            // Unlocks, as KDE has it that the password was right
            Qt.quit();
        }

        target: root.auth
        ignoreUnknownSignals: true
    }

    // KDE holds off for a moment after a wrong one
    Timer {
        id: retry

        interval: 500
        repeat: true
        onTriggered: {
            if (root.done || root.prompted) {
                stop();
            } else if (!root.auth.busy && !(root.auth.inPasswordDelay ?? false)) {
                stop();
                root.start();
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        color: "#111318"
        // Over the wallpaper the locker puts in with it
        z: 1

        MouseArea {
            anchors.fill: parent
            onClicked: password.forceActiveFocus()
        }

        Column {
            anchors.centerIn: parent
            spacing: 16

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                color: "#e2e2e9"
                font.pixelSize: 22
                text: root.userName
                textFormat: Text.PlainText
            }

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 320
                height: 52
                radius: height / 2
                color: "#282a2f"

                TextInput {
                    id: password

                    anchors.fill: parent
                    anchors.leftMargin: 24
                    anchors.rightMargin: 24
                    horizontalAlignment: TextInput.AlignHCenter
                    verticalAlignment: TextInput.AlignVCenter
                    clip: true
                    focus: true
                    color: "#e2e2e9"
                    font.pixelSize: 18
                    echoMode: TextInput.Password
                    inputMethodHints: Qt.ImhHiddenText | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText | Qt.ImhSensitiveData

                    onAccepted: root.submit()
                    onTextChanged: root.report()
                    onActiveFocusChanged: root.report()
                    Keys.onEscapePressed: clear()
                    Keys.onPressed: event => {
                        if (event.key === Qt.Key_U && (event.modifiers & Qt.ControlModifier)) {
                            clear();
                            event.accepted = true;
                        }
                    }
                }

                Text {
                    anchors.centerIn: parent
                    visible: password.length === 0
                    color: "#8d9099"
                    font.pixelSize: 16
                    text: root.checking ? qsTr("Checking…") : qsTr("Password")
                }
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                color: "#ffb4ab"
                font.pixelSize: 14
                text: root.message || " "
                textFormat: Text.PlainText
            }
        }
    }
}
