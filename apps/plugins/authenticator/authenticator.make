#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

AUTHENTICATORSRCDIR := $(APPSDIR)/plugins/authenticator
AUTHENTICATORBUILDDIR := $(BUILDDIR)/apps/plugins/authenticator

ROCKS += $(AUTHENTICATORBUILDDIR)/otp.rock

AUTHENTICATOR_SRC := $(call preprocess, $(AUTHENTICATORSRCDIR)/SOURCES)
AUTHENTICATOR_OBJ := $(call c2obj, $(AUTHENTICATOR_SRC))

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(AUTHENTICATOR_SRC)

$(AUTHENTICATORBUILDDIR)/otp.rock: $(AUTHENTICATOR_OBJ)

$(AUTHENTICATORBUILDDIR)/%.o: $(AUTHENTICATORSRCDIR)/%.c $(AUTHENTICATORSRCDIR)/authenticator.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@

# the scanner: an overlay, on players with a camera
SCAN_SRC := $(abspath $(call preprocess, $(AUTHENTICATORSRCDIR)/scan/SOURCES))
ifneq ($(strip $(SCAN_SRC)),)

OTHER_SRC += $(SCAN_SRC)
include $(APPSDIR)/plugins/lib/overlay.make
$(eval $(call overlay_rules,$(AUTHENTICATORBUILDDIR)/scan/otp,$(call c2obj, $(SCAN_SRC))))

endif
