#pragma once
/**********************************************************************************************************************
 *  SF2 - intermediate Data Design for ATMDS 4																		  *
 *  ==========================================																		  *
 *	Differences to conventional drivers:																			  *
 *	-	Uses a single order approach: a single order provides the sequence and transposition information for all 4    *
 *		tracks.																										  *
 *	-	The filter is a normal track, using instruments and commands and playing notes:								  *
 *		This approach becomes possible as soon as you abstract away music semantics from the driver. Then might come  *
 *		to realize there are 4 basic building blocks inside the SID chip, each of which having:						  *
 *		-	an own control register																					  *
 *		-	an output frequency selection of >8 bits																  *
 *		-	an integrated "result modulator" - hereby called "sound modificator"									  *
 *																													  *
 *		This description fits both: the filter block and the 3 voice blocks of the SID								  *
 *																													  *
 **********************************************************************************************************************
 *	This requires the "intermediate data design".  SF2-editing of 4 order lists must be broken down to the access	  *
 *	patterns and the single order list, the driver uses for playback.  Also, keeping a higher-level representation of *
 *	the other data opens up possibilities to "add custom editing facilities."										  *
 *																													  *
 *	-	upon load: scan music memory and traverse content → produce intermediate format								  *
 *		-	"virtual" order memory is "reserved" by the driver description:											  *
 *			OrderAddressTables: $CFC0|$CFE0;	Orders: $E000														  *
 *********************************************************************************************************************/
#if linux
#	pragma GCC diagnostic push
#	pragma GCC diagnostic ignored "-Woverflow"
#endif
#include "ATMDS_4-const.h"
#if linux
#	pragma GCC diagnostic pop
#endif

#include "runtime/editor/global_constants.h"
#include "runtime/editor/interfaces/ievent_definition.h"
#include "runtime/editor/datasources/idatasource_events.h"
#include "runtime/emulation/cpumemory.h"

#include <array>
#include <vector>

namespace ATMDS_4
{
	// forward declarations
	struct MusicPacket;

	// a template for collecting the necessary bit ranges for sequence encoding.
	template < int bits >
	struct BitRange
	{
		uint8_t i{ 0xff }, a{ 0xff };
		bool	init( uint8_t v ) { return ( i = a = v ), true; }
		bool	add( uint8_t v )
		{
			if ( i == 0xff ) return init( v );
			const int ni = std::min( i, v );
			const int na = std::max( a, v );
			if ( ( na - ni ) < ( 1 << bits ) ) return i = ni, a = na, true;
			return false;
		}
	};

	// the parameter list simply exists to provide packable space for init data of all kinds.  256x2
	struct Parameter
	{
		uint8_t par0{}, par1{};
		// chaining of parameters may be made possible, also we need some way to mark it "in use", as
		// well as describe those chains: "uses"-enums behave like Flags!
		enum { unused, in_use, usedByPrevious, usesNextItem = ( usedByPrevious << 1 ) } flags{ unused };
		operator bool() const noexcept { return flags; }
	};

	// The effect references a modulator engine to run and optionally a cumulator with or without initial value.
	// as there may be different kinds of effects, I believe a Pimpl-thingy may help abstract custom editors at
	// some point in time.
	struct IFX
	{ /* this class must receive any custom editing "base functionality" in a disabled form, so derived
		 classes can reimplement … e.g. CTOR: for overrideability needs a mem object to query data … */
		uint8_t fx_id{ 128 }; // ID > 127 → unused
		IFX() = default;
		IFX( const Emulation::CPUMemory& mem, uint8_t index )
			: fx_id( index )
		{}
		virtual ~IFX() = default;
		operator bool() const noexcept { return fx_id < 128; }
	};
	struct ZeroEffect : public IFX // the effect that sets up a 16 bit Zero-Value as its result.
	{
		using IFX::IFX;
		virtual ~ZeroEffect() = default;
	};
	struct ConstEffect : public IFX // WTF did I make a distinction, here? [because a position was free]
	{
		uint8_t	 parameter_id{ 128 };
		uint16_t const_value;
		ConstEffect( MusicPacket& parent, const Emulation::CPUMemory& mem, uint8_t index );
		virtual ~ConstEffect() = default;
	};
	struct SweepRow
	{
		bool	 loop{ false };
		uint8_t	 steps{ 0 };
		uint16_t payload{};
	};
	struct SweepEffect : public IFX
	{
		bool					has_initial{};
		bool					no_reset{};
		uint16_t				initial{};
		std::vector< SweepRow > rows;
		SweepEffect( const Emulation::CPUMemory& mem, uint8_t index );
		virtual ~SweepEffect() = default;
	};
	struct TriGenEffect : public IFX
	{
		uint8_t frqid_downset;	// Parameter 1
		uint8_t quarter_period; // Parameter 2, 6bits
		bool	start_upwards{ true }, single_shot{ false };
		TriGenEffect( MusicPacket& parent, const Emulation::CPUMemory& mem, uint8_t index );
		virtual ~TriGenEffect() = default;
	};
	struct Effect
	{
		enum Modulator : uint8_t { MOD_ZERO, MOD_CONST, MOD_SWEEP, MOD_TRIGEN } modulator{ Modulator::MOD_ZERO };
		uint8_t cumInitId, paramId;
		bool	in_use{ false };
		IFX		effect;
		void	initialize( MusicPacket& parent, const Emulation::CPUMemory& mem, int index );
				operator bool() const noexcept { return in_use; }
	};

