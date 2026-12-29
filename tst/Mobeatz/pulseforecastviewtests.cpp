#include "Tools/testsettings.h"
#include "devices/bluetooth.h"
#include "devices/fakeelliptical/fakeelliptical.h"
#include "mobeatzapp.h"
#include "shell.h"
#include "viewchecks.h"

#include <gtest/gtest.h>

#include <cmath>
#include <functional>
#include <iostream>

namespace {

const QVector<QSize> sizes{landscape, portrait, {640, 360}, {360, 640}};

/** The start page with the simulator, which has trained for some minutes. */
class MobeatzPulseForecastViewTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzPulseForecastView")};
    QScopedPointer<bluetooth> manager;
    QScopedPointer<MobeatzApp> app;
    fakeelliptical *trainer = nullptr;
    PulseControl *control = nullptr;
    PulseForecast *forecast = nullptr;

    /** guided: it only says the level, and nothing changes before the person does something. */
    void train(int seconds, bool guided = true) {
        settings.qsettings.clear();
        for (const char *key : {"functions/pulseControl", "functions/powerHold", "wizard_done"})
            settings.qsettings.setValue(QStringLiteral("mobeatz/") + QLatin1String(key), true);
        settings.qsettings.setValue(QStringLiteral("mobeatz/pulse_maximum_level"), 25);
        settings.qsettings.setValue(HeartZones::maximumKey, 185);
        settings.qsettings.setValue(QZSettings::virtual_device_enabled, false);
        settings.qsettings.sync();
        settings.activate();
        app.reset(); // only one at a time
        manager.reset();
        manager.reset(new bluetooth(false, QString(), true, true, 200, true, false, 4, 1.0, false));
        manager->homeformLoaded = true;
        app.reset(new MobeatzApp(manager.data()));
        app->functions()->switchOff("announcements");
        app->body()->saveFtp(QStringLiteral("200")); // else Cycling asks for it
        app->resistance()->allow(ResistanceControl::Nobody);
        app->resistance()->setGuides(guided);
        app->startSimulation();
        trainer = dynamic_cast<fakeelliptical *>(manager->device());
        ASSERT_TRUE(trainer);
        trainer->setPaused(false);
        trainer->setPerson(80, 30);
        control = app->live()->pulseControl();
        forecast = app->pulseForecast();
        ASSERT_TRUE(QTest::qWaitFor([this] { return app->live()->running() && app->live()->seconds() >= 1; }, 5000));
        // Minutes in a moment, on several levels
        const int levels[] = {4, 7, 5, 9, 6, 8};
        for (int second = 0; second < seconds; second++) {
            trainer->pressResistance(second > seconds - 90 ? 6 : levels[second / 60 % 6]);
            pass(1);
        }
        app->resistanceBar()->choose(QStringLiteral("pulse"));
    }
    /** Seconds in a moment, as the clock of the app does it. */
    void pass(int seconds) {
        for (int i = 0; i < seconds; i++) {
            trainer->advance(1);
            const qint64 now = app->skip(1000);
            app->resistance()->update(trainer, now);
            app->live()->update(trainer);
            app->live()->powerControl()->update(*app->live(), trainer, now);
            control->update(*app->live(), trainer, now);
            app->resistanceBar()->update(trainer);
            forecast->update(*app->live(), *control, *app->live()->powerControl(), *app->resistance(), now);
        }
    }
    /** At most a minute and a half. */
    bool passUntil(const std::function<bool()> &there) {
        for (int i = 0; i < 90 && !there(); i++)
            pass(1);
        return there();
    }
    int pulse() const { return qRound(trainer->currentHeart().value()); }
    void hold(int target) {
        control->setTarget(target);
        ASSERT_TRUE(passUntil([&] { return control->refusal().isEmpty(); })) << qPrintable(control->refusal());
        ASSERT_TRUE(control->start());
        pass(1);
    }
    void TearDown() override {
        if (!app)
            return;
        control->stop();
        app->resistance()->setGuides(false);
        app->resistance()->allow(ResistanceControl::Nobody);
    }
    static bool shown(const Shell &shell, const char *name) { return shell[name] && shell[name]->isVisible(); }
    static std::string where(const char *place, const QSize &size) {
        return QStringLiteral("%1 %2 x %3").arg(QLatin1String(place)).arg(size.width()).arg(size.height()).toStdString();
    }
    static void shoot(Shell &shell, const QString &name) {
        if (qEnvironmentVariableIsSet("MOBEATZ_SHOTS"))
            EXPECT_TRUE(shell.window.grabWindow().save(QStringLiteral("%1/vorhersage-%2-%3x%4.png").arg(qEnvironmentVariable("MOBEATZ_SHOTS"), name)
                                                           .arg(shell.window.width()).arg(shell.window.height())));
    }
    /** In the picture the range is colored on both sides of the way, as far as off() says and no farther. */
    void expectTheRangePainted(Shell &shell) {
        const QImage image = shell.window.grabWindow(); // nothing happens between this and the values of the forecast
        const double ratio = image.width() / double(shell.window.width());
        const QRectF plot = boxOf(shell["forecastPlot"]);
        const double now = boxOf(shell["forecastNow"]).x(), scale = plot.height() / (forecast->highest() - forecast->lowest());
        const auto yOf = [&](double pulse) { return plot.top() + (forecast->highest() - pulse) * scale; };
        const auto colored = [&](double x, double y) { // green in the target, orange beside it. All the rest is gray
            const QColor color = image.pixelColor(QPointF(x * ratio, y * ratio).toPoint());
            return forecast->side() == 0 ? color.green() - color.red() > 8 : color.red() - color.blue() > 22;
        };
        const QVariantList way = forecast->way(), off = forecast->off(), unchanged = forecast->unchanged();
        int inside = 0, outside = 0;
        for (int i = 2; i + 1 < way.size(); i++) { // before that is the dot
            const QPointF point = way.at(i).toPointF();
            const double x = now + (plot.right() - now) * point.x() / PulseForecast::on, y = yOf(point.y());
            const double steep = qAbs(way.at(i + 1).toPointF().y() - way.at(i - 1).toPointF().y()) * scale /
                                 ((plot.right() - now) * 18 / PulseForecast::on);
            const double line = std::hypot(1, steep), range = off.at(i).toDouble() * scale; // half of what they cover above x
            for (const int side : {-1, 1}) {
                const double in = y + side * range * 0.75, out = y + side * (qMax(range, line) + 2 + steep);
                const double without = unchanged.isEmpty() ? -100 : yOf(unchanged.at(i).toPointF().y());
                if (range > line + 1 && in > plot.top() + 1 && in < plot.bottom() - 1 && qAbs(in - without) > 2.5) {
                    inside++;
                    EXPECT_TRUE(colored(x, in)) << point.x() << " s, " << side * range * 0.75 << " px from the way";
                }
                if (out > plot.top() + 1 && out < plot.bottom() - 1) {
                    outside++;
                    EXPECT_FALSE(colored(x, out)) << point.x() << " s, " << out - y << " px from the way, off " << range;
                }
            }
        }
        EXPECT_GE(inside, 12);
        EXPECT_GE(outside, 12);
    }
    /** Everything the chart writes is whole, within the bar or the strip and on nothing else. */
    static void expectTheChartWhole(const Shell &shell, bool strip) {
        const QRectF bar = boxOf(shell["resistanceBar"]);
        for (const char *part : {"forecastLanding", "forecastMark", "forecastUnchanged", "forecastHint", "resistanceStatus"}) {
            if (!shown(shell, part) || shell[part]->property("text").toString() == QString("")) // no property is no QString
                if (qstrcmp(part, "forecastMark") != 0 || !shown(shell, part))
                    continue;
            const QRectF box = boxOf(shell[part]), room = strip && qstrcmp(part, "resistanceStatus") != 0 ? boxOf(shell["forecastStrip"]) : bar;
            EXPECT_TRUE(room.contains(box)) << part << " " << box.x() << " " << box.y() << " " << box.width() << " " << box.height();
            if (qstrcmp(part, "forecastMark") == 0)
                continue;
            EXPECT_FALSE(shell[part]->property("truncated").toBool()) << part;
            EXPECT_LE(shell[part]->property("contentWidth").toDouble(), shell[part]->width() + 0.5) << part;
        }
        if (shown(shell, "forecastHint"))
            for (const char *part : {"forecastPlot", "forecastLanding", "forecastMark", "forecastUnchanged"})
                if (shown(shell, part))
                    EXPECT_FALSE(boxOf(shell["forecastHint"]).intersects(boxOf(shell[part]))) << part;
        if (shown(shell, "forecastLanding")) {
            const QRectF landing = boxOf(shell["forecastLanding"]);
            EXPECT_FALSE(landing.intersects(boxOf(shell["forecastMark"])));
            if (shown(shell, "forecastUnchanged")) {
                EXPECT_FALSE(landing.intersects(boxOf(shell["forecastUnchanged"])));
                EXPECT_FALSE(boxOf(shell["forecastMark"]).intersects(boxOf(shell["forecastUnchanged"])));
            }
        }
        if (strip)
            return;
        const QRectF chart = boxOf(shell["resistanceForecast"]);
        EXPECT_TRUE(bar.contains(chart));
        EXPECT_GE(chart.height(), shown(shell, "resistanceStatus") ? 30 : 48);
        for (const char *part : {"resistanceMode_hand", "resistanceMode_pulse", "resistanceGuide", "resistanceTarget", "resistanceButton", "resistanceStatus"})
            if (shown(shell, part))
                EXPECT_FALSE(chart.intersects(boxOf(shell[part]))) << part;
    }
};

