#pragma once

#include <qobject.h>
#include <qpointer.h>
#include <qqmlintegration.h>
#include <qtimer.h>
#include <qvariant.h>
#include <qwindow.h>

namespace caelestia::shell::services::kwin {

class LockOverlay;

// Quickshell's WlSessionLock for KDE Plasma, where only KDE's own locker can lock the session.
// KDE locks it, and the shell's windows are let through on top of the locker, which goes on under them. The
// keyboard is the locker's alone, so that is where the password is typed and checked (kde/novae.desktop),
// and it tells how many characters there are and how it went. If the shell ends, the locker is what is left
class KWinLock : public QObject {
    Q_OBJECT
    QML_ELEMENT

    // Whether the lock screen is up. True from when it is asked for, and until it has gone away after the
    // session is unlocked, which is for whoever shows it to say
    Q_PROPERTY(bool locked READ locked WRITE setLocked NOTIFY lockedChanged)
    // Whether the session is locked, as KDE has it
    Q_PROPERTY(bool secure READ secure NOTIFY secureChanged)

    // From the locker: how much is typed, whether it is being checked, and whether a fingerprint will do
    Q_PROPERTY(int typed READ typed NOTIFY typedChanged)
    Q_PROPERTY(bool checking READ checking NOTIFY checkingChanged)
    Q_PROPERTY(bool fingerprint READ fingerprint NOTIFY fingerprintChanged)

public:
    explicit KWinLock(QObject* parent = nullptr);

    [[nodiscard]] bool locked() const { return m_locked; }

    void setLocked(bool locked);

    [[nodiscard]] bool secure() const { return m_secure; }

    [[nodiscard]] int typed() const { return m_typed; }

    [[nodiscard]] bool checking() const { return m_checking; }

    [[nodiscard]] bool fingerprint() const { return m_fingerprint; }

    // Has the window shown over the locker. Before it is on screen, as KWin does not take it later
    Q_INVOKABLE void cover(QObject* window);
    // Has KDE lock the session, which setting `locked` leaves a moment for so that a picture of the screen
    // can be taken first
    Q_INVOKABLE void hold();
    // Has KDE unlock it, without a password
    Q_INVOKABLE void release();
    // As pressing Enter
    Q_INVOKABLE void submit();

signals:
    void lockedChanged();
    void secureChanged();
    void typedChanged();
    void checkingChanged();
    void fingerprintChanged();
    // The session was unlocked, for the lock screen to go away and set `locked` once it has
    void unlock();
    void passwordRefused();
    void fingerprintRefused();
    void messageReceived(const QString& text);

private slots:
    void onActiveChanged(bool active);
    void onLockerChanged(const QVariantMap& state);
    void onLockerEvent(const QString& what, const QString& text);

private:
    void readLocker();
    // KDE's locker takes what it shows from the shell package of Plasma's own shell, which is a setting.
    // It is the user's again when the shell ends
    void useTheme();
    static void putThemeBack();

    bool m_available;
    bool m_locked = false;
    bool m_secure = false;
    int m_typed = 0;
    bool m_checking = false;
    bool m_fingerprint = false;
    QTimer m_holdTimer;
    QTimer m_releaseTimer;
    LockOverlay* m_overlay = nullptr;
};

} // namespace caelestia::shell::services::kwin
