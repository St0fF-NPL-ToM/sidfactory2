#include "ATMDS_4-DataDesign.h"

#include "utils/logging.h"
#include "runtime/editor/global_constants.h"

#include "foundation/base/assert.h"

#include <algorithm>
#include <set>


namespace ATMDS_4
{
	ConstEffect::ConstEffect( MusicPacket& parent, const Emulation::CPUMemory& mem, uint8_t index )
		: IFX( mem, index )
		, parameter_id( mem[ _effect_c1 + index ] )
		, const_value( ( mem[ _params_c0 + parameter_id ] << 8 ) | mem[ _params_c1 + parameter_id ] )
	{ parent.parameters[ index ] = { uint8_t( const_value >> 8 ), uint8_t( const_value & 0xff ), Parameter::in_use }; }


	SweepEffect::SweepEffect( const Emulation::CPUMemory& mem, uint8_t index )
		: IFX( mem, index )
		, has_initial( mem[ _sweep_c0 + index ] & 0x80 )
		, no_reset( mem[ _sweep_c0 + index ] & 0x40 )
		, initial( has_initial ? mem[ _sweep_c1 + index ] << 8 | mem[ _sweep_c2 + index ] : 0u )
	{
		// read sweep table into intermediate format
		int ti{ index + int( has_initial ) };
		do {
			auto& r	  = rows.emplace_back();
			r.loop	  = mem[ _sweep_c0 + ti ] & 0x80;
			r.steps	  = mem[ _sweep_c0 + ti ] & 0x7f;
			r.payload = ( mem[ _sweep_c1 + ti ] << 8 ) | mem[ _sweep_c2 + ti ];
		} while ( ++ti < 256 && !rows.back().loop );
		// overwork loop pointer, in case there is one:
		//	- zero means "stop" → translated to 0xffff
		//	- anything else is an index in the table → must offset, as local table only contains
		//	  effect-local entries, thus positions.
		if ( auto& r = rows.back(); r.loop )
			// should always be the case! → make it either point into indices, or -1
			r.payload = r.payload ? r.payload - index : 0xffff;
	}


	TriGenEffect::TriGenEffect( MusicPacket& parent, const Emulation::CPUMemory& mem, uint8_t index )
		: IFX( mem, index )
		, frqid_downset( mem[ _params_c0 + index ] )
		, quarter_period( mem[ _params_c1 + index ] & 0x3f )
		, start_upwards( mem[ _params_c1 + index ] & 0x80 )
		, single_shot( mem[ _params_c1 + index ] & 0x40 )
	{ parent.parameters[ index ] = { frqid_downset, mem[ _params_c1 + index ], Parameter::in_use }; }


	void Effect::initialize( MusicPacket& parent, const Emulation::CPUMemory& mem, int index )
	{
		// The effect describes the modulator to use and optionally if results shall be cumulated
		// (if so: which starting value to apply)
		in_use	  = true;
		cumInitId = mem[ _effect_c0 + index ], paramId = mem[ _effect_c1 + index ];
		modulator = Modulator( ( cumInitId & 0b11000000 ) >> 6 );
		cumInitId &= 0b00111111;
		switch ( modulator ) {
			case Modulator::MOD_ZERO: effect = ZeroEffect(); break;
			case Modulator::MOD_CONST: effect = ConstEffect( parent, mem, paramId ); break;
			case Modulator::MOD_SWEEP: effect = SweepEffect( mem, paramId ); break;
			case Modulator::MOD_TRIGEN: effect = TriGenEffect( parent, mem, paramId ); break;
		}
	}