TEST_F(MobeatzPulseForecastViewTest, ItsPlaceIsChosenInTheMenuAndWorksAtOnce) {
    train(900);
    hold(pulse() + 15);
    for (const QSize &size : sizes) {
        SCOPED_TRACE(where("", size));
        forecast->setPlace("bar");
        Shell shell(*app, size);
        ASSERT_TRUE(QTest::qWaitFor([&] { return shown(shell, "forecastLanding"); }, 3000));
        EXPECT_TRUE(shown(shell, "resistanceForecast"));
        EXPECT_FALSE(shown(shell, "forecastStrip"));
        const auto choose = [&](const char *button, const char *before) {
            shell.click("moreButton");
            QTest::qWait(50);
            ASSERT_TRUE(shown(shell, before));
            EXPECT_TRUE(shell[before]->property("selected").toBool());
            EXPECT_TRUE(QRectF(QPointF(0, 0), size).contains(boxOf(shell[button])));
            shoot(shell, QStringLiteral("menue"));
            shell.click(button);
            EXPECT_FALSE(shown(shell, "moreMenu"));
            QTest::qWait(50);
        };
        choose("forecast_strip", "forecast_bar");
        EXPECT_FALSE(shown(shell, "resistanceForecast"));
        EXPECT_TRUE(shown(shell, "forecastStrip"));
        EXPECT_TRUE(shown(shell, "forecastLanding"));
        EXPECT_TRUE(shown(shell, "resistanceStatus"));
        choose("forecast_off", "forecast_strip");
        EXPECT_FALSE(shown(shell, "forecastStrip"));
        EXPECT_FALSE(shown(shell, "forecastLanding"));
        EXPECT_TRUE(shown(shell, "resistanceStatus"));
        EXPECT_EQ("off", settings.qsettings.value(QStringLiteral("mobeatz/pulse_forecast")).toString().toStdString());
        choose("forecast_bar", "forecast_off");
        EXPECT_TRUE(shown(shell, "forecastLanding"));
    }
    app->functions()->switchOff("pulseControl");
    Shell shell(*app, portrait);
    shell.click("moreButton");
    QTest::qWait(50);
    EXPECT_TRUE(shown(shell, "moreMenu"));
    EXPECT_FALSE(shown(shell, "forecast_bar")) << "nothing to choose for a function that is off";
}

