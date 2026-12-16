#include <linux/module.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/uaccess.h>
#include <linux/errno.h>
#include <linux/slab.h>
#include <linux/mutex.h>
#include <linux/wait.h>
#include <linux/poll.h>
#include <linux/minmax.h>

#define DEVICE_NAME "sbpipe"
#define NUM_DEVS 2
#define SBPIPE_ATOMIC 64

static unsigned int capacity = 4096;
module_param(capacity, uint, 0444);
MODULE_PARM_DESC(capacity, "Ring buffer size in bytes per device (>= 64)");

struct sbpipe_device {
    struct cdev cdev;
    dev_t devt;
    u8 *buf;
    size_t cap;
    size_t head;
    size_t count;
    int readers;
    int writers;
    struct mutex lock;
    wait_queue_head_t rq;
    wait_queue_head_t wq;
};

static struct sbpipe_device sbdev[NUM_DEVS];
static struct class *sbclass;

static inline int sb_lock(struct sbpipe_device *d)
{
#ifdef SBPIPE_BUG_NOLOCK
    return 0;
#else
    return mutex_lock_interruptible(&d->lock);
#endif
}

static inline void sb_unlock(struct sbpipe_device *d)
{
#ifndef SBPIPE_BUG_NOLOCK
    mutex_unlock(&d->lock);
#endif
}

static int sbpipe_open(struct inode *inode, struct file *filp)
{
    struct sbpipe_device *dev;

    dev = container_of(inode->i_cdev, struct sbpipe_device, cdev);
    filp->private_data = dev;

    stream_open(inode, filp);

    if (sb_lock(dev))
        return -ERESTARTSYS;
    if (filp->f_mode & FMODE_READ)
        dev->readers++;
    if (filp->f_mode & FMODE_WRITE)
        dev->writers++;
    sb_unlock(dev);

    return 0;
}

static int sbpipe_release(struct inode *inode, struct file *filp)
{
    struct sbpipe_device *dev = filp->private_data;

    mutex_lock(&dev->lock);
    if (filp->f_mode & FMODE_READ)
        dev->readers--;
    if (filp->f_mode & FMODE_WRITE)
        dev->writers--;
    mutex_unlock(&dev->lock);

    wake_up_interruptible(&dev->rq);
    wake_up_interruptible(&dev->wq);

    return 0;
}

static ssize_t sbpipe_read(struct file *filp,
                           char __user *buf,
                           size_t count,
                           loff_t *ppos)
{
    struct sbpipe_device *dev = filp->private_data;
    size_t n, first;

    if (count == 0)
        return 0;

    if (sb_lock(dev))
        return -ERESTARTSYS;

    while (dev->count == 0) {
        if (dev->writers == 0) {
            sb_unlock(dev);
            return 0;
        }
        if (filp->f_flags & O_NONBLOCK) {
            sb_unlock(dev);
            return -EAGAIN;
        }
        sb_unlock(dev);
        if (wait_event_interruptible(dev->rq,
                                     READ_ONCE(dev->count) > 0 ||
                                     READ_ONCE(dev->writers) == 0))
            return -ERESTARTSYS;
        if (sb_lock(dev))
            return -ERESTARTSYS;
    }

    n = min(count, dev->count);
    first = min(n, dev->cap - dev->head);

    if (copy_to_user(buf, dev->buf + dev->head, first) ||
        (n > first && copy_to_user(buf + first, dev->buf, n - first))) {
        sb_unlock(dev);
        return -EFAULT;
    }

    dev->head = (dev->head + n) % dev->cap;
    dev->count -= n;
    sb_unlock(dev);

    wake_up_interruptible(&dev->wq);

    return n;
}

static ssize_t sbpipe_write(struct file *filp,
                            const char __user *buf,
                            size_t count,
                            loff_t *ppos)
{
    struct sbpipe_device *dev = filp->private_data;
    size_t need, n, tail, first;

    if (count == 0)
        return 0;

    need = count <= SBPIPE_ATOMIC ? count : 1;

    if (sb_lock(dev))
        return -ERESTARTSYS;

    while (dev->cap - dev->count < need) {
        if (filp->f_flags & O_NONBLOCK) {
            sb_unlock(dev);
            return -EAGAIN;
        }
        sb_unlock(dev);
        if (wait_event_interruptible(dev->wq,
                                     dev->cap - READ_ONCE(dev->count) >= need))
            return -ERESTARTSYS;
        if (sb_lock(dev))
            return -ERESTARTSYS;
    }

    n = min(count, dev->cap - dev->count);
    tail = (dev->head + dev->count) % dev->cap;
    first = min(n, dev->cap - tail);

    if (copy_from_user(dev->buf + tail, buf, first) ||
        (n > first && copy_from_user(dev->buf, buf + first, n - first))) {
        sb_unlock(dev);
        return -EFAULT;
    }

    dev->count += n;
    sb_unlock(dev);

    wake_up_interruptible(&dev->rq);

    return n;
}

