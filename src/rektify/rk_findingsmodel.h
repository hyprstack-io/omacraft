// Copied from REKTify (src/findingsmodel.h) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QVector>

#include "rk_catalog.h"
#include "rk_helperstream.h"

// The audit as a list for QML: every check with its latest result, sorted so
// what needs fixing comes first, and filtered by the tab the user picked.
class FindingsModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Role { IdRole = Qt::UserRole + 1, TitleRole, CategoryRole, SeverityRole, StatusRole, HasFixRole, HasBackupRole };

    explicit FindingsModel(QObject *parent = nullptr) : QAbstractListModel(parent) {}

    void setChecks(const QVector<Check> &checks);
    void setResult(const CheckResult &result);
    void clearResults();

    const QVector<Check> &checks() const { return m_checks; }
    const Check *check(const QString &id) const;
    const CheckResult *result(const QString &id) const;

    // pending, pass, fail, na, root, or error.
    QString status(const QString &id) const;
    static QString statusFor(int code);

    QString filter() const { return m_filter; }
    void setFilter(const QString &filter);

    Q_INVOKABLE int indexOf(const QString &id) const;
    Q_INVOKABLE QString idAt(int row) const;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

signals:
    void filterChanged();
    void countChanged();

private:
    void rebuild();
    bool visible(const Check &check) const;

    QVector<Check> m_checks;
    QHash<QString, CheckResult> m_results;
    QVector<int> m_rows;  // indexes into m_checks, in display order
    QString m_filter = "attention";
};
