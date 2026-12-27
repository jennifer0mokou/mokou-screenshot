#pragma once
#include <QList>
#include <QRect>
#include <memory>

// Collect geometry only during the capture. No titles, app names or live tracking in the editor.
class WindowSnapshot
{
public:
    WindowSnapshot();
    ~WindowSnapshot();
    void start();
    void clear();
    bool ready() const;
    QList<QRect> frontToBack(const QRect& desktop) const;

private:
    class Manager;
    std::unique_ptr<Manager> manager;
};
