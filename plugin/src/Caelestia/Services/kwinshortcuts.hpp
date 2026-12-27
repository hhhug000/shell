#pragma once

#include <qdbusmessage.h>
#include <qhash.h>
#include <qobject.h>
#include <qpointer.h>
#include <qqmlintegration.h>
#include <qstringlist.h>
#include <qtimer.h>

class QJSEngine;
class QQmlEngine;

namespace caelestia::shell::services::kwin {

// The shell's keyboard shortcuts on KDE Plasma, where they go through KDE's own service for them, so
// they are in System Settings along with every other program's.
// A key something else in KDE has is taken from it while the shell runs and given back when it stops.
// What was taken is written down first, for the shell to put right on its next start if it was killed.
// The same goes for the shell's own shortcuts: they are gone from KDE once it stops, and keys the user
// picked for them are kept in the shell's config
class KWinShortcuts : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    // One for the whole process: when the shell reloads, the old and the new shortcuts are both there
    // for a moment, and the old ones going must not take the new ones' keys with them
    static KWinShortcuts* create(QQmlEngine*, QJSEngine*);

    // Something with a `name`, a `description` and the signals `pressed` and `released`, which is what
    // Quickshell's GlobalShortcut has. Gone again once it is destroyed
    Q_INVOKABLE void add(QObject* shortcut, const QStringList& keys, bool repeats = false);

private slots:
    void onPressed(const QString& component, const QString& name);
    void onRepeated(const QString& component, const QString& name);
    void onReleased(const QString& component, const QString& name);
    void onKeysChanged(const QDBusMessage& message);

private:
    // As KDE has it: up to four presses, each a key with its modifiers
    using Keys = QList<int>;

    struct Action {
        QString description;
        QStringList defaults;
        bool repeats = false;
        bool registered = false;
        QList<Keys> keys;
        // Usually one, two while the shell reloads
        QList<QPointer<QObject>> shortcuts;
    };

    // A key that is someone else's
    struct Taken {
        QString component;
        QString action;
        Keys keys;
    };

    explicit KWinShortcuts(QObject* parent);

    void sync();
    void release();
    void connectService();
    void listenForTerm();
    void registerAction(const QString& name, Action& action);
    void take(const Keys& keys);
    void giveBackUnused();
    void send(const QString& component, const QString& name, const char* signal);

    void load();
    void saveTaken() const;
    void saveChosen() const;

    bool m_connected = false;
    QHash<QString, Action> m_actions;
    QHash<QString, QStringList> m_chosen;
    QList<Taken> m_taken;
    QTimer m_syncTimer;
};

} // namespace caelestia::shell::services::kwin
