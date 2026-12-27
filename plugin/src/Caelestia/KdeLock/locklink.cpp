#include "locklink.hpp"

#include <qcoreapplication.h>
#include <qdbusconnection.h>
#include <qloggingcategory.h>

Q_LOGGING_CATEGORY(lcLockLink, "caelestia.kdelock.link", QtInfoMsg)

using namespace Qt::StringLiterals;

namespace caelestia::shell::kdelock {

LockService* LockService::instance() {
    static auto* const service = new LockService(qApp);
    return service;
}

LockService::LockService(QObject* parent)
    : QObject(parent) {
    auto bus = QDBusConnection::sessionBus();
    if (!bus.registerObject(u"/LockScreen"_s, this,
            QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportScriptableSignals) ||
        !bus.registerService(u"org.novae.LockScreen"_s))
        qCWarning(lcLockLink) << "The shell can not be told about the lock screen";
}

void LockService::report(const QVariantMap& state) {
    auto merged = m_state;
    merged.insert(state);
    if (m_state == merged)
        return;
    m_state = merged;
    emit Changed(merged);
}

LockLink::LockLink(QObject* parent)
    : QObject(parent) {
    connect(LockService::instance(), &LockService::submitRequested, this, &LockLink::submitRequested);
}

void LockLink::report(const QVariantMap& state) {
    LockService::instance()->report(state);
}

void LockLink::tell(const QString& what, const QString& text) {
    emit LockService::instance() -> Event(what, text);
}

} // namespace caelestia::shell::kdelock
