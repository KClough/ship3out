/* ag3-decomp 8cbb764f69a57a520f19d758fb93ccba88a0ca74, imported SHA-256:
 * 8536c0f3020868e697164896df28d6159e3bbf929f2ae75c839ab3752c64f531
 */
/* 80178368, 52 bytes: the weapon damage amounts.
 *
 * FUN_801562b8 (the damage dispatcher) picks DAT_80178368[entry] by weapon
 * id when the caller passes no explicit amount, then scales it by the
 * per-class multiplier table at 801761f8: entry 0 is weapon 1, 1 weapon
 * 12, 2 weapon 13, 3 weapon 14, 4 weapon 2, 5 weapon 3, 6 weapon 15,
 * 7 weapon 5, 8 weapon 0x80, 9 weapon 0x82, 10 weapon 0x10, 11 weapon
 * 0x81 and 12 weapon 0x83, with amounts 0x800, 0xc00, 0x3e700, 0x1400,
 * 0x500, 0x500, 0xf00, 0x100, -0x100, 0x40, 8, 0x80 and 0x80 — weapon 5 entry
 * deals a negative 0x100 push and weapon 13, the mines, dwarfs the rest
 * at 0x3e700. The final word doubles as a scalar for FUN_800eb158,
 * which forms its capped value DAT_80178394*4 and the SFX volume
 * (DAT_80178394*strength)>>5 from it.
 *
 * The next object is the tuning cluster at 8017839c, so the image places
 * exactly these thirteen words here.
 */
#include <stdint.h>

/* Retail DAT_80178368: damage per weapon entry, selected by FUN_801562b8. */
int32_t weapon_damage_table[13] = {
    0x800, 0xc00, 0x3e700, 0x1400, 0x500, 0x500, 0xf00,
    0x100, -0x100, 0x40, 8, 0x80, 0x80,
};
