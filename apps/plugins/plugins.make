#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

# single-file plugins:
is_app_build =
ifdef APP_TYPE
ifneq ($(APP_TYPE),sdl-sim)
    is_app_build = yes
endif
endif

# Let's enable all plugins for the 3ds target
ifeq ($(APP_TYPE),3ds-homebrew)
    is_app_build =
endif

ifneq ($(SELECTED_PLUGINS_SRC),DEFAULT)
PLUGINS_SRC = $(SELECTED_PLUGINS_SRC)
else
ifdef is_app_build
PLUGINS_SRC = $(call preprocess, $(APPSDIR)/plugins/SOURCES.app_build)
else
PLUGINS_SRC = $(call preprocess, $(APPSDIR)/plugins/SOURCES)
endif
endif # if SELECTED_PLUGINS_SRC
OTHER_SRC += $(PLUGINS_SRC)
ROCKS1 := $(PLUGINS_SRC:.c=.rock)
ROCKS1 := $(call full_path_subst,$(ROOTDIR)/%,$(BUILDDIR)/%,$(ROCKS1))

ROCKS := $(ROCKS1)

ROCKS1 := $(ROCKS1:%.lua=)

# libplugin.a
PLUGINLIB := $(BUILDDIR)/apps/plugins/libplugin.a
PLUGINLIB_SRC = $(call preprocess, $(APPSDIR)/plugins/lib/SOURCES)
OTHER_SRC += $(PLUGINLIB_SRC)

PLUGINLIB_OBJ := $(PLUGINLIB_SRC:.c=.o)
PLUGINLIB_OBJ := $(PLUGINLIB_OBJ:.S=.o)
PLUGINLIB_OBJ := $(call full_path_subst,$(ROOTDIR)/%,$(BUILDDIR)/%,$(PLUGINLIB_OBJ))

ifdef USE_LTO
# We do NOT want LTO on the GCC support file.
$(BUILDDIR)/apps/plugins/lib/gcc-support.o: PLUGINFLAGS += -fno-lto
$(BUILDDIR)/apps/plugins/plugin_crt0.o: PLUGINFLAGS += -fno-lto
$(BUILDDIR)/apps/plugins/libpanel/gcc-support.o: PLUGINFLAGS += -fno-lto
$(BUILDDIR)/apps/plugins/libpanel/plugin_crt0.o: PLUGINFLAGS += -fno-lto
endif

### build data / rules
ifndef APP_TYPE
CONFIGFILE := $(FIRMDIR)/export/config/$(MODELNAME).h
PLUGIN_LDS := $(APPSDIR)/plugins/plugin.lds
PLUGINLINK_LDS := $(BUILDDIR)/apps/plugins/plugin.link
OVERLAYREF_LDS := $(BUILDDIR)/apps/plugins/overlay_ref.link
endif
OTHER_SRC += $(ROOTDIR)/apps/plugins/plugin_crt0.c

# each plugin's name and icons, on the end of its .rock
PLUGIN_INFO_FILES :=
ifneq ($(shell echo HAVE_PLUGIN_INFO | \
         $(CC) $(PPCFLAGS) -E -P -x c -include config.h -),HAVE_PLUGIN_INFO)
