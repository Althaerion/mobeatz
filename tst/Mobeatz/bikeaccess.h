#ifndef MOBEATZ_BIKEACCESS_H
#define MOBEATZ_BIKEACCESS_H

#include "devices/flywheelbike/flywheelbike.h"
#include "devices/ftmsbike/ftmsbike.h"
#include "devices/npecablebike/npecablebike.h"

/** Friend of the drivers that ICG bikes use. */
class MobeatzBikeAccess {
  public:
    template <class Bike> static void feed(Bike &bike, const QBluetoothUuid &characteristic, const QByteArray &packet) {
        bike.processCharacteristic(characteristic, packet);
    }
    /** What update() does every 200 ms while the bike is connected. */
    template <class Bike> static void tick(Bike &bike) { bike.updateMetrics(); }
    /** The commands after the connection. */
    static void start(flywheelbike &bike, QLowEnergyService *service) {
        bike.gattCommunicationChannelService = service;
        bike.gattWriteCharacteristic = service->characteristics().constFirst();
        bike.btinit();
        bike.gattCommunicationChannelService = nullptr;
    }
    /** The service and its characteristic for messages, as after the search for services. */
    static void setService(flywheelbike &bike, QLowEnergyService *service) { bike.gattCommunicationChannelService = service; }
    template <class Bike> static void setService(Bike &bike, QLowEnergyService *service) {
        bike.gattCommunicationChannelService.clear();
        if (service)
            bike.gattCommunicationChannelService.append(service);
    }
    /** The search for services is over. The driver has already asked for these, there is no trainer to ask. */
    template <class Bike> static void servicesFound(Bike &bike, const QList<QLowEnergyService *> &services) {
        breakConnection(bike);
        bike.gattCommunicationChannelService = services;
        bike.serviceScanDone();
    }
    /** As by the name, before the driver connects. */
    static void setBike(npecablebike &bike) { bike.BIKE_DEVICE = true; }
    /** Takes a bike that the app connects off Bluetooth: it counts as connected, the test sends the packets and ticks. */
    static void replaceBluetooth(npecablebike &bike) {
        bike.m_control = nullptr; // still a child of the driver
        bike.rawRecorder.setReplaying();
        bike.refresh->stop();
    }
    /** A controller that is not connected, as after a lost connection. */
    template <class Bike> static void breakConnection(Bike &bike) {
        bike.m_control = QLowEnergyController::createCentral(bike.bluetoothDevice, &bike);
    }
    static void restoreConnection(npecablebike &bike) {
        delete bike.m_control;
        bike.m_control = nullptr;
    }
};

#endif // MOBEATZ_BIKEACCESS_H
