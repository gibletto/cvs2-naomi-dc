# Capcom vs. SNK 2 (NAOMI GD-ROM) - the game image, SNKGD_SL.BIN decrypted (same steps as build.bat);
# make us builds the US disc's (GDL-0008), make dc the Dreamcast program, 1ST_READ.BIN.
# Set SHC to the bin folder of Hitachi SHC 5.1 Release 08, SHC_5_1R01 to Release 01's (and for dc
# SHC_5_0R28 to SHC 5.0 Release 28's) and SDK_LIBS to the SDK's library folders (README.md), and put
# your disc and its PIC in rom/ (or the folder ROM_DIR names).
PYTHON ?= python
ROM_DIR ?= rom
ifndef SHC
$(error set SHC to the folder of SHC 5.1 Release 08)
endif
ifndef SDK_LIBS
$(error set SDK_LIBS to the SDK library folders, separated by ;)
endif
export SHC_LIB = $(SHC)

# Capcom's compiler options
COPTS = -cpu=sh4 -endian=little -fpu=single -round=nearest -macsave=0 -pic=0 -optimize=1 -size \
	-string=const -extra=a=400 -define=_STRICT_UNION_,__DEV_TYPE_DC__
AFLAGS = -cpu=sh4 -endian=little
# make CHEATS=1: infinite vitality and gauge for both sides and an endless clock (src/s_play.c, cheat_apply).
# The result no longer matches the shipped program byte for byte.
ifdef CHEATS
COPTS := $(COPTS),CVS2_CHEATS
endif

