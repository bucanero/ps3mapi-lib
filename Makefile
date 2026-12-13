#---------------------------------------------------------------------------------
# Clear the implicit built in rules
#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

ifeq ($(strip $(PSL1GHT)),)
$(error "Please set PSL1GHT in your environment. export PSL1GHT=<path>")
endif

include	$(PSL1GHT)/ppu_rules



#---------------------------------------------------------------------------------
ifeq ($(strip $(PLATFORM)),)
#---------------------------------------------------------------------------------
export BASEDIR		:= $(CURDIR)
export DEPS			:= $(BASEDIR)/deps
export LIBS			:= $(BASEDIR)/lib

#---------------------------------------------------------------------------------
else
#---------------------------------------------------------------------------------

export LIBDIR		:= $(LIBS)/$(PLATFORM)
export DEPSDIR		:= $(DEPS)/$(PLATFORM)

#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------

TARGET		:=	libps3mapi
BUILD		:=	build
SOURCE		:=	source
INCLUDE		:=	include
DATA		:=	data
LIBS		:=	 

MACHDEP		:= -DBIGENDIAN 
CFLAGS		+= -O2 -Wall -mcpu=cell $(MACHDEP) -fno-strict-aliasing $(INCLUDES)

LD			:=	ppu-ld

ifneq ($(BUILD),$(notdir $(CURDIR)))

export OUTPUT	:=	$(CURDIR)/$(TARGET)
export VPATH	:=	$(foreach dir,$(SOURCE),$(CURDIR)/$(dir)) \
					$(foreach dir,$(DATA),$(CURDIR)/$(dir))
export BUILDDIR	:=	$(CURDIR)/$(BUILD)
export DEPSDIR	:=	$(BUILDDIR)

CFILES		:= $(foreach dir,$(SOURCE),$(notdir $(wildcard $(dir)/*.c)))
CXXFILES	:= $(foreach dir,$(SOURCE),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES		:= $(foreach dir,$(SOURCE),$(notdir $(wildcard $(dir)/*.S)))
BINFILES	:= $(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.bin)))


export OFILES	:=	$(CFILES:.c=.o) \
					$(CXXFILES:.cpp=.o) \
					$(SFILES:.S=.o) \
					$(BINFILES:.bin=.bin.o)

export BINFILES	:=	$(BINFILES:.bin=.bin.h)

export INCLUDES	=	$(foreach dir,$(INCLUDE),-I$(CURDIR)/$(dir)) \
					-I$(CURDIR)/$(BUILD) -I$(PSL1GHT)/ppu/include -I$(PORTLIBS)/include

.PHONY: $(BUILD) install clean shader plugin-lib

$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@make --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

# vshlink, plugin side (docs/VSHLINK.md): a separate library for VSH plugins,
# which link -nostdlib against PSL1GHT's libvsh.
PLUGIN_BUILD	:=	build_plugin
PLUGIN_CFLAGS	:=	-O2 -Wall -mcpu=cell -ffunction-sections -fdata-sections \
					-I$(CURDIR)/include -I$(PSL1GHT)/ppu/include

plugin-lib:
	@[ -d $(PLUGIN_BUILD) ] || mkdir -p $(PLUGIN_BUILD)
	@for f in plugin/*.c; do echo $$f; \
		$(CC) $(PLUGIN_CFLAGS) -c $$f -o $(PLUGIN_BUILD)/$$(basename $$f .c).o || exit 1; done
	@$(AR) rcs libps3mapi_vshlink_plugin.a $(PLUGIN_BUILD)/*.o

install: $(BUILD) plugin-lib
	@echo Copying...
	@cp include/ps3mapi_ps3_lib.h $(PORTLIBS)/include/ps3mapi.h
	@cp include/ps3mapi_vshlink.h include/vshlink_proto.h include/vshlink_plugin.h $(PORTLIBS)/include/
	@cp *.a $(PORTLIBS)/lib
	@echo Done!

clean:
	@echo Clean...
	@rm -rf $(BUILD) $(PLUGIN_BUILD) $(OUTPUT).elf $(OUTPUT).self $(OUTPUT).a libps3mapi_vshlink_plugin.a

else

DEPENDS	:= $(OFILES:.o=.d)

$(OUTPUT).a: $(OFILES)
$(OFILES): $(BINFILES) $(VCGFILES) $(VSAFILES)

-include $(DEPENDS)

endif