	struct ControlRow
	{
		uint8_t	 ctrl, delay;
		uint16_t payload;
		bool	 drum, prev, loop, stop;
	};

	struct Instrument // instruments need their control table range to be "usable"
	{
		std::vector< ControlRow > CTRL; // empty control → unused
		uint8_t					  mfx{ 0x80 }, xfx{ 0x80 }, par0, par1, flags;
		bool					  filterInstrument{ false };
		void initialize( MusicPacket& parent, const Emulation::CPUMemory& mem, int index, bool voice_seq );
			 operator bool() const noexcept { return !CTRL.empty(); }
	};

	// commands simply resemble the command table for now.
	struct Command
	{
		uint8_t type{ 0xff }; // initially no type → unused
		uint8_t parameterId;
		void	initialize( MusicPacket& parent, const Emulation::CPUMemory& mem, int index );
				operator bool() const noexcept { return type < 0xff; }
	};

	struct PackedSequenceInformation
	{ // Sequence Information structure
		struct SEV : public Editor::Event
		{
			bool	one_byte{ true }, frq5{ false }, cmd3{ false }, set_base{ false };
					operator uint8_t() const noexcept { return uint8_t( m_Reserved ); }
			uint8_t operator=( uint8_t duration ) noexcept { return ( uint8_t ) ( m_Reserved = duration ); }
		};

		std::vector< SEV >		   ir;
		Editor::IDataSourceEvents* ds{};
		int						   usage{};
		uint16_t				   tocks{}, lstEvtTock{};
		uint8_t					   id{}, size{}, insBank{}, minDur{}, baseFrq{ 0xff }, baseCmd{ 0xff };
		bool					   voice_sequence{ true };
		enum SPE : uint8_t { Packable, InstrumentBank, CommandRange, NoteRange, Packed } packable{};
			 operator bool() const noexcept { return usage; }

		// initialize from memory representation "EDITOR_LAYOUT" into intermediate rep
		bool initialize( MusicPacket& parent, const Emulation::CPUMemory& mem, int index );
		// read and parse the sequence content using previously polled information
		bool read( const Emulation::CPUMemory& mem, uint16_t addr );
		// secondary run after order decomposition: now the sequence usage is known, thus instruments
		// and commands can be decomposed.
		void parseUsage( MusicPacket& parent, const Emulation::CPUMemory& mem );
		void clear( Emulation::CPUMemory& mem, int duration, bool is_voice = true );
	};

	struct OrderEvent
	{
		int tock{}, dur{ INT_MAX };
		struct
		{ // default init are "empty"-sentinels!
			uint8_t transpose{};
			uint8_t sequence{ 0xff };
			uint8_t access_order{ 0xff }; // undefined access order!
		} track[ 4 ];
		enum class RowType : int { row, loop, stop } type{ RowType::stop };
	};
	using Order = std::vector< OrderEvent >;

	struct Song
	{
		Order		order;
		int			loop{ -1 }; // tock-index
		uint8_t		tempo_index, start_delay_ticks, initial_volume, frame_rate_id;
		// Auxiliary data
		std::string name;
		bool		initialize( MusicPacket& parent, const Emulation::CPUMemory& mem, int index );
					operator bool() const noexcept { return !order.empty(); }
	};

	// a complete intermediate packet of music - as used to with C64 music: there are hard restrictions
	// posed by the system and driver architectures.  Thus we use std::array for all elements with a
	// restricted count.
	struct MusicPacket
	{
		std::array< Instrument, 64 >				 instruments;
		std::array< Command, 128 >					 commands;
		std::array< Effect, 128 >					 effects;
		std::array< Parameter, 256 >				 parameters;
		std::array< uint16_t, 64 >					 cumulatorInit;
		// Sequences use instruments and commands - and they are EXACTLY what we get from SF2
		std::array< PackedSequenceInformation, 128 > sequences;
		// The list of songs connects all pieces together, as it provides the order
		std::array< Song, 16 >						 songs;
		int											 song_count{};

		// read a song from memory representation "EDITOR_LAYOUT" into intermediate rep
		bool										 initialize( const Emulation::CPUMemory& mem );
		bool										 initializeEmpty( Emulation::CPUMemory& mem );
		uint8_t										 initializeSong( Emulation::CPUMemory& mem );

		// Virtual data updates:
		//	It depends on the previous changes, which pieces of data need to be "refreshed".
		// 	- song_changed: A song was created, or its order was modified (resp. one of its virtual orders).
		// 	  				_song table in memory should be up-to-date, already.
		// 					Virtual orders must have changed for this specific song, thus the real driver
		//					order for that song needs to be updated.  When creating a new song, sequence
		//					usage etc. is kept up to date, deleting a song is NYI.
		//	- sequence_changed:
		//					A sequence manipulation makes it necessary to check, if order access
		//					patterns changed due to the sequence edit (e.g. lastEventTock did change).
		//					If so: the corresponding order(s) need re-evaluation so they still mirror
		//					the virtual table's contents.
		// 	- instruments_changed:
		//	- tables_changed:
		//					These two booleans are given in case we receive callbacks on table editing.
		//					They shall be used to keep internal records up to date - e.g. VDA READS
		//					modified instruments / tables from emulation memory into local data structures.
		void VirtualDataUpdate( int song_changed, int sequence_changed, bool instruments_changed, bool tables_changed );
	};

} // namespace ATMDS_4
