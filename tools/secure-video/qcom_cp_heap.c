// SPDX-License-Identifier: GPL-2.0
/*
 * Content-protection dma-buf heaps for Qualcomm SoCs whose TrustZone assigns
 * memory to the video content-protection VMIDs with hyp_assign
 * (qcom_scm_assign_mem), as msm8996's downstream ION "system secure" heap
 * did: qcom,cp-bitstream (VMID_CP_BITSTREAM: encrypted input, the decrypted
 * stream), qcom,cp-pixel (VMID_CP_PIXEL: decoded frames) and
 * qcom,cp-non-pixel (VMID_CP_NON_PIXEL: the decoder's internal buffers).
 *
 * A buffer is zeroed, written back from the CPU caches and then assigned
 * from HLOS to its VMID (read/write): the CPU must never touch it again, so
 * there is no mmap, vmap or CPU access, and devices map it without cache
 * maintenance. On release it is assigned back to HLOS, zeroed and freed; if
 * TrustZone refuses to give it back it is leaked, never reused.
 *
 * Prototype (gts3lwifi-mainline, secure video step 1).
 */
#include <linux/dma-buf.h>
#include <linux/dma-heap.h>
#include <linux/dma-mapping.h>
#include <linux/err.h>
#include <linux/firmware/qcom/qcom_scm.h>
#include <linux/highmem.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/scatterlist.h>
#include <linux/slab.h>
#include <dt-bindings/firmware/qcom,scm.h>

#define CP_MAX_ORDER	10	/* 4 MiB chunks */

struct cp_heap {
	const char *name;
	int vmid;
	bool one_piece;	/* one contiguous chunk below 4 GiB */
};

struct cp_buffer {
	struct cp_heap *heap;
	struct sg_table sgt;
	size_t size;
};

struct cp_attachment {
	struct sg_table sgt;
};

static struct platform_device *cp_pdev;	/* cache maintenance before assigning */

static struct cp_heap cp_heaps[] = {
	/*
	 * The bitstream goes to the Widevine TrustZone app as one physical
	 * address in a 32-bit field (qseecom's modfd commands): one piece,
	 * below 4 GiB, up to 4 MiB
	 */
	{ "qcom,cp-bitstream", QCOM_SCM_VMID_CP_BITSTREAM, true },
	{ "qcom,cp-pixel", QCOM_SCM_VMID_CP_PIXEL, false },
	{ "qcom,cp-non-pixel", QCOM_SCM_VMID_CP_NON_PIXEL, false },
};

/* the first n chunks of sgt: HLOS -> vmid (to_cp) or back */
static int cp_assign(struct sg_table *sgt, unsigned int n, int vmid, bool to_cp)
{
	struct qcom_scm_vmperm perm;
	struct scatterlist *sg;
	unsigned int i;
	u64 src;
	int ret;

	for_each_sgtable_sg(sgt, sg, i) {
		if (i >= n)
			break;
		src = to_cp ? BIT(QCOM_SCM_VMID_HLOS) : BIT(vmid);
		perm.vmid = to_cp ? vmid : QCOM_SCM_VMID_HLOS;
		perm.perm = to_cp ? QCOM_SCM_PERM_RW : QCOM_SCM_PERM_RWX;
		ret = qcom_scm_assign_mem(sg_phys(sg), sg->length, &src, &perm, 1);
		if (ret)
			return to_cp ? -(int)(i + 1) : ret;	/* to_cp: how many chunks it got */
	}
	return 0;
}

static void cp_free_pages(struct sg_table *sgt)
{
	struct scatterlist *sg;
	unsigned int i;

	for_each_sgtable_sg(sgt, sg, i) {
		struct page *p = sg_page(sg);
		unsigned int k;

		/* back with HLOS: nothing of the protected content stays */
		for (k = 0; k < sg->length >> PAGE_SHIFT; k++)
			clear_highpage(p + k);
		__free_pages(p, get_order(sg->length));
	}
	sg_free_table(sgt);
}

