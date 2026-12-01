#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <unistd.h>
#include <QDebug>

#include "dht11.h"

static int fd1;

void dht11_init(void)
{
    fd1 = open("/dev/my_dht11",O_RDWR);
    if(fd1 < 0)
    {
        qDebug()<<"open /dev/my_dht11 failed"<<endl;
    }
    qDebug()<<"open /dev/my_dht11 seccessful"<<endl;
}

int dht11_read(THData *data)
{
    if(data == nullptr)
    {
        return -1;
    }

    unsigned char buf[4] = {};

    const ssize_t ret = ::read(fd1, buf, sizeof(buf));

    if(ret != static_cast<ssize_t>(sizeof(buf)))
    {
        qDebug()<<"read /dev/my_dht11 failed"<<endl;
        return -1;
    }

    data->temperature = static_cast<double>(buf[2]);
    data->humidity = static_cast<double>(buf[0]);

    return 0;
}

int dht11_close()
{
    return close(fd1);
}







