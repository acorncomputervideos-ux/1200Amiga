/*
 * mfm.h - AmigaDOS track format: ADF sectors <-> MFM track words.
 *
 * A double-density track holds 11 sectors of 512 bytes. Each sector is:
 *   $AAAA $AAAA            two MFM-encoded zero bytes
 *   $4489 $4489            sync
 *   info   (2 longs)       $FF, track, sector, sectors before the gap
 *   label  (8 longs)       16 zero bytes
 *   header checksum (2 longs), data checksum (2 longs)
 *   data   (256 longs)     512 bytes
 * Every block is stored "odd bits, then even bits", with MFM clock bits
 * added. The track ends with a gap of $AAAA words.
 */
#ifndef MFM_H
#define MFM_H

#include <stdint.h>

#define ADF_SECTORS        11
#define ADF_SECTOR_SIZE    512
#define ADF_TRACKS         160                   /* 80 cylinders x 2 sides */
#define ADF_TRACK_BYTES    (ADF_SECTORS * ADF_SECTOR_SIZE)
#define ADF_SIZE           (ADF_TRACKS * ADF_TRACK_BYTES)   /* 901120 */

#define MFM_SECTOR_WORDS   544
#define MFM_GAP_WORDS      350
#define MFM_TRACK_WORDS    (ADF_SECTORS * MFM_SECTOR_WORDS + MFM_GAP_WORDS)  /* 6334 */
#define MFM_SYNC           0x4489

/* Encode one track (11 x 512 bytes) as MFM_TRACK_WORDS words. */
void mfm_encode_track(uint16_t *mfm, const uint8_t *data, int track);

/* Decode the sectors found in a circular MFM buffer of n words into data
 * (one track's worth). Returns a bitmask of the sectors decoded with good
 * checksums; sectors not found are left untouched. */
unsigned mfm_decode_track(const uint16_t *mfm, int n, uint8_t *data, int track);

#endif
