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

struct dht11_gpio_desc{
	int gpio;						//存储**GPIO 硬件编号**
	int irq;						//存储该 GPIO 对应的**中断号**。
    char name[128];					//该 GPIO / 按键设备名字符串
    int key;						//按键索引编号，业务自定义字段
	struct timer_list key_timer;	//内核定时器结构体，用于**按键消抖**。
} ;

static struct dht11_gpio_desc *gpios;
static int count;

/* 主设备号                                                                 */
static int major = 0;
static struct class *dht11_class;

static u64 g_DHT11_irq_time[84];
static int g_DHT11_irq_cnt = 0;

static void parse_DHT11_datas(void);
static irqreturn_t dht11_isr(int irq, void *dev_id);

/* 环形缓冲区 */
#define BUF_LEN 128
static char g_keys[BUF_LEN];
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

static void put_key(char key)
{
	if (!is_key_buf_full())
	{
		g_keys[w] = key;
		w = NEXT_POS(w);
	}
}

static char get_key(void)
{
	char key = 0;
	if (!is_key_buf_empty())
	{
		key = g_keys[r];
		r = NEXT_POS(r);
	}
	return key;
}


static DECLARE_WAIT_QUEUE_HEAD(gpio_wait);

// static void key_timer_expire(struct timer_list *t)
static void key_timer_expire(unsigned long data)
{
	//解析数据，放入环形缓冲区，唤醒APP
	parse_DHT11_datas();
}


/* 实现对应的open/read/write等函数，填入file_operations结构体                   */
static ssize_t dht11_read (struct file *file, char __user *buf, size_t size, loff_t *offset)
{
	int err ;
	char kern_buf[2];

	if(size != 2)
	{
		return -EINVAL;
	}

	g_DHT11_irq_cnt = 0;

	/*1.发送18ms的数据*/
	/*申请gpio*/
    err = gpio_request(gpios[0].gpio,gpios[0].name);
	if(err)
	{
		printk("gpio_request 1 fail\n");
		return err;
	}
    /*引脚设置为输出方向并输出低电平0*/
    gpio_direction_output(gpios[0].gpio,0);
    
	/*至少延时18ms*/
	mdelay(18);

	gpio_direction_input(gpios[0].gpio);		/*引脚变为输入方向，由上拉电阻拉为1*/
	

	/*2.注册中断*/
	err = request_irq(gpios[0].irq, dht11_isr, IRQF_TRIGGER_RISING | IRQF_TRIGGER_FALLING, gpios[0].name, &gpios[0]);
	if(err)
	{
		printk("request_irq fail\n");
		goto out_free_gpio;
	}
	mod_timer(&gpios[0].key_timer,jiffies + 10);


	/*3.休眠等待数据*/
	err = wait_event_interruptible(gpio_wait, !is_key_buf_empty());
	if(err < 0)
	{
		//被信号打断
		del_timer_sync(&gpios[0].key_timer);
		goto out_free_irq;
	}

	out_free_irq:
		free_irq(gpios[0].irq,&gpios[0]);
	out_free_gpio:
		/*引脚设置为输出方向并输出高电平1*/	
		gpio_direction_output(gpios[0].gpio,1);
		/*释放引脚*/
		gpio_free(gpios[0].gpio);

	if(err < 0)
		return err;

	/*4.copy_to_user*/
	kern_buf[0] = get_key();
	kern_buf[1]	= get_key();

	if((kern_buf[0] == (char)-1) && (kern_buf[1] == (char)-1))
	{
		printk("get err val\n");
		return -EIO;
	}

	err = copy_to_user(buf, kern_buf, 2);

	return 2;
}

static int dht11_release (struct inode * inode, struct file * file)
{
	return 0;
}

/* 定义自己的file_operations结构体                                              */
static struct file_operations dht11_drv = {
	.owner	 = THIS_MODULE,
	.read    = dht11_read,
	.release = dht11_release,
};


static void parse_DHT11_datas(void)
{
	int i;
	u64 high_time;
	unsigned char data = 0;
	int bits = 0;
	unsigned char datas[5];
	int byte = 0;
	unsigned char crc;

	/*数据个数可能是81 82 83 84*/
	if(g_DHT11_irq_cnt < 81)
	{
		/*出错了*/
		put_key(-1);
		put_key(-1);

		/*唤醒APP*/
		wake_up_interruptible(&gpio_wait);
		g_DHT11_irq_cnt = 0;
		return;
	}
	/*解析数据*/
	for(i = g_DHT11_irq_cnt - 80 ; i < g_DHT11_irq_cnt ; i += 2)
	{
		high_time = g_DHT11_irq_time[i] - g_DHT11_irq_time[i-1];

		data <<= 1;


		if(high_time > 50000)	/*data 1*/
		{
			data |= 1;
		}

		bits ++ ;

		if(bits == 8)
		{
			datas[byte] = data;
			data = 0;
			bits = 0;
			byte ++;
		}
	}

	/*放入缓冲区*/
	crc = datas[0] + datas[1] + datas[2] + datas[3];
	if(crc == datas[4])
	{
		put_key(datas[0]);	/*整数部分*/
		put_key(datas[2]);
	}
	else
	{
		put_key(-1);
		put_key(-1);
	}

	g_DHT11_irq_cnt = 0;

	/*唤醒APP*/
	wake_up_interruptible(&gpio_wait);

}


