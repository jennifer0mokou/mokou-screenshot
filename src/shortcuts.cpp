#include "shortcuts.h"
#include <KGlobalAccel>
#include <QAction>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusReply>
bool registerPrintShortcut(QAction* action, QString* error)
{
    error->clear();
    const auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.interface()) {
        *error = "用户 D-Bus 暂不可用。";
        return false;
    }
    const QDBusReply<bool> available = bus.interface()->isServiceRegistered("org.kde.kglobalaccel");
    if (!available.isValid() || !available.value()) {
        *error = "KDE 快捷键服务暂不可用。";
        return false;
    }
    const QKeySequence print(Qt::Key_Print);
    auto accelerator = KGlobalAccel::self();
    // Autoloading preserves the user's assignment, including an explicit unbind.
    accelerator->setDefaultShortcut(action, { print });
    if (!accelerator->setShortcut(action, { print }) || accelerator->shortcut(action).isEmpty()) {
        *error = "未绑定截图快捷键，请在 KDE 快捷键设置中调整。";
        return false;
    }
    return true;
}
QString captureShortcut(QAction* action)
{
    const auto keys = KGlobalAccel::self()->shortcut(action);
    return keys.isEmpty() ? QString("托盘菜单") : keys.first().toString(QKeySequence::NativeText);
}
