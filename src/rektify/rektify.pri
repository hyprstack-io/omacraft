# REKTify, OmaCraft's security suite: its C++ for the REKTify page.
HEADERS += \
    $$PWD/rk_backend.h \
    $$PWD/rk_catalog.h \
    $$PWD/rk_checklist.h \
    $$PWD/rk_cvesource.h \
    $$PWD/rk_hub.h \
    $$PWD/rk_rektifyclient.h \
    $$PWD/rk_sources.h \
    $$PWD/rk_wazuhsource.h \
    $$PWD/rk_findingsmodel.h \
    $$PWD/rk_helperstream.h \
    $$PWD/rk_portalfilepicker.h \
    $$PWD/rk_theme.h \
    $$PWD/rk_netparse.h \
    $$PWD/rk_rulegen.h \
    $$PWD/rk_network.h \
    $$PWD/rk_portscanner.h \
    $$PWD/rk_isolation.h \
    $$PWD/rk_securityreport.h \
    $$PWD/rk_filepicker.h \
    $$PWD/rk_idsengine.h \
    $$PWD/rk_ids.h \
    $$PWD/rk_privacy.h \
    $$PWD/rk_netdiag.h \

SOURCES += \
    $$PWD/rk_backend.cpp \
    $$PWD/rk_catalog.cpp \
    $$PWD/rk_checklist.cpp \
    $$PWD/rk_cvesource.cpp \
    $$PWD/rk_hub.cpp \
    $$PWD/rk_rektifyclient.cpp \
    $$PWD/rk_sources.cpp \
    $$PWD/rk_wazuhsource.cpp \
    $$PWD/rk_findingsmodel.cpp \
    $$PWD/rk_helperstream.cpp \
    $$PWD/rk_portalfilepicker.cpp \
    $$PWD/rk_theme.cpp \
    $$PWD/rk_netparse.cpp \
    $$PWD/rk_rulegen.cpp \
    $$PWD/rk_network.cpp \
    $$PWD/rk_portscanner.cpp \
    $$PWD/rk_isolation.cpp \
    $$PWD/rk_securityreport.cpp \
    $$PWD/rk_idsengine.cpp \
    $$PWD/rk_ids.cpp \
    $$PWD/rk_privacy.cpp \
    $$PWD/rk_netdiag.cpp \

RESOURCES += $$PWD/rektify.qrc
