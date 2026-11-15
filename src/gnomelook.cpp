#include "gnomelook.h"

#include "cursoricons.h"
#include "proc.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSet>
#include <QUrlQuery>

namespace {

const QString kApi = "https://api.gnome-look.org/ocs/v1/content/data";

// Only https, and only to hosts that look like a host.
bool safeLink(const QString &link) {
    const QUrl url(link);
    return url.isValid() && url.scheme() == "https" && !url.host().isEmpty() && url.userInfo().isEmpty();
}

QString plainText(QString html) {
    html.replace(QRegularExpression("<br\\s*/?>", QRegularExpression::CaseInsensitiveOption), " ");
    html.remove(QRegularExpression("<[^>]*>"));
    html.replace("&amp;", "&").replace("&lt;", "<").replace("&gt;", ">").replace("&quot;", "\"").replace("&#39;", "'");
    return html.simplified();
}

QString text(const QJsonObject &o, const QString &key) {
    const QJsonValue v = o.value(key);
    return v.isString() ? v.toString() : v.isDouble() ? QString::number(v.toDouble(), 'f', 0) : QString();
}

} // namespace

GnomeLook::GnomeLook(CursorsIcons *icons, const QString &home, QObject *parent)
    : QObject(parent), m_icons(icons), m_home(home.isEmpty() ? QDir::homePath() : home) {
    m_network.setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
    loadRecord();
    if (m_icons)
        connect(m_icons, &CursorsIcons::importDone, this, &GnomeLook::imported);
}

int GnomeLook::category(const QString &kind) {
    return kind == "cursors" ? kCursorsCategory : kIconsCategory;
}

QUrl GnomeLook::pageUrl(const QString &kind, int page) {
    QUrl url(kApi);
    QUrlQuery query;
    query.addQueryItem("categories", QString::number(category(kind)));
    query.addQueryItem("sortmode", "new");
    query.addQueryItem("page", QString::number(std::max(0, page)));
    query.addQueryItem("pagesize", QString::number(kPageSize));
    query.addQueryItem("format", "json");
    url.setQuery(query);
    return url;
}

QString GnomeLook::safeFileName(const QString &name) {
    QString out = QFileInfo(name).fileName();
    out.replace(QRegularExpression("[^A-Za-z0-9._+-]"), "_");
    while (out.startsWith('.'))
        out.remove(0, 1);
    return out.left(160);
}

QVariantList GnomeLook::parsePage(const QByteArray &json, int *totalPages, QString *why) {
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &error);
    if (!doc.isObject()) {
        if (why)
            *why = "gnome-look sent something that isn't JSON (" + error.errorString() + ")";
        return {};
    }
    const QJsonObject root = doc.object();
    if (root.value("status").toString() != "ok") {
        if (why)
            *why = "gnome-look said: " + (root.value("message").toString().isEmpty() ? root.value("status").toString()
                                                                                     : root.value("message").toString());
        return {};
    }
    if (totalPages) {
        const int total = text(root, "totalitems").toInt();
        const int per = std::max(1, text(root, "itemsperpage").toInt());
        *totalPages = (total + per - 1) / per;
    }
    QVariantList out;
    for (const QJsonValue &value : root.value("data").toArray()) {
        const QJsonObject o = value.toObject();
        const int id = text(o, "id").toInt();
        if (id <= 0)
            continue;
        QVariantList files;
        for (int i = 1; i <= 200; ++i) {
            const QString link = text(o, QString("downloadlink%1").arg(i));
            if (link.isEmpty()) {
                if (!o.contains(QString("downloadlink%1").arg(i)))
                    break;
                continue;
            }
            const QString name = text(o, QString("downloadname%1").arg(i));
            const QString price = text(o, QString("downloadprice%1").arg(i));
            // Paid files and links elsewhere (a GitHub page) can't be installed here.
            if (!safeLink(link) || !CursorsIcons::isArchiveName(name) || (!price.isEmpty() && price.toDouble() > 0))
                continue;
            const QString md5 = text(o, QString("downloadmd5sum%1").arg(i)).toLower();
            files << QVariantMap{
                {"index", i},
                {"name", name},
                {"kb", text(o, QString("downloadsize%1").arg(i)).toLongLong()},
                {"md5", QRegularExpression("^[0-9a-f]{32}$").match(md5).hasMatch() ? md5 : QString()},
                {"link", link},
            };
        }
        QString preview = text(o, "smallpreviewpic1");
        if (!safeLink(preview))
            preview = safeLink(text(o, "previewpic1")) ? text(o, "previewpic1") : QString();
        const QString page = text(o, "detailpage");
        out << QVariantMap{
            {"id", id},
            {"name", text(o, "name").simplified()},
            {"author", text(o, "personid")},
            {"version", text(o, "version").simplified().left(24)},
            {"changed", text(o, "changed").left(10)},
            {"score", text(o, "score").toInt()},
            {"summary", plainText(text(o, "summary").isEmpty() ? text(o, "description") : text(o, "summary")).left(220)},
            {"preview", preview},
            {"page", safeLink(page) ? page : QString("https://www.gnome-look.org/p/%1").arg(id)},
            {"files", files},
        };
    }
    return out;
}

