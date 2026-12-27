#include "kwinshortcuts.hpp"

#include <qcoreapplication.h>
#include <qdbusargument.h>
#include <qdbusconnection.h>
#include <qdbusmetatype.h>
#include <qdir.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qjsengine.h>
#include <qjsonarray.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qkeysequence.h>
#include <qloggingcategory.h>
#include <qqmlengine.h>
#include <qsavefile.h>
#include <qsocketnotifier.h>
#include <qstandardpaths.h>

#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <csignal>

Q_LOGGING_CATEGORY(lcKWinShortcuts, "caelestia.services.kwinshortcuts", QtInfoMsg)

using namespace Qt::StringLiterals;

namespace caelestia::shell::services::kwin {

// How a combination goes over D-Bus
struct WireKeys {
    QList<int> keys;
};

// NOLINTNEXTLINE(misc-use-internal-linkage)
QDBusArgument& operator<<(QDBusArgument& argument, const WireKeys& keys) {
    argument.beginStructure();
    argument << keys.keys;
    argument.endStructure();
    return argument;
}

// NOLINTNEXTLINE(misc-use-internal-linkage)
const QDBusArgument& operator>>(const QDBusArgument& argument, WireKeys& keys) {
    argument.beginStructure();
    argument >> keys.keys;
    argument.endStructure();
    return argument;
}

namespace {

constexpr auto k_component = "novae"_L1;
constexpr auto k_service = "org.kde.kglobalaccel"_L1;
constexpr auto k_path = "/kglobalaccel"_L1;
constexpr auto k_interface = "org.kde.KGlobalAccel"_L1;

// From KGlobalAccel's own header
constexpr uint k_setPresent = 2;
constexpr uint k_noAutoloading = 4;
constexpr uint k_isDefault = 8;

// It answers at once or not at all, and the shell waits for it
constexpr int k_timeout = 1000;

// The end of the pipe the signal handler writes to
int g_termPipe = -1;

void onTerm(int) {
    const char byte = 0;
    [[maybe_unused]] const auto written = write(g_termPipe, &byte, 1);
}

QList<int> trimmed(QList<int> keys) {
    while (!keys.isEmpty() && keys.last() == 0)
        keys.removeLast();
    return keys;
}

// Qt has no name for a modifier on its own, and KDE counts on it being the key
QList<int> parseKeys(const QString& text) {
    if (text == "Meta"_L1)
        return { Qt::Key_Meta };
    const auto sequence = QKeySequence::fromString(text, QKeySequence::PortableText);
    QList<int> keys;
    for (int i = 0; i < sequence.count(); ++i) {
        const auto combination = sequence[static_cast<uint>(i)];
        if (combination.key() == Qt::Key_unknown)
            return {};
        keys.append(combination.toCombined());
    }
    return keys;
}

QString keysText(const QList<int>& keys) {
    if (keys == QList<int>{ Qt::Key_Meta })
        return u"Meta"_s;
    const auto at = [&keys](int i) {
        return i < keys.size() ? keys.at(i) : 0;
    };
    return QKeySequence(at(0), at(1), at(2), at(3)).toString(QKeySequence::PortableText);
}

QList<QList<int>> parseAll(const QStringList& texts) {
    QList<QList<int>> all;
    for (const auto& text : texts) {
        const auto keys = parseKeys(text);
        if (keys.isEmpty())
            qCWarning(lcKWinShortcuts) << "Not a key combination:" << text;
        else
            all.append(keys);
    }
    return all;
}

QList<WireKeys> toWire(const QList<QList<int>>& all) {
    QList<WireKeys> wire;
    for (auto keys : all) {
        keys.resize(4);
        wire.append({ keys });
    }
    return wire;
}

QList<QList<int>> fromWire(const QVariant& value) {
    QList<QList<int>> all;
    const auto wires = qdbus_cast<QList<WireKeys>>(value);
    for (const auto& wire : wires) {
        const auto keys = trimmed(wire.keys);
        if (!keys.isEmpty())
            all.append(keys);
    }
    return all;
}

// The reply's one value, which is not valid when it failed
QVariant call(const QString& method, const QVariantList& arguments) {
    auto message = QDBusMessage::createMethodCall(k_service, k_path, k_interface, method);
    message.setArguments(arguments);
    const auto reply = QDBusConnection::sessionBus().call(message, QDBus::Block, k_timeout);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        qCWarning(lcKWinShortcuts) << method << "failed:" << reply.errorMessage();
        return {};
    }
    return reply.arguments().value(0);
}

QStringList actionId(const QString& component, const QString& action, const QString& description = {}) {
    return { component, action, component == k_component ? u"Novae"_s : QString(), description };
}

QList<QList<int>> keysOf(const QString& component, const QString& action) {
    return fromWire(call(u"shortcutKeys"_s, { actionId(component, action) }));
}

void setForeign(const QString& component, const QString& action, const QList<QList<int>>& keys) {
    // An empty list is taken for "nothing to change" by some versions, so none is one that is empty
    const auto wire = toWire(keys.isEmpty() ? QList<QList<int>>{ {} } : keys);
    call(u"setForeignShortcutKeys"_s, { actionId(component, action), QVariant::fromValue(wire) });
}

// Which shortcuts of other programs have it: component and action
QList<std::pair<QString, QString>> ownersOf(const QList<int>& keys) {
    auto padded = keys;
    padded.resize(4);

    // Only the very same keys, not ones that start with them
    QDBusArgument equal;
    equal.beginStructure();
    equal << 0;
    equal.endStructure();

    const auto reply =
        call(u"globalShortcutsByKey"_s, { QVariant::fromValue(WireKeys{ padded }), QVariant::fromValue(equal) });
    if (!reply.isValid())
        return {};

    QList<std::pair<QString, QString>> owners;
    const auto argument = reply.value<QDBusArgument>();
    argument.beginArray();
    while (!argument.atEnd()) {
        QString action;
        QString actionName;
        QString component;
        QString componentName;
        QString context;
        QString contextName;
        QList<int> current;
        QList<int> defaults;
        argument.beginStructure();
        argument >> action >> actionName >> component >> componentName >> context >> contextName >> current >> defaults;
        argument.endStructure();
        if (component != k_component)
            owners.append({ component, action });
    }
    argument.endArray();
    return owners;
}

QString chosenPath() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/caelestia/kde-shortcuts.json"_s;
}

