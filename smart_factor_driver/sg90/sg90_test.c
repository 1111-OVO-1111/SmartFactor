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
 * ./fan_test /dev/100ask_fan angle(0-180) 
 *
 */
int main(int argc, char **argv)
{
	int i;

    /* 1. 判断参数 */
	if (argc != 3) 
	{
		printf("Usage: %s <dev> angle(0-180)\n", argv[0]);
		return -1;
	}

    
    int angle = strtol(argv[2],NULL,0);
    char buf;

	

    if(angle<0 || angle>180 )
    {
        printf("please input right angle\n");
        return -1;
    }
    else
    {
        printf("the angle of sg90 is : %d\n",angle);
    }

    buf = (unsigned char)angle;

    /* 2. 打开文件 */
	fd = open(argv[1], O_RDWR | O_NONBLOCK);
	if (fd == -1)
	{
		printf("can not open file %s\n", argv[1]);
		return -1;
	}

    if (write(fd, &buf, 1) != 1) {
        perror("write");
        close(fd);
        return -1;
    }

	close(fd);
	
	return 0;
}