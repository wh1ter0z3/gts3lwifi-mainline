# Root for Android: KernelSU

Android from these zips (LineageOS on the open vendor and the mainline
kernel) can have root through [KernelSU](https://kernelsu.org), with SELinux
staying enforcing. It's off unless you turn it on, and Nura and the recovery
never load it.

## Turn it on

1. From the release you installed, copy `gts3-kernelsu-<kernel>.zip` to the
   microSD card. It fits that release's kernel only.
2. In OrangeFox (hold Volume Down at power-on, "orangefox" in lk2nd's menu):
   Install, choose the zip, swipe.
3. Start Android, install the KernelSU manager app named in the install
   message (the same KernelSU version, from
   [KernelSU's releases](https://github.com/tiann/KernelSU/releases)) and
   open it: it shows **Working**. Apps ask for root through it.

## Turn it off

Install `gts3-kernelsu-remove.zip` in OrangeFox. The manager app stays
installed; uninstall it in Android if you like.

## After an update

A new release's kernel needs that release's KernelSU zip: the module is
built for one kernel build. Until you install the new zip, Android starts
without root (nothing breaks).

## How it works

- KernelSU's kernel part is built as a module (`kernelsu.ko`) for exactly
  one kernel build. The zip puts it and `kernelsu.ko.kver` (that build's
  `uname -v`, and the KernelSU version) into Android's data partition, in
  `.gts3/` (`/data/.gts3/` in OrangeFox).
- gsi-init (`gsi` branch, `gsi/ramdisk/init`) loads it at every start when
  the file is there, as its last step before Android's init. KernelSU sets
  itself up for a boot only when PID 1 loads it, so `ksu-load`
  (`gsi/kernelsu/`) takes gsi-init's place: it checks that the `.kver` names
  the running kernel, resolves the module's symbols from `/proc/kallsyms`
  (as KernelSU's own `ksuinit` does: the module uses kernel data that no
  kernel exports) and loads it, then starts Android's init whatever the
  outcome.
- The kernel lists data symbols in `/proc/kallsyms` (`CONFIG_KALLSYMS_ALL`,
  patch 0251, from linux r33).

## Building the module

KernelSU's `kernel/` builds against the kernel package's own tree:
unpack and prepare the `linux-postmarketos-qcom-msm8996` APKBUILD
(`abuild unpack prepare`), then

    make ARCH=arm64 LLVM=1 modules_prepare
    make ARCH=arm64 LLVM=1 security/selinux/     # flask.h, KernelSU uses it
    make -C <kernel tree> ARCH=arm64 LLVM=1 M=<KernelSU>/kernel CONFIG_KSU=m KBUILD_MODPOST_WARN=1 modules

in the same environment the kernel package was built in (same compiler),
with KernelSU as a git checkout of a release tag (its version comes from
the commit count). Strip the debug info (`llvm-strip --strip-debug`) and
make the zips with `scripts/dualboot/twrp/mkkernelsuzip.sh`.

## Tested

SM-T820 board, LineageOS 24 on the microSD card, kernel r33, SELinux
enforcing: the manager (KernelSU v3.3.1) shows Working (LKM), its root
service runs as root in KernelSU's domain, the fingerprint and gatekeeper
services still run. The install and remove zips, run against the card's
data partition. Not tested yet: granting root to an app on a real screen,
KernelSU modules.
