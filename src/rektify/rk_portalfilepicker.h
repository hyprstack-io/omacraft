// Copied from REKTify (src/portalfilepicker.h) by bin/sync-rektify. Don't edit: change REKTify, then sync.
// In OmaCraft under the MIT licence, by its author; see LICENSE.md here.
#pragma once

#include <QObject>
#include <QVariantMap>

#include "rk_filepicker.h"

// Save dialogs through org.freedesktop.portal.FileChooser, so the desktop's
// own picker opens and the app never needs a toolkit file dialog.
class RektifyPortalFilePicker : public QObject, public RektifyFilePicker {
    Q_OBJECT

public:
    explicit RektifyPortalFilePicker(QObject *parent = nullptr) : QObject(parent) {}

    void saveFile(const QString &title, const QString &suggestedName,
                  std::function<void(const QString &, const QString &)> done) override;

private slots:
    void onResponse(uint response, const QVariantMap &results);

private:
    void finish(const QString &path, const QString &error);

    QString m_requestPath;
    std::function<void(const QString &, const QString &)> m_done;
};
