# Builds the Pico Cheat Parasite: picoLoader7.bin and picoLoader9_$(PICO_PLATFORM).bin.
#
# The blobs are built first, since the loaders embed them: the in-game cheat menu, its resident part, the DNS hook and
# the Wi-Fi bridge go into picoLoader7.bin, the installer goes into picoLoader9.bin.

.PHONY: all libraries blobs loader7 loader9 clean

PICO_PLATFORM ?= DSPICO

all: loader7 loader9

# libtwl defines a few registers that nds.h also defines, with the same addresses. With its headers as system headers,
# the compiler does not warn about that.
libraries:
	CFLAGS="-isystem libtwl9/include -isystem common/include" $(MAKE) -C libs/libtwl -f Makefile.arm9
	CFLAGS="-isystem libtwl7/include -isystem common/include" $(MAKE) -C libs/libtwl -f Makefile.arm7

blobs:
	$(MAKE) -f Makefile.blob NAME=cheatMenu SOURCEDIR=menu
	$(MAKE) -f Makefile.blob NAME=resident SOURCEDIR=resident
	$(MAKE) -f Makefile.blob NAME=dnsHook SOURCEDIR=dnsHook CPU="-mthumb -mcpu=arm7tdmi"
	$(MAKE) -f Makefile.wifiBridge
	$(MAKE) -f Makefile.installer

loader7: libraries blobs
	$(MAKE) -f Makefile.arm7

loader9: libraries blobs
	$(MAKE) -f Makefile.arm9 PLATFORM=$(PICO_PLATFORM)

clean:
	$(MAKE) -C libs/libtwl clean
	$(MAKE) -f Makefile.arm7 clean
	$(MAKE) -f Makefile.arm9 clean
	$(MAKE) -f Makefile.blob NAME=cheatMenu SOURCEDIR=menu clean
	$(MAKE) -f Makefile.blob NAME=resident SOURCEDIR=resident clean
	$(MAKE) -f Makefile.blob NAME=dnsHook SOURCEDIR=dnsHook clean
	$(MAKE) -f Makefile.wifiBridge clean
	$(MAKE) -f Makefile.installer clean
	rm -rf build arm7/data arm9/data
