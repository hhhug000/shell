#include "kwin.hpp"

#include <qdbusconnection.h>
#include <qdbusmessage.h>
#include <qdbuspendingcall.h>
#include <qdbuspendingreply.h>
#include <qguiapplication.h>
#include <qloggingcategory.h>
#include <qwindow.h>

#include <algorithm>

#include "plasmawindows.hpp"

Q_LOGGING_CATEGORY(lcKWin, "caelestia.services.kwin", QtInfoMsg)

using namespace Qt::StringLiterals;

namespace caelestia::shell::services::kwin {

namespace {

using State = QtWayland::org_kde_plasma_window_management;

const auto k_service = u"org.kde.KWin"_s;
const auto k_desktopsPath = u"/VirtualDesktopManager"_s;
const auto k_desktops = u"org.kde.KWin.VirtualDesktopManager"_s;
const auto k_properties = u"org.freedesktop.DBus.Properties"_s;

// KWin itself stops at 25
constexpr int k_maxDesktops = 20;

QDBusMessage kwinCall(const QString& path, const QString& interface, const QString& method, const QVariantList& args) {
    auto message = QDBusMessage::createMethodCall(k_service, path, interface, method);
    message.setArguments(args);
    return message;
}

// The bars and panels, which some versions list among the windows
bool isPanel(const PlasmaWindow* window) {
    static const QStringList shells = { u"quickshell"_s, u"org.quickshell"_s, u"plasmashell"_s,
        u"org.kde.plasmashell"_s };
    return window->has(State::state_skiptaskbar) && shells.contains(window->appId);
}

} // namespace

void KWinList::setValues(const QList<QObject*>& values) {
    if (m_values == values)
        return;
    m_values = values;
    emit valuesChanged();
}

KWinMonitor::KWinMonitor(QScreen* screen, QObject* parent)
    : QObject(parent)
    , m_screen(screen)
    , m_name(screen->name()) {}

int KWinMonitor::width() const {
    return qRound(m_geometry.width() * m_scale);
}

int KWinMonitor::height() const {
    return qRound(m_geometry.height() * m_scale);
}

QObject* KWinMonitor::activeWorkspace() const {
    return m_workspace;
}

QVariantMap KWinMonitor::lastIpcObject() const {
    QVariantMap workspace;
    if (const auto* current = m_workspace.data())
        workspace = { { u"id"_s, current->id() }, { u"name"_s, current->address() } };
    return {
        { u"id"_s, m_id },
        { u"name"_s, m_name },
        { u"x"_s, x() },
        { u"y"_s, y() },
        { u"width"_s, width() },
        { u"height"_s, height() },
        { u"scale"_s, m_scale },
        { u"transform"_s, 0 },
        { u"focused"_s, m_focused },
        { u"reserved"_s, QVariantList{ 0, 0, 0, 0 } },
        { u"activeWorkspace"_s, workspace },
    };
}

void KWinMonitor::update(int id, bool focused, KWinWorkspace* workspace) {
    if (!m_screen)
        return;
    const auto geometry = m_screen->geometry();
    const auto scale = m_screen->devicePixelRatio();
    if (m_id == id && m_focused == focused && m_workspace == workspace && m_geometry == geometry &&
        qFuzzyCompare(m_scale, scale))
        return;
    m_id = id;
    m_focused = focused;
    m_workspace = workspace;
    m_geometry = geometry;
    m_scale = scale;
    emit changed();
}

KWinWorkspace::KWinWorkspace(const QString& uuid, QObject* parent)
    : QObject(parent)
    , m_uuid(uuid)
    , m_toplevels(new KWinList(this)) {
    connect(m_toplevels, &KWinList::valuesChanged, this, &KWinWorkspace::changed);
}

QVariantMap KWinWorkspace::lastIpcObject() const {
    const auto windows = m_toplevels->values();
    const auto fullscreen = std::ranges::any_of(windows, [](const QObject* w) {
        return static_cast<const KWinToplevel*>(w)->lastIpcObject().value(u"fullscreen"_s).toInt() > 1;
    });
    const auto* monitor = m_monitor.data();
    return {
        { u"id"_s, m_id },
        { u"name"_s, address() },
        { u"type"_s, u"regular"_s },
        { u"windows"_s, windows.size() },
        { u"hasfullscreen"_s, fullscreen },
        { u"monitor"_s, monitor ? monitor->name() : QString() },
    };
}

void KWinWorkspace::update(int id, const QString& title, bool active, KWinMonitor* monitor) {
    if (m_id == id && m_title == title && m_active == active && m_monitor == monitor)
        return;
    m_id = id;
    m_title = title;
    m_active = active;
    m_monitor = monitor;
    emit changed();
}

KWinToplevel::KWinToplevel(PlasmaWindow* window, QObject* parent)
    : QObject(parent)
    , m_window(window) {
    window->setParent(this);
}

QString KWinToplevel::address() const {
    return m_window->uuid;
}

QString KWinToplevel::title() const {
    return m_title;
}

bool KWinToplevel::activated() const {
    return m_activated;
}

bool KWinToplevel::minimized() const {
    return m_details.value(u"minimized"_s).toBool();
}

void KWinToplevel::update(KWinWorkspace* workspace, KWinMonitor* monitor, int focusOrder) {
    const auto minimized = m_window->has(State::state_minimized);
    const auto maximized = m_window->has(State::state_maximized);
    // 2 is fullscreen and 1 maximised, as Hyprland counts them. One put away covers nothing
    const auto fullscreen = minimized ? 0 : m_window->has(State::state_fullscreen) ? 2 : maximized ? 1 : 0;
    const auto rect = m_window->geometry;

    QVariantMap ws;
    if (workspace)
        ws = { { u"id"_s, workspace->id() }, { u"name"_s, workspace->address() } };
    const QVariantMap details{
        { u"address"_s, QString(u"0x"_s + m_window->uuid) },
        { u"class"_s, m_window->appId },
        { u"initialClass"_s, m_window->appId },
        { u"title"_s, m_window->title },
        { u"pid"_s, m_window->pid },
        { u"mapped"_s, true },
        { u"hidden"_s, minimized },
        { u"minimized"_s, minimized },
        // Every window floats here, but one filling the screen covers the desktop as a tiled one does
        { u"floating"_s, fullscreen == 0 },
        { u"fullscreen"_s, fullscreen },
        { u"pinned"_s, m_window->has(State::state_on_all_desktops) },
        { u"at"_s, QVariantList{ rect.x(), rect.y() } },
        { u"size"_s, QVariantList{ rect.width(), rect.height() } },
        { u"workspace"_s, ws },
        { u"monitor"_s, monitor ? monitor->id() : -1 },
        { u"focusHistoryID"_s, focusOrder },
        { u"tags"_s, QVariantList{} },
    };

    const auto activated = m_window->has(State::state_active);
    if (m_workspace == workspace && m_monitor == monitor && m_activated == activated && m_details == details)
        return;
    m_workspace = workspace;
    m_monitor = monitor;
    m_title = m_window->title;
    m_activated = activated;
    m_details = details;
    emit changed();
}

KWin::KWin(QObject* parent)
    : QObject(parent)
    , m_available(!qEnvironmentVariableIsSet("HYPRLAND_INSTANCE_SIGNATURE") &&
                  qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(u':').contains(u"KDE"_s) &&
                  QGuiApplication::platformName().startsWith("wayland"_L1))
    , m_monitors(new KWinList(this))
    , m_workspaces(new KWinList(this))
    , m_toplevels(new KWinList(this)) {
    if (!m_available)
        return;

    // A lot changes at once when a window opens or moves, and only the end of it matters
    m_updateTimer.setSingleShot(true);
    m_updateTimer.setInterval(0);
    connect(&m_updateTimer, &QTimer::timeout, this, &KWin::update);

    // KWin settles on another window by itself within this when there is one for it to go to
    m_refocusTimer.setSingleShot(true);
    m_refocusTimer.setInterval(30);
    connect(&m_refocusTimer, &QTimer::timeout, this, &KWin::refocus);
    connect(qGuiApp, &QGuiApplication::focusWindowChanged, this, [this](const QWindow* window) {
        if (!window)
            m_refocusTimer.start();
    });

    connect(qGuiApp, &QGuiApplication::screenAdded, this, &KWin::schedule);
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, &KWin::schedule);

