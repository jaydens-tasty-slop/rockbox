# The codepage tables as a header, for unicode.c with HAVE_XIP_CODEPAGE_TABLES.
# On its own because warble compiles unicode.c without firmware.make.
$(BUILDDIR)/codepage-xip.h: $(TOOLSDIR)/codepages $(TOOLSDIR)/mkcodepage_xip.py
	$(call PRINTS,GEN codepage-xip.h)python3 $(TOOLSDIR)/mkcodepage_xip.py $(TOOLSDIR)/codepages $@
