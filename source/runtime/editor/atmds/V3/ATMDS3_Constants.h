/**
 *  SIDFactoryII - ATMDS 3.2 constant definitions
 *  =============================================
 *  This will probably become a lot more than simple constant definitions, as I have to understand
 *  SF2's layouting resulting from the table definitions.
 *
 *	As this file needs to work with KickAssembler sources as well, we'll have to manage with
 *	preprocessor constant definitions!
 */
#define _TableID  { MSP = 0, SONG = 1, GLIDE = 2, INSTRUMENT = 3, WAVE = 4, PULSE = 5, FILTER = 6, TRACK_CMD = 7, SECTOR_CMD = 8 }
// p.s.: sadly, KickAssembler's preprocessor does only support set / unset defines, but no macro values or expansion
