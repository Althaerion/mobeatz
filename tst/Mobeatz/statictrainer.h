#ifndef MOBEATZ_STATICTRAINER_H
#define MOBEATZ_STATICTRAINER_H

#include "devices/elliptical.h"

/** A trainer that shows exactly the values of the test. NaN leaves a value out, as if it was never sent. */
class StaticTrainer : public elliptical {
  public:
    StaticTrainer(double power, double heart, double cadence, double resistance) {
        if (qIsFinite(power))
            m_watt.setValue(power);
        if (qIsFinite(heart))
            Heart.setValue(heart);
        if (qIsFinite(cadence))
            Cadence.setValue(cadence);
        if (qIsFinite(resistance))
            Resistance.setValue(resistance);
    }
    bool online = true;
    bool connected() override { return online; }
    void setSeconds(int seconds) { elapsed.setValue(seconds); }
    void setHeart(double heart) { Heart.setValue(heart); }
};

#endif // MOBEATZ_STATICTRAINER_H
