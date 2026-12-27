#include "kwinscreenshot.hpp"

#include <qdbusargument.h>
#include <qdbusconnection.h>
#include <qdbusmessage.h>
#include <qdbusunixfiledescriptor.h>
#include <qloggingcategory.h>
#include <qtconcurrentrun.h>
#include <qvariant.h>

#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#include <cerrno>

Q_LOGGING_CATEGORY(lcKWinScreenshot, "caelestia.components.kwinscreenshot", QtInfoMsg)

using namespace Qt::StringLiterals;

namespace caelestia::shell::components {

namespace {

// For the reply, and between one part of the picture and the next
constexpr int k_timeout = 5000;

// Until the other end is closed or there is as much as there should be. Empty when it stopped short
QByteArray readAll(int fd, qsizetype size) {
    QByteArray data(size, Qt::Uninitialized);
    qsizetype done = 0;
    while (done < size) {
        pollfd waiting{ fd, POLLIN, 0 };
        const auto ready = poll(&waiting, 1, k_timeout);
        if (ready < 0 && errno == EINTR)
            continue;
        if (ready <= 0)
            return {};
        const auto count = read(fd, data.data() + done, static_cast<size_t>(size - done));
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0)
            return {};
        done += count;
    }
    return data;
}

QImage take(const QString& screen) {
    int ends[2];
    if (pipe2(ends, O_CLOEXEC) != 0)
        return {};

    auto message = QDBusMessage::createMethodCall(u"org.kde.KWin.ScreenShot2"_s, u"/org/kde/KWin/ScreenShot2"_s,
        u"org.kde.KWin.ScreenShot2"_s, u"CaptureScreen"_s);
    // The bar and panels are the caller's own windows, and belong in the picture
    const QVariantMap options{ { u"native-resolution"_s, true }, { u"include-cursor"_s, false },
        { u"hide-caller-windows"_s, false } };
    message << screen << options << QVariant::fromValue(QDBusUnixFileDescriptor(ends[1]));
    close(ends[1]);

    const auto reply = QDBusConnection::sessionBus().call(message, QDBus::Block, k_timeout);
    // It has a copy of the end that is written to, without which reading knows when KWin is gone
    message = {};

    QImage image;
    if (reply.type() == QDBusMessage::ErrorMessage) {
        qCWarning(lcKWinScreenshot) << "KWin did not take a picture of" << screen << reply.errorMessage();
    } else {
        const auto about = qdbus_cast<QVariantMap>(reply.arguments().value(0));
        const auto width = about.value(u"width"_s).toInt();
        const auto height = about.value(u"height"_s).toInt();
        const auto stride = about.value(u"stride"_s).toInt();
        const auto format = about.value(u"format"_s).toInt();
        const auto known = format > QImage::Format_Invalid && format < QImage::NImageFormats;
        if (known && width > 0 && height > 0 && stride >= width) {
            const auto data = readAll(ends[0], static_cast<qsizetype>(stride) * height);
            if (!data.isEmpty())
                image = QImage(reinterpret_cast<const uchar*>(data.constData()), width, height, stride,
                    static_cast<QImage::Format>(format))
                            .copy();
        }
        if (image.isNull())
            qCWarning(lcKWinScreenshot) << "KWin's picture of" << screen << "could not be read";
    }
    close(ends[0]);
    return image;
}

} // namespace

QFuture<QImage> captureWithKWin(const QString& screen) {
    return QtConcurrent::run(take, screen);
}

} // namespace caelestia::shell::components
