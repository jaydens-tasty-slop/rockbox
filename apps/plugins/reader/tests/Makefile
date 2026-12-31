# The Reader's engine, tested on a PC. Not part of the plugin.
#
#     make -C apps/plugins/reader/tests test
#     make -C apps/plugins/reader/tests fuzz SECONDS=600 BOOKS=folder TEXTS=folder
#
# The tests make their own books, in a temporary folder. BOOKS (.epub) and
# TEXTS (.txt, .md) are optional: real files that can't be in the repository.
SECONDS := 300
BOOKS :=
TEXTS :=

test:
	python3 run.py --quick

fuzz:
	python3 run.py --seconds $(SECONDS) $(if $(BOOKS),--books "$(BOOKS)") $(if $(TEXTS),--texts "$(TEXTS)")

.PHONY: test fuzz