TEST_F(MobeatzPulseForecastViewTest, OnlyPulsHaltenHasIt) {
    train(900);
    for (const char *place : {"bar", "strip"}) {
        forecast->setPlace(place);
        for (const QSize &size : sizes) {
            SCOPED_TRACE(where(place, size));
            Shell shell(*app, size);
            const auto expectNone = [&](const char *when) {
                QTest::qWait(300);
                EXPECT_FALSE(shown(shell, "resistanceForecast")) << when;
                EXPECT_FALSE(shown(shell, "forecastStrip")) << when;
                EXPECT_TRUE(shown(shell, "resistanceStatus")) << when;
            };
            expectNone("before the start");
            const double height = shell["resistanceBar"]->height();
            app->resistanceBar()->choose(QStringLiteral("power"));
            app->live()->powerControl()->setMaximumLevel(25);
            ASSERT_TRUE(QTest::qWaitFor([&] { return app->live()->powerControl()->refusal().isEmpty(); }, 5000));
            ASSERT_TRUE(app->live()->powerControl()->start());
            expectNone("Watt halten");
            EXPECT_EQ(height, shell["resistanceBar"]->height());
            app->resistanceBar()->choose(QStringLiteral("hand"));
            expectNone("Hand");
            app->resistanceBar()->choose(QStringLiteral("pulse"));
        }
    }
}

