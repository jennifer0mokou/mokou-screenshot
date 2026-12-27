#include "windowsnapshot.h"
#include "qwayland-plasma-window-management.h"
#include <QDBusConnection>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QGuiApplication>
#include <QSet>
#include <QWaylandClientExtensionTemplate>

namespace
{
using Management = QtWayland::org_kde_plasma_window_management;
class Frame final : public QtWayland::org_kde_plasma_window
{
public:
    using org_kde_plasma_window::org_kde_plasma_window;
    ~Frame() override
    {
        destroy();
    }
    QRect rect;
    bool mapped = true, initialized = false;
    void org_kde_plasma_window_initial_state() override
    {
        initialized = true;
    }
    uint flags = 0;
    QSet<QString> desktops, activities;

private:
    void org_kde_plasma_window_geometry(int32_t x, int32_t y, uint32_t w, uint32_t h) override
    {
        rect = QRect(x, y, w, h);
    }
    void org_kde_plasma_window_state_changed(uint32_t value) override
    {
        flags = value;
    }
    void org_kde_plasma_window_unmapped() override
    {
        mapped = false;
    }
    void org_kde_plasma_window_virtual_desktop_entered(const QString& id) override
    {
        desktops.insert(id);
    }
    void org_kde_plasma_window_virtual_desktop_left(const QString& id) override
    {
        desktops.remove(id);
    }
    void org_kde_plasma_window_activity_entered(const QString& id) override
    {
        activities.insert(id);
    }
    void org_kde_plasma_window_activity_left(const QString& id) override
    {
        activities.remove(id);
    }
};
class Order final : public QtWayland::org_kde_plasma_stacking_order
{
public:
    explicit Order(Management& management)
        : org_kde_plasma_stacking_order(management.get_stacking_order())
        , owner(management)
    {
    }
    Management& owner;
    QHash<QString, Frame*> windows;
    ~Order() override
    {
        qDeleteAll(windows);
        if (isInitialized())
            org_kde_plasma_stacking_order_destroy(object());
    }
    QStringList ids;
    bool complete = false;
    void org_kde_plasma_stacking_order_done() override
    {
        complete = true;
    }
    void org_kde_plasma_stacking_order_window(const QString& id) override
    {
        if (!windows.contains(id)) {
            ids.prepend(id);
            windows.insert(id, new Frame(owner.get_window_by_uuid(id)));
        }
    }
};
}
class WindowSnapshot::Manager final : public QWaylandClientExtensionTemplate<Manager>, public Management
{
public:
    Manager()
        : QWaylandClientExtensionTemplate(17)
    {
        initialize();
    }
    void start()
    {
        if (!isActive() || QWaylandClientExtension::version() < 17)
            return;
        order = std::make_unique<Order>(*this);
        auto bus = QDBusConnection::sessionBus();
        auto get = QDBusMessage::createMethodCall(
            "org.kde.KWin", "/VirtualDesktopManager", "org.freedesktop.DBus.Properties", "Get");
        get << "org.kde.KWin.VirtualDesktopManager" << "current";
        desktop = bus.asyncCall(get);
        activity = bus.asyncCall(QDBusMessage::createMethodCall("org.kde.ActivityManager",
            "/ActivityManager/Activities", "org.kde.ActivityManager.Activities", "CurrentActivity"));
    }
    ~Manager() override
    {
        order.reset();
        if (isInitialized())
            org_kde_plasma_window_management_destroy(object());
    }
    std::unique_ptr<Order> order;
    QDBusPendingReply<QDBusVariant> desktop;
    QDBusPendingReply<QString> activity;
    bool showingDesktop = false;

private:
    void org_kde_plasma_window_management_show_desktop_changed(uint32_t state) override
    {
        showingDesktop = state != 0;
    }
};
WindowSnapshot::WindowSnapshot() = default;
void WindowSnapshot::start()
{
    // The global protocol has no release request. Keep one binding per application,
    // and create per-window proxies only for the duration of this capture.
    if (!manager && QGuiApplication::platformName().startsWith("wayland"))
        manager = std::make_unique<Manager>();
    if (manager)
        manager->start();
}
bool WindowSnapshot::ready() const
{
    if (!manager || !manager->order || manager->showingDesktop)
        return true;
    if (!manager->order->complete)
        return false;
    for (const auto frame : std::as_const(manager->order->windows)) {
        if (!frame->mapped)
            continue;
        if (!frame->initialized || (!frame->desktops.isEmpty() && !manager->desktop.isFinished())
            || (!frame->activities.isEmpty() && !manager->activity.isFinished()))
            return false;
    }
    return true;
}
void WindowSnapshot::clear()
{
    if (manager)
        manager->order.reset();
}
WindowSnapshot::~WindowSnapshot() = default;
QList<QRect> WindowSnapshot::frontToBack(const QRect& desktop) const
{
    QList<QRect> result;
    if (!manager || !manager->order || manager->showingDesktop)
        return result;
    const auto& m = *manager;
    const auto current
        = m.desktop.isFinished() && m.desktop.isValid() ? m.desktop.value().variant().toString() : QString();
    const auto activity = m.activity.isFinished() && m.activity.isValid() ? m.activity.value() : QString();
    for (const auto& id : m.order->ids) {
        auto frame = m.order->windows.value(id);
        if (!frame || !frame->mapped
            || (frame->flags & (Management::state_minimized | Management::state_skiptaskbar))
            || (!frame->desktops.isEmpty() && !frame->desktops.contains(current))
            || (!frame->activities.isEmpty() && !frame->activities.contains(activity)))
            continue;
        const auto clipped = frame->rect.intersected(desktop);
        if (clipped.width() >= 8 && clipped.height() >= 8)
            result.append(clipped.translated(-desktop.topLeft()));
    }
    return result;
}
