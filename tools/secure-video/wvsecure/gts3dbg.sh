#!/system/bin/sh
# test only (secure video gate 2), run as root by /odm/etc/init/gts3-dbg.rc
L=/data/local/tmp/gts3dbg.log
{
	date
	grep -q '^qcom_cp_heap ' /proc/modules || insmod /data/local/tmp/qcom_cp_heap.ko
	echo "insmod: $?"
	chmod 0666 /dev/dma_heap/qcom,cp-bitstream /dev/dma_heap/qcom,cp-pixel /dev/dma_heap/qcom,cp-non-pixel
	ls -lZ /dev/dma_heap/
	echo 8 > /proc/sys/kernel/printk
	echo 'module qcom_cp_heap +p' > /sys/kernel/debug/dynamic_debug/control 2>/dev/null
} > $L 2>&1
dmesg > /data/local/tmp/dmesg.txt 2>&1
chmod 0644 $L /data/local/tmp/dmesg.txt
