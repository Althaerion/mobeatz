#ifndef MOBEATZ_ANDROIDBACKGROUND_H
#define MOBEATZ_ANDROIDBACKGROUND_H

#include "backgrounddisplay.h"

#ifdef Q_OS_ANDROID
/** Notification, floating window and wake lock of Android, see TrainingInBackground.java. */
class AndroidBackground : public BackgroundPlatform {
  public:
    void showNotification(const QString &title, const QString &text, const QString &chip) override;
    void keepAwake() override;
    bool mayShowWindow() override;
    void askForWindow() override;
    void showWindow(bool shown) override;
    void setWindowValues(const QString &json) override;
};
#endif

#endif // MOBEATZ_ANDROIDBACKGROUND_H
