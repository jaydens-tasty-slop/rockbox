#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#
# $(eval $(call overlay_rules,PATH,OBJECTS)): how to link the overlay PATH.ovl
# (lib/overlay.h). No plugin of the same PATH: both would have a PATH.elf.

ifndef APP_TYPE
define overlay_rules
ROCKS += $(1).ovl

$(1).refmap: $(2)

$(1).link: $$(PLUGIN_LDS) $(1).refmap
	$$(call PRINTS,PP $$(@F))$$(call preprocess2file,$$<,$$@,-DPLUGIN -DOVERLAY_OFFSET=$$(shell \
		$$(TOOLSDIR)/ovl_offset.pl $(1).refelf))

$(1).ovl: $(2) $(1).link
	$$(SILENT)$$(CC) $$(PLUGINFLAGS) -o $(1).elf \
		$$(filter %.o, $$^) \
		$$(filter %.a, $$+) \
		-lgcc -T$(1).link -Wl,--gc-sections -Wl,-Map,$(1).map $$(GLOBAL_LDOPTS)
	$$(call PRINTS,LD $$(@F))$$(call objcopy_plugin,$(1).elf,$$@)
endef
else
define overlay_rules
ROCKS += $(1).ovl

$(1).ovl: $(2)
	$$(SILENT)$$(CC) $$(PLUGINFLAGS) -o $(1).elf \
		$$(filter %.o, $$^) \
		$$(filter %.a, $$+) \
		-lgcc $$(SHARED_LDFLAGS) -Wl,$$(LDMAP_OPT),$(1).map $$(GLOBAL_LDOPTS)
	$$(call PRINTS,LD $$(@F))$$(call objcopy_plugin,$(1).elf,$$@)
endef
endif
