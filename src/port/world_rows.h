/* Offline reference for the two donor settings. These rows are excluded
   from the tab until weather and time requests have been verified. The
   two runtime pointers include the expected load base of 0x400000. */
static const struct pline world_rows[] = {
  {0xaaef720, 4, "0000803f", "00008841"},   /* Weather (obj+0xC70 f32): float max 1.0 -> 17.0 */
  {0xaaef724, 4, "cdcc4c3d", "0000803f"},   /* Weather: float step 0.05 -> 1.0 */
  {0xaaef728, 4, "2dca627a", "feedc8f2"},   /* Weather: page -> Display */
  {0xaaef730, 8, "b1cd469a01000000", "b893fb0e0a000000"},   /* Weather: section -> World, order 10 */
  {0xaaef738, 4, "5cc67f72", "c00bc098"},   /* Weather: title -> VIP_WEATHER */
  {0xaaef740, 4, "5defba07", "dc310c31"},   /* Weather: description -> VIP_WEATHER_DESC */
  {0xaac7e09, 8, "187cec0a00000000", "c0bfec0a00000000"},   /* Time obj+0x854: attribute container MO_RADIO -> 0xC5C container (runtime pointer) */
  {0xaac7e25, 1, "06", "05"},   /* Time: member type uint -> int */
  {0xaacc336, 8, "c0bfec0a00000000", "187cec0a00000000"},   /* obj+0xC5C: gets MO_RADIO container (stock words = hidden Audio row) */
  {0xaaef634, 4, "04000000", "18000000"},   /* Time (0xC5C container): int max 4 -> 24 (min = bss word 0, step default 1) */
  {0xaaef638, 4, "2dca627a", "feedc8f2"},   /* Time: page Graphics -> Display */
  {0xaaef640, 4, "65adc119", "6cf501b8"},   /* Time: title -> VIP_TIME_OF_DAY */
  {0xaaef648, 4, "d03a82bc", "90a10452"},   /* Time: description -> VIP_TIME_OF_DAY_DESC (now shown) */
  {0xaaef650, 4, "02000000", "01000000"},   /* Time: widget kind list -> slider */
  {0xaaef658, 8, "b1cd469a01000000", "b893fb0e0a000000"},   /* Time: section -> World, order 10 */
};
