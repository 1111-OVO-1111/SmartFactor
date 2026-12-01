#ifndef SR04THREAD_H
#define SR04THREAD_H

#include <QObject>
#include <QThread>
#include <QDebug>
#include "sr04.h"

class SR04Thread : public QThread
{
    Q_OBJECT
public:
    explicit SR04Thread(QObject *parent = nullptr);
    ~SR04Thread();

signals:
    void distanceUpdated(int diatance);
    void sendDistanceData(int distance);

protected:
    void run() override;

};

#endif // SR04THREAD_H