	void Instrument::initialize( MusicPacket& parent, const Emulation::CPUMemory& mem, int index, bool vi )
	{
		// Instruments have 6 Parameters:
		//	CTRL-Table-Index, MFX (Modificator-Effect), XFX (Extra-FX (e.g. Filter-Instr. to use))
		//	Flags, Par0, and Par1 → get those, first …
		filterInstrument = !vi;
		mfx				 = mem[ _ins_fx + index ];
		xfx				 = mem[ _ins_xi + index ];
		flags			 = mem[ _ins_flags + index ];
		par0			 = mem[ _ins_par0 + index ];
		par1			 = mem[ _ins_par1 + index ];
		// build control table content
		auto ti			 = mem[ _ins_ti + index ];
		bool busy		 = true;
		do { // read the control table entry
			const auto cv = mem[ _control_c0 + ti ];
			const auto tv = mem[ _control_c1 + ti ];
			const auto df = mem[ _control_c2 + ti ];
			if ( cv < 0x90 )
				if ( df & 1 ) // drum mode
					CTRL.emplace_back(
						cv, ( df & 0b11110 ) >> 1, ( tv << 8 ) | ( df & 0b11100000 ), true, false, false, false );
				else // ARP mode
					CTRL.emplace_back( cv, ( df & 0b1111110 ) >> 1, tv, false, bool( df & 0x80 ), false, false );
			else CTRL.emplace_back( cv, 0, tv, false, false, cv == 0x90, cv == 0x91 ), busy = false;
		} while ( busy && ++ti < 256 );
		// Modificator-Effect:
		if ( mfx < 128 ) parent.effects[ mfx ].initialize( parent, mem, mfx );
		// Extra-Effect: either filter instrument selection or on the filter: frqoffset-modulator-effect
		if ( xfx < 128 )
			if ( vi ) parent.effects[ xfx ].initialize( parent, mem, xfx );
			else parent.instruments[ xfx ].initialize( parent, mem, xfx, false );
	}


	void Command::initialize( MusicPacket& parent, const Emulation::CPUMemory& mem, int index )
	{
		type		= mem[ _cmd_id + index ];
		parameterId = mem[ _cmd_param + index ];
		switch ( type ) {
			// commands using a parameter ID
			case CMD::ADSR: // simple parameter init...
				parent.parameters[ parameterId ] = { mem[ _params_c0 + parameterId ], mem[ _params_c1 + parameterId ],
													 Parameter::in_use };
				break;
			// single / no parameter commands:
			default: break;
		}
	}


	bool PackedSequenceInformation::initialize( MusicPacket& parent, const Emulation::CPUMemory& mem, int si )
	{
		id			 = si;
		size		 = mem.GetByte( ATMDS_4::_seq_size + si );
		baseFrq		 = mem.GetByte( ATMDS_4::_seq_frqbase + si );
		baseCmd		 = mem.GetByte( ATMDS_4::_seq_cmdbase + si );
		const auto c = mem.GetByte( ATMDS_4::_seq_insdur + si );
		minDur		 = c & 0x1f;
		insBank		 = c & 0x20;
		packable	 = size > 0 ? SPE::Packed : SPE::Packable;
		ds			 = nullptr;	 // if this function is called, previous data is dismissed.
		usage		 = 0;		 // reset usage counter
		lstEvtTock = tocks = -1; // values unknown!
		return read( mem, _seq0 + 256 * si );
	}

