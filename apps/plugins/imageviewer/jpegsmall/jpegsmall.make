#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#

JPEGSMALLSRCDIR := $(IMGVSRCDIR)/jpegsmall
JPEGSMALLBUILDDIR := $(IMGVBUILDDIR)/jpegsmall


JPEGSMALL_SRC := $(call preprocess, $(JPEGSMALLSRCDIR)/SOURCES)
JPEGSMALL_OBJ := $(call c2obj, $(JPEGSMALL_SRC)) $(SMALL_PICTURES_OBJ)

OTHER_SRC += $(JPEGSMALL_SRC)

ROCKS += $(JPEGSMALLBUILDDIR)/jpegsmall.ovl

$(JPEGSMALLBUILDDIR)/jpegsmall.refmap: $(JPEGSMALL_OBJ)
$(JPEGSMALLBUILDDIR)/jpegsmall.link: $(PLUGIN_LDS) $(JPEGSMALLBUILDDIR)/jpegsmall.refmap
$(JPEGSMALLBUILDDIR)/jpegsmall.ovl: $(JPEGSMALL_OBJ)


$(JPEGSMALLBUILDDIR)/%.o: $(JPEGSMALLSRCDIR)/%.c $(JPEGSMALLSRCDIR)/jpegsmall.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(IMGDECFLAGS) -c $< -o $@
