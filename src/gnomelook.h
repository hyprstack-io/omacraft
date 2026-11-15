#pragma once

#include <QFile>
#include <QHash>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QUrl>
#include <QVariantList>

class CursorsIcons;
class QNetworkReply;

// gnome-look.org's icon themes and cursors, a page at a time, for the
// Cursors & Icons page. Pages come from the store's public OCS API (the
// website itself sits behind a bot check); files are downloaded over HTTPS
// only, checked against the MD5 the store lists, and handed to
// CursorsIcons::importFrom, which unpacks and screens them like any other
// import. What each item installed is remembered, so tiles can say so.
class GnomeLook : public QObject {
    Q_OBJECT
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    Q_PROPERTY(bool working READ working NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)

public:
    // The store's categories: Full Icon Themes and Cursors.
    static constexpr int kIconsCategory = 132;
    static constexpr int kCursorsCategory = 107;
    static constexpr int kPageSize = 10;
    // One file bigger than this isn't downloaded.
    static constexpr qint64 kMaxDownload = qint64(800) * 1024 * 1024;

    explicit GnomeLook(CursorsIcons *icons, const QString &home = {}, QObject *parent = nullptr);

    int revision() const { return m_revision; }
    bool working() const { return !m_queue.isEmpty() || m_reply || m_importing; }
    QString status() const { return m_status; }
    QString error() const { return m_error; }

    static int category(const QString &kind);
    // The API page, newest first, as the website's "Latest" tab lists them.
    static QUrl pageUrl(const QString &kind, int page);
    // The items on one API page, each with only the files OmaCraft can open.
    static QVariantList parsePage(const QByteArray &json, int *totalPages = nullptr, QString *why = nullptr);
    // A downloaded file's name, safe to put in a folder.
    static QString safeFileName(const QString &name);

    Q_INVOKABLE void load(const QString &kind, int page = 0);
    Q_INVOKABLE QVariantList items(const QString &kind) const;
    Q_INVOKABLE int page(const QString &kind) const { return m_page.value(kind); }
    Q_INVOKABLE int pages(const QString &kind) const { return m_pages.value(kind); }
    Q_INVOKABLE bool loading(const QString &kind) const { return m_loading.contains(kind); }
    // The theme ids an item installed that are still there.
    Q_INVOKABLE QStringList installedFrom(int id) const;
    // fileIndex -1 installs every file the item has (its variants).
    Q_INVOKABLE void install(const QString &kind, int id, int fileIndex = -1);
    Q_INVOKABLE void installPage(const QString &kind);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void dismiss();

signals:
    void changed();
    void loaded(const QString &kind);
    // The queue ran dry: how many files added themes, and how many didn't.
    void finished(int added, int failed);

private:
    struct Job {
        QString kind;
        int id = 0;
        QString item;
        QString name;
        QString link;
        QString md5;
        qint64 bytes = 0;
    };
    void enqueue(const QString &kind, const QVariantMap &item, int fileIndex);
    void pump();
    void download(const Job &job);
    void imported(const QString &label, const QStringList &added, const QString &why);
    void endJob(bool ok, const QString &why);
    void setStatus(const QString &status);
    void loadRecord();
    void saveRecord();
    QString recordPath() const { return m_home + "/.config/omacraft/gnome-look.json"; }
    QString downloadDir() const { return m_home + "/.cache/omacraft/gnome-look"; }

    CursorsIcons *m_icons;
    QString m_home;
    QNetworkAccessManager m_network;
    QHash<QString, QVariantList> m_items;
    QHash<QString, int> m_page;
    QHash<QString, int> m_pages;
    QSet<QString> m_loading;
    QList<Job> m_queue;
    Job m_job;
    QPointer<QNetworkReply> m_reply;
    QFile m_file;
    bool m_importing = false;
    int m_done = 0;
    int m_total = 0;
    int m_added = 0;
    int m_failed = 0;
    QStringList m_failures;
    QJsonObject m_record;
    int m_revision = 0;
    QString m_status;
    QString m_error;
};
