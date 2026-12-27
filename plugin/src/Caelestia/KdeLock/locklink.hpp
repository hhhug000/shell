#pragma once

#include <qobject.h>
#include <qqmlintegration.h>
#include <qvariant.h>

namespace caelestia::shell::kdelock {

// What of KDE's screen locker the shell draws its lock screen from. The password stays in the locker,
// which checks it itself: all that leaves is how many characters there are and how it went
class LockService : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.novae.LockScreen")

public:
    static LockService* instance();

    // Only what is in it changes, as the screens each know a part
    void report(const QVariantMap& state);

public slots:

    Q_SCRIPTABLE QVariantMap State() const { return m_state; }

    // As if Enter was pressed
    Q_SCRIPTABLE void Submit() { emit submitRequested(); }

signals:
    Q_SCRIPTABLE void Changed(const QVariantMap& state);
    // `what` is password or fingerprint when it was refused, and message for one from the system
    Q_SCRIPTABLE void Event(const QString& what, const QString& text);
    void submitRequested();

private:
    explicit LockService(QObject* parent);

    QVariantMap m_state;
};

// The locker has a view for each screen, all with the one service between them
class LockLink : public QObject {
    Q_OBJECT
    QML_ELEMENT

public:
    explicit LockLink(QObject* parent = nullptr);

    Q_INVOKABLE void report(const QVariantMap& state);
    Q_INVOKABLE void tell(const QString& what, const QString& text = {});

signals:
    void submitRequested();
};

} // namespace caelestia::shell::kdelock
