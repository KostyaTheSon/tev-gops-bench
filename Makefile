ifeq ($(strip $(DEVKITPRO)),)
$(error "Set DEVKITPRO first")
endif
export DEVKITPPC := $(DEVKITPRO)/devkitPPC
include $(DEVKITPPC)/wii_rules
export LD := $(CXX)

TARGET := tev_gops_bench
BUILD := build
SOURCES := source
CFLAGS = -O3 -ffast-math -flto -Wall $(MACHDEP) -I$(CURDIR)/source -I$(LIBOGC_INC)
CXXFLAGS = $(CFLAGS) -std=c++17 -fno-rtti -fno-exceptions
LDFLAGS = -O3 -flto $(MACHDEP)
LIBS := -lwiiuse -lbte -logc -lm

ifneq ($(INTREE),1)
export OUTPUT := $(CURDIR)/$(TARGET)
export DEPSDIR := $(CURDIR)/$(BUILD)
export VPATH := $(CURDIR)/source
export OFILES := main.o
export LIBPATHS := -L$(LIBOGC_LIB)
export TOPMAKE := $(CURDIR)/Makefile
.PHONY: all $(BUILD) clean
.PHONY: all $(BUILD) clean
all: $(TARGET).dol
$(TARGET).dol: $(BUILD)
	@elf2dol $(TARGET).elf $(TARGET).dol
$(BUILD):
	@mkdir -p $@ && $(MAKE) --no-print-directory INTREE=1 -C $(BUILD) -f $(TOPMAKE) $(OUTPUT).elf
clean:
	@rm -rf $(BUILD) $(TARGET).elf $(TARGET).dol
else
all: $(OUTPUT).elf
$(OUTPUT).elf: $(OFILES)
endif
