//
// ATTENTION:
//  This file is meant to be read by KickAssembler as well as the C/Cpp Buildchain.
//
//  It must be kept minimal, as the JS-PP does not understand most of the C/Cpp-PP.
//
#if !KICKASSEMBLER_SOURCE
#	include <cstdint>
namespace ATMDS_4
{
	enum class TableID : uint8_t
#endif

    { SNG = 0, TEMPO = 1, INSTRUMENT = 2, CTRL = 3, ARP = 4, COMMAND = 5, CMD_PAR2 = 6 }

#if !KICKASSEMBLER_SOURCE
    ;
	// openly exported driver assembly call addresses
	constexpr uint16_t driver_init_address		 = 0x1000;
	constexpr uint16_t driver_play_address		 = 0x1003;
	constexpr uint16_t driver_set_volume_address = 0x1006;
	constexpr uint16_t driver_file_text_address	 = 0x1020;
	constexpr uint16_t driver_file_text_length	 = 0x20;
	constexpr uint16_t driver_file_demo_address	 = 0x103f;
	constexpr uint8_t  driver_descriptor		 = 0xad;
	// Driver 4 Editor Memory Layout - let's assume it fits into 2,5kB - 0x1a00 is the start
	constexpr uint16_t table_song_addr			 = 0x1a00;
	// SNG: 8bytes per song. Max Table Size = 128 → maxSongs = 16 = 16*4 = 64 Tracks
	// (too many for full size in-memory layout!)
	constexpr uint16_t table_instrument			 = 0x1a80;
	// Instruments: TI+FX+MASK+AD+SR+FI = 64*6 * 0x0180 bytes
	constexpr uint16_t table_tempo_addr			 = 0x1c00;
	// TEMPO: max 256 bytes, table size = 256 / 128 depending on Multispeed
	constexpr uint16_t table_command			 = 0x1d00;
	// Commands: ID+Param * 128 → 1 page, 2 pieces
	constexpr uint16_t table_cmdPar				 = 0x1e00;
	// CommandParameterListTable: 256 Rows, 2 columns (used by commands in different ways, often multiples rows per
	// command)
	constexpr uint16_t table_arp				 = 0x2000;
	// ARP Table - also 256 rows of 2 columns
	constexpr uint16_t table_ctrl				 = 0x2200;
	// CTRL Table - shared Instrument control table: 256 rows, 3 columns
	constexpr uint16_t table_sequence_addrs		 = 0x2500;
	constexpr uint16_t table_sequence_info_addr	 = 0x2600;
	// SequenceInfos: 128 Sequences x 4 Columns
	constexpr uint16_t mem_sequence_space		 = 0x2800;
	// No dynamics needed on Sequences. $2800…$a7ff = 128 Sequences.
	constexpr uint16_t mem_orderspace			 = 0xa800;
	// Space for orders starts here: up until $d3ff it can be used without
    // any problems (at least in the emulation, 4 less in "reality").
    // This makes up for $d000-$a800 = 40 Order Lists uncompressed (10 Songs …)
    // further songs need to be placed under the KERNAL @ $e000…$f800!
}
#endif