static __poll_t sbpipe_poll(struct file *filp, poll_table *wait)
{
    struct sbpipe_device *dev = filp->private_data;
    __poll_t mask = 0;

    poll_wait(filp, &dev->rq, wait);
    poll_wait(filp, &dev->wq, wait);

    mutex_lock(&dev->lock);
    if (dev->count > 0)
        mask |= EPOLLIN | EPOLLRDNORM;
    if (dev->count < dev->cap)
        mask |= EPOLLOUT | EPOLLWRNORM;
    mutex_unlock(&dev->lock);

    return mask;
}

static const struct file_operations sbpipe_fops = {
    .owner = THIS_MODULE,
    .open = sbpipe_open,
    .release = sbpipe_release,
    .read = sbpipe_read,
    .write = sbpipe_write,
    .poll = sbpipe_poll,
};

static char *sbpipe_devnode(const struct device *dev, umode_t *mode)
{
    if (mode)
        *mode = 0666;
    return NULL;
}

static int sbpipe_setup(int i)
{
    struct sbpipe_device *d = &sbdev[i];
    int ret;

    d->cap = capacity;
    d->head = 0;
    d->count = 0;
    d->readers = 0;
    d->writers = 0;
    d->devt = MKDEV(MAJOR(sbdev[0].devt), MINOR(sbdev[0].devt) + i);
    mutex_init(&d->lock);
    init_waitqueue_head(&d->rq);
    init_waitqueue_head(&d->wq);

    d->buf = kmalloc(d->cap, GFP_KERNEL);
    if (!d->buf)
        return -ENOMEM;

    cdev_init(&d->cdev, &sbpipe_fops);
    d->cdev.owner = THIS_MODULE;

    ret = cdev_add(&d->cdev, d->devt, 1);
    if (ret < 0) {
        kfree(d->buf);
        d->buf = NULL;
        return ret;
    }

    return 0;
}

static void sbpipe_teardown(int i)
{
    cdev_del(&sbdev[i].cdev);
    kfree(sbdev[i].buf);
    sbdev[i].buf = NULL;
}

static int __init sbpipe_init(void)
{
    struct device *dev;
    int ret, i, j;

    if (capacity < SBPIPE_ATOMIC)
        return -EINVAL;

    ret = alloc_chrdev_region(&sbdev[0].devt, 0, NUM_DEVS, DEVICE_NAME);
    if (ret < 0)
        return ret;

    for (i = 0; i < NUM_DEVS; i++) {
        ret = sbpipe_setup(i);
        if (ret < 0)
            goto err_devs;
    }

    sbclass = class_create(DEVICE_NAME);
    if (IS_ERR(sbclass)) {
        ret = PTR_ERR(sbclass);
        goto err_devs;
    }
    sbclass->devnode = sbpipe_devnode;

    for (j = 0; j < NUM_DEVS; j++) {
        dev = device_create(sbclass, NULL, sbdev[j].devt, NULL,
                            DEVICE_NAME "%d", j);
        if (IS_ERR(dev)) {
            ret = PTR_ERR(dev);
            goto err_class;
        }
    }

    pr_info("sbpipe: registered sbpipe0 and sbpipe1 (major=%u, capacity=%u)\n",
            MAJOR(sbdev[0].devt), capacity);

    return 0;

err_class:
    while (--j >= 0)
        device_destroy(sbclass, sbdev[j].devt);
    class_destroy(sbclass);

err_devs:
    while (--i >= 0)
        sbpipe_teardown(i);
    unregister_chrdev_region(sbdev[0].devt, NUM_DEVS);
    return ret;
}

static void __exit sbpipe_exit(void)
{
    int i;

    for (i = NUM_DEVS - 1; i >= 0; i--)
        device_destroy(sbclass, sbdev[i].devt);

    class_destroy(sbclass);

    for (i = NUM_DEVS - 1; i >= 0; i--)
        sbpipe_teardown(i);

    unregister_chrdev_region(sbdev[0].devt, NUM_DEVS);

    pr_info("sbpipe: unregistered\n");
}

module_init(sbpipe_init);
module_exit(sbpipe_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Duc Anh Nguyen");
MODULE_DESCRIPTION("Pipe-like character devices with ring buffers");
