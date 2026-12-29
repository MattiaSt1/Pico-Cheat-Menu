#pragma once
#include <nds/ndstypes.h>

#define NDS_HEADER_UNIT_CODE_SUPPORTS_DSI_MODE      (1 << 1)
#define NDS_HEADER_TWL_FLAGS_HAS_DSI_AREA           (1 << 0)
#define NDS_HEADER_TITLE_ID_HIGH_DSIWARE            (1 << 2)

struct nds_header_ntr_t
{
    u8 gameTitle[12];
    u32 gameCode;
    u8 makerCode[2];
    u8 unitCode;
    u8 encryptionSeedSelect;
    u8 deviceCapacity;
    u8 gap15[7];
    u8 twlFlags;
    u8 flags;
    u8 softwareVersion;
    u8 flags2;
    u32 arm9RomOffset;
    u32 arm9EntryAddress;
    u32 arm9LoadAddress;
    u32 arm9Size;
    u32 arm7RomOffset;
    u32 arm7EntryAddress;
    u32 arm7LoadAddress;
    u32 arm7Size;
    u32 fntOffset;
    u32 fntSize;
    u32 fatOffset;
    u32 fatSize;
    u32 arm9OverlayTableOffset;
    u32 arm9OverlayTableSize;
    u32 arm7OverlayTableOffset;
    u32 arm7OverlayTableSize;
    u32 normalModeRomControl;
    u32 secureModeRomControl;
    u32 bannerOffset;
    u16 secureAreaCrc;
    u16 secureDelay;
    u32 arm9AutoLoadDoneHookAddress;
    u32 arm7AutoLoadDoneHookAddress;
    u8 secureAreaDisable[8];
    u32 ntrRomSize;
    u32 romHeaderSize;
    u32 arm9ModuleParamsAddress;
    u32 arm7ModuleParamsAddress;
    u16 ntrRegionEnd;
    u16 twlRegionStart;
    u16 nandRomRegionEnd;
    u16 nandBackupRegionStart;
    u8 gap98[0x28];
    u8 nintendoLogo[0x9C];
    u16 nintendoLogoCrc;
    u16 headerCrc;
    u32 debugRomOffset;
    u32 debugRomSize;
    u32 debugRomLoadAddress; // and ARM9 entry
    u32 debugRomArm7EntryAddress;
};

static_assert(sizeof(nds_header_ntr_t) == 0x170, "Invalid size for nds_header_ntr_t");