    auto bus = QDBusConnection::sessionBus();
    for (const auto& signal : { u"desktopCreated"_s, u"desktopRemoved"_s, u"desktopDataChanged"_s })
        bus.connect(k_service, k_desktopsPath, k_desktops, signal, this, SLOT(readDesktops()));
    bus.connect(
        k_service, k_desktopsPath, k_desktops, u"currentChanged"_s, this, SLOT(onCurrentDesktopChanged(QString)));

    m_management = new PlasmaWindowManagement(this);
    connect(m_management, &PlasmaWindowManagement::windowOpened, this, &KWin::onWindow);
    connect(m_management, &PlasmaWindowManagement::stackingOrderRead, this, &KWin::onStackingOrder);
    connect(m_management, &QWaylandClientExtension::activeChanged, this, &KWin::windowsAllowedChanged);
    m_management->start();
    if (!m_management->isActive())
        qCWarning(lcKWin) << "KWin does not let the shell see the windows. Its .desktop file has to list"
                             " org_kde_plasma_window_management in X-KDE-Wayland-Interfaces";

    readDesktops();
    readFocusedScreen();
    // Not through the timer: a panel can ask for its screen before the event loop runs
    update();
}

KWin::~KWin() = default;

bool KWin::windowsAllowed() const {
    return m_management && m_management->isActive();
}

