#pragma once

#include <QtWaylandClient/qwaylandclientextension.h>
#include <qobject.h>
#include <qrect.h>
#include <qstringlist.h>

#include "qwayland-plasma-window-management.h"

namespace caelestia::shell::services::kwin {

// One window, as KWin's plasma-window-management protocol tells it
class PlasmaWindow : public QObject, public QtWayland::org_kde_plasma_window {
    Q_OBJECT

public:
    PlasmaWindow(::org_kde_plasma_window* window, const QString& id, QObject* parent = nullptr);
    ~PlasmaWindow() override;

    QString uuid;
    QString title;
    QString appId;
    quint32 pid = 0;
    quint32 state = 0;
    QRect geometry;
    // The uuids of the desktops it is on. None means all of them
    QStringList desktops;
    // Everything above has been told once
    bool ready = false;

    [[nodiscard]] bool has(quint32 flag) const { return state & flag; }

    void setFlag(quint32 flag, bool on) { set_state(flag, on ? flag : 0); }

signals:
    void changed();
    void closed();

protected:
    void org_kde_plasma_window_title_changed(const QString& value) override;
    void org_kde_plasma_window_app_id_changed(const QString& value) override;
    void org_kde_plasma_window_pid_changed(uint32_t value) override;
    void org_kde_plasma_window_state_changed(uint32_t flags) override;
    void org_kde_plasma_window_geometry(int32_t x, int32_t y, uint32_t width, uint32_t height) override;
    void org_kde_plasma_window_virtual_desktop_entered(const QString& id) override;
    void org_kde_plasma_window_virtual_desktop_left(const QString& id) override;
    void org_kde_plasma_window_initial_state() override;
    void org_kde_plasma_window_unmapped() override;
};

class PlasmaStackingOrder : public QObject, public QtWayland::org_kde_plasma_stacking_order {
    Q_OBJECT

public:
    PlasmaStackingOrder(::org_kde_plasma_stacking_order* order, QObject* parent);
    ~PlasmaStackingOrder() override;

signals:
    void read(const QStringList& uuids);

protected:
    void org_kde_plasma_stacking_order_window(const QString& uuid) override;
    void org_kde_plasma_stacking_order_done() override;

private:
    QStringList m_uuids;
};

class PlasmaWindowManagement : public QWaylandClientExtensionTemplate<PlasmaWindowManagement>,
                               public QtWayland::org_kde_plasma_window_management {
    Q_OBJECT

public:
    explicit PlasmaWindowManagement(QObject* parent = nullptr);

    void start();

signals:
    void windowOpened(const QString& uuid);
    // The windows there are, from the bottom up
    void stackingOrderRead(const QStringList& uuids);

protected:
    void org_kde_plasma_window_management_window_with_uuid(uint32_t id, const QString& uuid) override;
};

} // namespace caelestia::shell::services::kwin
