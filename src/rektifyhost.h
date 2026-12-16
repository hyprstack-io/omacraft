#pragma once

#include <QPointer>
#include <QQmlContext>
#include <QQuickItem>
#include <QString>
#include <memory>

class Backend;
class Hub;
class Ids;
class Privacy;
class NetDiag;
class Isolation;
class Network;
class PortScanner;
class SecurityReport;

class RektifyPortalFilePicker;
class RektifyTheme;

// The REKTify page's whole app: REKTify's own RektifyView.qml (copied into
// src/rektify/), shown in this item.
//
// REKTify's QML talks to seven objects by name: theme, backend, hub, network,
// scanner, isolation and report (the system and network report). OmaCraft already has a `theme`, so they aren't
// added to the root context: the view gets a child context of its own where
// those names mean REKTify's objects, and OmaCraft's pages keep theirs.
//
// Nothing runs as root here. Audits, fixes and the network section's system
// changes go through REKTify's helper (/usr/lib/omacraft/rektify/rektify-helper)
// with pkexec, under OmaCraft's polkit action for that exact path; links and
// email headers go to the scanner on 127.0.0.1. Without the helper installed
// (a build that hasn't been installed yet), the page says so and nothing starts. The objects are made the
// first time the page opens, so OmaCraft's launch doesn't pay for them.
class RektifyHost : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(bool installed READ installed CONSTANT)
    Q_PROPERTY(QString missing READ missing CONSTANT)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QQuickItem *view READ view NOTIFY viewChanged)
    // REKTify's own accent (Gruvbox green) or the Omarchy theme's.
    Q_PROPERTY(bool followOmarchy READ followOmarchy WRITE setFollowOmarchy NOTIFY followOmarchyChanged)

public:
    explicit RektifyHost(QQuickItem *parent = nullptr);
    ~RektifyHost() override;

    static constexpr const char *kLibDir = "/usr/lib/omacraft/rektify";
    // For a build run from a checkout (appDir not under /usr): the checkout's
    // packaging/helpers/rektify, if it is there; otherwise empty. Used only
    // when kLibDir isn't installed.
    static QString checkoutLibDir(const QString &appDir);
    // Where OmaCraft installs REKTify's helper and checks. Tests point it
    // at a fake; OmaCraft always uses the package's, under REKTify's policy.
    static void setLibDirForTests(const QString &dir);

    bool installed() const;
    QString missing() const;
    bool active() const { return m_active; }
    void setActive(bool active);
    QString error() const { return m_error; }
    QQuickItem *view() const { return m_view; }
    bool followOmarchy() const;
    void setFollowOmarchy(bool follow);

    // The objects REKTify's QML sees, for tests.
    QQmlContext *viewContext() const { return m_context; }

signals:
    void activeChanged();
    void errorChanged();
    void viewChanged();
    void followOmarchyChanged();

protected:
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    void build();
    QString libDir() const;

    bool m_active = false;
    bool m_built = false;
    QString m_error;
    std::unique_ptr<RektifyTheme> m_theme;
    std::unique_ptr<RektifyPortalFilePicker> m_picker;
    std::unique_ptr<Backend> m_backend;
    std::unique_ptr<Hub> m_hub;
    std::unique_ptr<Network> m_network;
    std::unique_ptr<PortScanner> m_scanner;
    std::unique_ptr<Isolation> m_isolation;
    std::unique_ptr<Ids> m_ids;
    std::unique_ptr<Privacy> m_privacy;
    std::unique_ptr<NetDiag> m_netdiag;
    // Last, so it goes first: it points at the objects above.
    std::unique_ptr<SecurityReport> m_report;
    QPointer<QQmlContext> m_context;
    QPointer<QQuickItem> m_view;
};
