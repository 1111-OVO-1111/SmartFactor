#ifndef DHT11THREAD_H
#define DHT11THREAD_H

#include <QObject>
#include <QThread>
#include "dht11.h"

class DHT11Thread : public QThread
{
    Q_OBJECT
public:
    explicit DHT11Thread(QObject *parent = nullptr);
    ~DHT11Thread();

signals:
    void DHT11_dataUpdated(const THData &data);

protected:
    void run() override;

};

#endif // DHT11THREAD_H