QString takenPath() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) +
           u"/caelestia/kde-taken-shortcuts.json"_s;
}

QJsonDocument readJson(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()) : QJsonDocument();
}

void writeJson(const QString& path, const QJsonDocument& document) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(document.toJson()) < 0 || !file.commit())
        qCWarning(lcKWinShortcuts) << "Could not write" << path << file.errorString();
}

} // namespace

KWinShortcuts* KWinShortcuts::create(QQmlEngine*, QJSEngine*) {
    static auto* const instance = new KWinShortcuts(qApp);
    QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
    return instance;
}

KWinShortcuts::KWinShortcuts(QObject* parent)
    : QObject(parent) {
    // They come one by one as the shell loads, and go the same way
    m_syncTimer.setSingleShot(true);
    m_syncTimer.setInterval(0);
    connect(&m_syncTimer, &QTimer::timeout, this, &KWinShortcuts::sync);
}

void KWinShortcuts::add(QObject* shortcut, const QStringList& keys, bool repeats) {
    if (!shortcut)
        return;
    const auto name = shortcut->property("name").toString();
    if (name.isEmpty())
        return;

    auto& action = m_actions[name];
    action.description = shortcut->property("description").toString();
    action.defaults = keys;
    action.repeats = repeats;
    action.shortcuts.append(shortcut);
    connect(shortcut, &QObject::destroyed, &m_syncTimer, qOverload<>(&QTimer::start));
    m_syncTimer.start();
}

