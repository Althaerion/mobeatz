#ifndef MOBEATZ_SHELL_H
#define MOBEATZ_SHELL_H

#include "finditem.h"
#include "mobeatzapp.h"

#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>
#include <gtest/gtest.h>

/** The start page of Mobeatz in a window. */
class Shell {
  public:
    Shell(MobeatzApp &app, const QSize &size) {
        QQmlComponent component(&engine, QUrl(QStringLiteral("qrc:/mobeatz/qml/MobeatzShell.qml")));
        item.reset(qobject_cast<QQuickItem *>(component.createWithInitialProperties(
            {{QStringLiteral("app"), QVariant::fromValue(&app)}})));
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
    QString text(const char *name) const {
        QQuickItem *found = (*this)[name];
        return found ? found->property("text").toString() : QStringLiteral("not found");
    }
    void click(const char *name) {
        QTest::qWait(50); // the layout has settled
        QQuickItem *target = (*this)[name];
        ASSERT_TRUE(target && target->isVisible()) << name;
        const QPointF center = target->mapToScene(QPointF(target->width() / 2, target->height() / 2));
        ASSERT_TRUE(QRectF(0, 0, window.width(), window.height()).contains(center)) << name << " is off the screen";
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, center.toPoint());
    }
    void type(const char *name, const QString &text) { (*this)[name]->setProperty("text", text); }

    QQmlEngine engine;
    QQuickWindow window;
    QScopedPointer<QQuickItem> item;
};

#endif // MOBEATZ_SHELL_H
