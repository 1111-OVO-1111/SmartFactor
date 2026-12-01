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



static struct pwm_device *sg90_pwm;
static unsigned int pwm_period_ns = 20000000  ;

/*
 *- `period`：PWM 一个完整周期的总时间 (ns)
 *- `duty_cycle`：高电平持续时间 (ns)，**duty_cycle ≤ period**
*/

/* 主设备号*/
static int major = 0;
static struct class *sg90_class;

static ssize_t sg90_drv_write(struct file *file, const char __user *buf, size_t size, loff_t *offset)
{
    unsigned char ker_buf[1];
    int err;
    unsigned int duty_ns;

    if(size != 1)
    {
        return -EINVAL;
    }

    err = copy_from_user(ker_buf,buf,size);
    if(err)
    {
        return  -EINVAL;
    }

    // 设置角度（占空比）
	/*
	 * 
	*/
	if (ker_buf[0] > 180 )
		return -EINVAL;
	duty_ns = 500000 + 2000000 * ker_buf[0] / 180;
	printk("SG90 angle=%d duty=%u ns\n",ker_buf[0], duty_ns);
	pwm_config(sg90_pwm, duty_ns, pwm_period_ns);
    

    return 1;    
}


/* 定义自己的file_operations结构体                                              */
static struct file_operations sg90_drv = {
	.owner	 = THIS_MODULE,
	.write   = sg90_drv_write,
};


/* 在入口函数 */
static int sg90_drv_probe(struct platform_device *pdev)
{
    int err = 0;
    
	printk("%s %s line %d\n", __FILE__, __FUNCTION__, __LINE__);
	
    /*获取pwm设备*/
    /*名字要和设备树里`pwm‑names`严格对应*/
    sg90_pwm = devm_pwm_get(&pdev->dev,"pwma");
    if(IS_ERR(sg90_pwm))
    {
        dev_err(&pdev->dev,"failed to get PWM\n");
        return PTR_ERR(sg90_pwm);
    }

    /*配置pwm周期和初始占空比（0）*/
    pwm_config(sg90_pwm,0,pwm_period_ns);
    pwm_enable(sg90_pwm);
    

	/* 注册file_operations 	*/
	/*字符设备的名称 cat /proc/devices 字符设备标识，标记主设备号*/
	major = register_chrdev(0, "100ask_sg90", &sg90_drv);  /* /dev/sg90_desc */

	sg90_class = class_create(THIS_MODULE, "100ask_sg90_class");
	if (IS_ERR(sg90_class)) {
		printk("%s %s line %d\n", __FILE__, __FUNCTION__, __LINE__);
		unregister_chrdev(major, "100ask_sg90");
		return PTR_ERR(sg90_class);
	}

	//设备创建 ls /dev/ 中的设备
	device_create(sg90_class, NULL, MKDEV(major, 0), NULL, "100ask_sg90"); /* /dev/100ask_sg90 */

    dev_info(&pdev->dev, "sg90 driver probed successfully\n");
	
	return err;
}

/* 有入口函数就应该有出口函数：卸载驱动程序时，就会去调用这个出口函数
 */
static int sg90_drv_remove(struct platform_device *pdev)
{
    
	printk("%s %s line %d\n", __FILE__, __FUNCTION__, __LINE__);

	device_destroy(sg90_class, MKDEV(major, 0));
	class_destroy(sg90_class);
	unregister_chrdev(major, "100ask_sg90");

	if(sg90_pwm)
    {
        pwm_disable(sg90_pwm);
    }

	return 0;
}

static const struct of_device_id sg90_dt_ids[] = {
        { .compatible = "100ask,sg90drv", },		//与设备树中一致
        { /* sentinel */ }
};

static struct platform_driver sg90_platform_driver = {
	.driver		= {
		.name	= "100ask_sg90_plat_drv",	//important
		.of_match_table = sg90_dt_ids,
	},
	.probe		= sg90_drv_probe,
	.remove		= sg90_drv_remove,
};

static int __init sg90_drv_init(void)
{
	/* 注册platform_driver */
	return platform_driver_register(&sg90_platform_driver);
}

static void __exit sg90_drv_exit(void)
{
	/* 反注册platform_driver */
	platform_driver_unregister(&sg90_platform_driver);
}

/* 7. 其他完善：提供设备信息，自动创建设备节点                                     */

module_init(sg90_drv_init);
module_exit(sg90_drv_exit);

MODULE_LICENSE("GPL");







