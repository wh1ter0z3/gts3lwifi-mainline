// SPDX-License-Identifier: GPL-2.0
/*
 * Secure video, step 0b: TrustZone's content-protection layout for Venus
 * (TZBSP_MEM_PROTECT_VIDEO_VAR), with the values the stock msm8996 kernel
 * uses (msm8996-vidc.dtsi: venus_ns from 0x70800000, sec_non_pixel
 * 0x01000000 + 0x24800000). Reports and refuses to stay loaded.
 */
#include <linux/module.h>
#include <linux/firmware/qcom/qcom_scm.h>

static unsigned int cp_size = 0x70800000;
module_param(cp_size, uint, 0);

static int __init scmprobe2_init(void)
{
	int ret = qcom_scm_mem_protect_video_var(0, cp_size, 0x01000000, 0x24800000);

	pr_info("scmprobe2: mem_protect_video_var(0, 0x%x, 0x1000000, 0x24800000): %d\n", cp_size, ret);
	return -EAGAIN;
}
module_init(scmprobe2_init);
MODULE_DESCRIPTION("TZBSP_MEM_PROTECT_VIDEO_VAR probe");
MODULE_LICENSE("GPL");
