#ifndef MOBEATZ_VIEWCHECKS_H
#define MOBEATZ_VIEWCHECKS_H

#include "devices/fakeelliptical/fakeelliptical.h"
#include "evaluationstate.h"
#include "livestate.h"
#include "page.h"
#include "screenshot.h"
#include "statictrainer.h"

#include <QElapsedTimer>
#include <QJSValue>

/** Checks that hold for every view. They look at the view of the setting mobeatz/last_view. */

inline void train(LiveState &live, fakeelliptical &device, int seconds) {
    for (int i = 0; i < seconds; i++) {
        device.advance(1);
        live.update(&device);
    }
}

inline bool shoot(LiveState &live, const char *name) {
    return Screenshot().save(QUrl(QStringLiteral("qrc:/mobeatz/qml/LiveFrame.qml")), QLatin1String(name),
                             {{QStringLiteral("live"), QVariant::fromValue(&live)}});
}

inline QRectF boxOf(QQuickItem *item) { return item->mapRectToScene(QRectF(0, 0, item->width(), item->height())); }

/** The two more display fields of every view, in both orientations. */
inline void switchExtraFields(QSettings &settings, bool on) {
    for (const char *view : {"landscape", "orbit", "poster", "core", "mountains", "ladder", "map", "cycling", "comic", "horizont"})
        for (const char *orientation : {"landscape", "portrait"})
            settings.setValue(QStringLiteral("mobeatz/fields/%1/%2_extra").arg(QLatin1String(view), QLatin1String(orientation)), on);
    settings.sync();
}

/** Whether the heart beats within a second. */
/** The strong stroke is above 0.5 for a ninth of a beat only: a busy computer with few pictures a second can miss some. */
inline bool beats(const Page &page) {
    return QTest::qWaitFor([&] { return page["heartBeat"]->property("beat").toDouble() > 0.5; }, 10000);
}

/** Nothing leaves the screen or covers another part, from tiny to large values. */
inline void expectPartsApart(const QVector<const char *> &names) {
    for (const QVector<double> &v : {QVector<double>{5, 5, 5, 5}, {45, 95, 45, 45}, {999, 230, 188, 100}}) {
        for (const QSize &size : {landscape, portrait}) {
            LiveState state;
            StaticTrainer trainer(v.at(0), v.at(1), v.at(2), v.at(3));
            trainer.setProperty(LiveState::simulatedProperty, true);
            trainer.setSeconds(35999); // 9:59:59
            state.update(&trainer);
            EvaluationState evaluation; // as in the app
            Page page("LiveFrame.qml", {{QStringLiteral("live"), QVariant::fromValue(&state)},
                                        {QStringLiteral("evaluation"), QVariant::fromValue(&evaluation)}}, size);
            QTest::qWait(50);
            for (int i = 0; i < names.size(); i++) {
                QQuickItem *item = page[names.at(i)];
                ASSERT_TRUE(item) << names.at(i);
                EXPECT_TRUE(QRectF(QPointF(0, 0), size).contains(boxOf(item))) << names.at(i) << " of " << size.width();
                for (int k = 0; k < i; k++)
                    EXPECT_FALSE(boxOf(page[names.at(k)]).intersects(boxOf(item)))
                        << names.at(i) << " over " << names.at(k) << ", power " << v.at(0) << ", width " << size.width();
            }
        }
    }
}

/** The badge of the frame comes and goes with the connection. Nothing moves then. */
inline void expectTheBadgeMovesNothing(const QVector<const char *> &names) {
    for (const QSize &size : {landscape, portrait}) {
        LiveState state;
        EvaluationState evaluation;
        StaticTrainer trainer(150, 140, 60, 7);
        state.update(&trainer);
        Page page("LiveFrame.qml", {{QStringLiteral("live"), QVariant::fromValue(&state)},
                                    {QStringLiteral("evaluation"), QVariant::fromValue(&evaluation)},
                                    {QStringLiteral("reducedMotion"), true}}, size);
        ASSERT_FALSE(page["badge"]->isVisible());
        QVector<QPointF> before;
        for (const char *name : names)
            before.append(boxOf(page[name]).topLeft());
        trainer.setProperty(LiveState::simulatedProperty, true);
        state.update(&trainer);
        QTest::qWait(50);
        ASSERT_TRUE(page["badge"]->isVisible());
        for (int i = 0; i < names.size(); i++)
            EXPECT_EQ(before.at(i), boxOf(page[names.at(i)]).topLeft()) << names.at(i) << " of " << size.width();
    }
}

/** Every metric in every field, with the longest value it can reach. */
inline void expectEveryMetricFits(const QVector<const char *> &fields) {
    const auto shownSize = [](QQuickItem *text) {
        return text->property("fontInfo").value<QJSValue>().property(QStringLiteral("pixelSize")).toInt();
    };
    LiveState live;
    for (const QSize &size : {landscape, portrait}) {
        Page page("LiveFrame.qml", {{QStringLiteral("live"), QVariant::fromValue(&live)}}, size);
        for (const char *name : fields) {
            QQuickItem *field = page[name];
            ASSERT_TRUE(field) << name;
            QQuickItem *number = findItem(field, QStringLiteral("number"));
            QQuickItem *label = findItem(field, QStringLiteral("label"));
            ASSERT_TRUE(number && label);
            for (QObject *metric : live.metrics()) {
                const QString id = metric->property("id").toString();
                field->setProperty("standard", id);
                for (const char *text : {"1:23:45", "12345,67"}) {
                    number->setProperty("text", QString::fromLatin1(text));
                    QTest::qWait(1);
                    EXPECT_LE(number->property("contentWidth").toReal(), field->width()) << name << " " << qPrintable(id);
                    EXPECT_GE(shownSize(number), 18) << name;
                }
                EXPECT_FALSE(label->property("truncated").toBool()) << name << " " << qPrintable(id);
                EXPECT_GE(shownSize(label), 13) << name << " " << qPrintable(id);
            }
        }
    }
}

/** The picture of a new second takes about as long after 2 hours as after 10 minutes. Without a GPU, not the phone. */
inline void expectSteadySpeed(const char *view) {
    double drawing[2] = {};
    const int lengths[2] = {600, 7200};
    for (int run = 0; run < 2; run++) {
        LiveState state;
        fakeelliptical device(false, false, true);
        train(state, device, lengths[run]);
        Page page("LiveFrame.qml", {{QStringLiteral("live"), QVariant::fromValue(&state)}}, landscape);
        ASSERT_TRUE(page[view]);
        QTest::qWait(300);
        QElapsedTimer clock;
        clock.start();
        for (int i = 0; i < 50; i++)
            ASSERT_TRUE(QMetaObject::invokeMethod(page[view], "draw"));
        drawing[run] = clock.nsecsElapsed() / 50 / 1e6;
    }
    std::cout << view << ", drawn after 10 min: " << drawing[0] << " ms, after 2 h: " << drawing[1] << " ms" << std::endl;
    EXPECT_LT(drawing[1], 5 * drawing[0] + 5);
    EXPECT_LT(drawing[1], 200); // of 1000 until the next value
}

#endif // MOBEATZ_VIEWCHECKS_H
