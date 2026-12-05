// SPDX-License-Identifier: GPL-2.0
/*
 * Secure video, step 0: does TrustZone on the Tab S3 (msm8996) accept
 * hyp_assign (qcom_scm_assign_mem) of HLOS memory to the content-protection
 * VMIDs from a mainline kernel, and give it back? The pages are never
 * touched while assigned. Reports and refuses to stay loaded.
 */
#include <linux/module.h>
#include <linux/gfp.h>
#include <linux/mm.h>
#include <linux/firmware/qcom/qcom_scm.h>
#include <dt-bindings/firmware/qcom,scm.h>

static int order = 4;
module_param(order, int, 0);

static int probe_vmid(int vmid, int perm)
{
	struct qcom_scm_vmperm to = { .vmid = vmid, .perm = perm };
	struct qcom_scm_vmperm back = { .vmid = QCOM_SCM_VMID_HLOS, .perm = QCOM_SCM_PERM_RWX };
	u64 src = BIT(QCOM_SCM_VMID_HLOS);
	size_t sz = PAGE_SIZE << order;
	struct page *pg;
	phys_addr_t pa;
	int ret, r2;

	pg = alloc_pages(GFP_KERNEL, order);
	if (!pg)
		return -ENOMEM;
	pa = page_to_phys(pg);
	ret = qcom_scm_assign_mem(pa, sz, &src, &to, 1);
	pr_info("scmprobe: %pa+0x%zx HLOS -> vmid 0x%x perm 0x%x: %d (owners now 0x%llx)\n",
		&pa, sz, vmid, perm, ret, src);
	if (ret) {
		__free_pages(pg, order);
		return ret;
	}
	r2 = qcom_scm_assign_mem(pa, sz, &src, &back, 1);
	pr_info("scmprobe: back to HLOS: %d (owners now 0x%llx)\n", r2, src);
	if (r2) {
		pr_err("scmprobe: memory not returned, leaking it\n");
		return r2;
	}
	__free_pages(pg, order);
	return 0;
}

static int __init scmprobe_init(void)
{
	static const int vmids[] = { QCOM_SCM_VMID_CP_BITSTREAM, QCOM_SCM_VMID_CP_PIXEL,
				     QCOM_SCM_VMID_CP_NON_PIXEL };
	int i, ret;

	pr_info("scmprobe: scm available: %d\n", qcom_scm_is_available());
	for (i = 0; i < ARRAY_SIZE(vmids); i++) {
		ret = probe_vmid(vmids[i], QCOM_SCM_PERM_RW);
		if (ret)
			break;
	}
	pr_info("scmprobe: done\n");
	return -EAGAIN;	/* a probe: never stays loaded */
}
module_init(scmprobe_init);
MODULE_DESCRIPTION("hyp_assign probe for content-protection VMIDs");
MODULE_LICENSE("GPL");
