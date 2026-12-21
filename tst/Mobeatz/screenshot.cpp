#include "screenshot.h"

#include <QDir>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScopedPointer>
#include <QTest>
#include <QtDebug>
#include <QtMath>

QImage Screenshot::render(const QUrl &page, Orientation orientation, const QVariantMap &properties, int settleMs) {
    const QSize pixels = orientation == Landscape ? QSize(2856, 1280) : QSize(1280, 2856);
    const QSize units(qCeil(pixels.width() / double(pixelRatio)), qCeil(pixels.height() / double(pixelRatio)));

    QQmlComponent component(&engine, page);
    // Declared before the page, so that it outlives it
    QQuickWindow frame;
    QScopedPointer<QObject> object(component.isReady() ? component.createWithInitialProperties(properties) : nullptr);
    if (!object) {
        qCritical().noquote() << component.errorString();
        return QImage();
    }

    QQuickWindow *window = qobject_cast<QQuickWindow *>(object.data()); // a page that is a window itself
    if (!window) {
        QQuickItem *item = qobject_cast<QQuickItem *>(object.data());
        if (!item) {
            qCritical() << page << "is neither an item nor a window";
            return QImage();
        }
        window = &frame;
        item->setParentItem(frame.contentItem());
        item->setSize(units);
    }
    window->resize(units);
    window->show();
    if (!QTest::qWaitForWindowExposed(window)) {
        qCritical() << page << "was not shown";
        return QImage();
    }
    QTest::qWait(settleMs);

    // 1280 is no multiple of 3, the window is a bit larger than the picture
    return window->grabWindow().copy(QRect(QPoint(0, 0), pixels));
}

bool Screenshot::save(const QUrl &page, const QString &name, const QVariantMap &properties, int settleMs) {
    const QImage landscape = render(page, Landscape, properties, settleMs);
    const QImage portrait = render(page, Portrait, properties, settleMs);
    if (landscape.isNull() || portrait.isNull())
        return false;
    if (!qEnvironmentVariableIsSet("MOBEATZ_SHOTS"))
        return true;
    const QDir folder(qEnvironmentVariable("MOBEATZ_SHOTS"));
    return landscape.save(folder.filePath(name + QStringLiteral("-quer.png"))) &&
           portrait.save(folder.filePath(name + QStringLiteral("-hochkant.png")));
}
