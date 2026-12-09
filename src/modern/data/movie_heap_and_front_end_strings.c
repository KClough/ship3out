/* ag3-decomp 8cbb764f69a57a520f19d758fb93ccba88a0ca74, imported SHA-256:
 * 8c794ebddef1c08eecd20c4ce2aafa78b618d25cf98850cac6468b56c5628e2b
 */
/* The front-end's linker-merged literal pool, 1352 bytes: the movie player's
   five STR file names and the rectangle it paints over the frame, the LZSS and
   heap debug strings the memory code prints, the overlay loader's two
   complaints, the challenge result page's formats and ordinal suffixes, and the
   control-label, team and artist name tables the roster and challenge code
   read. The range is one maximal unclassified gap between two neighbours'
   rodata: it starts where FUN_80115470's rodata (8016db9c+24) ends and ends
   where FUN_8011bdd0's rodata (8016e0fc+48) begins, so no smaller declaration
   reproduces it; the literals of several translation units (lzss.c, main.c,
   menus.c, the front-end roster and challenge code) were merged here by the
   linker, each on a four-byte boundary with the zero padding that alignment
   leaves and the zero byte that ends it.

   FUN_80115b1c, the LZSS ExpandData, prints 8016dbb4 when its 8 KiB window
   cannot be allocated. The unmatched movie setup at main CdSearchFile's
   the five STR names through FUN_80118ea4(name, &DAT_801d1b94[i],
   &DAT_801d1ba8[i]) and copies the eight-byte RECT at 8016dbf0 into a stack
   RECT for FUN_8015d454; FUN_80115f34, the movie player, prints 8016dc40 when
   its 0xF000 buffer cannot be allocated. The heap allocators FUN_8011686c and
   FUN_80116a54 print 8016dc7c with the heap name at 8016dca0 or 8016dcac and
   then 8016dcb8; FUN_80116dbc prints 8016dcd4, and FUN_80116ec0's heap report
   uses 8016dd14 with the names at 8016dcfc and 8016dd08, choosing the empty
   string at 8016dd58 or the "s" at 8016dd5c for the block counts. FUN_801179b8
   passes the nfe.pb overlay path at 8016ddc8 to FUN_8014baec and prints the
   two menus.c complaints at 8016dddc and 8016de20. FUN_80116fe8, the challenge
   result page, sprintf's 8016deb8, 8016dec4, 8016dec8 and 8016dee0, picks the
   RD/TH/ND/ST suffix at 8016ded0..8016dedc by finishing place, and copies the
   orders at 8016dd68 and 8016dda8; FUN_80117c08 copies the map at 8016dd60,
   FUN_80117cf4 returns an entry of 8016dd88 and FUN_80117d54 one of 8016dda8.
   FUN_80117790 copies the default player names at 8016e0a4 and 8016e0b0 into a
   roster entry, and FUN_80119d50 copies the rectangle at 8016e0d4 and the two
   four-entry tables at 8016e0dc and 8016e0ec, which it divides the ship's
   speed by and compares the quotient against to decide whether to play the
   engine cue.

   No instruction materialises an address inside the range: every reader forms
   its own address as a lui/addiu pair. The name slots are instead reached
   through the pointer tables beside 80175b98, outside this unit, which hold
   the addresses below as words: the six control labels at 80175b98 have no
   reader at all, while FUN_80117b40 and FUN_80117b7c return entries of the
   team and artist tables at 80175bb0, 80175bec, 80175c28 and 80175c64. The
   format at 8016e0bc is referred to by nothing. No word in the range is an
   image address, so the unit has no symbolic references to resolve. */

#include <stdint.h>

/* Printed by the LZSS ExpandData at FUN_80115b1c when its window is missing. */
const char error_lzss_window_alloc[60] = "lzss.c:ExpandData(): Failed to allocate memory for window";
/* The RECT the movie setup copies for FUN_8015d454: x 115, y 213, 729 by 54. */
const int16_t movie_display_rect[4] = {115, 213, 729, 54};
/* The five movies main looks up on the CD, in the order it stores
   their start and end sectors: the Psygnosis reels and the Wipeout 3 intro. */
const char movie_file_gleed[16] = "\\PSYGLEED.STR;1";
const char movie_file_wo3[12] = "\\WO3.STR;1";
const char movie_file_psyg[12] = "\\PSYG.STR;1";
const char movie_file_curly44[16] = "\\CURLY44.STR;1";
const char movie_file_curly44b[16] = "\\CURLY44B.STR;1";
/* FUN_80115f34 prints this when the 0xF000 movie buffer cannot be allocated. */
const char error_movie_alloc[60] = "main.c::PlayIntroMovie: Failed to allocate movie memory\n";
/* The two lines FUN_8011686c and FUN_80116a54 print when no block is big
   enough: the heap the caller asked, and the request against what it holds. */
const char error_heap_contiguous[36] = "insufficient continuous memory! %s\n";
const char heap_name_temp[12] = "temp heap";
const char heap_name_main[12] = "main heap";
const char format_heap_request[28] = "requested:%d  -  free:%d ";
/* Printed by FUN_80116dbc when DFree cannot find the block it was given. */
const char error_dfree_not_found[40] = "error: DFree - memory block not found!\n";
/* The heap report FUN_80116ec0 prints: the heap's name, its free blocks and
   its used blocks, the plural "s" and the empty string at 8016dd58/8016dd5c
   chosen by the two counts. */