QObject* KWin::monitorNamed(const QString& name) const {
    return m_screens.value(name);
}

void KWin::readDesktops() {
    const auto call = kwinCall(k_desktopsPath, k_properties, u"GetAll"_s, { k_desktops });
    auto* watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<QVariantMap> reply = *watcher;
        if (reply.isError()) {
            qCWarning(lcKWin) << "Could not read the virtual desktops:" << reply.error().message();
            return;
        }

        const auto properties = reply.value();
        QList<std::pair<int, Desktop>> found;
        const auto list = properties.value(u"desktops"_s).value<QDBusArgument>();
        list.beginArray();
        while (!list.atEnd()) {
            // Signed in what KWin says of itself, unsigned in what it sends
            QVariant position;
            Desktop desktop;
            list.beginStructure();
            position = list.asVariant();
            list >> desktop.uuid >> desktop.name;
            list.endStructure();
            found.append({ position.toInt(), desktop });
        }
        list.endArray();
        std::ranges::stable_sort(found, {}, &std::pair<int, Desktop>::first);

        m_desktops.clear();
        for (const auto& [position, desktop] : std::as_const(found))
            m_desktops.append(desktop);
        m_currentDesktop = properties.value(u"current"_s).toString();
        update();

        const auto waiting = std::exchange(m_waiting, {});
        for (const auto& [number, action] : waiting) {
            if (auto* workspace = workspaceAt(number))
                action(workspace);
            else
                m_waiting.append({ number, action });
        }
    });
}

void KWin::onCurrentDesktopChanged(const QString& uuid) {
    m_currentDesktop = uuid;
    update();
}

void KWin::readFocusedScreen() {
    const auto call = kwinCall(u"/KWin"_s, k_service, u"activeOutputName"_s, {});
    auto* watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<QString> reply = *watcher;
        if (reply.isError() || reply.value() == m_focusedScreen)
            return;
        m_focusedScreen = reply.value();
        schedule();
    });
}

void KWin::onStackingOrder(const QStringList& uuids) {
    for (const auto& uuid : uuids)
        onWindow(uuid);
}

void KWin::onWindow(const QString& uuid) {
    if (m_windows.contains(uuid))
        return;

    auto* window = new PlasmaWindow(m_management->get_window_by_uuid(uuid), uuid);
    auto* toplevel = new KWinToplevel(window, this);
    m_windows.insert(uuid, toplevel);
    m_openOrder.append(uuid);
    m_focusOrder.append(uuid);
    connect(window, &PlasmaWindow::changed, this, &KWin::schedule);
    connect(window, &PlasmaWindow::closed, this, [this, uuid] {
        auto* gone = m_windows.take(uuid);
        m_openOrder.removeAll(uuid);
        m_focusOrder.removeAll(uuid);
        // Out of every list before it is deleted
        update();
        if (gone)
            gone->deleteLater();
    });
}

void KWin::schedule() {
    if (!m_updateTimer.isActive())
        m_updateTimer.start();
}