	bool PackedSequenceInformation::read( const Emulation::CPUMemory& mem, uint16_t addr )
	{
		ir.clear(); // clear internal extra-event list, it will be rebuilt
		const uint8_t NoHR = 0x80, CMD = 0x40, NoFRQ = 0x20, SetBase = 0x80;
		uint8_t		  src{}, lcs{ 0xff }, lis{ 0xff }, nb{ baseFrq }, cb{ baseCmd };

		while ( src < size ) {
			/* starting a row */ ++tocks;
			auto&	   I  = ir.emplace_back();
			const auto b0 = mem[ src++ ];
			const auto b1 = mem[ src ];
			I			  = minDur; // operator to set duration
			// Instrument setup variants: %0x1xxxxx
			if ( ( b0 & ( NoHR | NoFRQ ) ) == NoFRQ ) {
				lis = I.m_Param = insBank ^ ( b0 & 0x3f );
				// INS+noCMD → Note is full with rebase
				if ( ( b0 & ( NoHR | CMD | NoFRQ ) ) == NoFRQ ) {
					I.m_Payload = b1 & 0x7f;
					if ( b1 & 0x80 ) nb = I.m_Payload, I.set_base = true;
					I.frq5 = I.one_byte = false;
				}
			}
			// Pause setup variants: %1x1xxxxx
			if ( ( b0 & ( NoHR | NoFRQ ) ) == ( NoHR | NoFRQ ) ) {
				// Read sentinel and duration
				I = uint8_t( I ) + ( ( b0 >> 1 ) & 7 );
				switch ( b0 & 0b00010001 ) {
					case 00: I.m_Payload = ( uint8_t ) ATMDS_4::SEQ_PAYLD::EMPTY; break;
					case 01: I.m_Payload = ( uint8_t ) ATMDS_4::SEQ_PAYLD::GATE; break;
					case 16: I.m_Payload = ( uint8_t ) ATMDS_4::SEQ_PAYLD::MARK2; break;
					case 17: I.m_Payload = ( uint8_t ) ATMDS_4::SEQ_PAYLD::MARK; break;
				}
				I.cmd3 = false;
			}
			// Notes in b0: Tied Note, single Note without instrument → Y,X,0
			if ( ( b0 & NoFRQ ) == 0 ) {
				I.m_Payload = nb + ( b0 & 0x1f );
				I.frq5		= true;
				if ( b0 & NoHR ) I.m_Param = ( uint8_t ) ATMDS_4::SEQ_PARAM::LEGATO;
			}
			// So, this should conclude b0 contents … 2-byte-options left:
			// - b1 is shared, b1 is freq, b1 is cmd
			// → b1 is freq happens on: HR+INS+NOCMD → already implemented
			if ( ( b0 & ( NoHR | CMD | NoFRQ ) ) == 0b01100000 ) { // HR+CMD+NoFRQ = shared
				lcs = I.m_Command = ( b1 >> 5 ) + cb;
				I.m_Payload		  = ( b1 & 0x1f ) + nb;
				I.cmd3 = I.frq5 = true;
				I.one_byte		= false;
			} else if ( b0 & CMD ) {
				lcs = I.m_Command = b1 & 0x7f;
				I.cmd3 = I.one_byte = false;
				if ( b1 & 0x80 ) cb = I.m_Command, I.set_base = true;
			}
			lstEvtTock = tocks;
			tocks += ( uint8_t ) I;
		}
		return tocks > 0; // true if there were any tocks to count ...
	}

	void PackedSequenceInformation::parseUsage( MusicPacket& parent, const Emulation::CPUMemory& mem )
	{
		// so, this time we simply parse the already read internal representation and delegate actions.
		for ( int row{}; ir.size() > row; ) {
			auto& r = ir[ row++ ];

			if ( r.m_Param < uint8_t( SEQ_PARAM::EMPTY ) ) // Instrument selection
				parent.instruments[ r.m_Param ].initialize( parent, mem, r.m_Param, voice_sequence );

			if ( r.m_Command != uint8_t( SEQ_COMND::EMPTY ) ) // Command execution
				parent.commands[ r.m_Command ].initialize( parent, mem, r.m_Command );
		}
	}

	// Duration is given in Bars / Tocks (stored as a delay - e.g. D-1)
	void PackedSequenceInformation::clear( Emulation::CPUMemory& mem, int duration, bool vs )
	{
		// ATMDS-4-Solution: the minimum duration encountered inside a Sequence is kept inside mgmtData.
		// Thus, those sequences are a one-byte single pause with GAT off.
		ir = std::vector< SEV >{ 1 }; // one empty SEV describes that pause
		// begin pumping that data into memory
		// → this is a sequence with one non-extending pause, using this minimum duration.
		mem.SetByte( _seq0 + 256 * id, ATMDS_4::SEQ_NoHR | ATMDS_4::SEQ_NoFRQ );
		mem.SetByte( _seq_size + id, size = 1 );
		mem.SetByte( _seq_insdur + id, minDur = duration - 1 );
		mem.SetByte( _seq_frqbase + id, baseFrq = 0 );
		mem.SetByte( _seq_cmdbase + id, baseCmd = 0 );
		tocks		   = duration;
		voice_sequence = vs;
		usage = lstEvtTock = insBank = 0;
		packable					 = Packed;
		ds							 = nullptr;
	}


