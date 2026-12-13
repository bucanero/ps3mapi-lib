#---------------------------------------------------------------------------------
# companion: the VSH plugin half of the vshcompanion example (made from
# PSL1GHT's templates/vsh-plugin).  `make' builds
#   companion.sprx   the signed, padded plugin that the program loads
#   companion.prx    the module before signing
# Needs a PSL1GHT with PRX support (prxgen, lv2-prx.ld, libvsh) and ps3mapi-lib's
# plugin library (`make plugin-lib' at the top; ../Makefile does it).
#---------------------------------------------------------------------------------
.SUFFIXES:
ifeq ($(strip $(PSL1GHT)),)
$(error "Please set PSL1GHT in your environment. export PSL1GHT=<path>")
endif

include $(PSL1GHT)/ppu_rules

TARGET		:=	companion
BUILD		:=	build
SOURCES		:=	source
INCLUDES	:=	../include

# ps3mapi-lib's top folder (headers, libps3mapi_vshlink_plugin.a)
ROOT		?=	$(abspath $(CURDIR)/../../..)

CFLAGS		=	-O2 -Wall -mcpu=cell $(MACHDEP) $(INCLUDE) -I$(ROOT)/include
CXXFLAGS	=	$(CFLAGS)
ASFLAGS		=	$(MACHDEP) $(INCLUDE)

# -nostdlib: no newlib, no libgcc unless listed in LIBS, no start files.
LDFLAGS		=	$(MACHDEP) -nostdlib -Wl,-Map,$(notdir $@).map

# vshlink's server, lv2 calls, the XMB's exports (libvsh: stdc, vshmain,
# vshtask), then libgcc
LIBS		:=	-L$(ROOT) -lps3mapi_vshlink_plugin -llv2 -lvsh -lgcc

# HEN/Cobra load a VSH plugin only if the file is at least as long as its SCE
# header says (header + ELF size); a signed module is shorter, so pad it.
SPRX_FLAGS	:=	--pad

LIBDIRS		:=

ifneq ($(BUILD),$(notdir $(CURDIR)))

export OUTPUT	:=	$(CURDIR)/$(TARGET)
export ROOT
export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR	:=	$(CURDIR)/$(BUILD)
export BUILDDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))

export LD	:=	$(CC)

export OFILES	:=	$(CFILES:.c=.o)

export INCLUDE	:=	$(foreach dir,$(INCLUDES), -I$(CURDIR)/$(dir)) \
					$(LIBPSL1GHT_INC) \
					-I$(CURDIR)/$(BUILD)

export LIBPATHS	:=	$(LIBPSL1GHT_LIB)

.PHONY: $(BUILD) clean

$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

clean:
	@echo clean ...
	@rm -fr $(BUILD) $(OUTPUT).prx $(OUTPUT).prx.elf $(OUTPUT).sprx

else

DEPENDS	:=	$(OFILES:.o=.d)

all: $(OUTPUT).sprx

$(OUTPUT).prx: $(OFILES) $(ROOT)/libps3mapi_vshlink_plugin.a

-include $(DEPENDS)

endif
