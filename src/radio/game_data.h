#ifndef LEONIDA_RADIO_GAME_DATA_H
#define LEONIDA_RADIO_GAME_DATA_H

/* GTA VI PPSA38500 01.003.001. Shared by the player, station helper and payload.
   These are eboot-relative offsets. The last three are reserved in port/caves.map. */
#define RADIO_PED       0xDBF8000u   /* player character */
#define RADIO_OBJECT    0xDC08A10u   /* station list and current selection */
#define RADIO_CLONE     0xE6E2000u   /* station at +0, asset at +0x700 */
#define RADIO_SONG      0xE6E2CC0u   /* title, 192 bytes */
#define RADIO_STATE     0xE6E2E00u   /* shared player state */

/* The 16 wheel icon entries and the station asset fit their existing reservations. */
#define RADIO_MAX_FOLDERS 16
#define RADIO_SONG_SIZE   192
#define RADIO_ASSET_OFF   0x700u
#define RADIO_ASSET_SIZE  0x400u

#endif
