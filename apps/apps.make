#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

INCLUDES += -I$(APPSDIR) $(patsubst %,-I$(APPSDIR)/%,$(subst :, ,$(APPEXTRA)))
SRC += $(call preprocess, $(APPSDIR)/SOURCES)

# apps/features.txt is a file that (is preprocessed and) lists named features
# based on defines in the config-*.h files. The named features will be passed
# to genlang and thus (translated) phrases can be used based on those names.
# button.h is included for the HAS_BUTTON_HOLD define.
#
# Kludge: depends on config.o which only depends on config-*.h to have config.h
# changes trigger a genlang re-run
#

ifneq (,$(USE_LTO))
$(BUILDDIR)/apps/features: PPCFLAGS += -DUSE_LTO
endif

$(BUILDDIR)/apps/features: $(APPSDIR)/features.txt  $(BUILDDIR)/firmware/common/config.o
	$(SILENT)mkdir -p $(BUILDDIR)/apps
	$(SILENT)mkdir -p $(BUILDDIR)/lang
	$(call PRINTS,PP $(<F))
	$(SILENT)$(CC) $(PPCFLAGS) \
                 -E -P -imacros "config.h" -imacros "button.h" -x c $< | \
		grep -v "^#" | grep -v "^ *$$" > $(BUILDDIR)/apps/features; \
	echo "FLASH_LANGUAGE_OFFSET FLASH_LANGUAGE_SIZE FLASH_LANGUAGE_ADDR" | \
	$(CC) $(PPCFLAGS) -E -P -imacros "config.h" -x c - | \
		grep -v "^ *$$" > $(BUILDDIR)/apps/flash-language; \

# genlang keeps the English IDs it gives .lng files in english.list and
# reuses them while that is newer than english.lang: other features need
# new IDs (the YP3, the SL6806 players and the Lark players only; other
# targets build as upstream's).
$(BUILDDIR)/apps/genlang-features:  $(BUILDDIR)/apps/features
	$(call PRINTS,GEN $(subst $(BUILDDIR)/,,$@))tr \\n : < $< > $@
ifneq ($(filter yp3 yp3access yp3t28m ts17 ts28 yp4 m7 d30,$(MODELNAME)),)
	$(SILENT)rm -f $(BUILDDIR)/apps/lang/english.list
endif

ifneq ($(filter yp3 yp3access yp3t28m ts17 ts28 yp4 m7 d30,$(MODELNAME)),)
# Modules reach core structs (mp3entry, user_settings, ...) by pointer, so a
# layout change need not change the API size. With HAVE_EXACT_MODULE_API the
# core and every module link in a hash of the core's view of the module API
# (plugin.h, which includes codecs.h); the loaders reject other values. Only
# rewritten when the hash changes, so modules relink only then.
MODULE_BUILD_ID_LDS := $(BUILDDIR)/module_build_id.lds
$(MODULE_BUILD_ID_LDS): $(BUILDDIR)/apps/plugin.o
	$(call preprocess2file,$(APPSDIR)/plugin.h,$@.i,)
	$(SILENT)echo "module_build_id = 0x$$(cksum < $@.i | \
		awk '{printf "%08x", $$1}');" > $@_; rm $@.i
	$(SILENT)if cmp -s $@_ $@; then rm $@_; \
		else echo "GEN $(@F)"; mv $@_ $@; fi
$(BUILDDIR)/ram.link $(BUILDDIR)/apps/plugins/plugin.link \
$(BUILDDIR)/apps/plugins/overlay_ref.link \
$(BUILDDIR)/lib/rbcodec/codecs/codec.link: $(MODULE_BUILD_ID_LDS)
CLEANOBJS += $(MODULE_BUILD_ID_LDS)
endif

ifneq ($(filter yp3 yp3t28m yp4 m7 d30,$(MODELNAME)),)
# These functions are copied to RAM (recorder/row_code.h): they may take
# addresses outside (FAR()), but a direct branch or load there, of the
# compiler's own too, would miss from the copy
ROW_CODE_OBJS := $(addprefix $(BUILDDIR)/apps/recorder/,jpeg_load.o resize.o)
ROW_CODE_CHECKED := $(BUILDDIR)/apps/recorder/row_code.checked
$(ROW_CODE_CHECKED): $(ROW_CODE_OBJS)
	$(SILENT)for o in $^; do \
		if $(OC:%objcopy=%objdump) -r -j .text.row_code -j .text.scaler_code $$o | \
			grep R_ARM_ | grep -v 'R_ARM_ABS32 '; then \
			echo "$$o: the code to copy needs FAR() for these"; exit 1; \
		fi; \
	done; touch $@
$(BUILDDIR)/ram.link: $(ROW_CODE_CHECKED)
CLEANOBJS += $(ROW_CODE_CHECKED)
endif

ASMDEFS_SRC += $(APPSDIR)/core_asmdefs.c
