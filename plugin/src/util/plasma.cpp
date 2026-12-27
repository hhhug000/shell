#include "plasma.hpp"

#include <qcoreapplication.h>
#include <qdir.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qguiapplication.h>
#include <qloggingcategory.h>
#include <qsavefile.h>
#include <qsocketnotifier.h>
#include <qstandardpaths.h>

#include <fcntl.h>
#include <unistd.h>

#include <csignal>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

Q_LOGGING_CATEGORY(lcPlasma, "caelestia.util.plasma", QtInfoMsg)

// The end of the pipe the signal handler writes to
int g_termPipe = -1;

void onTerm(int) {
    const char byte = 0;
    [[maybe_unused]] const auto written = write(g_termPipe, &byte, 1);
}

QList<std::function<void()>>& exitActions() {
    static QList<std::function<void()>> actions;
    return actions;
}

void runExitActions() {
    // Taken out first, so that none of them runs twice
    const auto actions = std::exchange(exitActions(), {});
    for (const auto& action : actions)
        action();
}

void listenForTerm() {
    struct sigaction current = {};
    if (sigaction(SIGTERM, nullptr, &current) != 0 || current.sa_handler != SIG_DFL)
        return;

    int ends[2];
    if (pipe2(ends, O_CLOEXEC | O_NONBLOCK) != 0)
        return;
    g_termPipe = ends[1];

    auto* const notifier = new QSocketNotifier(ends[0], QSocketNotifier::Read, qApp);
    QObject::connect(notifier, &QSocketNotifier::activated, qApp, [] {
        runExitActions();
        // And then what would have happened anyway
        std::signal(SIGTERM, SIG_DFL);
        std::raise(SIGTERM);
    });

    struct sigaction action = {};
    action.sa_handler = onTerm;
    action.sa_flags = SA_RESTART;
    sigaction(SIGTERM, &action, nullptr);
}

} // namespace

namespace util::plasma {

bool isSession() {
    static const bool session = !qEnvironmentVariableIsSet("HYPRLAND_INSTANCE_SIGNATURE") &&
                                qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(u':').contains(u"KDE"_s) &&
                                QGuiApplication::platformName().startsWith("wayland"_L1);
    return session;
}

void requestAccess() {
    const auto executable = QFileInfo(QCoreApplication::applicationFilePath()).canonicalFilePath();
    const auto path =
        QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation) + u"/novae-shell.desktop"_s;
    const auto content = u"[Desktop Entry]\n"
                         "Type=Application\n"
                         "Name=Novae\n"
                         "Comment=Written by the shell, for KWin to let it use the below\n"
                         "NoDisplay=true\n"
                         "Exec=\"%1\"\n"
                         "X-KDE-Wayland-Interfaces=org_kde_plasma_window_management,kde_lockscreen_overlay_v1\n"
                         "X-KDE-DBUS-Restricted-Interfaces=org.kde.KWin.ScreenShot2\n"_s.arg(executable)
                             .toUtf8();

    QFile current(path);
    if (current.open(QIODevice::ReadOnly) && current.readAll() == content)
        return;

    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(content) < 0 || !file.commit())
        qCWarning(lcPlasma) << "Could not write" << path << file.errorString();
}

void beforeExit(const std::function<void()>& action) {
    static const bool listening = [] {
        QObject::connect(qApp, &QCoreApplication::aboutToQuit, qApp, runExitActions);
        listenForTerm();
        return true;
    }();
    Q_UNUSED(listening)
    exitActions().append(action);
}

} // namespace util::plasma
