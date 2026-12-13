// SPDX-License-Identifier: GPL-2.0
/*
 * simple_char.c - a virtual character device backed by a kernel memory buffer.
 *
 * The device appears as /dev/simple_char. It stores one message of up to
 * BUF_SIZE bytes. The message stays in the kernel until it is overwritten or
 * the module is unloaded.
 *
 * File position rules (the same idea as a small regular file):
 *   - read()  starts at the file position and returns 0 (EOF) at the end.
 *   - write() starts at the file position, and the message ends where the
 *             write ends. So a write on a fresh open() replaces the message.
 *   - O_APPEND makes every write() go to the end of the message.
 *   - lseek() moves the file position within the stored message.
 */

#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/version.h>

#define DEVICE_NAME "simple_char"
#define BUF_SIZE    1024

/* The device number (major + minor) that the kernel assigns to us. */
static dev_t dev_number;
/* The kernel object that links the device number to our file operations. */
static struct cdev schar_cdev;
/* The class appears in /sys/class and lets the device node be created. */
static struct class *schar_class;

/* Shared state. Every access to these two variables holds buffer_lock. */
static char kernel_buffer[BUF_SIZE];
static size_t buffer_len;
static DEFINE_MUTEX(buffer_lock);

static int schar_open(struct inode *inode, struct file *file)
{
	pr_info("device opened\n");
	return 0;
}

static int schar_release(struct inode *inode, struct file *file)
{
	pr_info("device closed\n");
	return 0;
}

static ssize_t schar_read(struct file *file, char __user *user_buf,
			   size_t count, loff_t *ppos)
{
	size_t available, not_copied;
	ssize_t ret;

	/* Returns non-zero if a signal arrives while we wait for the lock. */
	if (mutex_lock_interruptible(&buffer_lock))
		return -ERESTARTSYS;

	/* Nothing left to read: report end of file. */
	if (*ppos >= buffer_len) {
		ret = 0;
		goto out;
	}

	/* Never read past the end of the stored message. */
	available = buffer_len - *ppos;
	if (count > available)
		count = available;

	/* copy_to_user() returns the number of bytes it could NOT copy. */
	not_copied = copy_to_user(user_buf, kernel_buffer + *ppos, count);
	if (count && not_copied == count) {
		ret = -EFAULT;
		goto out;
	}

	ret = count - not_copied;
	*ppos += ret;
	pr_debug("read %zd bytes\n", ret);
out:
	mutex_unlock(&buffer_lock);
	return ret;
}

static ssize_t schar_write(struct file *file, const char __user *user_buf,
			    size_t count, loff_t *ppos)
{
	char *staging;
	loff_t pos;
	ssize_t ret;

	if (count == 0)
		return 0;

	/* No write can ever store more than BUF_SIZE bytes. */
	if (count > BUF_SIZE)
		count = BUF_SIZE;

	/*
	 * Copy into a temporary buffer first. If the user pointer is bad, the
	 * stored message stays untouched.
	 */
	staging = kmalloc(count, GFP_KERNEL);
	if (!staging)
		return -ENOMEM;

	if (copy_from_user(staging, user_buf, count)) {
		ret = -EFAULT;
		goto out_free;
	}

	if (mutex_lock_interruptible(&buffer_lock)) {
		ret = -ERESTARTSYS;
		goto out_free;
	}

	pos = (file->f_flags & O_APPEND) ? buffer_len : *ppos;

	if (pos >= BUF_SIZE) {
		ret = -ENOSPC;
		goto out_unlock;
	}

	/* Partial write: store only what fits. */
	if (count > BUF_SIZE - pos)
		count = BUF_SIZE - pos;

	/*
	 * Another process may have shortened the message since our last write.
	 * Zero the gap so that old bytes do not reappear.
	 */
	if (pos > buffer_len)
		memset(kernel_buffer + buffer_len, 0, pos - buffer_len);

	memcpy(kernel_buffer + pos, staging, count);
	buffer_len = pos + count;
	*ppos = buffer_len;
	ret = count;
	pr_debug("wrote %zd bytes\n", ret);

out_unlock:
	mutex_unlock(&buffer_lock);
out_free:
	kfree(staging);
	return ret;
}

static loff_t schar_llseek(struct file *file, loff_t offset, int whence)
{
	loff_t ret;

	if (mutex_lock_interruptible(&buffer_lock))
		return -ERESTARTSYS;

	/* Handles SEEK_SET/CUR/END and returns -EINVAL for bad offsets. */
	ret = fixed_size_llseek(file, offset, whence, buffer_len);

	mutex_unlock(&buffer_lock);
	return ret;
}

/* Tells the kernel which function handles which system call. */
static const struct file_operations schar_fops = {
	.owner   = THIS_MODULE,	/* blocks rmmod while the device is open */
	.open    = schar_open,
	.release = schar_release,
	.read    = schar_read,
	.write   = schar_write,
	.llseek  = schar_llseek,
};

static int __init schar_init(void)
{
	struct device *device;
	int ret;

	/* Ask the kernel for a free major number and one minor number. */
	ret = alloc_chrdev_region(&dev_number, 0, 1, DEVICE_NAME);
	if (ret) {
		pr_err("alloc_chrdev_region failed: %d\n", ret);
		return ret;
	}

	cdev_init(&schar_cdev, &schar_fops);
	schar_cdev.owner = THIS_MODULE;

	/* From here on the device can be opened through its device number. */
	ret = cdev_add(&schar_cdev, dev_number, 1);
	if (ret) {
		pr_err("cdev_add failed: %d\n", ret);
		goto err_unregister;
	}

	/* class_create() lost its owner argument in Linux 6.4. */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 4, 0)
	schar_class = class_create(DEVICE_NAME);
#else
	schar_class = class_create(THIS_MODULE, DEVICE_NAME);
#endif
	if (IS_ERR(schar_class)) {
		ret = PTR_ERR(schar_class);
		pr_err("class_create failed: %d\n", ret);
		goto err_cdev;
	}

	/* devtmpfs/udev creates /dev/simple_char in response to this call. */
	device = device_create(schar_class, NULL, dev_number, NULL,
			       DEVICE_NAME);
	if (IS_ERR(device)) {
		ret = PTR_ERR(device);
		pr_err("device_create failed: %d\n", ret);
		goto err_class;
	}

	pr_info("loaded: major %u, minor %u, buffer %d bytes\n",
		MAJOR(dev_number), MINOR(dev_number), BUF_SIZE);
	return 0;

	/* Undo the completed steps in reverse order. */
err_class:
	class_destroy(schar_class);
err_cdev:
	cdev_del(&schar_cdev);
err_unregister:
	unregister_chrdev_region(dev_number, 1);
	return ret;
}

static void __exit schar_exit(void)
{
	device_destroy(schar_class, dev_number);
	class_destroy(schar_class);
	cdev_del(&schar_cdev);
	unregister_chrdev_region(dev_number, 1);
	pr_info("unloaded\n");
}

module_init(schar_init);
module_exit(schar_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Nitish");
MODULE_DESCRIPTION("Simple virtual character device driver");
MODULE_VERSION("1.0");
