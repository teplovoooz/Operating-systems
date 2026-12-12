#include <linux/container_of.h>
#include <linux/delay.h>
#include <linux/errno.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/printk.h>
#include <linux/random.h>
#include <linux/workqueue.h>

#define JOB_COUNT 20U
#define MAX_ACTIVE_JOBS 2U

struct lab_job
{
	struct work_struct work;
	unsigned int id;
	unsigned int stages;
	unsigned int stage_ms;
};

static struct workqueue_struct *lab_queue;
static struct lab_job jobs[JOB_COUNT];

static void run_job(struct work_struct *work)
{
	struct lab_job *job = container_of(work, struct lab_job, work);
	unsigned int stage;

	for (stage = 1; stage <= job->stages; stage++)
	{
		pr_info("lab4: job %u, stage %u/%u (%u ms)\n",
			job->id, stage, job->stages, job->stage_ms);
		msleep(job->stage_ms);
	}

	pr_info("lab4: job %u completed\n", job->id);
}

static int __init lab4_init(void)
{
	unsigned int i;

	lab_queue = alloc_workqueue("lab4_queue", WQ_UNBOUND, MAX_ACTIVE_JOBS);
	if (!lab_queue)
	{
		return -ENOMEM;
	}

	for (i = 0; i < JOB_COUNT; i++)
	{
		jobs[i].id = i + 1;
		jjobs[i].stages = get_random_u32_inclusive(5, 10);
		jobs[i].stage_ms = get_random_u32_inclusive(1000, 1800);
		INIT_WORK(&jobs[i].work, run_job);
		queue_work(lab_queue, &jobs[i].work);
	}

	pr_info("lab4: %u jobs queued, max active %u\n",
		JOB_COUNT, MAX_ACTIVE_JOBS);
	return 0;
}

static void __exit lab4_exit(void)
{
	flush_workqueue(lab_queue);
	destroy_workqueue(lab_queue);
	pr_info("lab4: all %u jobs completed, workqueue destroyed\n", JOB_COUNT);
}

module_init(lab4_init);
module_exit(lab4_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Linux workqueue laboratory");
