// Copied from REKTify (src/findingsmodel.cpp) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#include "rk_findingsmodel.h"

#include <algorithm>

namespace {

// Display order: problems first, then what we couldn't tell, then the rest.
int statusRank(const QString &status) {
    static const QStringList order{"fail", "error", "root", "pending", "pass", "na"};
    return order.indexOf(status);
}

}  // namespace

void FindingsModel::setChecks(const QVector<Check> &checks) {
    m_checks = checks;
    m_results.clear();
    rebuild();
}

void FindingsModel::setResult(const CheckResult &result) {
    m_results.insert(result.id, result);
    rebuild();
}

void FindingsModel::clearResults() {
    m_results.clear();
    rebuild();
}

const Check *FindingsModel::check(const QString &id) const {
    for (const auto &check : m_checks)
        if (check.id == id)
            return &check;
    return nullptr;
}

const CheckResult *FindingsModel::result(const QString &id) const {
    const auto it = m_results.constFind(id);
    return it == m_results.constEnd() ? nullptr : &it.value();
}

QString FindingsModel::statusFor(int code) {
    switch (code) {
    case -1: return "pending";
    case 0: return "pass";
    case 1: return "fail";
    case 2: return "na";
    case 3: return "root";
    default: return "error";
    }
}

QString FindingsModel::status(const QString &id) const {
    const auto *r = result(id);
    return statusFor(r ? r->code : -1);
}

void FindingsModel::setFilter(const QString &filter) {
    if (filter == m_filter)
        return;
    m_filter = filter;
    rebuild();
    emit filterChanged();
}

bool FindingsModel::visible(const Check &check) const {
    const QString s = status(check.id);
    if (m_filter == "attention")
        return s == "fail" || s == "error" || s == "root";
    if (m_filter == "passed")
        return s == "pass";
    if (m_filter == "other")
        return s == "na" || s == "pending";
    return true;
}

void FindingsModel::rebuild() {
    beginResetModel();
    m_rows.clear();
    for (int i = 0; i < m_checks.size(); ++i)
        if (visible(m_checks[i]))
            m_rows << i;
    std::stable_sort(m_rows.begin(), m_rows.end(), [this](int a, int b) {
        const Check &x = m_checks[a], &y = m_checks[b];
        const int sx = statusRank(status(x.id)), sy = statusRank(status(y.id));
        if (sx != sy)
            return sx < sy;
        const int vx = Catalog::severityRank(x.severity), vy = Catalog::severityRank(y.severity);
        if (vx != vy)
            return vx < vy;
        return x.title.localeAwareCompare(y.title) < 0;
    });
    endResetModel();
    emit countChanged();
}

int FindingsModel::indexOf(const QString &id) const {
    for (int row = 0; row < m_rows.size(); ++row)
        if (m_checks[m_rows[row]].id == id)
            return row;
    return -1;
}

QString FindingsModel::idAt(int row) const {
    return row >= 0 && row < m_rows.size() ? m_checks[m_rows[row]].id : QString();
}

int FindingsModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : m_rows.size();
}

QVariant FindingsModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= m_rows.size())
        return {};
    const Check &check = m_checks[m_rows[index.row()]];
    switch (role) {
    case IdRole: return check.id;
    case TitleRole: return check.title;
    case CategoryRole: return check.category;
    case SeverityRole: return check.severity;
    case StatusRole: return status(check.id);
    case HasFixRole: return check.hasFix;
    case HasBackupRole: {
        const auto *r = result(check.id);
        return r && r->hasBackup;
    }
    }
    return {};
}

QHash<int, QByteArray> FindingsModel::roleNames() const {
    return {{IdRole, "checkId"},       {TitleRole, "title"},   {CategoryRole, "category"},
            {SeverityRole, "severity"}, {StatusRole, "status"}, {HasFixRole, "hasFix"},
            {HasBackupRole, "hasBackup"}};
}
