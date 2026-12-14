// Copied from REKTify (src/portalfilepicker.cpp) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#include "rk_portalfilepicker.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QRandomGenerator>
#include <QStringList>
#include <QUrl>

namespace {
const QString kService = "org.freedesktop.portal.Desktop";
const QString kPath = "/org/freedesktop/portal/desktop";
}

void RektifyPortalFilePicker::saveFile(const QString &title, const QString &suggestedName,
                                std::function<void(const QString &, const QString &)> done) {
    if (m_done) {
        done({}, "A save dialog is already open.");
        return;
    }
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        done({}, "There is no session D-Bus, so the save dialog can't open.");
        return;
    }
    m_done = std::move(done);

    // Subscribe to the reply before asking, at the request path the portal
    // will use for our token, so a fast answer can't slip past us.
    const QString token = QString("rektify%1").arg(QRandomGenerator::global()->generate());
    const QString sender = bus.baseService().mid(1).replace('.', '_');
    m_requestPath = QString("%1/request/%2/%3").arg(kPath, sender, token);
    bus.connect(kService, m_requestPath, "org.freedesktop.portal.Request", "Response", this,
                SLOT(onResponse(uint, QVariantMap)));

    QVariantMap options{{"handle_token", token}, {"current_name", suggestedName}};
    auto message = QDBusMessage::createMethodCall(kService, kPath, "org.freedesktop.portal.FileChooser", "SaveFile");
    message << QString() << title << options;

    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<QDBusObjectPath> reply = *w;
        w->deleteLater();
        if (reply.isError())
            finish({}, "The save dialog failed to open: " + reply.error().message() +
                           " (is xdg-desktop-portal running?)");
    });
}

void RektifyPortalFilePicker::onResponse(uint response, const QVariantMap &results) {
    if (response != 0) {  // 1 is cancelled, 2 is any other failure
        finish({}, response == 1 ? QString() : "The save dialog failed.");
        return;
    }
    const QVariant value = results.value("uris");
    QStringList uris = value.toStringList();
    if (uris.isEmpty() && value.canConvert<QDBusArgument>())
        value.value<QDBusArgument>() >> uris;
    finish(uris.isEmpty() ? QString() : QUrl(uris.first()).toLocalFile(), {});
}

void RektifyPortalFilePicker::finish(const QString &path, const QString &error) {
    QDBusConnection::sessionBus().disconnect(kService, m_requestPath, "org.freedesktop.portal.Request", "Response",
                                             this, SLOT(onResponse(uint, QVariantMap)));
    auto done = std::move(m_done);
    m_done = nullptr;
    if (done)
        done(path, error);
}
