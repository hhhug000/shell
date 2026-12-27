#include "kwinlock.hpp"

#include <QtWaylandClient/qwaylandclientextension.h>
#include <qdbusargument.h>
#include <qdbusconnection.h>
#include <qdbusmessage.h>
#include <qdbuspendingcall.h>
#include <qdbuspendingreply.h>
#include <qdir.h>
#include <qevent.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qloggingcategory.h>
#include <qpa/qplatformwindow_p.h>
#include <qsavefile.h>
#include <qstandardpaths.h>

#include "util/plasma.hpp"
#include "qwayland-kde-lockscreen-overlay-v1.h"

Q_LOGGING_CATEGORY(lcKWinLock, "caelestia.services.kwinlock", QtInfoMsg)

using namespace Qt::StringLiterals;

namespace caelestia::shell::services::kwin {

class LockOverlay : public QWaylandClientExtensionTemplate<LockOverlay>, public QtWayland::kde_lockscreen_overlay_v1 {
public:
    explicit LockOverlay(QObject* parent)
        : QWaylandClientExtensionTemplate<LockOverlay>(1) {
        setParent(parent);
        initialize();
    }

    ~LockOverlay() override {
        if (isInitialized() && isActive())
            destroy();
    }
};

namespace {

using WaylandWindow = QNativeInterface::Private::QWaylandWindow;

// Tells KWin about the window at the one moment it can be told: it has to know the surface as a window
// already, and it must not be on screen yet
class Cover : public QObject {
public:
    Cover(QWindow* window, LockOverlay* overlay)
        : QObject(window)
        , m_window(window)
        , m_overlay(overlay) {
        window->installEventFilter(this);
        attach();
    }

    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::PlatformSurface &&
            static_cast<QPlatformSurfaceEvent*>(event)->surfaceEventType() == QPlatformSurfaceEvent::SurfaceCreated)
            attach();
        return QObject::eventFilter(watched, event);
    }

private:
    void attach() {
        auto* const wayland = m_window->handle() ? m_window->nativeInterface<WaylandWindow>() : nullptr;
        if (!wayland || wayland == m_wayland)
            return;
        m_wayland = wayland;
        connect(wayland, &WaylandWindow::surfaceRoleCreated, this, [this, wayland] {
            if (m_overlay && m_overlay->isActive() && wayland->surface())
                m_overlay->allow(wayland->surface());
            else
                qCWarning(lcKWinLock) << "KWin does not let the lock screen over its own";
        });
    }

    QWindow* m_window;
    QPointer<LockOverlay> m_overlay;
    QPointer<WaylandWindow> m_wayland;
};

const auto k_screenSaver = u"org.freedesktop.ScreenSaver"_s;
const auto k_screenSaverPath = u"/ScreenSaver"_s;
const auto k_locker = u"org.novae.LockScreen"_s;
const auto k_lockerPath = u"/LockScreen"_s;
constexpr auto k_theme = "novae.desktop"_L1;

// The most the picture of the screen can hold up the lock
constexpr int k_holdDelay = 400;
// How long KDE has to unlock before it can be asked again
constexpr int k_releaseDelay = 2000;

QString plasmaConfigPath() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/plasmashellrc"_s;
}

// What the setting was before the shell changed it, empty for not set. Only there while it is changed
QString previousThemePath() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + u"/caelestia/kde-previous-shell"_s;
}

// Plasma runs what is in this folder at login, before its own shell starts. That one reads the same setting,
// and would come up with panels that are not the user's if this was killed, or the power went, before it
// could put the setting back. So this does it then
QString restoreScriptPath() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
           u"/plasma-workspace/env/novae-restore-shell.sh"_s;
}

const auto k_restoreScript =
    uR"(# Written by Novae while its lock screen is in use, and removed when it quits. Only does something when it
# was ended before it could put back the shell package KDE had
(
    previous="${XDG_STATE_HOME:-$HOME/.local/state}/caelestia/kde-previous-shell"
    config="${XDG_CONFIG_HOME:-$HOME/.config}/plasmashellrc"
    [ -f "$previous" ] || exit 0
    value=$(cat "$previous")
    case "$value" in
        "" | *[!A-Za-z0-9._-]*) sed -i --follow-symlinks '/^ShellPackage=novae\.desktop$/d' "$config" ;;
        *) sed -i --follow-symlinks "s/^ShellPackage=novae\.desktop\$/ShellPackage=$value/" "$config" ;;
    esac && rm -f "$previous"
)
)"_s;