const char heap_report_name_temp[12] = "Temp Heap";
const char heap_report_name_main[12] = "Main Heap";
const char format_heap_report[68] = "[%s] , Free Memory %d in %d block%s , Used Memory %d in %d block%s\n";
const char plural_empty[4] = "";
const char plural_s[4] = "s";
/* The three eight-entry orders the challenge code selects a track or a craft
   with, and the byte map FUN_80117c08 copies when its class is 1. All four are
   permutations of 0..7; FUN_80116fe8 uses 8016dd68 for speed class 1 and
   8016dda8 for the ship, FUN_80117c64 returns an 8016dd68 entry for mode 1,
   FUN_80117cf4 an 8016dd88 entry and FUN_80117d54 an 8016dda8 entry. */
const uint8_t challenge_track_map[8] = {0, 5, 1, 4, 2, 3, 6, 7};
const int32_t challenge_track_order_one[8] = {0, 2, 4, 5, 3, 1, 6, 7};
const int32_t challenge_track_order_two[8] = {0, 6, 3, 4, 1, 2, 5, 7};
const int32_t challenge_craft_order[8] = {0, 4, 5, 2, 3, 6, 1, 7};
/* The overlay file FUN_801179b8 hands to FUN_8014baec, and the two complaints
   it prints when the overlay cannot be placed in memory. */
const char fe_overlay_path[20] = "c:\\wipeout3\\nfe.pb";
const char error_overlay_no_match[68] = "menus.c::MenuControl: Failed to match memory address with overlay\n";
const char error_overlay_too_large[76] = "menus.c::MenuControl: FEOverlay Too large, please relocate lower in memory\n";
/* The six control labels the legend table at 80175b98 points at, in its order.
   Nothing in the image reads them. */
const char label_right_air_brake[16] = "RIGHT AIR BRAKE";
const char label_left_air_brake[16] = "LEFT AIR BRAKE";
const char label_discard_weapon[16] = "DISCARD WEAPON";
const char label_change_view[12] = "CHANGE VIEW";
const char label_fire[8] = "FIRE";
const char label_thrust[8] = "THRUST";
/* The challenge result page's formats: the speed-class banner, the plain name
   format used for the track and the ship, the placing with its suffix, and the
   score with a leading zero digit. */
const char format_speed_class[12] = "%s CLASS";
const char result_format_name[4] = "%s";
const char format_placing[8] = "%d%s";
const char ordinal_rd[4] = "RD";
const char ordinal_th[4] = "TH";
const char ordinal_nd[4] = "ND";
const char ordinal_st[4] = "ST";
const char format_score[4] = "0%d";
/* The empty slot the name tables use where a team or an artist is not set. */
const char name_empty[4] = "";
/* The thirteen teams in the roster's own order, lower case, with RANDOM the
   entry the random picker reports; FUN_80117b40 returns one of them. */
const char team_xpander[8] = "Xpander";
const char team_avenue[8] = "Avenue";
const char team_control[8] = "Control";
const char team_pirhana[8] = "Pirhana";
const char team_influence[12] = "Influence";
const char team_goteki_45[12] = "Goteki 45";
const char team_lethal_cut[12] = "Lethal Cut";
const char team_surrender[12] = "Surrender";
const char team_auricom[8] = "Auricom";
const char team_know_where_to_run[20] = "Know Where To Run";
const char team_icaras[8] = "Icaras";
const char team_kittens[8] = "Kittens";
const char team_feisar[8] = "Feisar";
const char team_random[8] = "RANDOM";
/* The same teams upper case, what FUN_80117b40 returns when it is asked for
   the upper-case table. */
const char team_xpander_upper[8] = "XPANDER";
const char team_avenue_upper[8] = "AVENUE";
const char team_control_upper[8] = "CONTROL";
const char team_pirhana_upper[8] = "PIRHANA";
const char team_influence_upper[12] = "INFLUENCE";
const char team_goteki_45_upper[12] = "GOTEKI 45";
const char team_lethal_cut_upper[12] = "LETHAL CUT";
const char team_surrender_upper[12] = "SURRENDER";
const char team_auricom_upper[8] = "AURICOM";
const char team_know_where_to_run_upper[20] = "KNOW WHERE TO RUN";
const char team_icaras_upper[8] = "ICARAS";
const char team_kittens_upper[8] = "KITTENS";
const char team_feisar_upper[8] = "FEISAR";
/* The music artists, lower case, then the same upper case: the tables at
   80175c28 and 80175c64 list Sasha for several tracks and point at MKL. */
const char artist_paul_van_dyk[16] = "Paul Van Dyk";
const char artist_chemical_brothers[24] = "The Chemical Brothers";
const char artist_propellerheads[16] = "Propellerheads";
const char artist_mkl[4] = "MKL";
const char artist_orbital[8] = "Orbital";
const char artist_underworld[12] = "Underworld";
const char artist_sasha[8] = "Sasha";
const char artist_paul_van_dyk_upper[16] = "PAUL VAN DYK";
const char artist_chemical_brothers_upper[24] = "THE CHEMICAL BROTHERS";
const char artist_propellerheads_upper[16] = "PROPELLERHEADS";
const char artist_orbital_upper[8] = "ORBITAL";
const char artist_underworld_upper[12] = "UNDERWORLD";
const char artist_sasha_upper[8] = "SASHA";
/* The default player names FUN_80117790 copies into a roster entry. */
const char player_one_name[12] = "PLAYER 1";
const char player_two_name[12] = "PLAYER 2";
/* A debug format nothing in the image refers to. */
const char format_debug_numbers[24] = "[%d] %d [%d] [%d] [%d]";
/* FUN_80119d50 copies this rectangle and the two four-entry tables beside it:
   the speed class divisor and the sound threshold it compares the quotient
   against. */
const int16_t control_rect[4] = {0, 6, 12, 18};
const int32_t control_speed_divisors[4] = {125, 167, 209, 250};
const int32_t control_speed_sound_thresholds[4] = {70, 65, 60, 55};
