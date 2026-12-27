#include "plasmawindows.hpp"

#include <qguiapplication.h>

namespace caelestia::shell::services::kwin {

namespace {

// The newest version this was written for. KWin gives an older one if that is all it has
constexpr int k_version = 20;

// The connection is gone by the time the last of these are deleted, and talking to it then crashes
bool connected() {
    return qGuiApp && !QCoreApplication::closingDown();
}

} // namespace

PlasmaWindow::PlasmaWindow(::org_kde_plasma_window* window, const QString& id, QObject* parent)
    : QObject(parent)
    , QtWayland::org_kde_plasma_window(window)
    , uuid(id) {}

PlasmaWindow::~PlasmaWindow() {
    if (isInitialized() && connected())
        destroy();
}

void PlasmaWindow::org_kde_plasma_window_title_changed(const QString& value) {
    title = value;
    emit changed();
}

void PlasmaWindow::org_kde_plasma_window_app_id_changed(const QString& value) {
    appId = value;
    emit changed();
}

void PlasmaWindow::org_kde_plasma_window_pid_changed(uint32_t value) {
    pid = value;
    emit changed();
}

void PlasmaWindow::org_kde_plasma_window_state_changed(uint32_t flags) {
    state = flags;
    emit changed();
}

void PlasmaWindow::org_kde_plasma_window_geometry(int32_t x, int32_t y, uint32_t width, uint32_t height) {
    geometry = QRect(x, y, static_cast<int>(width), static_cast<int>(height));
    emit changed();
}

void PlasmaWindow::org_kde_plasma_window_virtual_desktop_entered(const QString& id) {
    if (!desktops.contains(id))
        desktops.append(id);
    emit changed();
}

void PlasmaWindow::org_kde_plasma_window_virtual_desktop_left(const QString& id) {
    desktops.removeAll(id);
    emit changed();
}

void PlasmaWindow::org_kde_plasma_window_initial_state() {
    ready = true;
    emit changed();
}

void PlasmaWindow::org_kde_plasma_window_unmapped() {
    emit closed();
}

PlasmaStackingOrder::PlasmaStackingOrder(::org_kde_plasma_stacking_order* order, QObject* parent)
    : QObject(parent)
    , QtWayland::org_kde_plasma_stacking_order(order) {}

PlasmaStackingOrder::~PlasmaStackingOrder() {
    if (isInitialized() && connected())
        ::org_kde_plasma_stacking_order_destroy(object());
}

void PlasmaStackingOrder::org_kde_plasma_stacking_order_window(const QString& uuid) {
    m_uuids.append(uuid);
}

void PlasmaStackingOrder::org_kde_plasma_stacking_order_done() {
    emit read(m_uuids);
    deleteLater();
}

PlasmaWindowManagement::PlasmaWindowManagement(QObject* parent)
    : QWaylandClientExtensionTemplate<PlasmaWindowManagement>(k_version) {
    setParent(parent);
}

void PlasmaWindowManagement::start() {
    // The windows already open are only told about when asked for
    const auto read = [this] {
        if (!isActive() || QWaylandClientExtension::version() < 17)
            return;
        auto* order = new PlasmaStackingOrder(get_stacking_order(), this);
        connect(order, &PlasmaStackingOrder::read, this, &PlasmaWindowManagement::stackingOrderRead);
    };
    connect(this, &QWaylandClientExtension::activeChanged, this, read);
    initialize();
    if (isActive())
        read();
}

void PlasmaWindowManagement::org_kde_plasma_window_management_window_with_uuid(uint32_t id, const QString& uuid) {
    Q_UNUSED(id);
    emit windowOpened(uuid);
}

} // namespace caelestia::shell::services::kwin
