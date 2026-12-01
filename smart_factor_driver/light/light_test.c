#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>

static int fd;

/*
 * ./light_test /dev/100ask_light
 *
 */
int main(int argc, char **argv)
{
	int i , ret;
    int adc_value;

    /* 1. 判断参数 */
	if (argc != 2) 
	{
		printf("Usage: %s <dev>\n", argv[0]);
		return -1;
	}

    /* 2. 打开文件 */
	fd = open(argv[1], O_RDWR);
	if (fd == -1)
	{
		printf("can not open file %s\n", argv[1]);
		return -1;
	}

    /* 3.读取adc*/
    while(1)
    {
        ret = read(fd,&adc_value,sizeof(adc_value));

        if (ret != sizeof(adc_value)) {
            perror("read");
            break;
        }

        printf("light adc value = %d \n",adc_value);

        /* 每隔500ms读取一次 */
        usleep(500000);

    }

    /* 4. 退出循环后关闭设备*/
	close(fd);
	
	return 0;
}