void KWinShortcuts::connectService() {
    if (m_connected)
        return;
    m_connected = true;

    qDBusRegisterMetaType<WireKeys>();
    qDBusRegisterMetaType<QList<WireKeys>>();
    load();

    auto bus = QDBusConnection::sessionBus();
    const auto path = u"/component/"_s + k_component;
    const auto component = u"org.kde.kglobalaccel.Component"_s;
    bus.connect(k_service, path, component, u"globalShortcutPressed"_s, this, SLOT(onPressed(QString, QString)));
    bus.connect(k_service, path, component, u"globalShortcutRepeated"_s, this, SLOT(onRepeated(QString, QString)));
    bus.connect(k_service, path, component, u"globalShortcutReleased"_s, this, SLOT(onReleased(QString, QString)));
    bus.connect(k_service, k_path, k_interface, u"yourShortcutsChanged"_s, this, SLOT(onKeysChanged(QDBusMessage)));

    connect(qApp, &QCoreApplication::aboutToQuit, this, &KWinShortcuts::release);
    listenForTerm();
}

// Logging out ends the shell this way, which on its own leaves no time to give anything back
void KWinShortcuts::listenForTerm() {
    struct sigaction current = {};
    if (sigaction(SIGTERM, nullptr, &current) != 0 || current.sa_handler != SIG_DFL)
        return;

    int ends[2];
    if (pipe2(ends, O_CLOEXEC | O_NONBLOCK) != 0)
        return;
    g_termPipe = ends[1];

    auto* const notifier = new QSocketNotifier(ends[0], QSocketNotifier::Read, this);
    connect(notifier, &QSocketNotifier::activated, this, [this] {
        release();
        // And then what would have happened anyway
        std::signal(SIGTERM, SIG_DFL);
        std::raise(SIGTERM);
    });

    struct sigaction action = {};
    action.sa_handler = onTerm;
    action.sa_flags = SA_RESTART;
    sigaction(SIGTERM, &action, nullptr);
}

void KWinShortcuts::sync() {
    connectService();

    for (auto it = m_actions.begin(); it != m_actions.end();) {
        auto& action = it.value();
        action.shortcuts.removeIf([](const QPointer<QObject>& shortcut) {
            return shortcut.isNull();
        });
        if (action.shortcuts.isEmpty()) {
            if (action.registered)
                call(u"unregister"_s, { QString(k_component), it.key() });
            it = m_actions.erase(it);
            continue;
        }
        if (!action.registered)
            registerAction(it.key(), action);
        ++it;
    }

    giveBackUnused();
}

void KWinShortcuts::registerAction(const QString& name, Action& action) {
    const auto id = actionId(k_component, name, action.description);
    const auto defaults = parseAll(action.defaults);
    const auto wanted = m_chosen.contains(name) ? parseAll(m_chosen.value(name)) : defaults;

    for (const auto& keys : wanted)
        take(keys);

    call(u"doRegister"_s, { id });
    call(u"setShortcutKeys"_s, { id, QVariant::fromValue(toWire(defaults)), k_isDefault });
    action.keys = fromWire(
        call(u"setShortcutKeys"_s, { id, QVariant::fromValue(toWire(wanted)), k_setPresent | k_noAutoloading }));
    action.registered = true;

    for (const auto& keys : wanted) {
        if (!action.keys.contains(keys))
            qCWarning(lcKWinShortcuts) << "KDE did not give" << keysText(keys) << "to" << name;
    }
}

void KWinShortcuts::take(const Keys& keys) {
    const auto owners = ownersOf(keys);
    for (const auto& [component, action] : owners) {
        const auto known = std::ranges::any_of(m_taken, [&](const Taken& taken) {
            return taken.component == component && taken.action == action && taken.keys == keys;
        });
        if (!known) {
            m_taken.append({ component, action, keys });
            saveTaken();
        }

        auto left = keysOf(component, action);
        left.removeAll(keys);
        setForeign(component, action, left);
    }
}

