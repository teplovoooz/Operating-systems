#include <linux/errno.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/printk.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/time64.h>
#include <linux/timekeeping.h>

#define TOMSK_UTC_OFFSET (7 * 60 * 60)

static struct proc_dir_entry *birthday_entry;

static int birthday_show(struct seq_file *output, void *unused)
{
	struct tm tomsk_time;
	time64_t now = ktime_get_real_seconds();
	time64_t birthday;
	long year;

	time64_to_tm(now, TOMSK_UTC_OFFSET, &tomsk_time);
	year = tomsk_time.tm_year + 1900;

	birthday = mktime64(year, 1, 17, 0, 0, 0) - TOMSK_UTC_OFFSET;
	if (now > birthday)
	{
		birthday = mktime64(year + 1, 1, 17, 0, 0, 0) - TOMSK_UTC_OFFSET;
	}

	seq_printf(output, "%lld\n", (long long)(birthday - now));
	return 0;
}

static int birthday_open(struct inode *inode, struct file *file)
{
	return single_open(file, birthday_show, NULL);
}

static const struct proc_ops birthday_ops =
{
	.proc_open = birthday_open,
	.proc_read = seq_read,
	.proc_lseek = seq_lseek,
	.proc_release = single_release,
};

static int __init birthday_init(void)
{
	birthday_entry = proc_create("tsulab", 0444, NULL, &birthday_ops);
	if (!birthday_entry)
	{
		return -ENOMEM;
	}

	pr_info("Welcome to the Tomsk State University\n");
	return 0;
}

static void __exit birthday_exit(void)
{
	proc_remove(birthday_entry);
	pr_info("Tomsk State University forever!\n");
}

module_init(birthday_init);
module_exit(birthday_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Seconds until January 17 in Tomsk");
