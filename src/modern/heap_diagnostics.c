/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include <stdint.h>
#include <stdlib.h>
#include "heap_blk.h"
#include "bios_libc.h"
#include "pal.h"

extern const char heap_report_name_temp[];
extern const char heap_report_name_main[];
extern const char plural_empty[];
extern const char plural_s[];
extern const char format_heap_report[];
extern u32 DAT_801793f4;
extern heap_blk *ship_temp_heap;

void ship_heap_report(heap_blk *heap, const char *label)
{
    const bool verbose = getenv("SHIP3OUT_VERBOSE") != NULL;
    uint32_t free_size=0,used_size=0;
    int32_t free_count=0,used_count=0;
    heap_blk *node=heap;
    /* Only a taken branch retires with its delay slot as one indivisible
     * pair; a fall-through's delay slot is an ordinary boundary. */
    ship_psyz_advance_by(12);
    (heap ? ship_psyz_advance_by : ship_psyz_advance_atomic)(2);
    while(node){
        uint32_t used=node->flag;
        ship_psyz_advance_by(2);
        (used ? ship_psyz_advance_atomic : ship_psyz_advance_by)(2);
        uint32_t size=node->size;
        if(!used){
            free_count++;
            ship_psyz_advance_by(2);
            free_size+=size;
            ship_psyz_advance_atomic(2);
        }else{
            used_count++;
            used_size+=size;
            ship_psyz_advance_by(3);
        }
        node=node->next;
        ship_psyz_advance_by(2);
        (node ? ship_psyz_advance_atomic : ship_psyz_advance_by)(2);
    }
    ship_psyz_advance_by(1);
    bool temporary=heap==NULL||heap==ship_temp_heap;
    ship_psyz_advance_by(3);
    (temporary ? ship_psyz_advance_by : ship_psyz_advance_atomic)(2);
    if(temporary)ship_psyz_advance_by(1);
    ship_psyz_advance_atomic(2);
    /* The native formatter has no guest ABI stub: retire its three ticks
     * here, after the real call pair, rather than omitting both boundaries. */
    ship_psyz_advance_by(1);
    ship_psyz_advance_atomic(2);
    if (verbose) ship_bios_printf(stdout,temporary?heap_report_name_temp:heap_report_name_main);
    if(temporary)ship_psyz_advance_atomic(2);
    else ship_psyz_advance_by(1);
    ship_psyz_advance_by(1);
    (free_count==1 ? ship_psyz_advance_by : ship_psyz_advance_atomic)(2);
    const char *free_suffix=free_count==1?plural_empty:plural_s;
    if(free_count==1){
        ship_psyz_advance_by(1);
        ship_psyz_advance_atomic(2);
    }else ship_psyz_advance_by(2);
    ship_psyz_advance_by(3);
    (used_count==1 ? ship_psyz_advance_by : ship_psyz_advance_atomic)(2);
    const char *used_suffix=used_count==1?plural_empty:plural_s;
    if(used_count==1){
        ship_psyz_advance_by(1);
        ship_psyz_advance_atomic(2);
    }else ship_psyz_advance_by(2);
    ship_psyz_advance_by(3);
    ship_psyz_advance_atomic(2);
    ship_psyz_advance_by(1);
    ship_psyz_advance_atomic(2);
    if (verbose) ship_bios_printf(stdout,format_heap_report,label,free_size,free_count,
                                 free_suffix,used_size,used_count,used_suffix);
    ship_psyz_advance_by(6);
    ship_psyz_advance_atomic(2);
}
