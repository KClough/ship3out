/* ag3-decomp 8cbb764f69a57a520f19d758fb93ccba88a0ca74, imported SHA-256:
 * d502a596161346bb6e9f1b3db714cb1490ad76a7747a790fcfe4c5b4f5f96b00
 */
/* The challenge result page's literal pool: the banner FUN_800fe978 prints
   before the rows, the two prefixes it labels each row with, the four speed
   classes and the eight craft names, the six labels the rows use, two
   forty-byte character tables, and the message FUN_800ff7b8 prints when the
   last challenge track hands out its awards. Only three prefixes and that
   message have a reader: FUN_800fe978 loads 8016cfa8/8016cfb0/8016cfb4 with
   lui/addiu, FUN_800ff7b8 loads 8016d0a8. The character tables are reached only
   through the twelve-byte descriptor at 80173a30, which holds pointers to both
   of them and the count 37 and that no code in the image reads, and nothing at
   all refers to the twelve name slots or the six labels: no code materialises
   an address inside them and no word in the image holds one. This is the pool
   the linker put between FUN_800ff7b8's rodata, the twelve-byte {3, 3, 3}
   grades at 8016cf9c, and the cheat-code name table at 8016d0bc; every object
   is padded to a multiple of four bytes, which is what makes the eight-,
   twelve- and sixteen-byte slots. */

const char challenge_banner_result[8] = "RESULT:";
const char challenge_format_label[4] = "%s:";
const char challenge_format_label_spaced[8] = "%s: ";

/* The four speed classes then the eight craft names, one per slot. */
const char challenge_speed_class_vector[8] = "VECTOR";
const char challenge_speed_class_venom[8] = "VENOM";
const char challenge_speed_class_rapier[8] = "RAPIER";
const char challenge_speed_class_phantom[8] = "PHANTOM";
const char challenge_craft_ag[4] = "AG";
const char challenge_craft_auricom[8] = "AURICOM";
const char challenge_craft_qirex[8] = "QIREX";
const char challenge_craft_feisar[8] = "FEISAR";
const char challenge_craft_piranha[8] = "PIRANHA";
const char challenge_craft_goteki[8] = "GOTEKI";
const char challenge_craft_assegai[8] = "ASSEGAI";
const char challenge_craft_icaras[8] = "ICARAS";

/* The labels the result rows carry: the track and its layout, the opponent, the
   finishing place, the eliminations and the time. */
const char challenge_label_track[8] = "track";
const char challenge_label_layout[8] = "layout";
const char challenge_label_opponent[12] = "opponent";
const char challenge_label_position[12] = "position";
const char challenge_label_eliminations[16] = "eliminations";
const char challenge_label_time[8] = "time";

/* The two character tables the descriptor at 80173a30 points at, in the order
   it holds them: the space, A-Z, 1-9 and 'd' the count 37 beside it counts, one
   copy prefixed with 'e' and the other with a NUL. */
const char challenge_alphabet_e[40] = "e ABCDEFGHIJKLMNOPQRSTUVWXYZ123456789d";
const char challenge_alphabet[40] = "\0 ABCDEFGHIJKLMNOPQRSTUVWXYZ123456789d";

/* FUN_800ff7b8 prints this with printf when the last challenge track awards;
   the newline in the same slot is what printf consumes. */
const char challenge_message_show_rewards[20] = "show rewards set\n";
