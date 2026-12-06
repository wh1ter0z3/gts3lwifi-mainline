// SPDX-License-Identifier: GPL-2.0
/*
 * Secure video, gate 3 check: what TrustZone does with the content of a
 * page that goes from a content-protection VMID back to HLOS. A page gets
 * a pattern, is written back from the caches and assigned to CP_PIXEL;
 * then (a) moved back to HLOS, (b) shared as {CP_PIXEL RW, HLOS R},
 * (c) assigned {HLOS RW, CP_PIXEL RW} from the start. The page is read
 * only where TrustZone said yes. Reports and refuses to stay loaded.
 */
#include <linux/module.h>
#include <linux/delay.h>
#include <linux/dma-mapping.h>
#include <linux/gfp.h>
#include <linux/highmem.h>
#include <linux/mm.h>
#include <linux/platform_device.h>
#include <linux/firmware/qcom/qcom_scm.h>
#include <dt-bindings/firmware/qcom,scm.h>

static struct platform_device *pdev;
static int cases = 1;
module_param(cases, int, 0);

static struct page *pattern_page(dma_addr_t *da)
{
	struct page *pg = alloc_page(GFP_KERNEL);
	u8 *p;
	int i;

	if (!pg)
		return NULL;
	p = kmap_local_page(pg);
	for (i = 0; i < PAGE_SIZE; i++)
		p[i] = (i * 7 + 3) & 0xff;
	kunmap_local(p);
	*da = dma_map_page(&pdev->dev, pg, 0, PAGE_SIZE, DMA_BIDIRECTIONAL);
	return pg;
}

/* invalidate, then count bytes still holding the pattern */
static int check(struct page *pg, dma_addr_t da)
{
	u8 *p;
	int i, same = 0;

	dma_unmap_page(&pdev->dev, da, PAGE_SIZE, DMA_FROM_DEVICE);
	p = kmap_local_page(pg);
	for (i = 0; i < PAGE_SIZE; i++)
		same += READ_ONCE(p[i]) == ((i * 7 + 3) & 0xff);
	kunmap_local(p);
	return same;
}

static int give_back(struct page *pg, u64 *src)
{
	struct qcom_scm_vmperm hlos = { QCOM_SCM_VMID_HLOS, QCOM_SCM_PERM_RWX };
	int ret = qcom_scm_assign_mem(page_to_phys(pg), PAGE_SIZE, src, &hlos, 1);

	if (ret)
		pr_err("scmprobe3: page stays with TrustZone (%d): leaking it\n", ret);
	return ret;
}

static void case_a(void)
{
	struct qcom_scm_vmperm px = { QCOM_SCM_VMID_CP_PIXEL, QCOM_SCM_PERM_RW };
	u64 src = BIT(QCOM_SCM_VMID_HLOS);
	dma_addr_t da;
	struct page *pg = pattern_page(&da);
	int ret;

	ret = qcom_scm_assign_mem(page_to_phys(pg), PAGE_SIZE, &src, &px, 1);
	pr_info("scmprobe3 a: HLOS -> PIXEL: %d\n", ret);
	msleep(500);
	if (ret)
		return;
	ret = give_back(pg, &src);
	pr_info("scmprobe3 a: PIXEL -> HLOS: %d\n", ret);
	msleep(500);
	if (ret)
		return;
	pr_info("scmprobe3 a: back with HLOS, pattern bytes left: %d of %lu\n", check(pg, da), PAGE_SIZE);
	msleep(500);
	msleep(500);
	__free_page(pg);
}

static void case_b(void)
{
	struct qcom_scm_vmperm px = { QCOM_SCM_VMID_CP_PIXEL, QCOM_SCM_PERM_RW };
	struct qcom_scm_vmperm sh[] = {
		{ QCOM_SCM_VMID_CP_PIXEL, QCOM_SCM_PERM_RW },
		{ QCOM_SCM_VMID_HLOS, QCOM_SCM_PERM_READ },
	};
	u64 src = BIT(QCOM_SCM_VMID_HLOS);
	dma_addr_t da;
	struct page *pg = pattern_page(&da);
	int ret;

	ret = qcom_scm_assign_mem(page_to_phys(pg), PAGE_SIZE, &src, &px, 1);
	pr_info("scmprobe3 b: HLOS -> PIXEL: %d\n", ret);
	msleep(500);
	if (ret)
		return;
	ret = qcom_scm_assign_mem(page_to_phys(pg), PAGE_SIZE, &src, sh, ARRAY_SIZE(sh));
	pr_info("scmprobe3 b: PIXEL -> {PIXEL RW, HLOS R}: %d (owners 0x%llx)\n", ret, src);
	msleep(500);
	if (!ret)
		pr_info("scmprobe3 b: shared, pattern bytes: %d of %lu\n", check(pg, da), PAGE_SIZE);
	else
		dma_unmap_page(&pdev->dev, da, PAGE_SIZE, DMA_FROM_DEVICE);
	if (give_back(pg, &src))
		return;
	__free_page(pg);
}

static void case_c(void)
{
	struct qcom_scm_vmperm sh[] = {
		{ QCOM_SCM_VMID_HLOS, QCOM_SCM_PERM_RW },
		{ QCOM_SCM_VMID_CP_PIXEL, QCOM_SCM_PERM_RW },
	};
	u64 src = BIT(QCOM_SCM_VMID_HLOS);
	dma_addr_t da;
	struct page *pg = pattern_page(&da);
	int ret;

	ret = qcom_scm_assign_mem(page_to_phys(pg), PAGE_SIZE, &src, sh, ARRAY_SIZE(sh));
	pr_info("scmprobe3 c: HLOS -> {HLOS RW, PIXEL RW}: %d (owners 0x%llx)\n", ret, src);
	msleep(500);
	if (!ret)
		pr_info("scmprobe3 c: shared, pattern bytes: %d of %lu\n", check(pg, da), PAGE_SIZE);
	else
		dma_unmap_page(&pdev->dev, da, PAGE_SIZE, DMA_FROM_DEVICE);
	if (!ret && give_back(pg, &src))
		return;
	__free_page(pg);
}

static int __init scmprobe3_init(void)
{
	pdev = platform_device_register_simple("scmprobe3", -1, NULL, 0);
	if (IS_ERR(pdev))
		return PTR_ERR(pdev);
	dma_coerce_mask_and_coherent(&pdev->dev, DMA_BIT_MASK(64));
	if (cases & 1)
		case_a();
	if (cases & 2)
		case_b();
	if (cases & 4)
		case_c();
	platform_device_unregister(pdev);
	return -EAGAIN;
}
module_init(scmprobe3_init);
MODULE_DESCRIPTION("content-protection unassign probe");
MODULE_LICENSE("GPL");
