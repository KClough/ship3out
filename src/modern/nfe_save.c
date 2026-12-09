/* Retail NFE save resources. Game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "nfe_save.h"
#include "resources.h"
#include <libgpu.h>
#include <string.h>

void ship_frontend_save_name(int32_t speed, uint32_t track, uint32_t team, char *name)
{
    static const char classes[5][8] = {"Vector ", "Venom ", "Rapier ", "Phantm ", "Unknwn "};
    static const char tracks[22][8] = {"PortKr ", "MegaMl ", "SampaR ", "Stanza ", "HFumii ",
        "PmarPj ", "ManorT ", "Termil ", "Unknwn ", "Unknwn ", "Unknwn ", "Unknwn ",
        "Unknwn ", "Unknwn ", "Talons ", "Altim7 ", "Sagara ", "Phenit ", "Terra ",
        "GareDe ", "Odessa ", "Arrids "};
    static const char teams[9][8] = {"Feisr ", "Qirex ", "AGSys ", "Aurcm ", "Pirna ",
        "Asegi ", "Gotki ", "Icras ", "Unkwn "};
    strcpy(name, "W3SE ");
    strcat(name, classes[(uint32_t)speed < 4 ? speed : 4]);
    strcat(name, track < 22 ? tracks[track] : "Unknwn ");
    strcat(name, teams[team < 8 ? team : 8]);
}

void ship_frontend_save_path(const char *name, char *path, int32_t port)
{
    strcpy(path, port == 0 ? "bu00:BESCES-02845" : "bu10:BESCES-02845");
    strcat(path, name);
}

void ship_frontend_save_header(uint8_t record[256], const char *name,
                               const QuadTextureResource *icon, bool block)
{
    memset(record, 0, 256);
    record[0] = 'S'; record[1] = 'C'; record[2] = 0x11; record[3] = 2;
    size_t prefix = block ? 5 : 0;
    for (size_t i = 0;; ++i) {
        uint8_t ch = (uint8_t)(i < prefix ? "W3SE "[i] : name[i - prefix]);
        if (!ch) break;
        uint8_t high = 0x81, low = 0x40;
        if ((uint32_t)(ch - 'A') < 26 || (uint8_t)(ch - '0') < 10) {
            high = 0x82; low = (uint8_t)(ch + 0x1f);
        } else if (!block && (uint8_t)(ch - 'a') < 26) {
            high = 0x82; low = (uint8_t)(ch + 0x20);
        }
        record[4 + i * 2] = high; record[5 + i * 2] = low;
    }
    RECT rect = {(int16_t)icon->palette_x, (int16_t)icon->palette_y,
                 (int16_t)icon->palette_width, (int16_t)icon->palette_height};
    StoreImage(&rect, record + 0x60); DrawSync(0);
    rect = (RECT){icon->pixel_x, icon->pixel_y, 4, (int16_t)icon->pixel_height};
    StoreImage(&rect, record + 0x80); DrawSync(0);
}