void KWin::update() {
    const auto screens = qGuiApp->screens();

    // The window in use, moved to the front of the order they were last used in
    QString active;
    for (const auto& [uuid, toplevel] : std::as_const(m_windows).asKeyValueRange())
        if (toplevel->window()->ready && toplevel->window()->has(State::state_active))
            active = uuid;
    if (!active.isEmpty() && m_focusOrder.value(0) != active) {
        m_focusOrder.removeAll(active);
        m_focusOrder.prepend(active);
    }
    if (active != m_lastActive) {
        m_lastActive = active;
        readFocusedScreen();
    }

    // Everything is made before any of it is filled in, since they all point at each other
    QList<QObject*> monitors;
    QList<QObject*> goneObjects;
    QStringList names;
    for (auto* screen : screens) {
        // What Qt has in place of a screen when there is none
        if (screen->name().isEmpty())
            continue;
        names.append(screen->name());
        auto*& monitor = m_screens[screen->name()];
        if (!monitor) {
            monitor = new KWinMonitor(screen, this);
            connect(screen, &QScreen::geometryChanged, this, &KWin::schedule);
            connect(screen, &QScreen::physicalDotsPerInchChanged, this, &KWin::schedule);
        }
        monitors.append(monitor);
    }
    m_screens.removeIf([&](const auto& entry) {
        if (names.contains(entry.key()))
            return false;
        goneObjects.append(entry.value());
        return true;
    });

    QList<QObject*> workspaces;
    QStringList uuids;
    for (const auto& desktop : std::as_const(m_desktops)) {
        uuids.append(desktop.uuid);
        auto*& workspace = m_desktopObjects[desktop.uuid];
        if (!workspace)
            workspace = new KWinWorkspace(desktop.uuid, this);
        workspaces.append(workspace);
    }
    m_desktopObjects.removeIf([&](const auto& entry) {
        if (uuids.contains(entry.key()))
            return false;
        goneObjects.append(entry.value());
        return true;
    });

    auto* focusedMonitor = m_screens.value(m_focusedScreen);
    if (!focusedMonitor && !monitors.isEmpty())
        focusedMonitor = static_cast<KWinMonitor*>(monitors.first());
    auto* focusedWorkspace = m_desktopObjects.value(m_currentDesktop);

    for (int i = 0; i < monitors.size(); ++i)
        static_cast<KWinMonitor*>(monitors[i])->update(i, monitors[i] == focusedMonitor, focusedWorkspace);
    for (int i = 0; i < m_desktops.size(); ++i)
        static_cast<KWinWorkspace*>(workspaces[i])
            ->update(i + 1, m_desktops[i].name, workspaces[i] == focusedWorkspace, focusedMonitor);

    QList<QObject*> toplevels;
    QHash<KWinWorkspace*, QList<QObject*>> onDesktop;
    // As they were opened, not used: the bar has an icon for each, which would move about otherwise
    for (const auto& uuid : std::as_const(m_openOrder)) {
        auto* toplevel = m_windows.value(uuid);
        const auto* window = toplevel ? toplevel->window() : nullptr;
        if (!window || !window->ready || isPanel(window))
            continue;

        // One on every desktop is wherever the user is
        auto* workspace = window->desktops.isEmpty() || window->desktops.contains(m_currentDesktop)
                              ? focusedWorkspace
                              : m_desktopObjects.value(window->desktops.first());
        auto* screen = qGuiApp->screenAt(window->geometry.center());
        auto* monitor = screen ? m_screens.value(screen->name()) : focusedMonitor;
        toplevel->update(workspace, monitor, static_cast<int>(m_focusOrder.indexOf(uuid)));
        toplevels.append(toplevel);
        if (workspace)
            onDesktop[workspace].append(toplevel);
    }
    for (auto* object : std::as_const(workspaces)) {
        auto* workspace = static_cast<KWinWorkspace*>(object);
        workspace->toplevels()->setValues(onDesktop.value(workspace));
    }

    m_monitors->setValues(monitors);
    m_workspaces->setValues(workspaces);
    m_toplevels->setValues(toplevels);

    auto* activeToplevel = m_windows.value(active);
    if (activeToplevel && !toplevels.contains(activeToplevel))
        activeToplevel = nullptr;
    if (m_focusedMonitor != focusedMonitor || m_focusedWorkspace != focusedWorkspace ||
        m_activeToplevel != activeToplevel) {
        m_focusedMonitor = focusedMonitor;
        m_focusedWorkspace = focusedWorkspace;
        m_activeToplevel = activeToplevel;
        emit changed();
    }

    for (auto* object : std::as_const(goneObjects))
        object->deleteLater();
}

