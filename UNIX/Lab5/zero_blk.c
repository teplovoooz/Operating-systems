// SPDX-License-Identifier: GPL-2.0
#include <linux/bio.h>
#include <linux/blkdev.h>
#include <linux/err.h>
#include <linux/highmem.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/numa.h>
#include <linux/string.h>
#include <asm/cacheflush.h>

#define DEVICE_NAME "zero_blk"
#define ZERO_SECTORS (16 * 1024 * 1024 / 512)

static struct gendisk *zero_disk;

static void zero_submit_bio(struct bio *bio)
{
    struct bio_vec segment;
    struct bvec_iter iter;

    if (bio_op(bio) != REQ_OP_READ) {
        bio->bi_status = BLK_STS_NOTSUPP;
        bio_endio(bio);
        return;
    }

    bio_for_each_segment(segment, bio, iter) {
        char *page = kmap_local_page(segment.bv_page);

        memset(page + segment.bv_offset, 0, segment.bv_len);
        kunmap_local(page);
        flush_dcache_page(segment.bv_page);
    }

    bio_endio(bio);
}

static const struct block_device_operations zero_ops = {
    .owner = THIS_MODULE,
    .submit_bio = zero_submit_bio,
};

static int __init zero_blk_init(void)
{
    int ret;

    zero_disk = blk_alloc_disk(NULL, NUMA_NO_NODE);
    if (IS_ERR(zero_disk))
        return PTR_ERR(zero_disk);

    zero_disk->fops = &zero_ops;
    zero_disk->flags |= GENHD_FL_NO_PART;
    strscpy(zero_disk->disk_name, DEVICE_NAME, sizeof(zero_disk->disk_name));
    set_capacity(zero_disk, ZERO_SECTORS);
    set_disk_ro(zero_disk, true);

    ret = add_disk(zero_disk);
    if (ret) {
        put_disk(zero_disk);
        return ret;
    }

    pr_info(DEVICE_NAME ": registered read-only block device\n");
    return 0;
}

static void __exit zero_blk_exit(void)
{
    del_gendisk(zero_disk);
    put_disk(zero_disk);
    pr_info(DEVICE_NAME ": removed\n");
}

module_init(zero_blk_init);
module_exit(zero_blk_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Read-only block device that returns zero bytes");