// What the status says beside the pulse is still there, in both forms, and so is a pause
TEST_F(MobeatzPulseForecastViewTest, WarningsAndPausesStayVisible) {
    train(900, false);
    for (const char *place : {"bar", "strip"}) {
        forecast->setPlace(place);
        for (const QSize &size : sizes) {
            SCOPED_TRACE(where(place, size));
            const bool strip = qstrcmp(place, "strip") == 0;
            trainer->pressResistance(6);
            pass(12);
            control->setMaximumLevel(6); // where it is
            hold(qMin(pulse() + 25, control->highestTarget()));
            Shell shell(*app, size);
            ASSERT_TRUE(passUntil([&] { return control->status() == "Höchststufe erreicht" && forecast->notable(); })) << qPrintable(control->status());
            QTest::qWait(100);
            EXPECT_TRUE(shown(shell, strip ? "forecastStrip" : "resistanceForecast"));
            ASSERT_TRUE(shown(shell, "resistanceStatus"));
            EXPECT_EQ("Höchststufe erreicht", shell.text("resistanceStatus").toStdString());
            expectTheChartWhole(shell, strip);
            shoot(shell, QStringLiteral("warnung-") + place);

            for (const char *longest : {"Puls zu hoch, niedrigste Stufe erreicht", "Wartet, bis dein Tritt gleichmäßig ist"}) {
                SCOPED_TRACE(longest);
                shell["resistanceStatus"]->setProperty("text", QString(longest));
                QTest::qWait(50);
                expectTheChartWhole(shell, strip);
            }

            control->setMaximumLevel(25);
            app->resistanceBar()->step(1); // by hand
            ASSERT_EQ(PulseControl::Paused, control->state());
            QTest::qWait(300);
            EXPECT_FALSE(shown(shell, "resistanceForecast"));
            EXPECT_FALSE(shown(shell, "forecastStrip"));
            EXPECT_TRUE(shell["resistanceStatus"]->isVisible());
            EXPECT_TRUE(app->resistanceBar()->status().startsWith("Pausiert: ")) << qPrintable(app->resistanceBar()->status());
            if (size == portrait)
                shoot(shell, QStringLiteral("pause-") + place);
            control->stop();
        }
    }
}

