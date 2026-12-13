#---------------------------------------------------------------------------------
# vshcompanion: ps3mapi-lib's full vshlink example (README.md).
#
#   make pkg    everything: ps3mapi-lib and its plugin library, the plugin
#               (plugin/), this program, and the installable package
#               vshcompanion.pkg (EBOOT.BIN, and companion.sprx in USRDIR)
#   make        the same without the package
#   make clean
#
# Needs a PSL1GHT with PRX support (to build the plugin) and a console with
# Cobra/Mamba/HEN (to load it).
#---------------------------------------------------------------------------------
.SUFFIXES:
ifeq ($(strip $(PSL1GHT)),)
$(error "Please set PSL1GHT in your environment. export PSL1GHT=<path>")
endif

include $(PSL1GHT)/ppu_rules

TARGET		:=	$(notdir $(CURDIR))
BUILD		:=	build
SOURCES		:=	source
DATA		:=	data
INCLUDES	:=	include

TITLE		:=	VSH companion - ps3mapi-lib example
# plugin/source/main.c writes its log in this title's folder
APPID		:=	VSHCMP001
CONTENTID	:=	UP0001-$(APPID)_00-0000000000000000

# ps3mapi-lib's top folder (headers, libps3mapi.a)
ROOT		?=	$(abspath $(CURDIR)/../..)

CFLAGS		=	-O2 -Wall -mcpu=cell $(MACHDEP) $(INCLUDE)
CXXFLAGS	=	$(CFLAGS)

LDFLAGS		=	$(MACHDEP) -Wl,-Map,$(notdir $@).map

# ps3mapi-lib (vshlink), then video, pads and lv2
LIBS	:=	-lps3mapi -lrsx -lgcm_sys -lio -lsysutil -lrt -llv2

ifneq ($(BUILD),$(notdir $(CURDIR)))

export OUTPUT	:=	$(CURDIR)/$(TARGET)
export PLUGINDIR	:=	$(CURDIR)/plugin
export PKGFILES	:=	$(CURDIR)/pkgfiles
export ROOT

export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) \
					$(foreach dir,$(DATA),$(CURDIR)/$(dir))

export DEPSDIR	:=	$(CURDIR)/$(BUILD)

export BUILDDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
BINFILES	:=	$(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*)))

export LD	:=	$(CC)

export OFILES	:=	$(addsuffix .o,$(BINFILES)) $(CFILES:.c=.o)

export INCLUDE	:=	$(foreach dir,$(INCLUDES), -I$(CURDIR)/$(dir)) \
					-I$(ROOT)/include \
					$(LIBPSL1GHT_INC) \
					-I$(CURDIR)/$(BUILD)

export LIBPATHS	:=	-L$(ROOT) $(LIBPSL1GHT_LIB)

.PHONY: $(BUILD) lib plugin pkg clean run

# ps3mapi-lib's libraries, then the plugin, then this program; the plugin goes
# next to the program, which loads it from its own folder.
$(BUILD): plugin
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile
	@cp -f $(PLUGINDIR)/companion.sprx $(CURDIR)/
	@mkdir -p $(PKGFILES)/USRDIR
	@cp -f $(PLUGINDIR)/companion.sprx $(PKGFILES)/USRDIR/

lib:
	@$(MAKE) --no-print-directory -C $(ROOT)
	@$(MAKE) --no-print-directory -C $(ROOT) plugin-lib

plugin: lib
	@$(MAKE) --no-print-directory -C $(PLUGINDIR)

# Installable package: EBOOT.BIN plus companion.sprx in USRDIR.
pkg: $(BUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile $(OUTPUT).pkg

clean:
	@echo clean ...
	@rm -fr $(BUILD) $(OUTPUT).elf $(OUTPUT).self $(OUTPUT).fake.self \
		$(CURDIR)/companion.sprx $(PKGFILES) $(OUTPUT).pkg $(OUTPUT).gnpdrm.pkg
	@$(MAKE) --no-print-directory -C $(PLUGINDIR) clean

run:
	ps3load $(OUTPUT).self

else

DEPENDS	:=	$(OFILES:.o=.d)

$(OUTPUT).self: $(OUTPUT).elf
$(OUTPUT).elf:	$(OFILES) $(ROOT)/libps3mapi.a

%.bin.o	:	%.bin
	@echo $(notdir $<)
	@$(bin2o)

-include $(DEPENDS)

endif
