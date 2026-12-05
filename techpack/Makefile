# SPDX-License-Identifier: GPL-2.0-only
# vendor drivers that are normally external modules, built in for oscar
ifeq ($(CONFIG_ARCH_BLAIR),y)
export DISPLAY_BUILTIN := y
obj-y += display/
export KGSL_BUILTIN := y
export KERNEL_SRC := $(srctree)
obj-y += graphics/
export SSG_BUILTIN := y
obj-y += securemsm/
export DSP_BUILTIN := y
obj-y += dsp/
obj-y += audio/
export WLAN_BUILTIN := y
obj-y += wlan/platform/
obj-y += wlan/qcacld-3.0/
export BT_BUILTIN := y
obj-y += bt/
export NFC_BUILTIN := y
obj-y += nfc/
# stock 6.1 msm_video (hardware video codec)
export VIDEO_BUILTIN := y
obj-y += video/
export CAMERA_BUILTIN := y
obj-y += camera/
# stock 6.1 IPA (modem data hardware)
obj-y += dataipa/rmnet_mem/
obj-y += dataipa/drivers/platform/msm/
# rmnet data links for the modem (from datarmnet)
obj-y += datarmnet/core/
endif