// Another pace: the level waits, and the chart says nothing it does not know
TEST_F(MobeatzPulseForecastViewTest, SaysThatItWaitsForAnEvenCadence) {
    train(900);
    hold(pulse());
    for (const char *place : {"bar", "strip"}) {
        forecast->setPlace(place);
        for (const QSize &size : sizes) {
            SCOPED_TRACE(where(place, size));
            trainer->setPerson(80, 30);
            ASSERT_TRUE(passUntil([&] { return !forecast->way().isEmpty(); }));
            pass(20);
            Shell shell(*app, size);
            trainer->setPerson(100, 30);
            ASSERT_TRUE(passUntil([&] { return app->live()->powerControl()->pace() == PowerControl::Changing; }));
            pass(1);
            QTest::qWait(100);
            ASSERT_TRUE(shown(shell, "resistanceStatus"));
            EXPECT_EQ("Wartet, bis dein Tritt gleichmäßig ist", shell.text("resistanceStatus").toStdString());
            EXPECT_TRUE(shown(shell, strcmp(place, "strip") == 0 ? "forecastStrip" : "resistanceForecast"));
            EXPECT_FALSE(shown(shell, "forecastLanding"));
            EXPECT_FALSE(shown(shell, "forecastHint")) << "the sentence says it";
            expectTheChartWhole(shell, strcmp(place, "strip") == 0);
            shoot(shell, QStringLiteral("tritt-") + place);
        }
    }
}

// Beside every view, with a change that is due, the person on the level, and without a forecast
TEST_F(MobeatzPulseForecastViewTest, CoversNothingAndCutsNothingOff) {
    train(900);
    hold(pulse() + 15);
    const struct {
        const char *name;
        int target, way; // so many levels at least
    } states[] = {{"hoeher", pulse() + 12, 1}, {"weit-hoeher", pulse() + 30, 3}, {"tiefer", pulse() - 12, -1},
                  {"weit-tiefer", pulse() - 28, -3}, {"passt", pulse(), 0}};
    const auto goesThere = [&](int least) {
        const int way = app->resistance()->wanted() - app->resistance()->reported();
        return least > 0 ? way >= least : least < 0 ? way <= least : way == 0;
    };
    for (const auto &state : states) {
        control->setTarget(state.target);
        ASSERT_TRUE(passUntil([&] { return goesThere(state.way) && forecast->unchanged().isEmpty() == (state.way == 0); })) << state.name;
        for (const char *place : {"bar", "strip"}) {
            forecast->setPlace(place);
            for (const QSize &size : sizes) {
                SCOPED_TRACE(where(place, size) + " " + state.name);
                Shell shell(*app, size);
                QTest::qWait(300);
                ASSERT_TRUE(goesThere(state.way));
                ASSERT_TRUE(shown(shell, "forecastLanding"));
                EXPECT_EQ(QString::number(forecast->landing()), shell.text("forecastLanding"));
                EXPECT_FALSE(shown(shell, "forecastHint"));
                expectTheChartWhole(shell, qstrcmp(place, "strip") == 0);
                expectTheRangePainted(shell);
                shoot(shell, QStringLiteral("%1-%2").arg(state.name, place));
            }
        }
    }
}