	bool Song::initialize( MusicPacket& packet, const Emulation::CPUMemory& mem, int index )
	{
		// read memory
		const auto oaddr  = mem.GetWord( _song + index * 8 );
		const auto laddr  = mem.GetWord( _song + index * 8 + 2 );
		tempo_index		  = mem[ _song + index * 8 + 4 ];
		start_delay_ticks = mem[ _song + index * 8 + 5 ];
		initial_volume	  = mem[ _song + index * 8 + 6 ];
		frame_rate_id	  = mem[ _song + index * 8 + 7 ];
		// determine operation: oaddr != 0 → order defined == song defined
		//						laddr == 0 → order stops at end
		//						laddr > oaddr → order loops
		// Order loop case is hard to "take apart" …
		//
		if ( oaddr ) {
			// start traversing the song, so we can get an overview which
			// sequences are filter and which are voice.
			uint16_t rdPos				 = oaddr;
			int		 tocks				 = 0, rowAccessed;
			int		 nxtAccessTock[ 4 ]	 = { 0 }; // which is the next tock resp. track will access the order?
			int		 nxtSeqDoneTock[ 4 ] = { 0 }; // which is the next tock resp. track will access the order?
			bool	 keepTock;					  // marker if a track only received TRP value
			order.reserve( 256 );
			order.resize( 1 ); // init first item (in case of "really empty") via defaults
			while ( mem[ rdPos ] != ( uint8_t ) ORD_PARAM::LOP ) {
				// build the Order Row by row. Very first row has its "tock" initialized to zero
				auto& row	= order.back();
				rowAccessed = 0;
				row.type	= OrderEvent::RowType::row;
				do
					for ( int track = 3; track >= 0; --track ) {
						keepTock = false;
						// access order of tracks on the same tick is backwards
						if ( nxtAccessTock[ track ] == tocks ) {
							const auto V = mem[ rdPos++ ];			 // track pulls a byte from the order
							if ( V < ( uint8_t ) ORD_PARAM::TRPL ) { // a sequence ID
								// → mark sequence usage
								packet.sequences[ V ].voice_sequence = track < 3;
								packet.sequences[ V ].usage++;
								// then update current row and running vars - this access tock is "done on this
								// track"
								row.dur = std::min( row.dur, ( int ) packet.sequences[ V ].tocks );
								row.track[ track ].access_order = rowAccessed++;
								row.track[ track ].sequence		= V;
								nxtAccessTock[ track ]			= packet.sequences[ V ].lstEvtTock;
							} else {
								row.track[ track ].transpose = V;
								keepTock					 = true; // must be TRP, as LOP sentinel is while-loop-gate
							}
						}
					}
				while ( keepTock ); // this should conclude a tock's fetch operations … thus finish a "order row"
				tocks					  = std::min( std::min( nxtAccessTock[ 0 ], nxtAccessTock[ 1 ] ),
													  std::min( nxtAccessTock[ 2 ], nxtAccessTock[ 3 ] ) );
				// now, tocks have advanced till the next "fetch operation".  Time to add another row …
				order.emplace_back().tock = row.tock + row.dur; // This already sets the tock of the end sentinel!
			}
			order.back().dur  = 0;
			order.back().type = laddr ? OrderEvent::RowType::loop : OrderEvent::RowType::stop;
			return true;
		} else return false;
	}


	bool MusicPacket::initialize( const Emulation::CPUMemory& mem )
	{
		// First step: read sequence information as well as interpret sequence data
		// to build up the intermediate representation inside the Architecture.
		//
		//	Receiving: the important "last event tock" per sequence.
		//
		for ( int si = 0; si < 128; ++si ) sequences[ si ].initialize( *this, mem, si );
		//
		//	Now, we should try to initialize the Songs
		//  - which marks sequences usage	[ voice | filter ]
		//	- creates an internal order list comparable to the SF2 play markers
		//	- returns song_exists-state
		//
		for ( int s = 0; s < 16; ++s ) song_count += int( songs[ s ].initialize( *this, mem, s ) );
		//
		//	Re-Traverse sequences:
		//	-	find used instruments:
		//		-	distinguish voice / filter instruments
		//		-	accordingly, parse effects and parameters
		//	-	find used commands:
		//		-	accordingly, parse effects and parameters
		for ( int si = 0; si < 128; ++si )
			if ( sequences[ si ].packable == PackedSequenceInformation::Packed )
				sequences[ si ].parseUsage( *this, mem );

		return true;
	}

