#ifndef MOBEATZ_PAGE_H
#define MOBEATZ_PAGE_H

#include "finditem.h"

#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>
#include <gtest/gtest.h>

const QSize landscape(952, 427), portrait(427, 952); // the Pixel 10 Pro in QML units

inline QString textOf(QQuickItem *page, const char *name) {
    QQuickItem *item = findItem(page, QLatin1String(name));
    return item ? item->property("text").toString() : QStringLiteral("not found");
}

/** A page of Mobeatz in a window. */
class Page {
  public:
    Page(const char *file, const QVariantMap &properties, const QSize &size) {
        QQmlComponent component(&engine, QUrl(QStringLiteral("qrc:/mobeatz/qml/") + QLatin1String(file)));
        item.reset(component.isReady() ? qobject_cast<QQuickItem *>(component.createWithInitialProperties(properties)) : nullptr);
        if (!item) {
            qFatal("%s", qPrintable(component.errorString()));
        }
        window.resize(size);
        item->setParentItem(window.contentItem());
        item->setSize(size);
        window.show();
        EXPECT_TRUE(QTest::qWaitForWindowExposed(&window));
    }
    QQuickItem *operator[](const char *name) const { return findItem(item.data(), QLatin1String(name)); }
    QString text(const char *name) const { return textOf(item.data(), name); }
    void click(const char *name) {
        QQuickItem *target = (*this)[name];
        ASSERT_TRUE(target && target->isVisible()) << name;
        const QPointF center = target->mapToScene(QPointF(target->width() / 2, target->height() / 2));
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, center.toPoint());
    }

    /** Taps an entry of the menu "Mehr" of the frame. */
    void clickMore(const char *entry) {
        click("moreButton");
        QTest::qWait(50); // the layout has settled
        click(entry);
    }

    QQmlEngine engine;
    QQuickWindow window;
    QScopedPointer<QQuickItem> item;
};

#endif // MOBEATZ_PAGE_H
