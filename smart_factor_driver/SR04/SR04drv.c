#include <linux/module.h>
#include <linux/poll.h>

#include <linux/fs.h>
#include <linux/errno.h>
#include <linux/miscdevice.h>
#include <linux/kernel.h>
#include <linux/major.h>
#include <linux/mutex.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/stat.h>
#include <linux/init.h>
#include <linux/device.h>
#include <linux/tty.h>
#include <linux/kmod.h>
#include <linux/gfp.h>
#include <linux/gpio/consumer.h>
#include <linux/platform_device.h>
#include <linux/of_gpio.h>
#include <linux/of_irq.h>
#include <linux/interrupt.h>
#include <linux/irq.h>
#include <linux/slab.h>
#include <linux/fcntl.h>
#include <linux/timer.h>
#include <linux/delay.h>

#define CMD_TRIG 100

struct sr04_gpio_desc{
	int gpio;						//存储**GPIO 硬件编号**
	int irq;						//存储该 GPIO 对应的**中断号**。
    char name[128];					//该 GPIO / 按键设备名字符串
    int key;						//按键索引编号，业务自定义字段
	struct timer_list key_timer;	//内核定时器结构体，用于**按键消抖**。
} ;

static struct sr04_gpio_desc *gpios;
static int count;

/* 主设备号                                                                 */
static int major = 0;
static struct class *sr04_class;

/* 环形缓冲区 */
#define BUF_LEN 128
static int g_keys[BUF_LEN];
static int r, w;

struct fasync_struct *button_fasync;

#define NEXT_POS(x) ((x+1) % BUF_LEN)

static int is_key_buf_empty(void)
{
	return (r == w);
}

static int is_key_buf_full(void)
{
	return (r == NEXT_POS(w));
}

static void put_key(int key)
{
	if (!is_key_buf_full())
	{
		g_keys[w] = key;
		w = NEXT_POS(w);
	}
}

static int get_key(void)
{
	int key = 0;
	if (!is_key_buf_empty())
	{
		key = g_keys[r];
		r = NEXT_POS(r);
	}
	return key;
}


static DECLARE_WAIT_QUEUE_HEAD(gpio_wait);


/* 实现对应的open/read/write等函数，填入file_operations结构体                   */
static ssize_t sr04_read (struct file *file, char __user *buf, size_t size, loff_t *offset)
{
	//printk("%s %s line %d\n", __FILE__, __FUNCTION__, __LINE__);
	int err;
	int key;

	if (is_key_buf_empty() && (file->f_flags & O_NONBLOCK))
		return -EAGAIN;
	
	wait_event_interruptible(gpio_wait, !is_key_buf_empty());
	key = get_key();
	if(key == -1)
	{
		return -ENODATA;
	}
	err = copy_to_user(buf, &key, 4);
	
	return 4;
}

static unsigned int sr04_poll(struct file *fp, poll_table * wait)
{
	//printk("%s %s line %d\n", __FILE__, __FUNCTION__, __LINE__);
	poll_wait(fp, &gpio_wait, wait);
	return is_key_buf_empty() ? 0 : POLLIN | POLLRDNORM;
}

/*异步通知*/
static int sr04_fasync(int fd, struct file *file, int on)
{
	if (fasync_helper(fd, file, on, &button_fasync) >= 0)
		return 0;
	else
		return -EIO;
}

static long sr04_ioctl(struct file * file , unsigned int command , unsigned long arg)
{
	//发出 trig信号
	switch (command)
	{
	case CMD_TRIG:
		{
			//发出触发信号
			gpio_set_value(gpios[0].gpio, 1);
			udelay(20);
			gpio_set_value(gpios[0].gpio, 0);

			//启动定时器
			//将定时器正式加入内核的定时器队列，让内核开始管理它。
			mod_timer(&gpios[1].key_timer,jiffies + msecs_to_jiffies(50));
		}
	}

	return 0;

}

/* 定义自己的file_operations结构体*/
static struct file_operations sr04_drv = {
	.owner	 = THIS_MODULE,
	.read    = sr04_read,
	.poll    = sr04_poll,
	.fasync  = sr04_fasync,
	.unlocked_ioctl = sr04_ioctl,
};


static irqreturn_t gpio_key_isr(int irq, void *dev_id)
{
	struct sr04_gpio_desc *gpio_desc = dev_id;
	int val;

	static u64 rising_time = 0;
	u64 time;

	val = gpio_get_value(gpio_desc->gpio);
	//printk("gpio_key_isr echo pin is %d\n",val);

	if(val)
	{
		//上升沿记录起始时间
		rising_time = ktime_get_ns();
	}
	else
	{
		if(rising_time == 0)
		{
			//printk("missing rising interrupt !\n");
			return IRQ_HANDLED;
		}
		//下降沿记录结束时间，并计算时间差，计算距离

		//停止定时器
		del_timer(&gpios[1].key_timer);

		time = ktime_get_ns() - rising_time; 
		rising_time = 0;

		put_key(time);
		wake_up_interruptible(&gpio_wait);
		kill_fasync(&button_fasync, SIGIO, POLL_IN);
	}

	return IRQ_HANDLED;
}

static void key_timer_expire(unsigned long data)
{
	put_key(-1);
	wake_up_interruptible(&gpio_wait);
	kill_fasync(&button_fasync, SIGIO, POLL_IN);
}

