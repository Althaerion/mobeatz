#ifndef MOBEATZ_SCREENSHOT_H
#define MOBEATZ_SCREENSHOT_H

#include <QImage>
#include <QQmlEngine>
#include <QUrl>
#include <QVariantMap>

/**
 * Renders a QML page as the Pixel 10 Pro shows it: 2856x1280 or 1280x2856 pixels, 3 pixels per QML unit.
 *
 * State from C++ comes in as initial properties of the page (objects as QVariant::fromValue(&object))
 * or, for pages that use context properties, through engine.rootContext().
 */
class Screenshot {
  public:
    enum Orientation { Landscape, Portrait };
    static constexpr int pixelRatio = 3;

    QQmlEngine engine;

    /** The rendered page, a null image when it does not load (the reason goes to the log).
        settleMs is the time the page gets before the picture is taken, for images and animations. */
    QImage render(const QUrl &page, Orientation orientation, const QVariantMap &properties = {}, int settleMs = 300);

    /** Renders both orientations and writes <name>-quer.png and <name>-hochkant.png into the folder
        in the environment variable MOBEATZ_SHOTS. Without the variable it only renders. */
    bool save(const QUrl &page, const QString &name, const QVariantMap &properties = {}, int settleMs = 300);
};

#endif // MOBEATZ_SCREENSHOT_H