void KWinShortcuts::giveBackUnused() {
    const auto given = m_taken.removeIf([this](const Taken& taken) {
        const auto used = std::ranges::any_of(std::as_const(m_actions), [&taken](const Action& action) {
            return action.registered && action.keys.contains(taken.keys);
        });
        if (used)
            return false;

        // Added to what it has now, which the user can have changed since
        auto keys = keysOf(taken.component, taken.action);
        if (!keys.contains(taken.keys)) {
            keys.append(taken.keys);
            setForeign(taken.component, taken.action, keys);
        }
        return true;
    });
    if (given > 0)
        saveTaken();
}

void KWinShortcuts::release() {
    m_syncTimer.stop();
    for (auto it = m_actions.begin(); it != m_actions.end(); ++it) {
        if (it->registered)
            call(u"unregister"_s, { QString(k_component), it.key() });
        it->registered = false;
    }
    giveBackUnused();
}

void KWinShortcuts::send(const QString& component, const QString& name, const char* signal) {
    if (component != k_component)
        return;
    const auto action = m_actions.constFind(name);
    if (action == m_actions.constEnd())
        return;
    for (auto it = action->shortcuts.crbegin(); it != action->shortcuts.crend(); ++it) {
        if (auto* const shortcut = it->data()) {
            // By name, as Quickshell has a property called `pressed` too, which is what QML finds
            QMetaObject::invokeMethod(shortcut, signal, Qt::DirectConnection);
            return;
        }
    }
}

void KWinShortcuts::onPressed(const QString& component, const QString& name) {
    send(component, name, "pressed");
}

void KWinShortcuts::onRepeated(const QString& component, const QString& name) {
    if (m_actions.value(name).repeats)
        send(component, name, "pressed");
}

void KWinShortcuts::onReleased(const QString& component, const QString& name) {
    send(component, name, "released");
}

// Changed in System Settings, by hand or because another program was given the key there
void KWinShortcuts::onKeysChanged(const QDBusMessage& message) {
    const auto arguments = message.arguments();
    const auto id = arguments.value(0).toStringList();
    if (id.value(0) != k_component)
        return;
    const auto action = m_actions.find(id.value(1));
    if (action == m_actions.end() || !action->registered)
        return;

    action->keys = fromWire(arguments.value(1));
    if (action->keys == parseAll(action->defaults)) {
        m_chosen.remove(action.key());
    } else {
        QStringList texts;
        for (const auto& keys : std::as_const(action->keys))
            texts.append(keysText(keys));
        m_chosen.insert(action.key(), texts);
    }
    saveChosen();
    giveBackUnused();
}

void KWinShortcuts::load() {
    const auto chosen = readJson(chosenPath()).object();
    for (auto it = chosen.constBegin(); it != chosen.constEnd(); ++it)
        m_chosen.insert(it.key(), it.value().toVariant().toStringList());

    const auto taken = readJson(takenPath()).array();
    for (const auto& value : taken) {
        const auto entry = value.toObject();
        const auto keys = parseKeys(entry.value("keys"_L1).toString());
        if (!keys.isEmpty())
            m_taken.append({ entry.value("component"_L1).toString(), entry.value("action"_L1).toString(), keys });
    }
}

void KWinShortcuts::saveTaken() const {
    if (m_taken.isEmpty()) {
        QFile::remove(takenPath());
        return;
    }
    QJsonArray entries;
    for (const auto& taken : m_taken) {
        entries.append(QJsonObject{
            { u"component"_s, taken.component },
            { u"action"_s, taken.action },
            { u"keys"_s, keysText(taken.keys) },
        });
    }
    writeJson(takenPath(), QJsonDocument(entries));
}

void KWinShortcuts::saveChosen() const {
    QJsonObject chosen;
    for (auto it = m_chosen.constBegin(); it != m_chosen.constEnd(); ++it)
        chosen.insert(it.key(), QJsonArray::fromStringList(it.value()));
    writeJson(chosenPath(), QJsonDocument(chosen));
}

} // namespace caelestia::shell::services::kwin

Q_DECLARE_METATYPE(caelestia::shell::services::kwin::WireKeys)
