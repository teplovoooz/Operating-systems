#include <linux/errno.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/printk.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/time64.h>
#include <linux/timekeeping.h>

#define TOMSK_UTC_OFFSET (7 * 60 * 60)

static struct proc_dir_entry *proc_file;

static int tsulab_show(struct seq_file *file, void *unused)
{
	struct tm tomsk_time;
	time64_t now = ktime_get_real_seconds();
	time64_t birthday;
	long year;

	time64_to_tm(now, TOMSK_UTC_OFFSET, &tomsk_time);
	year = tomsk_time.tm_year + 1900;

	/* mktime64 treats the supplied date as UTC. */
	birthday = mktime64(year, 1, 17, 0, 0, 0) - TOMSK_UTC_OFFSET;
	if (now > birthday)
		birthday = mktime64(year + 1, 1, 17, 0, 0, 0) - TOMSK_UTC_OFFSET;

	seq_printf(file, "%lld\n", (long long)(birthday - now));
	return 0;
}

static int tsulab_open(struct inode *inode, struct file *file)
{
	return single_open(file, tsulab_show, NULL);
}

static const struct proc_ops tsulab_ops = {
	.proc_open = tsulab_open,
	.proc_read = seq_read,
	.proc_lseek = seq_lseek,
	.proc_release = single_release,
};

static int __init tsulab_init(void)
{
	proc_file = proc_create("tsulab", 0444, NULL, &tsulab_ops);
	if (!proc_file)
		return -ENOMEM;

	pr_info("Welcome to the Tomsk State University\n");
	return 0;
}

static void __exit tsulab_exit(void)
{
	proc_remove(proc_file);
	pr_info("Tomsk State University forever!\n");
}

module_init(tsulab_init);
module_exit(tsulab_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Seconds until January 17 in Tomsk");
