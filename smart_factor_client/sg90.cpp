#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <unistd.h>
#include <QDebug>

#include "sg90.h"

static int fd3;

void sg90_init(void)
{
    fd3 = open("/dev/my_sg90",O_RDWR);
    if(fd3 < 0)
    {
        qDebug()<<"open /dev/my_sg90 failed " ;
        return;
    }
        qDebug()<<"open /dev/my_sg90 successfully ";
}

void sg90_control(int angle)
{
    int ret;
    unsigned char data;
    data = angle;
    ret = write(fd3,&data,1);
    if(ret < 0)
    {
        qDebug() <<"read /dev/sg90 failed";
    }

}

int sg90_close()
{
    return close(fd3);
}