# the link order is cvs2.sub's and cvs2test.sub's
SRCS = $(wildcard src/*.c src/*.src)
LIBSRCS = $(wildcard src/lib/*/*.c)
LIBASMS = $(wildcard src/lib/*/*.src)
OBJS = $(patsubst src/%,build/obj/%.obj,$(basename $(SRCS))) \
	$(patsubst %,build/obj/%.obj,$(basename $(notdir $(LIBSRCS) $(LIBASMS))))
TESTSRCS = $(wildcard src/test/*.c src/test/*.src)
TESTOBJS = $(patsubst src/test/%,build/obj/test/%.obj,$(basename $(TESTSRCS)))
# what the source does not have, taken from your disc (tools/cvs2rom.py): the game's files (their
# pictures, the sound and the stages, image 0x800000 to 0x93DB8C0), and the program Sega's library
# sends to the I/O controller
DATA = build/link/data_800000.bin
US_DATA = build/linkus/data_800000.bin
IO6149 = build/orig/nla6149.h
# the tools take Windows paths (asmsh reads / as an option)
win = '$(subst /,\,$1)'

all: image

# each compile has its own folder for SHC's temporary files, so make -j works
build/obj/%.obj: src/%.c | build/obj
	@echo $<
	@mkdir -p build/tmp/$*; SHC_TMP='build\tmp\$*' "$(SHC)/shc.exe" $(call win,$<) $(COPTS) -include=include \
		-object=$(call win,$@) >$(@:.obj=.log) 2>&1; r=$$?; rm -rf build/tmp/$*; \
		grep ') : ' $(@:.obj=.log); rm -f $(@:.obj=.log); [ $$r = 0 ]

build/obj/%.obj: src/%.src | build/obj
	@echo $<
	@"$(SHC)/asmsh.exe" $(call win,$<) -object=$(call win,$@) $(AFLAGS) >$(@:.obj=.log); r=$$?; \
		grep '(E)\|(W)' $(@:.obj=.log); rm -f $(@:.obj=.log); [ $$r = 0 ]

# the compiler for a library module $1: SHC, unless its folder's file shc names an older release
# that built the library (5.1r01: the one in SHC_5_1R01), as tools/shc.py does
release = $(shell tr a-z. A-Z_ <$(dir $1)shc)
shcdir = $(if $(wildcard $(dir $1)shc),$(or $(SHC_$(call release,$1)),$(error set SHC_$(call release,$1) to the folder of SHC $(shell cat $(dir $1)shc))),$(SHC))

# a module of Sega's libraries: its source, its folder for SHC's temporary files, whether it has
# inline assembler (then it is compiled to assembler source and assembled, as Sega's makefiles did)
define LIBRARY
build/obj/$(basename $(notdir $1)).obj: $1 $(or $(wildcard $(1:.c=.options)),$(dir $1)options) $(wildcard $(dir $1)*.h) | build/obj
	@echo $$<
	@mkdir -p build/tmp/$2; SHC_TMP='build\tmp\$2' SHC_LIB='$$(call shcdir,$1)' "$$(call shcdir,$1)/shc.exe" $$(call win,$$<) $$(shell cat $(or $(wildcard $(1:.c=.options)),$(dir $1)options)) \
		-include=$$(call win,$(dir $1)),include,'build\orig' $(if $3,-code=asmcode -object='build\tmp\$2\$2.src',-object=$$(call win,$$@)) \
		>$$(@:.obj=.log) 2>&1; r=$$$$?; \
		$(if $3,[ $$$$r = 0 ] && { "$$(call shcdir,$1)/asmsh.exe" 'build\tmp\$2\$2.src' -object=$$(call win,$$@) $$(AFLAGS) >>$$(@:.obj=.log); r=$$$$?; };) \
		rm -rf build/tmp/$2; grep ') : \|(E)' $$(@:.obj=.log); rm -f $$(@:.obj=.log); [ $$$$r = 0 ]
endef
INLINEASM := $(if $(LIBSRCS),$(shell grep -l 'pragma inline_asm' $(LIBSRCS)))
$(foreach s,$(LIBSRCS),$(eval $(call LIBRARY,$s,$(basename $(notdir $s)),$(filter $s,$(INLINEASM)))))

# Sega's assembler modules
vpath %.src $(sort $(dir $(LIBASMS)))
build/obj/%.obj: %.src | build/obj
	@echo $<
	@"$(SHC)/asmsh.exe" $(call win,$<) -object=$(call win,$@) $(AFLAGS) >$(@:.obj=.log); r=$$?; \
		grep '(E)\|(W)' $(@:.obj=.log); rm -f $(@:.obj=.log); [ $$r = 0 ]

# the test program's own modules (src/test)
build/obj/test/%.obj: src/test/%.c | build/obj/test
	@echo $<
	@mkdir -p build/tmp/test_$*; SHC_TMP='build\tmp\test_$*' "$(SHC)/shc.exe" $(call win,$<) $(COPTS) \
		-include='src\test',include -object=$(call win,$@) >$(@:.obj=.log) 2>&1; r=$$?; rm -rf build/tmp/test_$*; \
		grep ') : ' $(@:.obj=.log); rm -f $(@:.obj=.log); [ $$r = 0 ]

build/obj/test/%.obj: src/test/%.src | build/obj/test
	@echo $<
	@"$(SHC)/asmsh.exe" $(call win,$<) -object=$(call win,$@) $(AFLAGS) >$(@:.obj=.log); r=$$?; \
		grep '(E)\|(W)' $(@:.obj=.log); rm -f $(@:.obj=.log); [ $$r = 0 ]

$(DATA):
	$(PYTHON) tools/cvs2rom.py $(ROM_DIR) build

# the fighters' data (data/*.c): each file is a part of a fighter's pack, linked alone at 0 (its
# tables hold offsets from its own start); tools/chrpack.py packs them as the image has them, at
# 0x240000. $1 is the source, $2 the folder, $3 the name and $4 the options.
datatmp = build/tmp/$(subst /,_,$1)_$2
databin = mkdir -p $(call datatmp,$2,$3); SHC_TMP=$(call win,$(call datatmp,$2,$3)) "$(SHC)/shc.exe" $(call win,$1) $4 \
	-include=include -object=$(call win,build/$2/$3.obj) >build/$2/$3.log 2>&1; r=$$?; rm -rf $(call datatmp,$2,$3); \
	grep ') : ' build/$2/$3.log; [ $$r = 0 ] && \
	printf 'input $3.obj\r\noutput $3.abs\r\nelf\r\nform a\r\nstart C(0)\r\nexit\r\n' >build/$2/$3.sub && \
	cd build/$2 && "$(SHC)/lnk.exe" -subcommand=$3.sub >$3.log 2>&1 && rm -f $3.bin && \
	"$(SHC)/elf2bin.exe" $3.abs $3.bin >$3.log 2>&1 && rm -f $3.log $3.sub
DATASRCS = $(wildcard data/*.c)
DATABINS = $(patsubst data/%.c,build/data/%.bin,$(DATASRCS))
CHARDATA = build/chardata.bin

build/data/%.bin: data/%.c $(wildcard include/*.h) | build/data
	@echo $<
	@$(call databin,$<,data,$*,$(COPTS))

$(CHARDATA): $(DATABINS) tools/chrpack.py
	$(PYTHON) tools/chrpack.py build/data $@
# (cut from the US disc for make us)
$(IO6149): $(if $(filter us,$(MAKECMDGOALS)),$(US_DATA),$(DATA))
build/obj/nlam.obj: $(IO6149)

# shc writes no dependency lists, so a header change rebuilds everything
$(OBJS) $(TESTOBJS): $(wildcard include/*.h)
$(TESTOBJS): $(wildcard src/test/*.h)

build/obj build/obj/test build/data:
	mkdir -p $@

# the libraries the links take modules from: build/sdk/N has those of the Nth folder of SDK_LIBS
build/sdk/libs: cvs2.sub cvs2test.sub
	@n=0; printf '%s\n' '$(SDK_LIBS)' | tr ';' '\n' | while read -r d; do n=$$((n + 1)); mkdir -p build/sdk/$$n; \
		for f in $$(grep -oh "sdk.$$n.[a-z0-9_]*[.][a-z]*" cvs2.sub cvs2test.sub | sort -u | sed 's/sdk.[0-9]*.//'); do \
			cp "$$d/$$f" build/sdk/$$n/ || exit 1; done; done
	@touch $@

build/cvs2.abs: $(OBJS) build/sdk/libs cvs2.sub
	"$(SHC)/lnk.exe" -subcommand=cvs2.sub >build/lnk.log 2>&1; r=$$?; grep '^[*][*]' build/lnk.log; [ $$r = 0 ]

build/cvs2test.abs: $(OBJS) $(TESTOBJS) build/sdk/libs cvs2test.sub
	"$(SHC)/lnk.exe" -subcommand=cvs2test.sub >build/lnktest.log 2>&1; r=$$?; grep '^[*][*]' build/lnktest.log; [ $$r = 0 ]

# the head and the main program from 0C020000 (image 0), and the test program from 0C020000
# (image 0x200000), to the end of their data: between sections the fill is elf2bin's 0xFF
ELF2BIN = "$(SHC)/elf2bin.exe"
build/cvs2.bin: build/cvs2.abs
	rm -f $@; cd build && $(ELF2BIN) -b ff -s 0C020000 cvs2.abs cvs2.bin >cvs2.log 2>&1

build/cvs2test.bin: build/cvs2test.abs
	rm -f $@; cd build && $(ELF2BIN) -b ff -s 0C020000 cvs2test.abs cvs2test.bin >cvs2test.log 2>&1

# 0xFF fill to length, cut from a link of nothing else
build/fill.abs: Makefile | build/obj
	printf "          .SECTION  FILL,DATA,ALIGN=4\r\n          .DATAB.B  H'500000,H'FF\r\n          .END\r\n" >build/fill.src
	printf 'input fill.obj\r\noutput fill.abs\r\nelf\r\nform a\r\nstart FILL(0)\r\nexit\r\n' >build/fill.sub
	cd build && "$(SHC)/asmsh.exe" fill.src -object=fill.obj $(AFLAGS) >fill.log && "$(SHC)/lnk.exe" -subcommand=fill.sub >>fill.log

# the 0xFF between the fighters' data and the game's files (image 0x310000 to 0x800000), and after
# the files to the image's end (0x93DB8C0 to 0x9800000)
build/gap.bin: build/fill.abs
	rm -f $@; cd build && $(ELF2BIN) -s 0 -e 4F0000 fill.abs gap.bin >>fill.log 2>&1
build/end.bin: build/fill.abs
	rm -f $@; cd build && $(ELF2BIN) -s 0 -e 424740 fill.abs end.bin >>fill.log 2>&1

# SNKGD_SL.BIN: the head and the main program, 0xFF up to 0x200000 (the main program's load is
# 0x200000 bytes from 0x1000, so its last 0x1000 are the test program's first), the test program
# and 0xFF to 0x240000, the fighters' data (from data/), 0xFF to 0x800000, the game's files (cut from
# your image) and 0xFF to the end
IMAGE = build/SNKGD_SL.BIN
IMAGE_SHA1 = 27186663ebae9e8c7206327ba012296b63c29568
MAIN_SHA1 = c3a46a43f54d3002ffd1cf7b33774e874d90d1fb
TEST_SHA1 = a12c0ea32ef417ed241ae96e3a903014ad43df05

$(IMAGE): build/cvs2.bin build/cvs2test.bin build/fill.abs $(CHARDATA) build/gap.bin $(DATA) build/end.bin
	cd build && rm -f fill.bin tail.bin && \
		$(ELF2BIN) -s 0 -e $$(printf %X $$((0x200000 - $$(wc -c <cvs2.bin)))) fill.abs fill.bin >>fill.log 2>&1 && \
		$(ELF2BIN) -s 0 -e $$(printf %X $$((0x40000 - $$(wc -c <cvs2test.bin)))) fill.abs tail.bin >>fill.log 2>&1
	cat build/cvs2.bin build/fill.bin build/cvs2test.bin build/tail.bin $(CHARDATA) build/gap.bin $(DATA) build/end.bin >$@

# $1 is $3 if its SHA-1 is $2
check = echo "$2 *$1" | sha1sum -c - >/dev/null 2>&1 && echo "$1 is $3: SHA-1 $2" || { echo "$1 is not $3"; exit 1; }

# the two programs and the image are checked, and the image is encrypted again with the PIC's key,
# which gives SNKGD_SL.BIN as the GD-ROM has it (tools/cvs2rom.py checks it)
image: $(IMAGE)
	@$(call check,build/cvs2.bin,$(MAIN_SHA1),the arcade's head and main program)
	@$(call check,build/cvs2test.bin,$(TEST_SHA1),the arcade's test program)
	@$(call check,$(IMAGE),$(IMAGE_SHA1),the arcade's)
	@$(PYTHON) tools/cvs2rom.py --encrypt $(ROM_DIR) $(IMAGE) build/gdrom/SNKGD_SL.BIN

# The US disc's image, GDL-0008 (make us): Capcom's modules compiled with TARGET_US (build/obj/us),
# Sega's the arcade's, linked by cvs2us.sub; the test program is the arcade's, the fighters' data
# data/*.c with TARGET_US, the rest your US disc's (gdl-0008.chd in ROM_DIR, with the same PIC as
# 317-5078-com.pic or in cvs2.zip)
USOPTS = $(COPTS),TARGET_US
US_IMAGE = build/us/SNKGD_SL.BIN
US_IMAGE_SHA1 = 1258fc29838da2b7d1202474df2e71be9615350f
US_MAIN_SHA1 = 8d14c4f59472643b65b5d519a8efee73e2e5c0e2
US_DATABINS = $(patsubst data/%.c,build/data/us/%.bin,$(DATASRCS))
US_CHARDATA = build/us/chardata.bin
USOBJS = $(patsubst src/%,build/obj/us/%.obj,$(basename $(SRCS))) \
	$(patsubst %,build/obj/%.obj,$(basename $(notdir $(LIBSRCS) $(LIBASMS))))

build/obj/us/%.obj: src/%.c | build/obj/us
	@echo $<
	@mkdir -p build/tmp/us_$*; SHC_TMP='build\tmp\us_$*' "$(SHC)/shc.exe" $(call win,$<) $(USOPTS) -include=include \
		-object=$(call win,$@) >$(@:.obj=.log) 2>&1; r=$$?; rm -rf build/tmp/us_$*; \
		grep ') : ' $(@:.obj=.log); rm -f $(@:.obj=.log); [ $$r = 0 ]

build/obj/us/%.obj: src/%.src | build/obj/us
	@echo $<
	@"$(SHC)/asmsh.exe" $(call win,$<) -object=$(call win,$@) $(AFLAGS) -define=TARGET_US=1 >$(@:.obj=.log); r=$$?; \
		grep '(E)\|(W)' $(@:.obj=.log); rm -f $(@:.obj=.log); [ $$r = 0 ]

$(USOBJS): $(wildcard include/*.h)

build/obj/us build/data/us:
	mkdir -p $@

build/data/us/%.bin: data/%.c $(wildcard include/*.h) | build/data/us
	@echo $<
	@$(call databin,$<,data/us,$*,$(USOPTS))

$(US_CHARDATA): $(US_DATABINS) tools/chrpack.py
	mkdir -p build/us; $(PYTHON) tools/chrpack.py build/data/us $@

$(US_DATA):
	$(PYTHON) tools/cvs2rom.py --us $(ROM_DIR) build

build/sdk/uslibs: cvs2us.sub
	@n=0; printf '%s\n' '$(SDK_LIBS)' | tr ';' '\n' | while read -r d; do n=$$((n + 1)); mkdir -p build/sdk/$$n; \
		for f in $$(grep -oh "sdk.$$n.[a-z0-9_]*[.][a-z]*" cvs2us.sub | sort -u | sed 's/sdk.[0-9]*.//'); do \
			cp "$$d/$$f" build/sdk/$$n/ || exit 1; done; done
	@touch $@

build/cvs2us.abs: $(USOBJS) build/sdk/uslibs cvs2us.sub
	"$(SHC)/lnk.exe" -subcommand=cvs2us.sub >build/lnkus.log 2>&1; r=$$?; grep '^[*][*]' build/lnkus.log; [ $$r = 0 ]

build/cvs2us.bin: build/cvs2us.abs
	rm -f $@; cd build && $(ELF2BIN) -b ff -s 0C020000 cvs2us.abs cvs2us.bin >cvs2us.log 2>&1

$(US_IMAGE): build/cvs2us.bin build/cvs2test.bin build/fill.abs $(US_CHARDATA) build/gap.bin $(US_DATA) build/end.bin
	mkdir -p build/us; cd build && rm -f us/fill.bin us/tail.bin && \
		$(ELF2BIN) -s 0 -e $$(printf %X $$((0x200000 - $$(wc -c <cvs2us.bin)))) fill.abs us/fill.bin >>fill.log 2>&1 && \
		$(ELF2BIN) -s 0 -e $$(printf %X $$((0x40000 - $$(wc -c <cvs2test.bin)))) fill.abs us/tail.bin >>fill.log 2>&1
	cat build/cvs2us.bin build/us/fill.bin build/cvs2test.bin build/us/tail.bin $(US_CHARDATA) build/gap.bin $(US_DATA) build/end.bin >$@

us: $(US_IMAGE)
	@$(call check,build/cvs2us.bin,$(US_MAIN_SHA1),the US disc's head and main program)
	@$(call check,build/cvs2test.bin,$(TEST_SHA1),the arcade's test program)
	@$(call check,$(US_IMAGE),$(US_IMAGE_SHA1),the US disc's)
	@$(PYTHON) tools/cvs2rom.py --us --encrypt $(ROM_DIR) $(US_IMAGE) build/us/gdrom/SNKGD_SL.BIN

# The Dreamcast program, 1ST_READ.BIN of the Japanese disc (make dc). SDK_LIBS has five more folders
# (README.md). Each object that cvs2dc.sub links is compiled from the first of src/dc, src, src/dc/lib and src/lib that has it:
# Capcom's with TARGET_DC defined, Sega's (and the start-up's, which has its own options) with theirs.
comma = ,
DCOPTS = $(COPTS),TARGET_DC
DC_SHA1 = 9ffd21399fdf3dfcdacaddfc1bb6e0dc9cfc28a8
DCNAMES = $(shell tr -d '\r' <cvs2dc.sub | sed -n 's/^input build.obj.dc.\(.*\)\.obj$$/\1/p')
DCOBJS = $(patsubst %,build/obj/dc/%.obj,$(DCNAMES))
dcsrc = $(firstword $(wildcard src/dc/$1.c src/dc/$1.src src/$1.c src/$1.src src/dc/lib/*/$1.c \
	src/dc/lib/*/$1.cpp src/dc/lib/*/$1.src src/lib/*/$1.c src/lib/*/$1.src $(call libsrc,$1)))