bool writeFile(const QString& path, const QString& text) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly) && file.write(text.toUtf8()) >= 0 && file.commit())
        return true;
    qCWarning(lcKWinLock) << "Could not write" << path << file.errorString();
    return false;
}

QString readFile(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

// ShellPackage in the [Shell] group, with the rest of the file left as it is: the line it is on, or where
// it would go, or -1 for no such group
struct ThemeLine {
    QStringList lines;
    qsizetype at = -1;
    bool there = false;

    explicit ThemeLine(const QString& text)
        : lines(text.split(u'\n')) {
        const auto group = lines.indexOf(u"[Shell]"_s);
        if (group < 0)
            return;
        at = group + 1;
        for (auto i = at; i < lines.size() && !lines.at(i).startsWith(u'['); ++i) {
            if (lines.at(i).startsWith("ShellPackage="_L1)) {
                at = i;
                there = true;
                return;
            }
        }
    }

    [[nodiscard]] QString value() const { return there ? lines.at(at).section(u'=', 1).trimmed() : QString(); }

    void set(const QString& value) {
        if (there)
            lines.removeAt(at);
        there = false;
        if (value.isEmpty())
            return;
        if (at < 0) {
            while (!lines.isEmpty() && lines.last().isEmpty())
                lines.removeLast();
            if (!lines.isEmpty())
                lines.append(QString());
            lines.append(u"[Shell]"_s);
            at = lines.size();
            lines.append(QString());
        }
        lines.insert(at, u"ShellPackage="_s + value);
        there = true;
    }
};

} // namespace

KWinLock::KWinLock(QObject* parent)
    : QObject(parent)
    , m_available(util::plasma::isSession()) {
    if (!m_available)
        return;

    m_overlay = new LockOverlay(this);
    m_holdTimer.setSingleShot(true);
    m_holdTimer.setInterval(k_holdDelay);
    connect(&m_holdTimer, &QTimer::timeout, this, &KWinLock::hold);

    m_releaseTimer.setSingleShot(true);
    m_releaseTimer.setInterval(k_releaseDelay);

    useTheme();

    auto bus = QDBusConnection::sessionBus();
    bus.connect(k_screenSaver, k_screenSaverPath, k_screenSaver, u"ActiveChanged"_s, this, SLOT(onActiveChanged(bool)));
    bus.connect(k_locker, k_lockerPath, k_locker, u"Changed"_s, this, SLOT(onLockerChanged(QVariantMap)));
    bus.connect(k_locker, k_lockerPath, k_locker, u"Event"_s, this, SLOT(onLockerEvent(QString, QString)));

    // Locked already when the shell was started again
    const auto call = QDBusMessage::createMethodCall(k_screenSaver, k_screenSaverPath, k_screenSaver, u"GetActive"_s);
    auto* const watcher = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        const QDBusPendingReply<bool> reply = *watcher;
        if (reply.isValid() && reply.value())
            onActiveChanged(true);
        watcher->deleteLater();
    });
}

void KWinLock::setLocked(bool locked) {
    if (!m_available || m_locked == locked)
        return;
    m_locked = locked;
    if (locked && !m_secure)
        m_holdTimer.start();
    else
        m_holdTimer.stop();
    emit lockedChanged();
    // It is never put away over a session that is still locked, which would leave KDE's own to unlock
    if (!locked && m_secure)
        release();
}

void KWinLock::cover(QObject* window) {
    if (auto* const w = qobject_cast<QWindow*>(window); w && m_overlay)
        new Cover(w, m_overlay);
}

void KWinLock::hold() {
    m_holdTimer.stop();
    if (!m_available || !m_locked || m_secure)
        return;
    QDBusConnection::sessionBus().asyncCall(
        QDBusMessage::createMethodCall(k_screenSaver, k_screenSaverPath, k_screenSaver, u"Lock"_s));
}

