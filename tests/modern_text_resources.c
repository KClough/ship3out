/* Retail language copying and all six font layouts, not host wire overlays. */
#define _POSIX_C_SOURCE 200809L
#include "text_resources.h"
#include "asset.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "test_assets.h"
static u8 *exe; static size_t exe_bytes; static u32 load_address;
static heap_blk *heap;
static const u32 languages[6]={0x8004d208,0x8004b4f4,0x80049bf0,0x8004eeec,0x80048004,0x80050c30};
static const u32 widths[6]={0x80173c74,0x80173cd8,0x80173de8,0x80173d30,0x80173ea0,0x80173f0c};
static ShipLanguageResources language;
static ShipFontLayouts fonts;
static const u8 *asset(u32 address){assert(address>=load_address&&address-load_address+0x800<exe_bytes);return exe+0x800+address-load_address;}
static void initialize(void) {
 FILE *f=test_asset_open("files/SCES_028.45");assert(fseek(f,0,SEEK_END)==0);
 exe_bytes=ftell(f);rewind(f);exe=malloc(exe_bytes);assert(exe&&fread(exe,exe_bytes,1,f)==1&&fclose(f)==0);
 load_address=ship_asset_u32(exe+0x18);
 heap=malloc(65536);assert(heap);ship_heap_init(heap,65536,heap,65536);
 for(unsigned i=0;i<6;++i){language.table_bytes[i]=16384;language.tables[i]=malloc(language.table_bytes[i]);assert(language.tables[i]);memcpy(language.tables[i],asset(languages[i]),language.table_bytes[i]);}
 for(unsigned i=0;i<6;++i)fonts.widths[i]=asset(widths[i]);
}
static void languages_case(FILE *out,unsigned selected) {
 ship_language_select(&language,selected);u8 *buffer=language.buffer;u32 bytes=language.written;
 assert(bytes<=language.capacity);
 if(selected==5)assert(bytes==8384);
 for(unsigned i=0;i<347;++i){u32 offset=language.strings[i]-buffer;assert(fwrite(&offset,4,1,out)==1);}
 assert(fwrite(&bytes,4,1,out)==1&&fwrite(buffer,bytes,1,out)==1);
}
static void fonts_case(FILE *out,unsigned font,unsigned mode) {
 unsigned slot=font==18?0:font==16?4:font==9?3:mode==1?2:mode==2?5:1;
 unsigned count=slot==2||slot==3?100:64;
 ship_font_configure(&fonts,font,mode);
 Glyph *tables[]={fonts.font18,fonts.font8,fonts.side9,fonts.side8,fonts.font16,fonts.special8};
 assert(fwrite(tables[slot],sizeof(Glyph),count,out)==count);
}
int main(int argc,char **argv){test_assets_require("check-modern-text-resources",(const char *const[]){"files/SCES_028.45",NULL});
 assert(argc==2);initialize();FILE *out=fopen(argv[1],"wb");assert(out);
 for(unsigned i=0;i<12;++i)languages_case(out,i<6?5-i:i-6);
 fonts_case(out,18,0);fonts_case(out,8,0);fonts_case(out,8,1);fonts_case(out,9,1);fonts_case(out,16,0);fonts_case(out,8,2);
 assert(fclose(out)==0);printf("text resources: twelve language selections/reuse, including safe legacy alternate and six complete glyph layouts, pointer=%zu\n",sizeof(void*));return 0;}
