#pragma once

#include <qdbusargument.h>
#include <qhash.h>
#include <qobject.h>
#include <qpointer.h>
#include <qqmlintegration.h>
#include <qscreen.h>
#include <qstringlist.h>
#include <qtimer.h>
#include <qvariant.h>
#include <qwindow.h>

#include <functional>

namespace caelestia::shell::services::kwin {

class PlasmaWindow;
class PlasmaWindowManagement;
class KWinWorkspace;

// Something with the list of objects in `values`, the way Quickshell's Hyprland models have it
class KWinList : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(QList<QObject*> values READ values NOTIFY valuesChanged)

public:
    using QObject::QObject;

    [[nodiscard]] QList<QObject*> values() const { return m_values; }

    void setValues(const QList<QObject*>& values);

signals:
    void valuesChanged();

private:
    QList<QObject*> m_values;
};

class KWinMonitor : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(int id READ id NOTIFY changed)
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(int x READ x NOTIFY changed)
    Q_PROPERTY(int y READ y NOTIFY changed)
    // In pixels, so not divided by the scale
    Q_PROPERTY(int width READ width NOTIFY changed)
    Q_PROPERTY(int height READ height NOTIFY changed)
    Q_PROPERTY(qreal scale READ scale NOTIFY changed)
    Q_PROPERTY(bool focused READ focused NOTIFY changed)
    Q_PROPERTY(QObject* activeWorkspace READ activeWorkspace NOTIFY changed)
    Q_PROPERTY(QVariantMap lastIpcObject READ lastIpcObject NOTIFY changed)

public:
    explicit KWinMonitor(QScreen* screen, QObject* parent = nullptr);

    [[nodiscard]] int id() const { return m_id; }

    [[nodiscard]] QString name() const { return m_name; }

    [[nodiscard]] int x() const { return m_geometry.x(); }

    [[nodiscard]] int y() const { return m_geometry.y(); }

    [[nodiscard]] int width() const;
    [[nodiscard]] int height() const;

    [[nodiscard]] qreal scale() const { return m_scale; }

    [[nodiscard]] bool focused() const { return m_focused; }

    [[nodiscard]] QObject* activeWorkspace() const;
    [[nodiscard]] QVariantMap lastIpcObject() const;

    [[nodiscard]] QRect geometry() const { return m_geometry; }

    void update(int id, bool focused, KWinWorkspace* workspace);

signals:
    void changed();

private:
    QPointer<QScreen> m_screen;
    QString m_name;
    int m_id = 0;
    QRect m_geometry;
    qreal m_scale = 1;
    bool m_focused = false;
    QPointer<KWinWorkspace> m_workspace;
};

// A virtual desktop. One is on every screen at once, so `monitor` is only the one in use
class KWinWorkspace : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    // Its place in the row, from 1, which is what everything calls it by
    Q_PROPERTY(int id READ id NOTIFY changed)
    Q_PROPERTY(QString address READ address NOTIFY changed)
    Q_PROPERTY(QString name READ address NOTIFY changed)
    // What the user called it
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(bool active READ active NOTIFY changed)
    Q_PROPERTY(bool focused READ active NOTIFY changed)
    Q_PROPERTY(QObject* monitor READ monitor NOTIFY changed)
    Q_PROPERTY(caelestia::shell::services::kwin::KWinList* toplevels READ toplevels CONSTANT)
    Q_PROPERTY(QVariantMap lastIpcObject READ lastIpcObject NOTIFY changed)

public:
    explicit KWinWorkspace(const QString& uuid, QObject* parent = nullptr);

    [[nodiscard]] QString uuid() const { return m_uuid; }

    [[nodiscard]] int id() const { return m_id; }

    [[nodiscard]] QString address() const { return QString::number(m_id); }

    [[nodiscard]] QString title() const { return m_title; }

    [[nodiscard]] bool active() const { return m_active; }

    [[nodiscard]] QObject* monitor() const { return m_monitor; }

    [[nodiscard]] KWinList* toplevels() const { return m_toplevels; }

    [[nodiscard]] QVariantMap lastIpcObject() const;

    void update(int id, const QString& title, bool active, KWinMonitor* monitor);

signals:
    void changed();

private:
    QString m_uuid;
    int m_id = 0;
    QString m_title;
    bool m_active = false;
    QPointer<KWinMonitor> m_monitor;
    KWinList* m_toplevels;
};

class KWinToplevel : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(QString address READ address CONSTANT)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(bool activated READ activated NOTIFY changed)
    Q_PROPERTY(bool minimized READ minimized NOTIFY changed)
    Q_PROPERTY(QObject* workspace READ workspace NOTIFY changed)
    Q_PROPERTY(QObject* monitor READ monitor NOTIFY changed)
    // For a live picture of it. KWin has no such handle to give, so there is never one
    Q_PROPERTY(QObject* wayland READ wayland CONSTANT)
    Q_PROPERTY(QVariantMap lastIpcObject READ lastIpcObject NOTIFY changed)

