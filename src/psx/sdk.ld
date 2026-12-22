/* PSY-Q entry points in the SDK region of SCES_028.45. These are KSEG0
 * addresses, not offsets in the disc file. Keep the SDK and its data at
 * their original addresses: its internal calls are already linked. */

/* LIBPRESS. The table builder precedes the VLC decoder and uses the
 * scratchpad. The linked DMA1 wait at 80163b4c always blocks. */
psx_vlc_table        = 0x8015bdc4;
DecDCTvlc            = 0x8015be10;
DecDCTReset          = 0x801637b8;
DecDCTin             = 0x801637ec;
DecDCTout            = 0x80163868;
psx_mdec_wait        = 0x80163b4c;

/* Fixed-point math */
rsin                 = 0x8015c318;
rcos                 = 0x8015c3e8;
SquareRoot0          = 0x8015c488;
ratan2               = 0x8015c518;
VectorNormal         = 0x8015fbdc;

/* Graphics and video */
ResetGraph           = 0x8015cf78;
SetGraphDebug        = 0x8015d0ec;
DrawSyncCallback     = 0x8015d148;
SetDispMask          = 0x8015d1a8;
DrawSync             = 0x8015d240;
ClearImage           = 0x8015d3c4;
LoadImage            = 0x8015d454;
StoreImage           = 0x8015d4b4;
ClearOTagR           = 0x8015d514;
DrawPrim             = 0x8015d5c0;
DrawOTag             = 0x8015d61c;
PutDrawEnv           = 0x8015d68c;
PutDispEnv           = 0x8015d74c;
SetPolyFT3           = 0x8015f784;
SetPolyFT4           = 0x8015f7a4;
SetVideoMode         = 0x8015f7c4;
GetVideoMode         = 0x8015f7d8;
SetDrawStp           = 0x8015f814;
SetDefDrawEnv        = 0x8015f844;
SetDefDispEnv        = 0x8015fb14;
SetSemiTrans         = 0x8015fd4c;
SetDrawMode          = 0x801601b4;
GetTPage             = 0x80160274;
SetTile              = 0x80166e70;
SetPolyG4            = 0x80166e90;

/* Interrupts, counters and events. kernel.h prefixes the BIOS calls;
 * the Sw variants are distinct functions that operate on COP0 directly. */
SwExitCriticalSection  = 0x8015f764;
SwEnterCriticalSection = 0x8015f7f4;
PS1_ExitCriticalSection  = 0x80165550;
PS1_EnterCriticalSection = 0x801671d0;
VSync                = 0x8015f904;
ResetCallback        = 0x8016258c;
DMACallback          = 0x801625ec;
VSyncCallback        = 0x8016261c;
SetRCnt              = 0x80162be4;
GetRCnt              = 0x80162c80;
EnableEvent          = 0x8015f594;
OpenEvent            = 0x8015f5c4;
TestEvent            = 0x8015f5f4;
WaitEvent            = 0x80160e78;

/* Direct controller driver */
ChangeClearPAD       = 0x80162464;
ChangeClearRCnt      = 0x801671c0;
PadInitDirect        = 0x80164c84;
PadStartCom          = 0x801652e4;
PadStopCom           = 0x80165304;
PadGetState          = 0x80165324;
PadInfoAct           = 0x801653f0;
PadSetActAlign       = 0x801654c4;
PadSetAct            = 0x801654fc;

/* Memory cards. Use the game's file API names, not libc's file descriptors. */
InitCARD             = 0x8015fd9c;
StartCARD            = 0x8015fe2c;
InitCARD2            = 0x80167384;
StartCARD2           = 0x801675b4;
_bu_init             = 0x8015fe84;
_card_info           = 0x8015cf58;
_card_clear          = 0x8015fe94;
_card_load           = 0x8015f634;
psyz_open            = 0x8015f624;
psyz_close           = 0x8015cf68;
psyz_read            = 0x8015ff04;
psyz_write           = 0x8015fe74;
firstfile            = 0x8015ff14;
nextfile             = 0x8015fed4;
erase                = 0x8015fd8c;

/* CD drive. CdSync is the command-completion wait used by CdControlB;
 * CdReadSync instead waits for all requested sectors and the final pause. */
CdGetToc             = 0x801602c4;
CdRead               = 0x80160a74;
CdReadSync           = 0x80160c10;
CdReadCallback       = 0x80160d14;
CdInit               = 0x80160d28;
CdReady              = 0x80160ed4;
CdSyncCallback       = 0x80160ef4;
CdReadyCallback      = 0x80160f08;
CdControl            = 0x80160f1c;
CdControlF           = 0x80161058;
CdControlB           = 0x8016118c;
CdMix                = 0x801612d8;
CdGetSector          = 0x801612f8;
CdDataCallback       = 0x80161338;
CdSearchFile         = 0x80163e38;
StGetNext            = 0x801647d8;
CdIntToPos           = 0x801649c4;
CdPosToInt           = 0x80164ac8;
CdSync               = 0x80167b38;

/* SPU. The sample uploader at 80120ec0 calls 80165bc0 for RAM -> SPU
 * transfers (DMA write), despite the SpuRead label in the reference map. */
SpuGetKeyStatus          = 0x80165560;
SpuInitMalloc            = 0x801655f0;
SpuSetTransferMode       = 0x80165650;
SpuSetTransferStartAddr  = 0x80165680;
SpuSetReverbModeParam    = 0x801656e0;
SpuWrite                 = 0x80165bc0;
SpuSetCommonAttr         = 0x80165c20;
SpuSetKey                = 0x80165fa0;
SpuMalloc                = 0x80166160;
SpuReserveReverbWorkArea = 0x80166430;
SpuClearReverbWorkArea   = 0x80166480;
SpuFree                  = 0x80166620;
SpuSetReverbVoice        = 0x801666a0;
SpuSetReverb             = 0x801666d0;
SpuInit                  = 0x801667a0;
SpuIsTransferCompleted   = 0x801667c0;
SpuSetVoiceAttr          = 0x80166870;