static int cp_attach(struct dma_buf *dmabuf, struct dma_buf_attachment *att)
{
	struct cp_buffer *buf = dmabuf->priv;
	struct scatterlist *s, *d;
	struct cp_attachment *a;
	unsigned int i;
	int ret;

	a = kzalloc(sizeof(*a), GFP_KERNEL);
	if (!a)
		return -ENOMEM;
	ret = sg_alloc_table(&a->sgt, buf->sgt.orig_nents, GFP_KERNEL);
	if (ret) {
		kfree(a);
		return ret;
	}
	d = a->sgt.sgl;
	for_each_sgtable_sg(&buf->sgt, s, i) {
		sg_set_page(d, sg_page(s), s->length, 0);
		d = sg_next(d);
	}
	att->priv = a;
	return 0;
}

static void cp_detach(struct dma_buf *dmabuf, struct dma_buf_attachment *att)
{
	struct cp_attachment *a = att->priv;

	sg_free_table(&a->sgt);
	kfree(a);
}

static struct sg_table *cp_map(struct dma_buf_attachment *att, enum dma_data_direction dir)
{
	struct cp_attachment *a = att->priv;
	int ret;

	/* no cache maintenance: the CPU may not touch the memory */
	ret = dma_map_sgtable(att->dev, &a->sgt, dir, DMA_ATTR_SKIP_CPU_SYNC);
	return ret ? ERR_PTR(ret) : &a->sgt;
}

static void cp_unmap(struct dma_buf_attachment *att, struct sg_table *sgt,
		     enum dma_data_direction dir)
{
	dma_unmap_sgtable(att->dev, sgt, dir, DMA_ATTR_SKIP_CPU_SYNC);
}

static int cp_no_cpu(struct dma_buf *dmabuf, enum dma_data_direction dir)
{
	return -EPERM;
}

static int cp_no_mmap(struct dma_buf *dmabuf, struct vm_area_struct *vma)
{
	return -EPERM;
}

static int cp_no_vmap(struct dma_buf *dmabuf, struct iosys_map *map)
{
	return -EPERM;
}

static void cp_release(struct dma_buf *dmabuf)
{
	struct cp_buffer *buf = dmabuf->priv;
	int ret;

	ret = cp_assign(&buf->sgt, buf->sgt.orig_nents, buf->heap->vmid, false);
	if (ret) {
		pr_err("qcom_cp_heap: %s: TrustZone kept %zu bytes (%d): leaking them\n",
		       buf->heap->name, buf->size, ret);
		kfree(buf);
		return;
	}
	cp_free_pages(&buf->sgt);
	kfree(buf);
}

static const struct dma_buf_ops cp_buf_ops = {
	.attach = cp_attach,
	.detach = cp_detach,
	.map_dma_buf = cp_map,
	.unmap_dma_buf = cp_unmap,
	.begin_cpu_access = cp_no_cpu,
	.end_cpu_access = cp_no_cpu,
	.mmap = cp_no_mmap,
	.vmap = cp_no_vmap,
	.release = cp_release,
};