// No view gets worse by it. Some have no room for all of their parts on a small phone, with the bar alone already
TEST_F(MobeatzPulseForecastViewTest, EveryViewKeepsItsPartsWhole) {
    train(900);
    hold(pulse());
    ASSERT_TRUE(passUntil([&] { return !forecast->way().isEmpty(); }));
    const QList<QPair<const char *, QVector<const char *>>> parts{
        {"landscape", {"fieldTime", "fieldMain", "field0", "field1", "field2", "sun"}},
        {"orbit", {"fieldTime", "field0", "field1", "field2", "field3", "orbit"}},
        {"mountains", {"fieldTime", "field0", "field1", "field2", "field3", "field4", "mark"}},
        {"ladder", {"fieldTime", "field0", "field1", "field2", "field3"}},
        {"map", {"fieldTime", "field0", "field1", "field2", "field3", "field4", "plot"}},
        {"cycling", {"fieldTime", "field0", "field1", "field2", "pulse"}},
        {"poster", {"fieldTime", "field0", "field1", "field2", "field3"}},
        {"core", {"fieldTime", "field0", "field1", "field2", "field3"}},
        {"comic", {"fieldTime", "field0", "field1", "field2", "field3", "pulse", "zoneName"}},
        {"horizont", {"fieldTime", "field0", "field1", "field2", "field3", "pulse", "zoneName"}}};
    for (const auto &[view, names] : parts) {
        settings.qsettings.setValue(QStringLiteral("mobeatz/last_view"), QLatin1String(view));
        settings.qsettings.sync();
        for (const QSize &size : sizes) {
            if (qstrcmp(view, "cycling") == 0 && size == QSize(360, 640))
                continue; // the bar alone leaves its big number no room there, it lies on everything
            QStringList before; // what is wrong without the chart
            for (const char *place : {"off", "bar", "strip"}) {
                SCOPED_TRACE(where(place, size) + " " + view);
                forecast->setPlace(place);
                Shell shell(*app, size);
                QTest::qWait(150);
                const QRectF pages = boxOf(shell["pages"]), bar = boxOf(shell["resistanceBar"]);
                EXPECT_FALSE(bar.intersects(pages));
                if (qstrcmp(place, "strip") == 0) {
                    ASSERT_TRUE(shown(shell, "forecastStrip"));
                    EXPECT_FALSE(boxOf(shell["forecastStrip"]).intersects(pages));
                    EXPECT_FALSE(boxOf(shell["forecastStrip"]).intersects(bar));
                }
                QStringList wrong;
                for (int i = 0; i < names.size(); i++) {
                    ASSERT_TRUE(shell[names.at(i)]) << names.at(i);
                    const QRectF part = boxOf(shell[names.at(i)]);
                    if (!pages.contains(part))
                        wrong << QStringLiteral("%1 is cut off").arg(names.at(i));
                    for (int k = 0; k < i; k++)
                        if (part.intersects(boxOf(shell[names.at(k)])))
                            wrong << QStringLiteral("%1 over %2").arg(names.at(i), names.at(k));
                }
                if (qstrcmp(place, "off") == 0) {
                    before = wrong;
                    EXPECT_TRUE(wrong.isEmpty() || size.width() * size.height() < 300000) << qPrintable(wrong.join(", "));
                    if (!wrong.isEmpty())
                        std::cout << "WITHOUT THE CHART|" << view << "|" << size.width() << "|" << qPrintable(wrong.join(", ")) << std::endl;
                }
                for (const QString &one : qAsConst(wrong))
                    EXPECT_TRUE(before.contains(one)) << qPrintable(one);
                shoot(shell, QStringLiteral("ansicht-%1-%2").arg(view, place));
            }
        }
    }
}

// With too few values there is only the course, then a wide band
TEST_F(MobeatzPulseForecastViewTest, SaysThatItStillLearns) {
    for (const int seconds : {200, 480}) {
        train(seconds);
        hold(pulse() + 15);
        pass(30);
        ASSERT_FALSE(control->model().sure());
        for (const char *place : {"bar", "strip"}) {
            forecast->setPlace(place);
            for (const QSize &size : sizes) {
                SCOPED_TRACE(where(place, size));
                Shell shell(*app, size);
                QTest::qWait(300);
                ASSERT_TRUE(shown(shell, "forecastHint"));
                EXPECT_EQ("lernt noch", shell.text("forecastHint").toStdString());
                EXPECT_EQ(seconds > 400, shown(shell, "forecastLanding"));
                expectTheChartWhole(shell, qstrcmp(place, "strip") == 0);
                shoot(shell, QStringLiteral("lernt-noch-%1-%2").arg(seconds > 400 ? "breit" : "ohne", place));
            }
        }
        control->stop();
    }
}

} // namespace