void GnomeLook::load(const QString &kind, int page) {
    if (m_loading.contains(kind))
        return;
    m_loading.insert(kind);
    m_error.clear();
    emit changed();
    QNetworkRequest request(pageUrl(kind, page));
    request.setHeader(QNetworkRequest::UserAgentHeader, "OmaCraft/0.3");
    request.setTransferTimeout(30000);
    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, kind, page] {
        reply->deleteLater();
        m_loading.remove(kind);
        QString why;
        int pages = 0;
        const QVariantList items = reply->error() == QNetworkReply::NoError
            ? parsePage(reply->readAll(), &pages, &why) : QVariantList();
        if (reply->error() != QNetworkReply::NoError)
            why = "Can't reach gnome-look: " + reply->errorString();
        if (!why.isEmpty()) {
            m_error = why;
        } else {
            m_items.insert(kind, items);
            m_page.insert(kind, page);
            m_pages.insert(kind, pages);
        }
        ++m_revision;
        emit changed();
        emit loaded(kind);
    });
}

QVariantList GnomeLook::items(const QString &kind) const {
    return m_items.value(kind);
}

QStringList GnomeLook::installedFrom(int id) const {
    QStringList out;
    for (const QJsonValue &theme : m_record.value(QString::number(id)).toArray()) {
        const QString name = theme.toString();
        if (!name.isEmpty() && QFileInfo::exists(m_home + "/.local/share/icons/" + name))
            out << name;
    }
    return out;
}

void GnomeLook::enqueue(const QString &kind, const QVariantMap &item, int fileIndex) {
    for (const QVariant &f : item.value("files").toList()) {
        const QVariantMap file = f.toMap();
        if (fileIndex >= 0 && file.value("index").toInt() != fileIndex)
            continue;
        Job job{kind, item.value("id").toInt(), item.value("name").toString(), file.value("name").toString(),
                file.value("link").toString(), file.value("md5").toString(), file.value("kb").toLongLong() * 1024};
        bool queued = m_job.link == job.link;
        for (const Job &other : std::as_const(m_queue))
            queued = queued || other.link == job.link;
        if (!queued) {
            m_queue << job;
            ++m_total;
        }
    }
}

void GnomeLook::install(const QString &kind, int id, int fileIndex) {
    for (const QVariant &v : m_items.value(kind)) {
        if (v.toMap().value("id").toInt() == id) {
            enqueue(kind, v.toMap(), fileIndex);
            break;
        }
    }
    m_error.clear();
    emit changed();
    pump();
}

void GnomeLook::installPage(const QString &kind) {
    for (const QVariant &v : m_items.value(kind))
        enqueue(kind, v.toMap(), -1);
    m_error.clear();
    emit changed();
    pump();
}

void GnomeLook::cancel() {
    m_queue.clear();
    if (m_reply)
        m_reply->abort();
    setStatus("Stopped.");
}

void GnomeLook::dismiss() {
    m_error.clear();
    m_status.clear();
    emit changed();
}

void GnomeLook::pump() {
    if (m_reply || m_importing)
        return;
    if (m_queue.isEmpty()) {
        if (m_total > 0) {
            setStatus(QString("Installed %1 of %2 file%3 from gnome-look.").arg(m_added).arg(m_total).arg(m_total == 1 ? "" : "s"));
            if (!m_failures.isEmpty())
                m_error = "Not installed: " + m_failures.join("; ");
            emit finished(m_added, m_failed);
            m_total = m_done = m_added = m_failed = 0;
            m_failures.clear();
            ++m_revision;
            emit changed();
        }
        return;
    }
    // One import at a time: the page's own import may be running.
    if (m_icons && m_icons->busy()) {
        connect(m_icons, &CursorsIcons::busyChanged, this, &GnomeLook::pump, Qt::SingleShotConnection);
        return;
    }
    download(m_queue.takeFirst());
}