public:
    explicit KWinToplevel(PlasmaWindow* window, QObject* parent = nullptr);

    [[nodiscard]] QString address() const;
    [[nodiscard]] QString title() const;
    [[nodiscard]] bool activated() const;
    [[nodiscard]] bool minimized() const;

    [[nodiscard]] QObject* workspace() const { return m_workspace; }

    [[nodiscard]] QObject* monitor() const { return m_monitor; }

    [[nodiscard]] QObject* wayland() const { return nullptr; }

    [[nodiscard]] QVariantMap lastIpcObject() const { return m_details; }

    [[nodiscard]] PlasmaWindow* window() const { return m_window; }

    void update(KWinWorkspace* workspace, KWinMonitor* monitor, int focusOrder);

signals:
    void changed();

private:
    PlasmaWindow* m_window;
    QPointer<KWinWorkspace> m_workspace;
    QPointer<KWinMonitor> m_monitor;
    QString m_title;
    bool m_activated = false;
    QVariantMap m_details;
};

// Screens, virtual desktops and windows on KDE Plasma, in the shape services/Hypr.qml has them in on
// Hyprland, so the rest of the shell does not have to know which of the two it is running on.
// Windows come from KWin's own Wayland protocol, which it only lets a program use when its .desktop
// file asks for it (X-KDE-Wayland-Interfaces), and desktops from its D-Bus service
class KWin : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // Whether this is a Plasma session at all. Nothing is connected to when it is not
    Q_PROPERTY(bool available READ available CONSTANT)
    // Whether KWin lets the shell see the windows
    Q_PROPERTY(bool windowsAllowed READ windowsAllowed NOTIFY windowsAllowedChanged)
    Q_PROPERTY(caelestia::shell::services::kwin::KWinList* monitors READ monitors CONSTANT)
    Q_PROPERTY(caelestia::shell::services::kwin::KWinList* workspaces READ workspaces CONSTANT)
    Q_PROPERTY(caelestia::shell::services::kwin::KWinList* toplevels READ toplevels CONSTANT)
    Q_PROPERTY(QObject* focusedMonitor READ focusedMonitor NOTIFY changed)
    Q_PROPERTY(QObject* focusedWorkspace READ focusedWorkspace NOTIFY changed)
    Q_PROPERTY(QObject* activeToplevel READ activeToplevel NOTIFY changed)

public:
    explicit KWin(QObject* parent = nullptr);
    ~KWin() override;

    [[nodiscard]] bool available() const { return m_available; }

    [[nodiscard]] bool windowsAllowed() const;

    [[nodiscard]] KWinList* monitors() const { return m_monitors; }

    [[nodiscard]] KWinList* workspaces() const { return m_workspaces; }

    [[nodiscard]] KWinList* toplevels() const { return m_toplevels; }

    [[nodiscard]] QObject* focusedMonitor() const { return m_focusedMonitor; }

    [[nodiscard]] QObject* focusedWorkspace() const { return m_focusedWorkspace; }

    [[nodiscard]] QObject* activeToplevel() const { return m_activeToplevel; }

    Q_INVOKABLE QObject* monitorNamed(const QString& name) const;

    // By number, from 1, or "+1"/"-1" (with or without Hyprland's r, e or m before it) for one beside
    // this one. A number past the last makes the desktops up to it
    Q_INVOKABLE void focusWorkspace(const QString& workspace);
    Q_INVOKABLE void focusWindow(const QString& address);
    Q_INVOKABLE void closeWindow(const QString& address);
    Q_INVOKABLE void minimizeWindow(const QString& address);
    Q_INVOKABLE void moveWindowToWorkspace(const QString& address, int workspace, bool follow = false);
    // For a panel that closed but whose window is still there. KWin leaves the keyboard with it, and typing
    // goes nowhere until something is clicked, so it goes back to the window that had it before
    Q_INVOKABLE void letGoOfKeyboard(QObject* window);

signals:
    void windowsAllowedChanged();
    void changed();

private slots:
    void readDesktops();
    void onCurrentDesktopChanged(const QString& uuid);

private:
    void onWindow(const QString& uuid);
    void onStackingOrder(const QStringList& uuids);
    void readFocusedScreen();
    void schedule();
    void update();
    void refocus();
    void withDesktop(int number, const std::function<void(KWinWorkspace*)>& action);
    void setCurrentDesktop(const KWinWorkspace* workspace);
    [[nodiscard]] KWinWorkspace* workspaceAt(int number) const;
    [[nodiscard]] PlasmaWindow* windowAt(const QString& address) const;

    bool m_available = false;
    KWinList* m_monitors;
    KWinList* m_workspaces;
    KWinList* m_toplevels;
    QPointer<KWinMonitor> m_focusedMonitor;
    QPointer<KWinWorkspace> m_focusedWorkspace;
    QPointer<KWinToplevel> m_activeToplevel;

    PlasmaWindowManagement* m_management = nullptr;
    QHash<QString, KWinToplevel*> m_windows;
    // As they were opened
    QStringList m_openOrder;
    // Most recently used first
    QStringList m_focusOrder;

    struct Desktop {
        QString uuid;
        QString name;
    };

    QList<Desktop> m_desktops;
    QHash<QString, KWinWorkspace*> m_desktopObjects;
    QString m_currentDesktop;
    QHash<QString, KWinMonitor*> m_screens;
    QString m_focusedScreen;
    QString m_lastActive;

    // What is waiting on a desktop that is still being made
    QList<std::pair<int, std::function<void(KWinWorkspace*)>>> m_waiting;
    QTimer m_updateTimer;
    QTimer m_refocusTimer;
    QPointer<QWindow> m_letGo;
};

} // namespace caelestia::shell::services::kwin