	bool MusicPacket::initializeEmpty( Emulation::CPUMemory& mem )
	{
		// What exactly does "empty" mean?  "Prepare an initial memory configuration", I'd say …
		mem.Set( 0x01, _seq_size, 128 );   // single byte sequences
		mem.Set( 0x0f, _seq_insdur, 128 ); // duration 16, insBank #0
										   // unset bases, resets everything following to zero!
		mem.Set( 0x00, _seq_frqbase, _seq0 + 256 * 128 - _seq_frqbase );
		mem.Set( 0xff, _cmd_id, 128 );	   // commands should have no type initially
		mem.Set( 0xff, _ins_fx, 64 );	   // initial INS cfg.: no FX
		mem.Set( 0xff, _ins_xi, 64 );	   // initial INS cfg.: no FX
		mem.Set( 0x91, _control_c0, 256 ); // set CTRL value "STOP" on all rows
		mem.Set( 0x80, _sweep_c0, 256 );   // same about Sweeps.
		for ( int s = 0; s < 128; ++s )	   // prepare sequence pointers
			mem.SetByte( _seq_lo + s, uint8_t( ( _seq0 + s * 256 ) & 0xff ) ),
				mem.SetByte( _seq_hi + s, uint8_t( ( _seq0 + s * 256 ) >> 8 ) ),
				mem.SetByte( _seq0 + 256 * s, SEQ_NoHR | SEQ_NoFRQ ); // single pause sequence
		if ( initializeSong( mem ) == 0 )							  // but I guess one song should be initialized
			return initialize( mem );								  // and virtual data also needs to be reset.
		else return false;
	}

	uint8_t MusicPacket::initializeSong( Emulation::CPUMemory& mem )
	{
		int		 song{};
		uint16_t lastOA{};
		auto	 findNextUnused = [ & ]( int si )
		{
			while ( si < 128 && sequences[ si ].usage == 0 && sequences[ si ].size < 2 ) ++si;
			return si;
		};
		// first, find an unused song by scanning for undefined order addresses:
		while ( song < 16 && ( lastOA = mem.GetWord( _song + 8 * song ) > 0 ) ) ++song;

		if ( song < 16 ) {
			// Check the amount of unused sequences: a song with less than 2 distinct order rows
			// doesn't make up for music, I'd guess.  Which leads to the conclusion, that 16 songs
			// are way too much for only 128 distinct sequences …
			int free_seq{}, min_free{ 0xff }, si{};
			for ( ; si < 128; ++si )
				if ( sequences[ si ].usage == 0 ) ++free_seq, min_free = std::min( min_free, si );

			// find next order address: error state in case "out of memory"!
			const uint16_t newOA = ( lastOA ? ( lastOA + 256 ) & 0xff00 : _order0 );

			// prepare data for a "stopping" song.
			if ( newOA < _seq0 && free_seq > 7 ) {
				// First: prepare init data (the same for all songs, adjustable in the editor.)
				const uint8_t song_init[] = {
					uint8_t( newOA & 255 ), uint8_t( ( newOA >> 8 ) & 0xffu ), 0, 0, 0, 4, 15, 0 };
				mem.SetData( _song + 8 * song, song_init, sizeof( song_init ) );

				// Now, prepare the order and first empty sequences.
				for ( int _trk{ 3 }, i{}; _trk >= 0; --_trk, ++i ) {
					mem.SetByte( newOA + i, free_seq ); // add sequence to order
					// set it up
					sequences[ free_seq ].clear( mem, 16, bool( _trk != 3 ) );
					sequences[ free_seq ].usage++;
				}
				mem.SetByte( newOA + 4, 0xff ); // set end marker
				return song;
			}
		}
		return 0xff;
	}

	void MusicPacket::VirtualDataUpdate( int  song_changed,
										 int  sequence_changed,
										 bool instruments_changed,
										 bool tables_changed )
	{
		if ( song_changed >= 0 && song_changed < 16 ) { // updates after song changes
		}
		if ( sequence_changed >= 0 && sequence_changed < abs( _seq_hi - _seq_lo ) ) {}
		if ( instruments_changed ) {}
		if ( tables_changed ) {}
	}

} // namespace ATMDS_4