/*中断函数*/
static irqreturn_t dht11_isr(int irq, void *dev_id)
{
	struct dht11_gpio_desc *gpio_desc = dev_id;
	u64 time;
	
	/*1.记录中断发生的时间*/
	/*获得内核当前精确时间*/
	
	time = ktime_get_ns();
	g_DHT11_irq_time[g_DHT11_irq_cnt] = time;

	/*2.累加次数*/
	g_DHT11_irq_cnt ++;

	/*3.次数足够，解析数据，放入环形缓冲区，唤醒APP*/
	if(g_DHT11_irq_cnt == 84)
	{
		del_timer(&gpio_desc->key_timer);
		parse_DHT11_datas();
	}

	return IRQ_HANDLED;
}


/* 在入口函数 */
static int dht11_drv_probe(struct platform_device *pdev)
{
    int err = 0;
    int i;
	struct device_node *np = pdev->dev.of_node;
    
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

		gpios = kmalloc(count * sizeof(struct dht11_gpio_desc), GFP_KERNEL);
		if (!gpios)
		{
			printk("kmalloc gpios failed!\n");
			err = -ENOMEM;
			goto out_free_gpios;
		}

		for (i = 0; i < count; i++)
		{
			gpios[i].gpio = of_get_gpio(np, i);
			if (!gpio_is_valid(gpios[i].gpio))
			{
    			printk("gpio invalid!\n");
				err = -ENODEV;
				goto out_free_gpios;
			}
			//sprintf(gpios[i].name, "%s_pin_%d", np->name, i);
			snprintf(gpios[i].name, sizeof(gpios[i].name), "dht_pin_%d", i);
		}
	}

	for (i = 0; i < count; i++)
	{		
		gpios[i].irq  = gpio_to_irq(gpios[i].gpio);
		if (gpios[i].irq < 0)
		{
    		printk("gpio_to_irq fail\n");
    		return gpios[i].irq;
		}

        /*设置DH11 GPIO引脚的初始状态 output1*/
        /*申请gpio*/
        err = gpio_request(gpios[i].gpio,gpios[i].name);
        /*引脚设置为输出方向并输出高电平1*/
        gpio_direction_output(gpios[i].gpio,1);
        /*释放引脚*/
        gpio_free(gpios[i].gpio);

		//初始化定时器
		setup_timer(&gpios[i].key_timer, key_timer_expire, (unsigned long)&gpios[i]);
	 	//timer_setup(&gpios[i].key_timer, key_timer_expire, 0);
		//gpios[i].key_timer.expires = ~0;
		//add_timer(&gpios[i].key_timer);
		//err = request_irq(gpios[i].irq, gpio_key_isr, IRQF_TRIGGER_RISING | IRQF_TRIGGER_FALLING, "100ask_gpio_key", &gpios[i]);
	}

	/* 注册file_operations 	*/
	/*字符设备的名称 cat /proc/devices 字符设备标识，标记主设备号*/
	major = register_chrdev(0, "100ask_DHT11", &dht11_drv);  /* /dev/gpio_desc */

	dht11_class = class_create(THIS_MODULE, "100ask_dht11_class");
	if (IS_ERR(dht11_class)) {
		printk("%s %s line %d\n", __FILE__, __FUNCTION__, __LINE__);
		unregister_chrdev(major, "100ask_DHT11");
		return PTR_ERR(dht11_class);
	}

	//设备创建 ls /dev/ 中的设备
	device_create(dht11_class, NULL, MKDEV(major, 0), NULL, "100ask_myDHT11"); /* /dev/100ask_dht11 */
	
	return err;

	out_free_gpios:
		printk("probe goto out_free_gpios err=%d\n",err);
		kfree(gpios);
		return err;
}

/* 有入口函数就应该有出口函数：卸载驱动程序时，就会去调用这个出口函数
 */
static int dht11_drv_remove(struct platform_device *pdev)
{
    int i;
    
	printk("%s %s line %d\n", __FILE__, __FUNCTION__, __LINE__);

	device_destroy(dht11_class, MKDEV(major, 0));
	class_destroy(dht11_class);
	unregister_chrdev(major, "100ask_DHT11");

	for (i = 0; i < count; i++)
	{
		del_timer_sync(&gpios[i].key_timer);
		//free_irq(gpios[i].irq, &gpios[i]);
		//del_timer(&gpios[i].key_timer);
	}
	kfree(gpios);

	return 0;
}

static const struct of_device_id dht11_dt_ids[] = {
        { .compatible = "100ask,DHT11drv", },		//与设备树中一致
        { /* sentinel */ }
};

static struct platform_driver dht11_platform_driver = {
	.driver		= {
		.name	= "100ask_DHT11_qxh_plat_drv",
		.of_match_table = dht11_dt_ids,
	},
	.probe		= dht11_drv_probe,
	.remove		= dht11_drv_remove,
};

static int __init dht11_drv_init(void)
{
	/* 注册platform_driver */
	return platform_driver_register(&dht11_platform_driver);
}

static void __exit dht11_drv_exit(void)
{
	/* 反注册platform_driver */
	platform_driver_unregister(&dht11_platform_driver);
}

/* 7. 其他完善：提供设备信息，自动创建设备节点                                     */

module_init(dht11_drv_init);
module_exit(dht11_drv_exit);

MODULE_LICENSE("GPL");