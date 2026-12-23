# SPDX-License-Identifier: GPL-2.0-only
obj-$(CONFIG_OPLUS_NANDSWAP) += nandswap_core.o
obj-$(CONFIG_OPLUS_HEALTHINFO) += healthinfo.o
obj-$(CONFIG_OPLUS_DEVINFO) += devinfo.o
obj-$(CONFIG_OPLUS_SCHED_ASSIST) += sched_assist.o
obj-$(CONFIG_OPLUS_JANK_INFO) += jank_info.o
obj-$(CONFIG_OPLUS_THEIA) += theia.o
obj-$(CONFIG_OPLUS_AFS_CONFIG) += afs_config.o
obj-$(CONFIG_OPLUS_SHELL_TEMP) += horae_temp.o
obj-$(CONFIG_OPLUS_CHARGER_COMPAT) += charger_compat.o
obj-$(CONFIG_MEIZU_COMPAT) += meizu_compat.o

# Minimal compatibility nodes (touchpanel, display, oplus_chg, ...)
obj-$(CONFIG_OPLUS_COMPAT)			+= oplus_compat.o
oplus_compat-y					:= common.o
oplus_compat-$(CONFIG_OPLUS_COMPAT_PROJECT)	+= project.o
oplus_compat-$(CONFIG_OPLUS_COMPAT_TOUCHPANEL)	+= touchpanel.o
oplus_compat-$(CONFIG_OPLUS_COMPAT_DISPLAY)	+= display.o
oplus_compat-$(CONFIG_OPLUS_COMPAT_CHG)		+= chg.o
oplus_compat-$(CONFIG_OPLUS_COMPAT_SCHED)	+= sched.o
