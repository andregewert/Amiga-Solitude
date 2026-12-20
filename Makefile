# Solitude - solitaire games for the Workbench
# Cross build with bebbo's amiga-gcc (m68k-amigaos-gcc) and NDK 3.2.

PREFIX  ?= /opt/amiga
CC      := $(PREFIX)/bin/m68k-amigaos-gcc
STRIP   := $(PREFIX)/bin/m68k-amigaos-strip
CPU     ?= -m68000
B       := build
O       := bin

# shared tools (git submodule): catalogs, charcheck, docs
DEVKIT  := amiga-devkit
ifeq ($(wildcard $(DEVKIT)/make/charcheck.mk),)
$(error $(DEVKIT) is missing: git submodule update --init)
endif
CATCOMP := $(DEVKIT)/tools/catcomp.py

CFLAGS  := $(CPU) -Os -noixemul -fno-common -Wall -Wextra -Wno-unused-parameter \
           -Wno-pointer-sign -Isrc

# portable modules (also in the host test) and the Amiga ones
CORE    := rules game layout
AMIGA   := main view cardset backdrop colorwin numberwin settings locale stats help sound
OBJS    := $(addprefix $(B)/,$(addsuffix .o,$(CORE) $(AMIGA)))
HEADERS := $(wildcard src/*.h)

# translations: catalogs/<language>.ct -> bin/Catalogs/<language>/Solitude.catalog
LANGUAGES := $(basename $(notdir $(wildcard catalogs/*.ct)))
CATALOGS  := $(foreach l,$(LANGUAGES),$(O)/Catalogs/$(l)/Solitude.catalog)

# rule files, card sets and sound effects next to the program
RULES   := $(patsubst rules/%,$(O)/Rules/%,$(wildcard rules/*.rules))
CARDS   := $(patsubst cards/%,$(O)/Cards/%,$(wildcard cards/*.iff))
SOUNDS  := $(patsubst sounds/%,$(O)/Sounds/%,$(wildcard sounds/*.8svx))
BACKDROPS := $(patsubst backdrops/%,$(O)/Backdrops/%,$(wildcard backdrops/*.iff))

all: charcheck $(O)/Solitude $(O)/Solitude.info $(O)/Solitude.guide $(CATALOGS) $(RULES) $(CARDS) $(SOUNDS) $(BACKDROPS)

# the built-in strings; src/strings.h is in git, so building needs no
# Python as long as catalogs/Solitude.cd is not changed
src/strings.h: catalogs/Solitude.cd $(CATCOMP)
	python3 $(CATCOMP) header $< $@

$(O)/Catalogs/%/Solitude.catalog: catalogs/%.ct catalogs/Solitude.cd $(CATCOMP)
	@mkdir -p $(dir $@)
	python3 $(CATCOMP) catalog catalogs/Solitude.cd $< $@

$(B)/%.o: src/%.c $(HEADERS)
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -c $< -o $@

$(O)/Solitude: $(OBJS)
	@mkdir -p $(O)
	$(CC) $(CPU) -noixemul -Wl,-u,___stkinit -o $@.debug $(OBJS)
	$(STRIP) -o $@ $@.debug

$(O)/Solitude.info: tools/mkicon.py masonicons/Solitude/Solitude.info
	@mkdir -p $(O)
	python3 tools/mkicon.py $(O)/Solitude

$(O)/Solitude.guide: guide/Solitude.guide
	@mkdir -p $(O)
	cp $< $@

$(O)/Rules/%: rules/%
	@mkdir -p $(dir $@)
	cp $< $@

$(O)/Cards/%: cards/%
	@mkdir -p $(dir $@)
	cp $< $@

$(O)/Sounds/%: sounds/%
	@mkdir -p $(dir $@)
	cp $< $@

$(O)/Backdrops/%: backdrops/%
	@mkdir -p $(dir $@)
	cp $< $@

# the card sets are in git; "make cards" draws them again, "make classic"
# builds Classic.iff from Byron Knoll's cards (download, rsvg-convert, Pillow)
cards:
	python3 tools/mkcards.py cards --preview

classic:
	python3 tools/importcards.py cards --preview

# the sound effects are in git; "make sounds" synthesises them again (WAV
# copies to listen to in build/sounds)
sounds:
	python3 tools/mksounds.py sounds --wav $(B)/sounds

# the table pictures are in git; "make backdrops" draws them again (PNG
# previews in build/backdrops)
backdrops:
	python3 tools/mkbackdrop.py backdrops
	python3 tools/mkbackdrop.py $(B)/backdrops --preview

# Amiga sources and texts must be ISO-8859-1 (amiga-devkit/make/charcheck.mk).
# Not checked: README*.md, CLAUDE.md, TECHNICAL.md, tools/*.py (UTF-8).
LATIN1  := $(wildcard src/*.c src/*.h catalogs/* rules/* guide/* test/*.c package/* LICENSE Makefile)
include $(DEVKIT)/make/charcheck.mk

# host test of the portable modules (rules, engines, layout)
test/hosttest: test/hosttest.c $(addprefix src/,$(addsuffix .c,$(CORE))) src/rules.h src/game.h src/layout.h
	cc -g -Wall -Wextra -fsanitize=address,undefined -Isrc -o $@ test/hosttest.c \
		$(addprefix src/,$(addsuffix .c,$(CORE)))

check: test/hosttest
	./test/hosttest rules/*.rules

# documentation comments (Doxygen), fails on warnings
include $(DEVKIT)/make/docs.mk
$(eval $(call DOXYGEN_DOCS,docs,Solitude,1.0,src test,$(B)/docs))

# Aminet archive dist/Solitude.lha (tools/mkdist.py)
dist: all
	python3 tools/mkdist.py

clean:
	rm -rf $(B) $(O) dist test/hosttest

.PHONY: all clean check cards classic sounds backdrops dist