void KWinLock::release() {
    if (!m_available)
        return;
    if (!m_secure) {
        // Not locked yet, so there is only the lock screen to put away
        m_holdTimer.stop();
        if (m_locked)
            emit unlock();
        return;
    }
    // logind tells the whole session about it, the shell included, which then asks for the same again
    if (m_releaseTimer.isActive())
        return;
    m_releaseTimer.start();
    const auto call = QDBusMessage::createMethodCall(u"org.freedesktop.login1"_s,
        u"/org/freedesktop/login1/session/auto"_s, u"org.freedesktop.login1.Session"_s, u"Unlock"_s);
    auto* const watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher] {
        const QDBusPendingReply<> reply = *watcher;
        if (reply.isError())
            qCWarning(lcKWinLock) << "Could not unlock the session:" << reply.error().message();
        watcher->deleteLater();
    });
}

void KWinLock::submit() {
    if (m_secure)
        QDBusConnection::sessionBus().asyncCall(
            QDBusMessage::createMethodCall(k_locker, k_lockerPath, k_locker, u"Submit"_s));
}

void KWinLock::onActiveChanged(bool active) {
    if (m_secure == active)
        return;
    m_secure = active;
    m_releaseTimer.stop();
    if (active) {
        onLockerChanged({ { u"typed"_s, 0 }, { u"checking"_s, false } });
        readLocker();
    }
    emit secureChanged();

    if (active)
        // By KDE itself, when idle or before sleep, as much as by the shell
        setLocked(true);
    else if (m_locked)
        emit unlock();
}

void KWinLock::readLocker() {
    const auto call = QDBusMessage::createMethodCall(k_locker, k_lockerPath, k_locker, u"State"_s);
    auto* const watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        // Not there until it has started, and then it tells by itself
        const QDBusPendingReply<QVariantMap> reply = *watcher;
        if (reply.isValid())
            onLockerChanged(reply.value());
        watcher->deleteLater();
    });
}

void KWinLock::onLockerChanged(const QVariantMap& state) {
    const auto typed = state.value(u"typed"_s, m_typed).toInt();
    const auto checking = state.value(u"checking"_s, m_checking).toBool();
    const auto fingerprint = state.value(u"fingerprint"_s, m_fingerprint).toBool();
    if (checking != m_checking) {
        m_checking = checking;
        emit checkingChanged();
    }
    if (typed != m_typed) {
        m_typed = typed;
        emit typedChanged();
    }
    if (fingerprint != m_fingerprint) {
        m_fingerprint = fingerprint;
        emit fingerprintChanged();
    }
}

void KWinLock::onLockerEvent(const QString& what, const QString& text) {
    if (what == "password"_L1)
        emit passwordRefused();
    else if (what == "fingerprint"_L1)
        emit fingerprintRefused();
    else if (what == "message"_L1)
        emit messageReceived(text);
}

void KWinLock::useTheme() {
    if (QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"plasma/shells/"_s + k_theme + u"/metadata.json"_s)
            .isEmpty()) {
        qCWarning(lcKWinLock) << "The lock screen's part for KDE is not installed, so typing will not show";
        return;
    }

    ThemeLine config(readFile(plasmaConfigPath()));
    if (config.value() != k_theme) {
        // Written down first, for the next start to know if this one is killed
        if (!writeFile(previousThemePath(), config.value()) || !writeFile(restoreScriptPath(), k_restoreScript))
            return;
        config.set(k_theme);
        writeFile(plasmaConfigPath(), config.lines.join(u'\n'));
    }

    // Once for the process: the shell reloading makes a new one of these
    static const bool registered = [] {
        util::plasma::beforeExit(putThemeBack);
        return true;
    }();
    Q_UNUSED(registered)
}

void KWinLock::putThemeBack() {
    if (!QFile::exists(previousThemePath()))
        return;
    ThemeLine config(readFile(plasmaConfigPath()));
    // Not when it was changed to something else since
    if (config.value() == k_theme) {
        config.set(readFile(previousThemePath()));
        if (!writeFile(plasmaConfigPath(), config.lines.join(u'\n')))
            return;
    }
    QFile::remove(previousThemePath());
    QFile::remove(restoreScriptPath());
}

} // namespace caelestia::shell::services::kwin
