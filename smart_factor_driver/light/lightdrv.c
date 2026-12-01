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
#include <linux/pwm.h>
#include <linux/iio/consumer.h>


/*
 * ADC通道
 */
static struct iio_channel *light_adc;

/* 主设备号*/
static int major = 0;
static struct class *light_class;

static ssize_t light_drv_read(struct file *file,char __user *buf,size_t size,loff_t *offset)
{
	int adc_value;
	int err;

	/*
     * 用户必须读取一个int
     */
    if (size < sizeof(adc_value))
    {
        return -EINVAL;
    }

	/*
     * 读取ADC原始值
	 * light_adc使我们在前面定义的ADC通道 static struct iio_channel *light_adc;
	 * adc_value 读取出来的数据放到哪里
     */
    err = iio_read_channel_raw(light_adc, &adc_value);

    if (err < 0)
    {
        printk("light: read adc failed, err = %d\n", err);
        return err;
    }

	printk("light adc value = %d\n", adc_value);

	/*
     * 把内核中的ADC值
     * 复制到用户空间
	 * 把内核空间中的 adc_value 数据，复制到用户空间 buf 指向的内存中
     */
    err = copy_to_user(buf,&adc_value,sizeof(adc_value));

	if (err)
    {
        return -EFAULT;
    }


    return sizeof(adc_value);

};

/* 定义自己的file_operations结构体                                              */
static struct file_operations light_drv = {
	.owner	 = THIS_MODULE,
	.read = light_drv_read,
};


/* 在入口函数 */
static int light_drv_probe(struct platform_device *pdev)
{
    
	printk("%s %s line %d\n", __FILE__, __FUNCTION__, __LINE__);
	
    /*获取ADC通道*/
    /*名字要和设备树里`pwm‑names`严格对应*/
    light_adc = devm_iio_channel_get(&pdev->dev,"light");
    if(IS_ERR(light_adc))
    {
        dev_err(&pdev->dev,"failed to get light adc channel\n");
        return PTR_ERR(light_adc);
    } 

	/* 注册file_operations 	*/
	/*字符设备的名称 cat /proc/devices 字符设备标识，标记主设备号*/
	major = register_chrdev(0, "100ask_light", &light_drv);  /* /dev/gpio_desc */

	light_class = class_create(THIS_MODULE, "100ask_light_class");
	if (IS_ERR(light_class)) {
		printk("%s %s line %d\n", __FILE__, __FUNCTION__, __LINE__);
		unregister_chrdev(major, "100ask_light");
		return PTR_ERR(light_class);
	}

	//设备创建 ls /dev/ 中的设备
	device_create(light_class, NULL, MKDEV(major, 0), NULL, "100ask_light"); /* /dev/100ask_sg90 */

    dev_info(&pdev->dev, "light driver probed successfully\n");
	
	return 0;
}

/* 有入口函数就应该有出口函数：卸载驱动程序时，就会去调用这个出口函数
 */
static int light_drv_remove(struct platform_device *pdev)
{
    
	printk("%s %s line %d\n", __FILE__, __FUNCTION__, __LINE__);

	device_destroy(light_class, MKDEV(major, 0));
	class_destroy(light_class);
	unregister_chrdev(major, "100ask_light");

	return 0;
}

static const struct of_device_id light_dt_ids[] = {
        { .compatible = "100ask,lightdrv", },		//与设备树中一致
        { /* sentinel */ }
};

static struct platform_driver light_platform_driver = {
	.driver		= {
		.name	= "100ask_light_plat_drv",
		.of_match_table = light_dt_ids,
	},
	.probe		= light_drv_probe,
	.remove		= light_drv_remove,
};

static int __init light_drv_init(void)
{
	/* 注册platform_driver */
	return platform_driver_register(&light_platform_driver);
}

static void __exit light_drv_exit(void)
{
	/* 反注册platform_driver */
	platform_driver_unregister(&light_platform_driver);
}

/* 7. 其他完善：提供设备信息，自动创建设备节点                                     */

module_init(light_drv_init);
module_exit(light_drv_exit);

MODULE_LICENSE("GPL");