KWinWorkspace* KWin::workspaceAt(int number) const {
    if (number < 1 || number > m_desktops.size())
        return nullptr;
    return m_desktopObjects.value(m_desktops[number - 1].uuid);
}

PlasmaWindow* KWin::windowAt(const QString& address) const {
    const auto* toplevel = m_windows.value(address.startsWith("0x"_L1) ? address.sliced(2) : address);
    return toplevel ? toplevel->window() : nullptr;
}

void KWin::withDesktop(int number, const std::function<void(KWinWorkspace*)>& action) {
    if (auto* workspace = workspaceAt(number)) {
        action(workspace);
        return;
    }
    // Nothing is known of the desktops until KWin has answered once, and none may be made before then
    if (number < 1 || number > k_maxDesktops || m_desktops.isEmpty())
        return;

    // Those already asked for are still on their way
    auto count = static_cast<int>(m_desktops.size());
    for (const auto& [waiting, unused] : std::as_const(m_waiting))
        count = std::max(count, waiting);
    m_waiting.append({ number, action });
    for (int i = count; i < number; ++i)
        QDBusConnection::sessionBus().asyncCall(kwinCall(
            k_desktopsPath, k_desktops, u"createDesktop"_s, { static_cast<uint>(i), tr("Desktop %1").arg(i + 1) }));
}

void KWin::setCurrentDesktop(const KWinWorkspace* workspace) {
    QDBusConnection::sessionBus().asyncCall(kwinCall(k_desktopsPath, k_properties, u"Set"_s,
        { k_desktops, u"current"_s, QVariant::fromValue(QDBusVariant(workspace->uuid())) }));
}

void KWin::focusWorkspace(const QString& workspace) {
    auto text = workspace;
    if (text.size() > 1 && QStringView(u"rem").contains(text[0]))
        text = text.sliced(1);

    bool ok = false;
    auto number = text.toInt(&ok);
    if (!ok)
        return;
    if (text.startsWith(u'+') || text.startsWith(u'-')) {
        // Round again at the ends, rather than making new ones by scrolling
        const auto count = static_cast<int>(m_desktops.size());
        const auto* current = m_focusedWorkspace.data();
        if (count == 0 || !current)
            return;
        number = ((current->id() - 1 + number) % count + count) % count + 1;
    }
    withDesktop(number, [this](const KWinWorkspace* target) {
        setCurrentDesktop(target);
    });
}

void KWin::focusWindow(const QString& address) {
    auto* window = windowAt(address);
    if (!window)
        return;
    // KWin goes to the window's desktop on its own, but leaves one put away where it is
    if (window->has(State::state_minimized))
        window->setFlag(State::state_minimized, false);
    window->setFlag(State::state_active, true);
}

void KWin::letGoOfKeyboard(QObject* window) {
    if (!m_available)
        return;
    m_letGo = qobject_cast<QWindow*>(window);
    m_refocusTimer.start();
}

void KWin::refocus() {
    // The one that let go still counts as having it. Any other of the shell's does have it
    const auto* const holder = qGuiApp->focusWindow();
    if ((holder && holder != m_letGo) || !m_lastActive.isEmpty())
        return;
    for (const auto& uuid : std::as_const(m_focusOrder)) {
        const auto* toplevel = m_windows.value(uuid);
        auto* window = toplevel ? toplevel->window() : nullptr;
        if (!window || !window->ready || isPanel(window) || window->has(State::state_minimized))
            continue;
        if (!window->desktops.isEmpty() && !window->desktops.contains(m_currentDesktop))
            continue;
        window->setFlag(State::state_active, true);
        return;
    }
}

void KWin::closeWindow(const QString& address) {
    if (auto* window = windowAt(address))
        window->close();
}

void KWin::minimizeWindow(const QString& address) {
    if (auto* window = windowAt(address))
        window->setFlag(State::state_minimized, true);
}

void KWin::moveWindowToWorkspace(const QString& address, int workspace, bool follow) {
    withDesktop(workspace, [this, address, follow](const KWinWorkspace* target) {
        // It may have closed while the desktop was being made
        auto* window = windowAt(address);
        if (!window)
            return;
        const auto before = window->desktops;
        window->request_enter_virtual_desktop(target->uuid());
        for (const auto& uuid : before)
            if (uuid != target->uuid())
                window->request_leave_virtual_desktop(uuid);
        if (follow)
            setCurrentDesktop(target);
    });
}

} // namespace caelestia::shell::services::kwin
