// Copied from REKTify (src/checklist.h) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QVariantList>
#include <QVector>

#include "rk_helperstream.h"
#include "rk_sources.h"

class FindingsModel;

// One entry on the combined checklist, whichever tool found it.
struct HubItem {
    QString key;          // unique: hardening:ID, wazuh:POLICY:ID, cve:AVG-N, fim:PATH, rkhunter:..., link:..., mail:...
    QString source;       // hardening, wazuh, cve, fim, rkhunter, link
    QString title;
    QString severity;     // critical, high, medium, low, info
    QString category;
    QString state = "open";  // open, reviewed (you looked and chose to keep it), explained (not a gap here)
    QString summary;      // one line under the title
    QString description;
    QString rationale;
    QStringList remediation;
    QString evidence;
    QString action = "none";  // fix (REKTify fix scripts), restore (put a package file back),
                              // baseline (rkhunter --propupd), none
    QStringList fixIds;
    QString path;         // fim: the file
    QString sha256;       // fim: the hash Wazuh last saw
    QString checkId;      // the REKTify check this belongs to, if any
    QStringList refs;     // CVE IDs, CIS numbers
    QString link;         // where to read more
    QString note;         // why it's explained, or what Wazuh's view means here
    QVariantList related; // the same problem as other tools report it
    QString when;
    QVariantMap extra;    // network: {proto, port} for the rule builder

    QVariantMap toMap() const;
    static HubItem fromMap(const QVariantMap &map);
};

// Everything the checklist is built from, so tests can build one directly.
struct ChecklistInputs {
    const FindingsModel *checks = nullptr;
    QVector<ScaFinding> sca;
    QHash<QString, ScaLink> scaMap;
    QString scaScannedAt;
    QVector<Advisory> advisories;
    QVector<FimFile> changedFiles;
    RkhunterReport rkhunter;
    QVector<HubItem> network;
    QVector<HubItem> links;
    QHash<QString, QString> reviewed;  // key -> when you marked it
    QHash<QString, QString> accepted;  // fim path -> the sha256 you accepted
};

namespace Checklist {
// Merges every source into one list: a Wazuh failure REKTify also sees joins
// REKTify's item instead of being listed twice, and Wazuh failures that
// aren't real gaps on Arch say why.
QVector<HubItem> build(const ChecklistInputs &in);
int stateRank(const QString &state);
QString severityForPath(const QString &path);
QVector<HubItem> rkhunterItems(const RkhunterReport &report);
}

// The combined checklist for QML, filtered by what to show and by source.
class ChecklistModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY filterChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Role { KeyRole = Qt::UserRole + 1, SourceRole, TitleRole, SeverityRole, CategoryRole, StateRole,
                SummaryRole, ActionRole, RelatedRole };

    explicit ChecklistModel(QObject *parent = nullptr) : QAbstractListModel(parent) {}

    void setItems(const QVector<HubItem> &items);
    const QVector<HubItem> &items() const { return m_items; }
    const HubItem *item(const QString &key) const;

    QString filter() const { return m_filter; }
    void setFilter(const QString &filter);
    QString source() const { return m_source; }
    void setSource(const QString &source);

    Q_INVOKABLE int indexOf(const QString &key) const;
    Q_INVOKABLE QString keyAt(int row) const;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

signals:
    void filterChanged();
    void countChanged();

private:
    void rebuild();
    bool visible(const HubItem &item) const;

    QVector<HubItem> m_items;
    QVector<int> m_rows;
    QString m_filter = "open";  // open, fixable, explained, all
    QString m_source;           // empty for every source
};