void GnomeLook::download(const Job &job) {
    m_job = job;
    ++m_done;
    if (job.bytes > kMaxDownload) {
        endJob(false, QString("%1 is %2 MB, over OmaCraft's limit").arg(job.name).arg(job.bytes >> 20));
        return;
    }
    QDir().mkpath(downloadDir());
    const QString path = downloadDir() + "/" + QString::number(job.id) + "-" + safeFileName(job.name);
    m_file.setFileName(path);
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        endJob(false, "can't write " + path);
        return;
    }
    setStatus(QString("Downloading %1 (%2 of %3)…").arg(job.name).arg(m_done).arg(m_total));
    QNetworkRequest request{QUrl(job.link)};
    request.setHeader(QNetworkRequest::UserAgentHeader, "OmaCraft/0.3");
    request.setTransferTimeout(120000);
    QNetworkReply *reply = m_network.get(request);
    m_reply = reply;
    connect(reply, &QNetworkReply::readyRead, this, [this, reply] {
        m_file.write(reply->readAll());
        if (m_file.size() > kMaxDownload)
            reply->abort();
    });
    connect(reply, &QNetworkReply::downloadProgress, this, [this, reply](qint64 got, qint64 total) {
        if (total > kMaxDownload)
            reply->abort();
        if (total > 0)
            setStatus(QString("Downloading %1: %2 of %3 MB (%4 of %5)…")
                          .arg(m_job.name).arg(got / 1048576.0, 0, 'f', 1).arg(total / 1048576.0, 0, 'f', 1)
                          .arg(m_done).arg(m_total));
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, path] {
        reply->deleteLater();
        m_reply = nullptr;
        m_file.write(reply->readAll());
        m_file.close();
        // Redirects are followed only to https (NoLessSafeRedirectPolicy).
        if (reply->error() != QNetworkReply::NoError) {
            QFile::remove(path);
            // Name the host: a refused connection is usually a firewall or
            // sandbox that doesn't allow the store's file server.
            endJob(false, m_file.size() > kMaxDownload ? "it's over OmaCraft's size limit"
                                                       : reply->errorString() + " (" + reply->url().host() + ")");
            return;
        }
        if (!m_job.md5.isEmpty()) {
            QFile file(path);
            QCryptographicHash hash(QCryptographicHash::Md5);
            if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file) || QString::fromLatin1(hash.result().toHex()) != m_job.md5) {
                QFile::remove(path);
                endJob(false, "the download doesn't match the checksum gnome-look lists");
                return;
            }
        }
        if (!m_icons) {
            QFile::remove(path);
            endJob(false, "nothing to import into");
            return;
        }
        setStatus(QString("Installing %1 (%2 of %3)…").arg(m_job.name).arg(m_done).arg(m_total));
        m_importing = true;
        m_icons->importFrom(path);
    });
}

void GnomeLook::imported(const QString &label, const QStringList &added, const QString &why) {
    if (!m_importing)
        return; // an import from the page itself
    Q_UNUSED(label);
    m_importing = false;
    QFile::remove(m_file.fileName());
    if (!added.isEmpty()) {
        QJsonArray themes = m_record.value(QString::number(m_job.id)).toArray();
        for (const QString &id : added)
            if (!themes.contains(id))
                themes << id;
        m_record.insert(QString::number(m_job.id), themes);
        saveRecord();
    }
    endJob(!added.isEmpty(), why);
}

void GnomeLook::endJob(bool ok, const QString &why) {
    if (ok) {
        ++m_added;
    } else {
        ++m_failed;
        m_failures << m_job.name + ": " + why;
    }
    m_job = Job{};
    ++m_revision;
    emit changed();
    pump();
}

void GnomeLook::setStatus(const QString &status) {
    m_status = status;
    emit changed();
}

void GnomeLook::loadRecord() {
    QFile file(recordPath());
    if (file.open(QIODevice::ReadOnly))
        m_record = QJsonDocument::fromJson(file.readAll()).object();
}

void GnomeLook::saveRecord() {
    QDir().mkpath(QFileInfo(recordPath()).path());
    Proc::writeAtomically(recordPath(), QJsonDocument(m_record).toJson());
}