/* 在入口函数 */
static int sr04_probe(struct platform_device *pdev)
{
    int err = 0;
    int i;
	struct device_node *np = pdev->dev.of_node;
	struct resource *res;
    
	printk("%s %s line %d\n", __FILE__, __FUNCTION__, __LINE__);
	

	/* 从platfrom_device获得引脚信息 
	 * 1. pdev来自c文件
     * 2. pdev来自设备树
	 */
	
	if (np)
	{
		/* pdev来自设备树 : 示例
        reg_usb_ltemodule: regulator@1 {
            compatible = "100ask,gpiodemo";
            gpios = <&gpio5 5 GPIO_ACTIVE_HIGH>, <&gpio5 3 GPIO_ACTIVE_HIGH>;
        };
		*/
		/*这里使用的是老的gpio设置，设备树只能写gpios，不能自定义名称*/
		count = of_gpio_count(np);
		if (!count)
			return -EINVAL;

		gpios = kmalloc(count * sizeof(struct sr04_gpio_desc), GFP_KERNEL);
		for (i = 0; i < count; i++)
		{
			gpios[i].gpio = of_get_gpio(np, i);
			sprintf(gpios[i].name, "%s_pin_%d", np->name, i);
		}
	}
	else
	{
		/* pdev来自c文件 
		static struct resource omap16xx_gpio3_resources[] = {
			{
					.start  = 115,
					.end    = 115,
					.flags  = IORESOURCE_IRQ,
			},
			{
					.start  = 118,
					.end    = 118,
					.flags  = IORESOURCE_IRQ,
			},		};		
		*/
		
		count = 0;
		while (1)
		{
			res = platform_get_resource(pdev, IORESOURCE_IRQ, count);
			if (res)
			{
				count++;
			}
			else
			{
				break;
			}
		}

		if (!count)
			return -EINVAL;

		gpios = kmalloc(count * sizeof(struct sr04_gpio_desc), GFP_KERNEL);
		for (i = 0; i < count; i++)
		{
			res = platform_get_resource(pdev, IORESOURCE_IRQ, i);
			gpios[i].gpio = res->start;
			sprintf(gpios[i].name, "%s_pin_%d", pdev->name, i);
		}

	}

	//trig引脚（橘黄色）
	err = gpio_request(gpios[0].gpio,gpios[0].name);
	gpio_direction_output(gpios[0].gpio,0);

	//echo引脚（黄色）
	gpios[1].irq  = gpio_to_irq(gpios[1].gpio);
	err = request_irq(gpios[1].irq, gpio_key_isr, IRQF_TRIGGER_RISING | IRQF_TRIGGER_FALLING, gpios[1].name, &gpios[1]);

	//初始化一个内核定时器结构体。
	setup_timer(&gpios[1].key_timer, key_timer_expire, (unsigned long)&gpios[1]);

	/*
	for (i = 0; i < count; i++)
	{		
		//将 GPIO 编号（硬件引脚号）转换为 Linux 内核能识别的 IRQ 中断号。
		gpios[i].irq  = gpio_to_irq(gpios[i].gpio);
		//初始化一个内核定时器结构体。
		setup_timer(&gpios[i].key_timer, key_timer_expire, (unsigned long)&gpios[i]);
	 	//timer_setup(&gpios[i].key_timer, key_timer_expire, 0);
		//设置定时器的到期时间。
		gpios[i].key_timer.expires = ~0;
		//将定时器正式加入内核的定时器队列，让内核开始管理它。
		add_timer(&gpios[i].key_timer);
		//向内核注册一个硬件中断处理函数。
		err = request_irq(gpios[i].irq, gpio_key_isr, IRQF_TRIGGER_RISING | IRQF_TRIGGER_FALLING, "100ask_gpio_key", &gpios[i]);
	}
	*/

	/* 注册file_operations 	*/
	/*字符设备的名称 cat /proc/devices 字符设备标识，标记主设备号*/
	major = register_chrdev(0, "100ask_sr04", &sr04_drv);  /* /dev/sr04_desc */

	sr04_class = class_create(THIS_MODULE, "100ask_sr04_class");
	if (IS_ERR(sr04_class)) {
		printk("%s %s line %d\n", __FILE__, __FUNCTION__, __LINE__);
		unregister_chrdev(major, "100ask_sr04");
		return PTR_ERR(sr04_class);
	}

	//设备创建 ls /dev/ 中的设备
	device_create(sr04_class, NULL, MKDEV(major, 0), NULL, "100ask_sr04"); /* /dev/100ask_sr04 */
	
	return err;
}

/* 有入口函数就应该有出口函数：卸载驱动程序时，就会去调用这个出口函数
 */
static int sr04_remove(struct platform_device *pdev)
{
	printk("%s %s line %d\n", __FILE__, __FUNCTION__, __LINE__);

	device_destroy(sr04_class, MKDEV(major, 0));
	class_destroy(sr04_class);
	unregister_chrdev(major, "100ask_sr04");

	//trig
	gpio_free(gpios[0].gpio);

	//echo
	free_irq(gpios[1].irq, &gpios[1]);
	del_timer(&gpios[1].key_timer);

	/*
	for (i = 0; i < count; i++)
	{
		free_irq(gpios[i].irq, &gpios[i]);
		del_timer(&gpios[i].key_timer);
	}
	*/

	return 0;
}

static const struct of_device_id sr04_dt_ids[] = {
        { .compatible = "100ask,SR04drv", },		//与设备树中一致
        { /* sentinel */ }
};

static struct platform_driver sr04_platform_driver = {
	.driver		= {
		.name	= "100ask_sr04_plat_drv",
		.of_match_table = sr04_dt_ids,
	},
	.probe		= sr04_probe,
	.remove		= sr04_remove,
};

static int __init sr04_init(void)
{
	/* 注册platform_driver */
	return platform_driver_register(&sr04_platform_driver);
}

static void __exit sr04_exit(void)
{
	/* 反注册platform_driver */
	platform_driver_unregister(&sr04_platform_driver);
}

/* 7. 其他完善：提供设备信息，自动创建设备节点                                     */

module_init(sr04_init);
module_exit(sr04_exit);

MODULE_LICENSE("GPL");