static struct dma_buf *cp_allocate(struct dma_heap *heap, unsigned long len,
				   u32 fd_flags, u64 heap_flags)
{
	struct cp_heap *ch = dma_heap_get_drvdata(heap);
	DEFINE_DMA_BUF_EXPORT_INFO(exp);
	struct page **chunks = NULL;
	unsigned int *orders = NULL;
	unsigned int n = 0, max, i;
	size_t left = PAGE_ALIGN(len);
	struct scatterlist *sg;
	struct cp_buffer *buf;
	struct dma_buf *dmabuf;
	int ret;

	if (!left || (ch->one_piece && left > (PAGE_SIZE << CP_MAX_ORDER)))
		return ERR_PTR(-EINVAL);
	max = DIV_ROUND_UP(left, PAGE_SIZE);
	buf = kzalloc(sizeof(*buf), GFP_KERNEL);
	chunks = kcalloc(max, sizeof(*chunks), GFP_KERNEL);
	orders = kcalloc(max, sizeof(*orders), GFP_KERNEL);
	if (!buf || !chunks || !orders) {
		ret = -ENOMEM;
		goto err;
	}
	buf->heap = ch;
	buf->size = left;

	/* zeroed chunks, as large as the allocator gives them */
	while (left) {
		unsigned int order = min_t(unsigned int, CP_MAX_ORDER, get_order(left));
		struct page *p;

		while ((PAGE_SIZE << order) > left && order)
			order--;
		if (ch->one_piece) {
			/* the whole buffer, one piece, below 4 GiB */
			order = get_order(left);
			p = alloc_pages(GFP_KERNEL | GFP_DMA32 | __GFP_ZERO | __GFP_NOWARN, order);
		} else {
			for (;;) {
				p = alloc_pages(GFP_KERNEL | __GFP_ZERO | __GFP_NOWARN |
						(order ? __GFP_NORETRY : 0), order);
				if (p || !order)
					break;
				order--;
			}
		}
		if (!p) {
			ret = -ENOMEM;
			goto err_pages;
		}
		chunks[n] = p;
		orders[n++] = order;
		left -= min_t(size_t, left, PAGE_SIZE << order);
	}
	ret = sg_alloc_table(&buf->sgt, n, GFP_KERNEL);
	if (ret)
		goto err_pages;
	for_each_sgtable_sg(&buf->sgt, sg, i)
		sg_set_page(sg, chunks[i], PAGE_SIZE << orders[i], 0);

	/* the zeroes written back to memory: no dirty line may be evicted later */
	ret = dma_map_sgtable(&cp_pdev->dev, &buf->sgt, DMA_TO_DEVICE, 0);
	if (ret)
		goto err_sgt;
	dma_unmap_sgtable(&cp_pdev->dev, &buf->sgt, DMA_TO_DEVICE, DMA_ATTR_SKIP_CPU_SYNC);

	ret = cp_assign(&buf->sgt, n, ch->vmid, true);
	if (ret) {
		unsigned int got = -ret - 1;

		pr_err("qcom_cp_heap: %s: assigning chunk %u of %u failed\n", ch->name, got, n);
		if (got && cp_assign(&buf->sgt, got, ch->vmid, false)) {
			pr_err("qcom_cp_heap: %s: and TrustZone kept the rest: leaking %zu bytes\n",
			       ch->name, buf->size);
			goto err_leak;
		}
		ret = -EIO;
		goto err_sgt;
	}

	pr_debug("qcom_cp_heap: %s: %zu bytes, %u piece(s), first at %pa\n", ch->name,
		 buf->size, n, &(phys_addr_t){ sg_phys(buf->sgt.sgl) });
	exp.ops = &cp_buf_ops;
	exp.size = buf->size;
	exp.flags = fd_flags;
	exp.priv = buf;
	dmabuf = dma_buf_export(&exp);
	if (IS_ERR(dmabuf)) {
		ret = PTR_ERR(dmabuf);
		if (cp_assign(&buf->sgt, n, ch->vmid, false))
			goto err_leak;
		goto err_sgt;
	}
	kfree(chunks);
	kfree(orders);
	return dmabuf;

err_sgt:
	cp_free_pages(&buf->sgt);
	n = 0;
err_pages:
	for (i = 0; i < n; i++)
		__free_pages(chunks[i], orders[i]);
err:
	kfree(buf);
	kfree(chunks);
	kfree(orders);
	return ERR_PTR(ret);
err_leak:
	kfree(buf);
	kfree(chunks);
	kfree(orders);
	return ERR_PTR(-EIO);
}

static const struct dma_heap_ops cp_heap_ops = {
	.allocate = cp_allocate,
};

static int __init cp_heap_init(void)
{
	struct dma_heap_export_info exp = { .ops = &cp_heap_ops };
	unsigned int i;
	int ret;

	if (!qcom_scm_is_available())
		return -EPROBE_DEFER;
	cp_pdev = platform_device_register_simple("qcom-cp-heap", -1, NULL, 0);
	if (IS_ERR(cp_pdev))
		return PTR_ERR(cp_pdev);
	ret = dma_coerce_mask_and_coherent(&cp_pdev->dev, DMA_BIT_MASK(64));
	if (ret)
		goto err;
	for (i = 0; i < ARRAY_SIZE(cp_heaps); i++) {
		struct dma_heap *h;

		exp.name = cp_heaps[i].name;
		exp.priv = &cp_heaps[i];
		h = dma_heap_add(&exp);
		if (IS_ERR(h)) {
			ret = PTR_ERR(h);
			goto err;	/* dma-heaps can't be removed: no unloading anyway */
		}
	}
	return 0;
err:
	platform_device_unregister(cp_pdev);
	return ret;
}
module_init(cp_heap_init);	/* no exit: dma-buf heaps can't be removed */

MODULE_DESCRIPTION("Qualcomm content-protection dma-buf heaps (hyp_assign)");
MODULE_LICENSE("GPL");
MODULE_IMPORT_NS("DMA_BUF");
MODULE_IMPORT_NS("DMA_BUF_HEAP");