PLUGIN_INFO_FILES := $(APPSDIR)/plugins/PLUGIN_INFO \
	$(APPSDIR)/plugins/CATEGORIES $(wildcard $(APPSDIR)/plugins/icons/*.bmp) $(TOOLSDIR)/pluginfo.pl
$(eval objcopy_rock = $(value objcopy_plugin))
objcopy_plugin = $(objcopy_rock) && perl $(TOOLSDIR)/pluginfo.pl \
	$(APPSDIR)/plugins $(2)
endif
PLUGIN_CRT0 := $(BUILDDIR)/apps/plugins/plugin_crt0.o
# multifile plugins (subdirs):
ifneq ($(SELECTED_PLUGINS_SUBDIRS),DEFAULT)
PLUGINSUBDIRS := $(SELECTED_PLUGINS_SUBDIRS)
else
ifdef is_app_build
PLUGINSUBDIRS := $(call preprocess, $(APPSDIR)/plugins/SUBDIRS.app_build)
else
PLUGINSUBDIRS := $(call preprocess, $(APPSDIR)/plugins/SUBDIRS)
endif
endif # if SELECTED_PLUGINS_SUBDIRS

PLUGIN_LIBS := $(PLUGINLIB) $(PLUGINBITMAPLIB) $(SETJMPLIB) $(FIXEDPOINTLIB)

# include <dir>.make from each subdir (yay!)
$(foreach dir,$(PLUGINSUBDIRS),$(eval include $(dir)/$(notdir $(dir)).make))

ifneq ($(shell echo HAVE_MODERN_PLUGINS | \
         $(CC) $(PPCFLAGS) -E -P -x c -include config.h -),HAVE_MODERN_PLUGINS)
include $(APPSDIR)/plugins/lib/ui/texts.make
else ifneq ($(shell echo HAVE_ROCKTRACK | \
         $(CC) $(PPCFLAGS) -E -P -x c -include config.h -),HAVE_ROCKTRACK)
PLUGIN_TEXTS_ONLY_ENGLISH := yes
include $(APPSDIR)/plugins/lib/ui/texts.make
endif

OTHER_INC += -I$(APPSDIR)/plugins -I$(APPSDIR)/plugins/lib

# special compile flags for plugins:
PLUGINFLAGS = -I$(APPSDIR)/plugins -DPLUGIN $(CFLAGS)

# On a panel with round corners plugins have a smaller screen (config.h): those
# in FULL_PANEL are built for the whole panel, with a libplugin.a for it too
PANEL_ROCKS :=
ifneq ($(shell echo HAVE_PLUGIN_CANVAS | \
         $(CC) $(PPCFLAGS) -E -P -x c -include config.h -),HAVE_PLUGIN_CANVAS)
PANEL_DIR := $(BUILDDIR)/apps/plugins
PANEL_NAMES := $(notdir $(call preprocess, $(APPSDIR)/plugins/FULL_PANEL))
PANEL_ROCKS := $(filter $(foreach n,$(PANEL_NAMES),$(PANEL_DIR)/$(n)/% \
	$(PANEL_DIR)/$(n).rock),$(ROCKS))
PANELLIB := $(PANEL_DIR)/libpanel/libplugin.a
PANEL_CRT0 := $(PANEL_DIR)/libpanel/plugin_crt0.o
# generated and assembler ones are the same for both
PANELLIB_REST := $(filter %_helper.o,$(PLUGINLIB_OBJ)) \
	$(filter $(PLUGINLIB_OBJ),$(call c2obj,$(filter %.S,$(PLUGINLIB_SRC))))
PANELLIB_OBJ := $(patsubst $(PANEL_DIR)/lib/%,$(PANEL_DIR)/libpanel/%, \
	$(filter-out $(PANELLIB_REST),$(PLUGINLIB_OBJ)))
PANEL_LIBS := $(subst $(PLUGINLIB),$(PANELLIB),$(PLUGIN_LIBS))

# private: libpanel's objects depend on lib's, which are not for the whole panel
$(foreach n,$(PANEL_NAMES),$(PANEL_DIR)/$(n)/%.o $(PANEL_DIR)/$(n).o) \
$(PANEL_DIR)/libpanel/%.o: private PLUGINFLAGS += -DPLUGIN_FULL_PANEL

$(PANELLIB): $(PANELLIB_OBJ) $(PANELLIB_REST)
	$(SILENT)$(shell rm -f $@)
	$(call PRINTS,AR panel $(@F))$(AR) rcs $@ $^ >/dev/null

$(PANEL_ROCKS): $(APPSDIR)/plugin.h $(PLUGINLINK_LDS) $(PANEL_LIBS) \
	$(PANEL_CRT0) $(PLUGIN_INFO_FILES)

$(PANEL_CRT0): $(APPSDIR)/plugins/plugin_crt0.c $(PLUGIN_CRT0)
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC panel $(subst $(ROOTDIR)/,,$<))$(CC) $(PLUGINFLAGS) -c $< -o $@
endif

# single-file plugins depend on their respective .o
$(ROCKS1): $(BUILDDIR)/%.rock: $(BUILDDIR)/%.o

# dependency for all plugins
$(filter-out $(PANEL_ROCKS),$(ROCKS)): $(APPSDIR)/plugin.h $(PLUGINLINK_LDS) $(PLUGIN_LIBS) $(PLUGIN_CRT0) \
	$(PLUGIN_INFO_FILES)

$(PLUGINLIB): $(PLUGINLIB_OBJ)
	$(SILENT)$(shell rm -f $@)
	$(call PRINTS,AR $(@F))$(AR) rcs $@ $^ >/dev/null

$(PLUGINLINK_LDS): $(PLUGIN_LDS) $(CONFIGFILE)
	$(call PRINTS,PP $(@F))
	$(shell mkdir -p $(dir $@))
	$(call preprocess2file,$<,$@,-DPLUGIN)

$(OVERLAYREF_LDS): $(PLUGIN_LDS)
	$(call PRINTS,PP $(@F))
	$(shell mkdir -p $(dir $@))
	$(call preprocess2file,$<,$@,-DPLUGIN -DOVERLAY_OFFSET=0)

$(BUILDDIR)/credits.raw credits.raw: $(DOCSDIR)/CREDITS
	$(call PRINTS,Create credits.raw)perl $(APPSDIR)/plugins/credits.pl < $< > $(BUILDDIR)/$(@F)

$(BUILDDIR)/apps/plugins/open_plugins.opx:
	$(call PRINTS,MK open_plugins.opx) touch $< $(BUILDDIR)/apps/plugins/open_plugins.opx

$(BUILDDIR)/apps/plugins/open_plugins.rock: $(BUILDDIR)/apps/plugins/open_plugins.opx

# special dependencies
$(BUILDDIR)/apps/plugins/wav2wv.rock: $(RBCODEC_BLD)/codecs/libwavpack.a $(PLUGIN_LIBS)
# it includes plugin.h only as a plugin, which make dep doesn't see
$(BUILDDIR)/apps/plugins/lib/small_inflate.o: $(BUILDDIR)/sysfont.h $(BUILDDIR)/lang_enum.h

# Do not use '-ffunction-sections' and '-fdata-sections' when compiling sdl-sim
ifeq ($(findstring sdl-sim, $(APP_TYPE)), sdl-sim)
    PLUGINLIBFLAGS = $(PLUGINFLAGS)
else
    PLUGINLIBFLAGS = $(PLUGINFLAGS) -ffunction-sections -fdata-sections
endif

ROOT_PLUGINSLIB_DIR := $(ROOTDIR)/apps/plugins/lib
BUILD_PLUGINSLIB_DIR := $(BUILDDIR)/apps/plugins/lib

# action_helper #
ACTION_REQ := $(addprefix $(ROOT_PLUGINSLIB_DIR)/,action_helper.pl action_helper.h) \
				$(BUILD_PLUGINSLIB_DIR)/pluginlib_actions.o

# special rule for generating and compiling action_helper
$(BUILD_PLUGINSLIB_DIR)/action_helper.o: $(ACTION_REQ)
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,GEN $(@F))$(CC) $(PLUGINFLAGS) $(INCLUDES) -E -P \
		$(ROOT_PLUGINSLIB_DIR)/pluginlib_actions.h - < /dev/null | $< > $(basename $@).c
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(ROOT_PLUGINSLIB_DIR) \
		$(PLUGINLIBFLAGS) -c $(basename $@).c -o $@

# button_helper #
BUTTON_REQ := $(addprefix $(ROOT_PLUGINSLIB_DIR)/,button_helper.pl button_helper.h) \
				$(BUILD_PLUGINSLIB_DIR)/action_helper.o

# special rule for generating and compiling button_helper
$(BUILD_PLUGINSLIB_DIR)/button_helper.o: $(BUTTON_REQ) $(ROOTDIR)/firmware/export/button.h
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,GEN $(@F))$(CC) $(PLUGINFLAGS) $(INCLUDES) -dM -E -P \
		$(addprefix -include ,button-target.h button.h) - < /dev/null | $< > $(basename $@).c
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(ROOT_PLUGINSLIB_DIR) \
		$(PLUGINLIBFLAGS) -c $(basename $@).c -o $@

# special pattern rule for compiling plugin lib (with function and data sections)
$(BUILD_PLUGINSLIB_DIR)/%.o: $(ROOT_PLUGINSLIB_DIR)/%.c
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINLIBFLAGS) -c $< -o $@

# the same for the whole panel; the other one's object has its dependencies
$(BUILDDIR)/apps/plugins/libpanel/%.o: $(ROOT_PLUGINSLIB_DIR)/%.c $(BUILD_PLUGINSLIB_DIR)/%.o
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC panel $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINLIBFLAGS) -c $< -o $@

# special pattern rule for compiling plugins with extra flags
$(BUILDDIR)/apps/plugins/%.o: $(ROOTDIR)/apps/plugins/%.c
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@

ifdef APP_TYPE
 PLUGINLDFLAGS = $(SHARED_LDFLAGS) -Wl,$(LDMAP_OPT),$*.map
 PLUGINFLAGS += $(SHARED_CFLAGS) # <-- from Makefile
else
 PLUGINLDFLAGS = -T$(PLUGINLINK_LDS) -Wl,--gc-sections -Wl,-Map,$*.map
 OVERLAYLDFLAGS = -T$(OVERLAYREF_LDS) -Wl,--gc-sections -Wl,-Map,$*.refmap $(GLOBAL_LDOPTS)
endif
PLUGINLDFLAGS += $(GLOBAL_LDOPTS)

ifdef USE_LTO
 PLUGINFLAGS += -fno-builtin -ffreestanding
 PLUGINLDFLAGS += -fno-builtin -ffreestanding
 PLUGINLDFLAGS += -e plugin_start
endif

$(BUILDDIR)/%.rock:
	$(call PRINTS,LD $(@F))$(CC) $(PLUGINFLAGS) -o $(BUILDDIR)/$*.elf \
		$(filter %.o, $^) \
		$(filter %.a, $+) \
		-lgcc $(PLUGINLDFLAGS)
	$(SILENT)$(call objcopy_plugin,$(BUILDDIR)/$*.elf,$@)

$(BUILDDIR)/apps/plugins/%.lua: $(ROOTDIR)/apps/plugins/%.lua
	$(call PRINTS,CP $(subst $(ROOTDIR)/,,$<))cp $< $(BUILDDIR)/apps/plugins/

$(BUILDDIR)/%.refmap: $(APPSDIR)/plugin.h $(OVERLAYREF_LDS) $(PLUGIN_LIBS) $(PLUGIN_CRT0)
	$(call PRINTS,LD $(@F))$(CC) $(PLUGINFLAGS) -o $(basename $@).refelf \
		$(filter %.o, $^) \
		$(filter %.a, $+) \
		-lgcc $(OVERLAYLDFLAGS)