# LIBRARY_NAME: a library's module with the name of one of Capcom's (tools/shc.py)
libsrc = $(foreach l,$(firstword $(subst _, ,$1)),src/dc/lib/$l/$(1:$l_%=%).c src/lib/$l/$(1:$l_%=%).c)
# a module's own options, its folder's, or else its library's in src/lib
dcopts = $(or $(wildcard $(basename $1).options),$(wildcard $(dir $1)options),src/lib/$(notdir $(patsubst %/,%,$(dir $1)))/options)
sega = $(filter src/lib/% src/dc/lib/%,$1)$(wildcard $(basename $1).options)

define DCMODULE
build/obj/dc/$1.obj: $2 $(if $(filter %.c %.cpp,$2),$(wildcard include/*.h $(dir $2)*.h)) | build/obj/dc
	@echo $2
ifneq ($(filter %.src,$2),)
	@"$$(SHC)/asmsh.exe" $$(call win,$2) -object='build\obj\dc\$1.obj' $$(AFLAGS) >build/obj/dc/$1.log; r=$$$$?; \
		grep '(E)\|(W)' build/obj/dc/$1.log; rm -f build/obj/dc/$1.log; [ $$$$r = 0 ]
else ifneq ($(filter %.cpp,$2),)
	@# a C++ module (Sega's modem library), by the release's shcpp.exe: its command line is too short
	@# for the options, so they go in a subcommand file
	@mkdir -p build/tmp/dc_$1; printf '%s\n' '$$(shell cat $(call dcopts,$2)) -include=$(subst /,\,$(dir $2)),include -object=build\obj\dc\$1.obj' \
		>build/tmp/dc_$1/options.sub; SHCPP_TMP='build\tmp\dc_$1' SHCPP_LIB='$$(call shcdir,$2)' "$$(call shcdir,$2)/shcpp.exe" \
		$$(call win,$2) -subcommand='build\tmp\dc_$1\options.sub' >build/obj/dc/$1.log 2>&1; r=$$$$?; \
		rm -rf build/tmp/dc_$1; grep ') : \|(E)' build/obj/dc/$1.log; rm -f build/obj/dc/$1.log; [ $$$$r = 0 ]
else ifneq ($(call sega,$2),)
	@mkdir -p build/tmp/dc_$1; SHC_TMP='build\tmp\dc_$1' SHC_LIB='$$(call shcdir,$2)' "$$(call shcdir,$2)/shc.exe" $$(call win,$2) $$(shell cat $(call dcopts,$2)) \
		-include=$$(call win,$(dir $2)),include \
		$(if $(shell grep -l 'pragma inline_asm' $2),-code=asmcode -object='build\tmp\dc_$1\$1.src',-object='build\obj\dc\$1.obj') \
		>build/obj/dc/$1.log 2>&1; r=$$$$?; \
		$(if $(shell grep -l 'pragma inline_asm' $2),[ $$$$r = 0 ] && { "$$(call shcdir,$2)/asmsh.exe" 'build\tmp\dc_$1\$1.src' -object='build\obj\dc\$1.obj' $$(AFLAGS) >>build/obj/dc/$1.log; r=$$$$?; };) \
		rm -rf build/tmp/dc_$1; grep ') : \|(E)' build/obj/dc/$1.log; rm -f build/obj/dc/$1.log; [ $$$$r = 0 ]
else
	@mkdir -p build/tmp/dc_$1; SHC_TMP='build\tmp\dc_$1' "$$(SHC)/shc.exe" $$(call win,$2) $$(DCOPTS) \
		-include=$(if $(filter src/dc/%,$2),'src\dc'$$(comma)include,include$$(comma)'src\dc') -object='build\obj\dc\$1.obj' >build/obj/dc/$1.log 2>&1; \
		r=$$$$?; rm -rf build/tmp/dc_$1; grep ') : ' build/obj/dc/$1.log; rm -f build/obj/dc/$1.log; [ $$$$r = 0 ]
endif
endef
ifneq ($(filter dc build/1ST_READ.BIN build/cvs2dc.%,$(MAKECMDGOALS)),)
$(foreach n,$(DCNAMES),$(eval $(call DCMODULE,$n,$(call dcsrc,$n))))
endif

build/obj/dc:
	mkdir -p $@

# the libraries the Dreamcast link takes, as build/sdk/libs has the arcade's
build/sdk/dclibs: cvs2dc.sub
	@n=0; printf '%s\n' '$(SDK_LIBS)' | tr ';' '\n' | while read -r d; do n=$$((n + 1)); mkdir -p build/sdk/$$n; \
		for f in $$(grep -oh "sdk.$$n.[a-z0-9_]*[.][a-z]*" cvs2dc.sub | sort -u | sed 's/sdk.[0-9]*.//'); do \
			cp "$$d/$$f" build/sdk/$$n/ || exit 1; done; done
	@touch $@

build/cvs2dc.abs: $(DCOBJS) build/sdk/dclibs cvs2dc.sub
	"$(SHC)/lnk.exe" -subcommand=cvs2dc.sub >build/lnkdc.log 2>&1; r=$$?; grep '^[*][*]' build/lnkdc.log; [ $$r = 0 ]

# from 8C010000 to the end of DSG; the Dreamcast's gaps are 0
build/1ST_READ.BIN: build/cvs2dc.abs
	rm -f $@; cd build && $(ELF2BIN) -b 00 -s 8C010000 cvs2dc.abs 1ST_READ.BIN >cvs2dc.log 2>&1

dc: build/1ST_READ.BIN
	@echo "$(DC_SHA1) *build/1ST_READ.BIN" | sha1sum -c - >/dev/null 2>&1 \
		&& echo "build/1ST_READ.BIN is the disc's: SHA-1 $(DC_SHA1)" \
		|| { echo "build/1ST_READ.BIN is not the disc's"; exit 1; }

clean:
	rm -rf build/obj build/tmp build/data build/chardata.bin build/sdk/libs build/sdk/dclibs build/sdk/uslibs build/cvs2.* build/cvs2test.* \
		build/cvs2dc.* build/cvs2us.* build/fill.* build/tail.bin build/gap.bin build/end.bin build/lnk*.log $(IMAGE) build/gdrom build/1ST_READ.BIN \
		build/us

.PHONY: all image us dc clean
