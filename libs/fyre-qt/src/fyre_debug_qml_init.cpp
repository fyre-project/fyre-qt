#include <QtCore/QtResource>

static void initFyreQtDebugQmlGlobal() {
    Q_INIT_RESOURCE(fyre_qt_debug_qml);
}

namespace fyre::qt::detail {

void initDebugQmlResources() {
    initFyreQtDebugQmlGlobal();
}

} // namespace fyre::qt::detail
