#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#
# The players of old music formats: midi.rock from common/ and notes/ with the
# synthesizer in ../midi, mikmod.rock from common/ and modules/ with
# ../mikmod's library.

TUNESSRCDIR := $(APPSDIR)/plugins/tunes
TUNESBUILDDIR := $(BUILDDIR)/apps/plugins/tunes
TUNESMIDIDIR := $(APPSDIR)/plugins/midi
TUNESMIKMODDIR := $(APPSDIR)/plugins/mikmod

ROCKS += $(TUNESBUILDDIR)/midi.rock $(TUNESBUILDDIR)/mikmod.rock

TUNES_COMMON_SRC := $(call preprocess, $(TUNESSRCDIR)/SOURCES)
TUNES_NOTES_SRC := $(call preprocess, $(TUNESSRCDIR)/notes/SOURCES)
TUNES_MODULES_SRC := $(call preprocess, $(TUNESSRCDIR)/modules/SOURCES)

# The engines without their old screens
TUNES_SYNTH_SRC := $(addprefix $(TUNESMIDIDIR)/,guspat.c sequencer.c synth.c)
TUNES_MIKMOD_SRC := $(filter-out %/mikmod.c, \
	$(call preprocess, $(TUNESMIKMODDIR)/SOURCES))

# add source files to OTHER_SRC to get automatic dependencies
OTHER_SRC += $(TUNES_COMMON_SRC) $(TUNES_NOTES_SRC) $(TUNES_MODULES_SRC) \
	$(TUNES_SYNTH_SRC) $(TUNES_MIKMOD_SRC)

$(TUNESBUILDDIR)/midi.rock: $(call c2obj, $(TUNES_COMMON_SRC) \
	$(TUNES_NOTES_SRC) $(TUNES_SYNTH_SRC))
$(TUNESBUILDDIR)/mikmod.rock: $(call c2obj, $(TUNES_COMMON_SRC) \
	$(TUNES_MODULES_SRC) $(TUNES_MIKMOD_SRC)) $(TLSFLIB)

TUNESMIKMODFLAGS := -DMIKMOD_STATIC

$(TUNESBUILDDIR)/modules/%.o: PLUGINFLAGS += $(TUNESMIKMODFLAGS)

$(TUNESBUILDDIR)/%.o: $(TUNESSRCDIR)/%.c $(TUNESSRCDIR)/tunes.make
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) -I$(dir $<) $(PLUGINFLAGS) -c $< -o $@

$(BUILDDIR)/apps/plugins/midi/%.o: $(TUNESMIDIDIR)/%.c
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) $(PLUGINFLAGS) -O2 -c $< -o $@

# -Wno-stringop-truncation: the library cuts names on purpose
$(BUILDDIR)/apps/plugins/mikmod/%.o: $(TUNESMIKMODDIR)/%.c
	$(SILENT)mkdir -p $(dir $@)
	$(call PRINTS,CC $(subst $(ROOTDIR)/,,$<))$(CC) $(PLUGINFLAGS) $(TUNESMIKMODFLAGS) -O2 -Wno-stringop-truncation -c $< -o $@
