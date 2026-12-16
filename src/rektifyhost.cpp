#include "rektifyhost.h"

#include <QCoreApplication>

#include <QDir>
#include <QFileInfo>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QSettings>
#include <QStandardPaths>

#include "rektify/rk_backend.h"
#include "rektify/rk_hub.h"
#include "rektify/rk_ids.h"
#include "rektify/rk_isolation.h"
#include "rektify/rk_privacy.h"
#include "rektify/rk_netdiag.h"
#include "rektify/rk_network.h"
#include "rektify/rk_portalfilepicker.h"
#include "rektify/rk_portscanner.h"
#include "rektify/rk_rektifyclient.h"
#include "rektify/rk_securityreport.h"
#include "rektify/rk_theme.h"

namespace {

QString g_libDirForTests;
// Every host, so an accent switched on one page reaches the others.
QList<RektifyHost *> g_hosts;

// OmaCraft's own choice of accent for the page; REKTify's window keeps its own.
QSettings &settings() {
    static QSettings s(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                           + "/omacraft/rektify.ini",
                       QSettings::IniFormat);
    return s;
}

void registerTypes() {
    static bool done = false;
    if (done)
        return;
    done = true;
    // The same names REKTify registers, so its QML reads them the same way.
    qmlRegisterUncreatableType<PacketModel>("REKTify", 1, 0, "PacketModel", "Owned by the network view");
    qmlRegisterUncreatableType<ChecklistModel>("REKTify", 1, 0, "ChecklistModel", "Owned by the hub");
    qmlRegisterUncreatableType<RektifyClient>("REKTify", 1, 0, "RektifyClient", "Owned by the hub");
}

}  // namespace

RektifyHost::RektifyHost(QQuickItem *parent) : QQuickItem(parent) {
    setFlag(ItemHasContents, false);
    g_hosts << this;
}

RektifyHost::~RektifyHost() {
    g_hosts.removeAll(this);
    // The view first: its bindings read the objects below.
    delete m_view.data();
    delete m_context.data();
}

void RektifyHost::setLibDirForTests(const QString &dir) { g_libDirForTests = dir; }

QString RektifyHost::checkoutLibDir(const QString &appDir) {
    const QString app = QDir::cleanPath(appDir);
    if (app == "/usr" || app.startsWith("/usr/"))
        return {};
    const QString dir = QDir::cleanPath(app + "/../packaging/helpers/rektify");
    return QFileInfo(dir + "/rektify-helper").isExecutable() ? dir : QString();
}

QString RektifyHost::libDir() const {
    if (!g_libDirForTests.isEmpty())
        return g_libDirForTests;
    if (QFileInfo(QString(kLibDir) + "/rektify-helper").isExecutable())
        return kLibDir;
    const QString checkout = checkoutLibDir(QCoreApplication::applicationDirPath());
    return checkout.isEmpty() ? QString(kLibDir) : checkout;
}

QString RektifyHost::missing() const {
    const QString dir = libDir();
    QStringList gone;
    if (!QFileInfo(dir + "/rektify-helper").isExecutable())
        gone << dir + "/rektify-helper";
    if (!QFileInfo(dir + "/checks").isDir())
        gone << dir + "/checks";
    return gone.join(", ");
}

bool RektifyHost::installed() const { return missing().isEmpty(); }

void RektifyHost::setActive(bool active) {
    if (active == m_active)
        return;
    m_active = active;
    if (m_active && !m_built)
        build();
    if (m_view)
        m_view->setProperty("active", m_active);
    emit activeChanged();
}

bool RektifyHost::followOmarchy() const { return m_theme ? m_theme->followOmarchy() : settings().value("followOmarchy", false).toBool(); }

void RektifyHost::setFollowOmarchy(bool follow) {
    settings().setValue("followOmarchy", follow);
    for (RektifyHost *host : std::as_const(g_hosts)) {
        if (host->m_theme)
            host->m_theme->setFollowOmarchy(follow);
        emit host->followOmarchyChanged();
    }
}

void RektifyHost::build() {
    m_built = true;
    if (!installed())
        return;  // the page shows what's missing
    QQmlEngine *engine = qmlEngine(this);
    if (!engine) {
        m_error = "REKTify's page isn't in a QML engine.";
        emit errorChanged();
        return;
    }
    registerTypes();

    const QString dir = libDir();
    m_theme = std::make_unique<RektifyTheme>();
    m_theme->setFollowOmarchy(settings().value("followOmarchy", false).toBool());
    // Shift+T on the page flips it; remember that here.
    connect(m_theme.get(), &RektifyTheme::changed, this, [this] {
        if (settings().value("followOmarchy", false).toBool() != m_theme->followOmarchy())
            setFollowOmarchy(m_theme->followOmarchy());
    });
    m_picker = std::make_unique<RektifyPortalFilePicker>();
    m_backend = std::make_unique<Backend>(dir + "/rektify-helper", dir + "/checks", m_picker.get());
    m_hub = std::make_unique<Hub>(m_backend.get());
    m_network = std::make_unique<Network>(m_backend.get());
    m_scanner = std::make_unique<PortScanner>();
    m_isolation = std::make_unique<Isolation>();
    m_ids = std::make_unique<Ids>(m_backend.get(), dir);
    m_privacy = std::make_unique<Privacy>(m_backend.get());
    m_netdiag = std::make_unique<NetDiag>();
    m_hub->setNetwork(m_network.get(), m_scanner.get());
    m_report = std::make_unique<SecurityReport>(m_backend.get(), m_hub.get(), m_network.get(), m_scanner.get(), m_picker.get());

    m_context = new QQmlContext(qmlContext(this), this);
    m_context->setContextProperty("theme", m_theme.get());
    m_context->setContextProperty("backend", m_backend.get());
    m_context->setContextProperty("hub", m_hub.get());
    m_context->setContextProperty("network", m_network.get());
    m_context->setContextProperty("scanner", m_scanner.get());
    m_context->setContextProperty("isolation", m_isolation.get());
    m_context->setContextProperty("ids", m_ids.get());
    m_context->setContextProperty("privacy", m_privacy.get());
    m_context->setContextProperty("netdiag", m_netdiag.get());
    m_context->setContextProperty("report", m_report.get());

    QQmlComponent component(engine, QUrl("qrc:/rektify/RektifyView.qml"));
    QObject *object = component.beginCreate(m_context);
    auto *item = qobject_cast<QQuickItem *>(object);
    if (!item) {
        delete object;
        m_error = "REKTify's view didn't load: " + component.errorString();
        emit errorChanged();
        return;
    }
    item->setProperty("embedded", true);
    item->setProperty("active", m_active);
    item->setParentItem(this);
    item->setParent(this);
    component.completeCreate();
    item->setSize(size());
    m_view = item;
    emit viewChanged();

    m_hub->refresh();
}

void RektifyHost::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (m_view)
        m_view->setSize(newGeometry.size());
}
