#ifndef LIGHTCURTAINTHREAD_H
#define LIGHTCURTAINTHREAD_H

#include <QObject>
#include <QThread>
#include "ldr.h"
#include "sg90.h"
#include "curtainstate.h"

class LightCurtainThread : public QThread
{
    Q_OBJECT
public:
    explicit LightCurtainThread(QObject *parent = nullptr);
    ~LightCurtainThread();

signals:
    void lightValueUpdated(int lightValue);
    void sendLightValue(int lightValue);
    void curtainAngleChanged(int angle);
    void sendCurtainAngle(int angle);

protected:
    void run() override;

};

#endif // LIGHTCURTAINTHREAD_H
