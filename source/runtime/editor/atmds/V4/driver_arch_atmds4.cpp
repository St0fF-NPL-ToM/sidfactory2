#include "driver_arch_atmds4.h"

#include "runtime/editor/global_constants.h"
#include "runtime/editor/driver/driver_info.h"
#include "runtime/emulation/cpumemory.h"
#include "runtime/editor/auxilarydata/auxilary_data_collection.h"
#include "runtime/editor/auxilarydata/auxilary_data_table_text.h"

#include "foundation/base/assert.h"

#include <algorithm>
#include <regex>

namespace Editor
{
#define SN SentinelType::NoSentinel

	template < int bits >
	struct rng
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

	void DriverArchitectureATMDS4::InitSeqDataFromMemoryIfAvailable( const IDataSourceEvents& inData ) noexcept
	{
		// this call should collect the whole "internal" sequence_info table
		const auto sz = inData.m_DriverInfo.GetMusicData().m_SequenceCount;
		m_SequenceInfo.resize( ( size_t ) sz );
		for ( int i = 0; i < sz; ++i ) {
			auto& s		 = m_SequenceInfo[ i ];
			s.size		 = inData.Peek( ATMDS_4::_seq_size + i );
			const auto c = inData.Peek( ATMDS_4::_seq_insdur + i );
			s.minDur	 = c & 0x1f;
			s.insBank	 = c & 0x20;
			s.baseFrq	 = inData.Peek( ATMDS_4::_seq_frqbase + i );
			s.baseCmd	 = inData.Peek( ATMDS_4::_seq_cmdbase + i );
			s.packable	 = s.size ? SI::Packed : SI::Packable;
		}
	}

	DriverArchitectureATMDS4::DriverArchitectureATMDS4()
		: IDriverArchitecture( { { -0x3f, 0x3f, 0xbf, 0x00 },
								 { { SentinelType::Empty, 0x00, "  " },
								   { SentinelType::Loop, 0xff, "loop" },
								   { SentinelType::Stop, 0xfe, "stop" } } },
							   { { 0, 0, 0, 0 }, {} }, { { 0x00, 0x7f, 0x00, 0x00 }, {} },
							   { { 0x00, 0x3f, 0x0 },
								 { { SentinelType::Empty, 0x80, "  " },
								   { SentinelType::Legato, 0xf0, "**" },
								   { SentinelType::Stop, 0xff, "  " } } },
							   { { 0x00, 0x7f, 0x00 }, { { SentinelType::Empty, 0x80, "  " } } },
							   { { 0x00, 0x5f, 0x00 },
								 { { SentinelType::Empty, 0xfe, "---" },
								   { SentinelType::Gate, 0xff, "+++" },
								   { SentinelType::Mark, 0xfd, "+o+" },
								   { SentinelType::Mark2, 0xfc, "-o-" } } } )
	{}

	bool DriverArchitectureATMDS4::MayPushData( IDataSourceEvents& s, const DriverInfo& di, const DriverState& ds )
	{
		if ( typeid( s ) == typeid( DataSourceOrderList ) ) {
			return true;
		} else {
			// Test driver for current playback position. Sequence interpretation will fail if changes are applied while
			// reading behind the point of insertion. Orders may jump, but normally, if inserting orders, playback is
			// disabled.
			if ( ds.GetPlayState() == DriverState::PlayState::Playing ) {
				const auto& dc = di.GetDriverCommon();
				const auto	id = s.GetId();
				const auto	sc = di.GetMusicData().m_SequenceCount;
				// check all tracks, if they're currently processing this sequence
				for ( int i = 0; i < 4; ++i )
					if ( s.Peek( dc.m_CurrentSequenceAddress + 7 * i ) == id ) return false;
				// The sequence is not currently processed - we can update sequence data as well as sequence info data.
				s.Poke( ATMDS_4::_seq_size + id, m_SequenceInfo[ id ].size );
				s.Poke( ATMDS_4::_seq_insdur + id,
						( m_SequenceInfo[ id ].minDur & 0x1f ) | ( m_SequenceInfo[ id ].insBank & 0x20 ) );
				s.Poke( ATMDS_4::_seq_frqbase + id, m_SequenceInfo[ id ].baseFrq );
				s.Poke( ATMDS_4::_seq_cmdbase + id, m_SequenceInfo[ id ].baseCmd );
			}
			return true;
		}
	}

	EventsPackResult DriverArchitectureATMDS4::PackEvents( const IDataSourceEvents& inData, uint8_t* od )
	{
		if ( typeid( inData ) == typeid( DataSourceOrderList ) ) {
			int				   out{}, trp{};
			std::vector< int > rowStarts( 1, out );

			for ( int row{}; row < inData.GetSize(); ++row ) {
				// Finde die Inhalte heraus:
				switch ( inData.GetSentinel( row, Semantic::Parameter ) ) {
					case SentinelType::NoSentinel: od[ out++ ] = inData.GetParameter( row );
					case SentinelType::Empty: od[ out++ ] = inData.GetPayload( row ); break;
					case SentinelType::Loop:
						od[ out++ ] = 0xff;
						od[ out++ ] = rowStarts[ inData.GetPayload( row ) ];
						break;
					default: od[ out++ ] = 0xfe; break; // STOP sentinel is left ...
				};
				// Schiebe die Startposition der "Row" in den Lookup-Speicher
				rowStarts.push_back( out );
			}
			// Create a buffer of the exact size of the packed data and copy the data into it
			if ( out < MAX_ORDER_PACKED_SIZE ) {
				uint8_t* pd = new uint8_t[ out ];
				memcpy( pd, od, out );
				return { pd, out };
			}
		} else {
			// First off: test packability, retrieve intermediate representation
			auto x = PPSequence( inData );
			if ( x.packable == SI::Packable ) {
				const auto	  SeqID = inData.GetId(); // ID and Architecture Access are a necessity!
				const auto	  Tied	= m_SequenceEvents.m_Param.m_Sentinels.GetSentinel( SentinelType::Legato );
				const auto	  NoCmd = m_SequenceEvents.m_Command.m_Sentinels.GetSentinel( SentinelType::Empty );
				const auto	  Gated = ( m_SequenceEvents.m_Payload.m_Sentinels.GetSentinel( SentinelType::Gate )
										^ m_SequenceEvents.m_Payload.m_Sentinels.GetSentinel( SentinelType::Empty ) );
				const auto	  Reset = ( m_SequenceEvents.m_Payload.m_Sentinels.GetSentinel( SentinelType::Gate )
										^ m_SequenceEvents.m_Payload.m_Sentinels.GetSentinel( SentinelType::Mark ) );
				const uint8_t NoHR = 0x80, CMD = 0x40, NoFRQ = 0x20, SetBase = 0x80;
				auto& arch	 = *static_cast< DriverArchitectureATMDS4* >( inData.m_DriverInfo.GetDriverArchitecture() );
				uint8_t *tgt = od, cfb{ x.baseFrq }, ccb{ x.baseCmd };

				auto	 getDur = [ & ]( int i, const auto& E )
				{
					int j{ 1 };
					for ( ; i + j < x.ir.size(); ++j ) // count following "same sentinels" without extra commands
						if ( x.ir[ i + j ].m_Payload != E.m_Payload || x.ir[ i + j ].m_Command != NoCmd ) break;
					return j - 1;
				};
				auto pauseBits = [ & ]( const auto& E, auto dur )
				{
					// Reset and Gate-Bits get mask-tested,
					// EvtDur: reduce by minDur, shift left once to fit into the mask
					return ( ( ( E.m_Payload & Reset ) ? 0x10 : 0 ) | ( ( E.m_Payload & Gated ) ? 1 : 0 ) )
						   | uint8_t( ( dur - x.minDur ) << 1 );
				};
				auto frq5Bits = [ & ]( const auto& E ) { return ( E.m_Payload - cfb ) & 0x1f; };
				auto frqBits  = [ & ]( const auto& E )
				{
					if ( E.set_base ) cfb = E.m_Payload;
					return ( E.set_base ? SetBase : 0 ) | E.m_Payload;
				};
				auto cmd3Bits = [ & ]( const auto& E ) { return ( ( ( E.m_Command - ccb ) & 7 ) << 5 ); };
				auto cmdBits  = [ & ]( const auto& E )
				{
					if ( E.set_base ) ccb = E.m_Command;
					return ( E.set_base ? SetBase : 0 ) | E.m_Command;
				};
				for ( int i{}; i < x.ir.size(); ++i ) {
					const auto& E  = x.ir[ i ];
					const auto	pl = E.m_Payload; // read current sentinel
					if ( E.one_byte ) {
						// Payloads fit into a byte: test, which ones
						if ( E.frq5 && E.m_Param == Tied ) { // a tied note?
							*( tgt++ ) = NoHR | frq5Bits( E );
							// As this is a tie-note, it will already have "minimum duration", thus maybe skip rows.
							i += x.minDur; // Mindur was already calculated, so no extra checking necessary.
						} else { // No frq5 and one_byte can only be a pause. Means: here we check duration further.
							int j{ getDur( i, E ) };
							*( tgt++ ) = NoHR | NoFRQ | pauseBits( E, j );
							i += j;
						}
					} else {							  // all 2-byte-schemes …
						if ( pl < 0x80 ) {				  // Notes - still one "tied" option left: with command setter
							if ( E.m_Command == NoCmd ) { // No Command Path: Note + Ins
								*( tgt++ ) = NoFRQ | ( E.m_Param & 0x1f ); // set INS+NOCMD+HR (cannot be tied!)
								*( tgt++ ) = frqBits( E );
							} else { // Note + CMD → can be tied
								*( tgt++ ) = ( E.m_Param == Tied ? NoHR : 0 ) | CMD | frq5Bits( E );
								*( tgt++ ) = cmdBits( E );
							}
							i += x.minDur; // Mindur was already calculated, so no extra checking necessary.
						} else {		   // no_note payload with more than 1 byte: Pause + CMD (only option)
							int j{ getDur( i, E ) };
							*( tgt++ ) = NoHR | CMD | NoFRQ | pauseBits( E, j );
							*( tgt++ ) = cmdBits( E );
							i += j;
						}
					}
				}
				const int sz = tgt - od;
				if ( sz < MAX_SEQUENCE_PACKED_SIZE ) {
					x.size = static_cast< uint8_t >( sz );
					x.ir.clear();
					x.packable = SI::Packed;
					// update internal sequence info - will be written as soon as MayPushData returns true!
					if ( m_SequenceInfo.size() <= SeqID ) m_SequenceInfo.resize( SeqID );
					m_SequenceInfo[ SeqID ] = x;
					// Create a buffer of the exact size of the packed data and copy the data into it
					uint8_t* pd				= new uint8_t[ sz ];
					memcpy( pd, od, sz );
					return { pd, sz };
				}
			}
		}
		return {}; // error state.
	}

	EventsUnpackResult DriverArchitectureATMDS4::UnpackEvents( IDataSourceEvents& o, uint8_t* inTernalBuffer )
	{
		if ( typeid( o ) == typeid( DataSourceOrderList ) ) {
			// Lies den Eingabestrom eines Tracks … ACHTUNG: Repeat nicht vergessen!
			unsigned			 index{}, pos{};
			std::map< int, int > rowStarts;
			bool				 trpC{ true }; // always tell SF2 to start with TRP #0
			rowStarts[ 0 ] = 0;
			EventsUnpackResult r{ .m_LastParameterSet = ( uint8_t ) m_OrderEvents.m_Param.m_Value.m_Offset,
								  .m_LastCommandSet	  = 0xff }; // no cmds in the orders, 0-bias for transpose

			do {
				uint8_t C = inTernalBuffer[ pos++ ];
				if ( C == 0xfe ) { // STOP
					o.SetSentinel( index, SentinelType::Stop, Semantic::Parameter );
					break;
				} else if ( C == 0xff ) {
					o.SetSentinel( index, SentinelType::Loop, Semantic::Parameter );
					o.SetValue( rowStarts[ inTernalBuffer[ pos++ ] ], index, Semantic::Payload );
					break;
				} else if ( C >= 0x80 ) {
					// Transposition Range is set up via the sentinel
					o.SetValue( C, index, Semantic::Parameter );
					trpC				 = true;
					r.m_LastParameterSet = o.GetParameter( index );
				} else { // eine Sequenz - also ein Event …
					// Sequenz selbst
					o.SetValue( C, index, Semantic::Payload );
					// Transpose-Änderung?
					if ( trpC ) o.SetParameter( index, r.m_LastParameterSet ), trpC = false;
					++index;
				}
			} while ( pos < MAX_ORDER_PACKED_SIZE );

			r.m_PackedSize		  = pos;
			r.m_Length			  = index + 1;
			r.m_PackingErrorState = ( pos >= MAX_ORDER_PACKED_SIZE );
			return r;
		} else {
			uint8_t *	  src{ inTernalBuffer }, D{}, lcs{ 0xff }, lis{ 0xff }, nb, cb;
			int			  row{ -1 };
			const auto	  SeqID = o.GetId();
			const uint8_t NoHR = 0x80, CMD = 0x40, NoFRQ = 0x20, SetBase = 0x80;
			if ( m_SequenceInfo.size() <= SeqID ) InitSeqDataFromMemoryIfAvailable( o );
			return { 0, 0, 0xff, 0xff, true };
			const auto& info = m_SequenceInfo.at( SeqID );
			nb = info.baseFrq, cb = info.baseCmd;
			while ( src < inTernalBuffer + info.size ) {
				auto&	   E  = o.ClearEvent( ++row );
				const auto b0 = *( src++ );
				const auto b1 = *( src );
				D			  = info.minDur;
				// Instrument setup variants: %0x1xxxxx
				if ( ( b0 & ( NoHR | NoFRQ ) ) == NoFRQ ) {
					lis = E.m_Param = info.insBank ^ ( b0 & 0x3f );
					// INS+noCMD → Note is full with rebase
					if ( ( b0 & ( NoHR | CMD | NoFRQ ) ) == NoFRQ ) {
						E.m_Payload = b1 & 0x7f;
						if ( b1 & 0x80 ) nb = E.m_Payload;
					}
				}
				// Pause setup variants: %1x1xxxxx
				if ( ( b0 & ( NoHR | NoFRQ ) ) == ( NoHR | NoFRQ ) ) {
					// Read sentinel and duration
					D += ( ( b0 >> 1 ) & 7 ) + 1;
					switch ( b0 & 0b00010001 ) {
						case 0:
							E.m_Payload = m_SequenceEvents.m_Payload.m_Sentinels.GetSentinel( SentinelType::Empty );
							break;
						case 1:
							E.m_Payload = m_SequenceEvents.m_Payload.m_Sentinels.GetSentinel( SentinelType::Gate );
							break;
						case 16:
							E.m_Payload = m_SequenceEvents.m_Payload.m_Sentinels.GetSentinel( SentinelType::Mark2 );
							break;
						case 17:
							E.m_Payload = m_SequenceEvents.m_Payload.m_Sentinels.GetSentinel( SentinelType::Mark );
							break;
					}
				}
				// Notes in b0: Tied Note, single Note without instrument → Y,X,0
				if ( ( b0 & NoFRQ ) == 0 ) {
					E.m_Payload = nb + ( b0 & 0x1f );
					if ( b0 & NoHR )
						E.m_Param = m_SequenceEvents.m_Param.m_Sentinels.GetSentinel( SentinelType::Legato );
				}
				// So, this should conclude b0 contents … 2-byte-options left:
				// - b1 is shared, b1 is freq, b1 is cmd
				// → b1 is freq happens on: HR+INS+NOCMD → already implemented
				if ( ( b0 & ( NoHR | CMD | NoFRQ ) ) == 0b01100000 ) { // HR+CMD+NoFRQ = shared
					lcs = E.m_Command = ( b1 >> 5 ) + cb;
					E.m_Payload		  = ( b1 & 0x1f ) + nb;
				} else if ( b0 & CMD ) {
					lcs = E.m_Command = b1 & 0x7f;
					if ( b1 & 0x80 ) cb = E.m_Command;
				}
				while ( D-- > 0 ) { // Repeat Sentinel Duration times / add Gate sentinels after Note
					auto& F = o.ClearEvent( ++row );
					F.m_Payload =
						( !( b0 & NoHR ) ? m_SequenceEvents.m_Payload.m_Sentinels.GetSentinel( SentinelType::Gate )
										 : E.m_Payload );
				}
			}
			o.ClearEvent( ++row ).m_Param = m_SequenceEvents.m_Param.m_Sentinels.GetSentinel( SentinelType::Stop );
			return { ( unsigned ) row, info.size, lis, lcs, false };
		}
	}

	EventsPackedRowPos DriverArchitectureATMDS4::GetNextIndexPackedPosition( const IDataSourceEvents& inSource,
																			 int inEventPosition, uint8_t* m_Data,
																			 uint16_t m_PackedSize ) const
	{
		if ( typeid( inSource ) == typeid( DataSourceOrderList ) ) {
			for ( uint8_t pos{}, trp{}, seq{}, row{}; pos < m_PackedSize; ) {
				// get "next" always means find "end of row"
				auto C = m_Data[ pos++ ];
				if ( C > 0x7f ) { // all commands are no sectors. But may be ends…
					if ( C < 0xfe ) {
						// Transpose command
						trp = uint8_t( C - m_OrderEvents.m_Param.m_Value.m_Offset );
					} else { // End Of Order markers …
						// End Song:
						if ( C == m_OrderEvents.m_Param.m_Sentinels.GetSentinel( SentinelType::Loop ) )
							pos = m_Data[ pos ]; // a loop simply loops on
						else break;
					}
					C = m_Data[ pos++ ];
				} else { // Sequence ID: row ends here.
					seq = C;
					if ( ++row == inEventPosition )
						return { true, pos < m_PackedSize && m_Data[ pos ] >= 0xfe, pos, seq, trp };
				}
			}
		} else {
			const auto SI = m_SequenceInfo.at( inSource.GetId() );
			// only packed sequence infos are complete - otherwise that sequence was in error state
			if ( SI.packable == SI::Packed ) {
				// Yes. This type is a left-over of non-unified order and sequence handling
				DataSourceSequence::PackedDataEventPosition ep;
				// base-Dur, no Ins, Length remaining …
				ep.m_CurrentDurationValue = SI.minDur;
				ep.m_CurrentInstrument	  = 0xff;
				ep.m_RemainingTicks		  = inSource.GetLength();

				// begin Sequence traversal to find position inEventPosition's next data ptr
				unsigned row{};
				uint8_t *src{ m_Data }, cmd{ 0xff }, N{}, baseCmd{ SI.baseCmd }, baseFrq{ SI.baseFrq },
					insBank{ SI.insBank };
				bool rowDone{ false }, hasNote{ false };
				while ( row < inEventPosition ) {
					// like the internal pipeline … first read both bytes, but advance only 1 position
					const uint8_t B0		  = *( src++ );
					const uint8_t B1		  = *src;
					// interpret leading MSBs
					const bool	  NoHR		  = B0 & 0x80;
					const bool	  hasCmd	  = B0 & 0x40;
					const bool	  NoB0Frq	  = B0 & 0x20;
					// split paths "no attack" / "attack"
					ep.m_CurrentDurationValue = SI.minDur;
					if ( NoHR ) {
						if ( hasCmd ) { // NoHR-Rows only use 2 bytes when enconding a command.
							cmd = ( B1 & 0x7f );
							if ( B1 & 0x80 ) baseCmd = cmd; // update baseCmd in case update-bit is set
							++src;							// only command uses 2nd byte
						}
						// no Attack cannot have an instrument. Thus if it has no FrqId in the first
						if ( NoB0Frq ) {								  // byte, it is a PAUSE.
							ep.m_CurrentDurationValue += ( B0 >> 1 ) & 7; // Pause duration is longer
						} else {										  // otherwise we happen to see a tied note row
							N = ( B0 & 0x1f ) | baseFrq;
						}
					} else {			 // Attack path always has a note, may have a command and single duration
						if ( NoB0Frq ) { // no freq in first byte means: instrument encoded
							ep.m_CurrentInstrument = B0 & 0x1f | insBank;
							if ( hasCmd ) { // instrument, command, note → FULL HOUSE!
								cmd = ( B1 >> 5 ) | baseCmd;
								N	= ( B1 & 0x1f ) | baseFrq;
							} else { // Instrument + Note - Row
								N = B1 & 0x7f;
								if ( B1 & 0x80 ) baseFrq = N; // update baseFrq in case update-bit is set
							}
							++src; // 2nd byte was used
						} else {   // Frq encoded in B0
							N = ( B0 & 0x1f ) | baseFrq;
							if ( hasCmd ) {
								cmd = ( B1 & 0x7f );
								if ( B1 & 0x80 ) baseCmd = cmd; // update baseCmd in case update-bit is set
								++src;							// only command uses 2nd byte
							}
						}
					}
					// advance this row
					row += ep.m_CurrentDurationValue, ep.m_RemainingTicks -= ep.m_CurrentDurationValue;
				}
				return { row > inEventPosition, ( src - m_Data ) >= SI.size, uint8_t( src - m_Data ),
						 ep.m_CurrentDurationValue, cmd };
			}
		}
		return { false, false, 0, 0, 0 };
	}

	DriverArchitectureATMDS4::SI DriverArchitectureATMDS4::PPSequence( const IDataSourceEvents& inData ) const noexcept
	{
		// ATMDS 4 uses FrqIdBase, CmdBase, InsBase for better SNR, stored outside the actual sequence data.
		// We need a "gather info" run through the sequence, first, to determine parameters and if at all
		// this sequence can be packed using the ATMDS 4 scheme.
		uint8_t			   frq_base{ 0xff }, cmd_base{ 0xff }, min_ins{}, max_ins{ 0xff };
		std::vector< int > f7_rows, c7_rows; // remember where the bases could be switched

		SI				   ir;
		rng< 6 >		   inss;
		// 1st lap: produce intermediate representation and lists of base-changeable-rows
		for ( int i{}; i < inData.GetLength(); ++i ) {
			// we need a length an not an end sentinel - wtf ...
			if ( inData.GetSentinel( i, Semantic::Parameter ) == SentinelType::Stop ) break;
			// So, no end sentinel - only "used rows" are extended
			auto& c	  = ir.ir.emplace_back( inData[ i ] );
			bool  ins = ( c.m_Param < 0x80 ), cmd = ( c.m_Command < 0x80 ), tie = ( c.m_Param == 0x80 );
			if ( c.m_Payload < 0x80 ) { // any Note Row
				c.frq5 = tie || ( ins && cmd );
				c.cmd3 = cmd && c.frq5;
				if ( !c.frq5 ) f7_rows.push_back( i );
			}
			if ( cmd && !c.cmd3 ) c7_rows.push_back( i );
			if ( ins ) inss.add( c.m_Param );
			c.one_byte = !( cmd || ins );
		}
		// determine packability → in case it is not packable: set errstate, return empty.
		if ( ( inss.i & 0x20 ) != ( inss.a & 0x20 ) ) { // Sequence is not packable. Set error state and return empty.
			ir.packable = SI::SPE::InstrumentBank;
			return ir;
		} else ir.insBank = inss.i & 0x20;
		// 2nd lap: find bases
		rng< 3 >   cmds;
		rng< 5 >   frqs;
		int		   dur{ -1 };
		const auto gated   = m_SequenceEvents.m_Payload.m_Sentinels.GetSentinel( SentinelType::Gate );
		uint8_t	   prev_pl = 0xff;
		for ( int i{}; i < ir.ir.size(); ++i ) {
			auto& e = ir.ir[ i ];
			if ( e.frq5 ) {
				// Try to extend the current range
				if ( !frqs.add( e.m_Payload ) ) { // failed …
					// at this point the sequence is either not packable, or there are already entries that
					// can shift the base bits.
					if ( ir.baseFrq == 0xff ) ir.baseFrq = frqs.i; // base range is set
					frqs = {};
					// search for a previous full note with "set" option unused, prior to the previous 5bit note.
					bool foundStart{ false }; // using our pre-recorded and emptied on the run list …
					while ( !f7_rows.empty() ) {
						auto r = f7_rows.front();
						if ( ir.ir[ r ].m_Payload <= e.m_Payload && ir.ir[ r ].m_Payload + 0x1f >= e.m_Payload ) {
							frqs.init( ir.ir[ r ].m_Payload );
							frqs.add( e.m_Payload );
							foundStart = ir.ir[ r ].set_base = true;
							break;
						} else f7_rows.erase( f7_rows.begin() );
					}
					if ( !foundStart ) {
						// Sequence is not packable. Set error state and return empty.
						ir.packable = SI::SPE::NoteRange;
						return ir;
					}
				} else {
					// Extension succeeded - remove prior f7_rows
					for ( auto it{ f7_rows.begin() }; it != f7_rows.end(); )
						if ( *it < i ) it = f7_rows.erase( it );
						else ++it;
				}
			}
			if ( e.cmd3 ) { // same game as with frqIds, only much stricter
				if ( !cmds.add( e.m_Command ) ) {
					if ( ir.baseCmd == 0xff ) ir.baseCmd = cmds.i;
					cmds = {};
					// search for a previous full cmd with "set" option unused, prior to the previous 3bit cmd.
					bool foundStart{ false };
					while ( !c7_rows.empty() ) {
						auto r = c7_rows.front();
						if ( ir.ir[ r ].m_Command <= e.m_Command && ir.ir[ r ].m_Command + 7 >= e.m_Command ) {
							cmds.init( ir.ir[ r ].m_Command );
							cmds.add( e.m_Command );
							foundStart = ir.ir[ r ].set_base = true;
							break;
						} else c7_rows.erase( c7_rows.begin() );
					}
					if ( !foundStart ) {
						// Sequence is not packable. Set error state and return empty.
						ir.packable = SI::SPE::CommandRange;
						return ir;
					}
				} else {
					// Extension succeeded - remove prior c7_rows
					for ( auto it{ c7_rows.begin() }; it != c7_rows.end(); )
						if ( *it < i ) it = c7_rows.erase( it );
						else ++it;
				}
			}
			// Durations need to be processed, too: any note takes the minimum duration, Pauses can add up wait-tocks.
			// So, to find out minimum duration we need to find out the minimum dur where "nothing changes."
			if ( ( ( prev_pl < 0x80 ) && ( e.m_Payload == gated ) ) || ( prev_pl == e.m_Payload ) ) ++dur;
			else {
				ir.minDur = std::min( ir.minDur, ( uint8_t ) dur );
				dur		  = 0;
				prev_pl	  = e.m_Payload;
			}
		}
		// If execution reaches here, sequence can be compressed.
		ir.packable = SI::SPE::Packable;
		return ir;
	}

	void DriverArchitectureATMDS4::SetEmptySequence( Emulation::CPUMemory* inCPUMemory, unsigned short inAddress )
	{
		FOUNDATION_ASSERT( inCPUMemory != nullptr );
		FOUNDATION_ASSERT( inCPUMemory->IsLocked() );

		// Empty as in "only has some pause" - but we don't get the "how long is empty"-value ... bad abstraction,
		// dudes!
		const auto seqId = ( inAddress - ATMDS_4::_seq0 ) >> 8;
		auto&	   si	 = m_SequenceInfo[ seqId ];
		// Sequence taking a 16 bar pause (where that 16 dur will be encoded by N-1)
		si.ir			 = std::vector< SI::SEV >{ 1 }; // one empty SEV describes that pause
		// begin pumping that data into memory
		inCPUMemory->SetByte( ATMDS_4::_seq_size + seqId, si.size = 1 );
		inCPUMemory->SetByte( ATMDS_4::_seq_insdur + seqId, si.minDur = 15 );
		inCPUMemory->SetByte( ATMDS_4::_seq_frqbase + seqId, si.baseFrq = 0 );
		inCPUMemory->SetByte( ATMDS_4::_seq_cmdbase + seqId, si.baseCmd = 0 );
		inCPUMemory->SetByte( inAddress, 0b10100000 ); // this is a sequence with one non-extending pause.
		si.packable = SI::Packed;
	}


	void DriverArchitectureATMDS4::SetEmptyOrderList( Emulation::CPUMemory* inCPUMemory, unsigned short inAddress )
	{
		FOUNDATION_ASSERT( inCPUMemory != nullptr );
		FOUNDATION_ASSERT( inCPUMemory->IsLocked() );

		unsigned char empty_orderlist_data[] = { 0, 0xff, 0 }; // as the others do it: seqId = 0, loop it.
		inCPUMemory->SetData( inAddress, empty_orderlist_data, sizeof( empty_orderlist_data ) );
	}

	void DriverArchitectureATMDS4::PostInitSetPlaybackIndices( std::vector< PlayMarkerInfo >& inPlayMarkerInfoList,
															   Emulation::CPUMemory*		  inCPUMemory,
															   const DriverInfo&			  inDriverInfo )
	{
		const auto&			driver_common = inDriverInfo.GetDriverCommon();
		const auto&			music_data	  = inDriverInfo.GetMusicData();

		const unsigned char track_count	  = music_data.m_TrackCount;

		if ( track_count == inPlayMarkerInfoList.size() ) {
			const unsigned short order_list_index_address		= driver_common.m_OrderListIndexAddress;
			const unsigned short sequence_index_address			= driver_common.m_SequenceIndexAddress;
			const unsigned short tick_counter_address			= driver_common.m_TickCounterAddress;
			const unsigned short current_sequence_address		= driver_common.m_CurrentSequenceAddress;
			const unsigned short current_transpose_address		= driver_common.m_CurrentTransposeAddress;
			const unsigned short current_event_duration_address = driver_common.m_CurrentSequenceEventDurationAddress;
			const unsigned short next_instrument_address		= driver_common.m_NextInstrumentAddress;

			for ( int i = 0; i < 7 * music_data.m_TrackCount; i += 7 ) {
				( *inCPUMemory )[ order_list_index_address + i ]  = inPlayMarkerInfoList[ i ].m_OrderListIndex;
				( *inCPUMemory )[ sequence_index_address + i ]	  = inPlayMarkerInfoList[ i ].m_SequenceIndex;
				( *inCPUMemory )[ tick_counter_address + i ]	  = inPlayMarkerInfoList[ i ].m_TickCounters;
				( *inCPUMemory )[ current_sequence_address + i ]  = inPlayMarkerInfoList[ i ].m_CurrentSequence;
				( *inCPUMemory )[ current_transpose_address + i ] = inPlayMarkerInfoList[ i ].m_CurrentTranspose;
				( *inCPUMemory )[ current_event_duration_address + i ] =
					inPlayMarkerInfoList[ i ].m_CurrentSequenceEventDuration;
				( *inCPUMemory )[ driver_common.m_SequenceInUseAddress + i ] =
					inPlayMarkerInfoList[ i ].m_SequenceInUse ? 1 : 0;

				if ( inPlayMarkerInfoList[ i ].m_NextInstrumentAddress >= 0x80 )
					( *inCPUMemory )[ next_instrument_address + i ] = inPlayMarkerInfoList[ i ].m_NextInstrumentAddress;
			}
		}
	}

	std::vector< uint16_t >
	DriverArchitectureATMDS4::GetOrderListsLength( const DriverInfo&						 di,
												   const Emulation::IMemoryRandomReadAccess& mem ) const noexcept
	{
		std::vector< uint16_t > res;
		auto&					md = di.GetMusicData();
		uint16_t				t0 = md.m_OrderListTrack1Address;
		for ( int s = 0; s < 8; s++ )
			for ( int t = 0; t < md.m_TrackCount; ++t )
				for ( int l = 0; l < 256; ++l ) // Tracks / Orders are easy: may not contain FE/FF except at END
					if ( auto b = mem[ t0 + 256 * ( s * md.m_TrackCount + t ) + l ]; b >= 0xfe )
						res.push_back( l + ( b == 0xff ? 2 : 1 ) ), l = 255;
		return res;
	}

	bool DriverArchitectureATMDS4::Supports( AdditionalFeatures feat ) const noexcept
	{ return ( feat == AdditionalFeatures::VirtualDataTables ); };

	void DriverArchitectureATMDS4::UpdateVirtualTableMemory( DriverInfo& di, Emulation::CPUMemory& mem ) noexcept
	{
		auto			it		  = std::find_if( di.GetTableDefinitions().begin(), di.GetTableDefinitions().end(),
												  [ & ]( const DriverInfo::TableDefinition& td )
												  { return ( td.m_ID == ( uint8_t ) ATMDS_4::SONG ); } );
		const auto		song_list = it->m_Address;
		const auto		song_cols = it->m_ColumnCount;
		const auto		sa		  = di.GetMusicData().m_Sequence00Address;
		char			tmp[ 256 ], ts[ 256 ];

		ATMDS4TrackCmd	tcmd;
		ATMDS4SectorCmd scmd;
		auto&			tate = di.GetAuxilaryDataCollection().GetTableText();

		// alway re-initialize sequence usage counter, as we have to update them anyways
		// to keep track if a sequence was already processed.
		m_SequenceUsage.resize( di.GetMusicData().m_SequenceCount, 0 );

		// parse all songs, all tracks, all used sequences …
		for ( int song = 0; song < 4; song++ ) {
			const auto track_pointers = song_list + ( song_cols * song );
			for ( int track = 0; track < 3; track++ ) {
				// use the song track data pointer to retrieve the track address
				const auto tp = mem.GetWord( track_pointers + 2 * track );
				// then get the track into easily accessible local mem
				mem.GetData( tp, tmp, 256 );

				// parse one track only regarding commands, but increment sequence usage count!
				for ( int pos = 0, trow = 0; pos < 256; pos++ ) {
					const uint8_t T = tmp[ pos ];
					// SPD command?
					if ( ( T > 0x60u ) && ( T < 0x80u ) ) tcmd.set( ATMDS4_CMD::uses_S, T & 0x1f );
					// VOL command?
					if ( ( T > 0xe0u ) && ( T < 0xf0u ) ) tcmd.set( ATMDS4_CMD::uses_V, T & 0x0f );
					// Sector
					if ( T < 0x60u ) {
						// find rowCmd, as row is finished with a sector id appearing - or push the new command
						if ( tcmd.m_c0 > 0 ) {
							auto id = m_TrackEventDef.GetTrackCommandIndex( tcmd );
							if ( id < 0 ) {
								m_TrackEventDef.m_OrderCommands.push_back( tcmd );
								tate.SetText( int( ATMDS4::TableID::TRACK_CMD ),
											  m_TrackEventDef.m_OrderCommands.size() - 1,
											  std::format( "{:s} - {}@{}", ( std::string ) tcmd, track, trow ) );
							} else {
								const auto& os = tate.GetText( int( ATMDS4::TableID::TRACK_CMD ), id );
								std::smatch ma;
								std::regex_match( os, ma, std::regex{ std::format( "{}@", track ) } );
								tate.SetText( int( ATMDS4::TableID::TRACK_CMD ), id,
											  ma.ready() ? std::format( "{:s},@{}", os, trow )
														 : std::format( "{:s}, {}@{}", os, track, trow ) );
							}
							tcmd = {};
						}
						// now, parse the sector in case it wasn't encountered, before …
						if ( m_SequenceUsage.at( T ) == 0 ) {
							mem.GetData( sa + ( 0x100 * T ), ts, 256 );
							for ( int sr{}, sp{}; sp < 256; sp++ ) {
								const uint8_t S = ts[ sp ];
								if ( S < 0x60u || S >= 0xfcu ) // row-end
								{ // row-end always makes a command "finished" - find or insert.
									if ( scmd.m_Uses != ATMDS4_CMD::none ) {
										auto it = std::find( m_SectorEventDef.m_SequenceCommands.begin(),
															 m_SectorEventDef.m_SequenceCommands.end(), scmd );
										if ( it == m_SectorEventDef.m_SequenceCommands.end() ) {
											m_SectorEventDef.m_SequenceCommands.push_back( scmd );
											tate.SetText( int( ATMDS4::TableID::SECTOR_CMD ),
														  m_SectorEventDef.m_SequenceCommands.size() - 1,
														  std::format( "{:s} - {}@{}", ( std::string ) scmd, T, sr ) );
										} else {
											const auto	id = it - m_SectorEventDef.m_SequenceCommands.begin();
											const auto& os = tate.GetText( int( ATMDS4::TableID::SECTOR_CMD ), id );
											std::smatch ma;
											std::regex_match( os, ma, std::regex{ std::format( "{}@", T ) } );
											tate.SetText( int( ATMDS4::TableID::SECTOR_CMD ), id,
														  ma.ready() ? std::format( "{:s},@{}", os, sr )
																	 : std::format( "{:s}, {}@{}", os, T, sr ) );
										}
										scmd.clear();
									}
									sr++;					 // increment row (why?)
									if ( S == 0xffu ) break; // end of sequence marker?
								} else if ( S < 0x80u ) {	 // glide table index and target note
									scmd.set( ATMDS4_CMD::uses_G, S & 0x1f );
									scmd.set( ATMDS4_CMD::none, ts[ ++sp ] );
									// after the glide-fx, sp points to the respective note
								} else if ( S == 0xf6u ) scmd.set( ATMDS4_CMD::uses_FP, ts[ ++sp ] );
								else if ( S == 0xf7u ) scmd.set( ATMDS4_CMD::uses_PP, ts[ ++sp ] );
								else if ( S == 0xf8u ) scmd.set( ATMDS4_CMD::uses_FF, ts[ ++sp ] );
								else if ( S == 0xf9u ) scmd.set( ATMDS4_CMD::uses_SR, ts[ ++sp ] );
								else if ( S == 0xfau ) scmd.set( ATMDS4_CMD::uses_AD, ts[ ++sp ] );
								// all other commands are single byte, thus we can ignore them.
							}
						}
						m_SequenceUsage[ T ]++;
						trow++;
					}
					// Song/Jump/Stop
					if ( T >= 0xF0u ) break;
				}
			}
		}
		// Command Tables sollten nun vollständig gebaut sein ... also übertragen.
		const auto& td = di.GetTableDefinitions();
		for ( const auto& t: td ) {
			auto SET = [ & ]( unsigned inAddress, const void* inSourceBuffer, unsigned inSourceBufferCount,
							  unsigned inElementSize )
			{
				if ( inSourceBufferCount > 0 )
					mem.SetData( inAddress, inSourceBuffer, inSourceBufferCount * inElementSize );
				else mem.Set( inAddress, 0, t.m_RowCount * t.m_ColumnCount );
			};
			if ( t.m_ID == static_cast< uint8_t >( ATMDS4::TableID::TRACK_CMD ) )
				SET( t.m_Address, m_TrackEventDef.m_OrderCommands.data(), m_TrackEventDef.m_OrderCommands.size(),
					 sizeof( ATMDS4TrackCmd ) );
			else if ( t.m_ID == static_cast< uint8_t >( ATMDS4::TableID::SECTOR_CMD ) )
				SET( t.m_Address, m_SectorEventDef.m_SequenceCommands.data(),
					 m_SectorEventDef.m_SequenceCommands.size(), sizeof( ATMDS4SectorCmd ) );
		}
	}

	std::vector< int >
	DriverArchitectureATMDS4::GetSequenceUsageCount( const DriverInfo&						   di,
													 const Emulation::IMemoryRandomReadAccess& mem ) const noexcept
	{
		if ( m_SequenceUsage.empty() ) {
			// this should not happen, but the code pre-existed anyways
			auto&			   md = di.GetMusicData();
			std::vector< int > res( md.m_SequenceCount, 0 );
			auto			   it = std::find_if( di.GetTableDefinitions().begin(), di.GetTableDefinitions().end(),
												  [ & ]( const DriverInfo::TableDefinition& td )
												  { return ( td.m_ID == ( uint8_t ) ATMDS4::TableID::SONG ); } );
			const auto		   song_list = it->m_Address;
			uint8_t			   tmp[ 256 ];
			for ( int song = 0; song < 4; song++ ) {
				const auto track_pointers = song_list + 8 * song;
				for ( int track = 0; track < 3; track++ ) {
					// use the song track data pointer to retrieve the track address
					const auto tp = mem.GetWord( track_pointers + 2 * track );
					mem.GetData( tp, tmp, 256 );
					for ( int pos = 0; pos < 256; pos++ ) {
						// Sector → reset row command
						if ( tmp[ pos ] < 0x60u ) res[ tmp[ pos ] ]++;
						else if ( tmp[ pos ] >= 0xf0 ) pos = 255;
					}
				}
			}
			return res;
		} else return m_SequenceUsage;
	}

	uint16_t
	DriverArchitectureATMDS4::GetEndOfMusicDataAddress( const DriverInfo&						  di,
														const Emulation::IMemoryRandomReadAccess& mem ) const noexcept
	{
		return 0xb4c0; // in case the sequence pointer tables are located in editor layout, they're behind the
					   // last seq
	}

	uint16_t DriverArchitectureATMDS4::GetSequenceLength( uint8_t inSequenceIndex, const DriverInfo& di,
														  const Emulation::IMemoryRandomReadAccess& mem ) const noexcept
	{
		auto&	 md = di.GetMusicData();
		uint16_t s0 = md.m_Sequence00Address + md.m_SequenceSize * inSequenceIndex;
		for ( int l = 0; l < md.m_SequenceSize; ++l ) {
			const auto C = mem.GetByte( s0 + l );
			if ( C == 0xff ) return l + 1;
			else if ( C >= 0xf6 && C < 0xfb ) ++l; // Commands with additional parameters
			else if ( C >= 0x60 && C < 0x80 )
				++l; // which could be 0xff's
					 // any other byte value is consumed "as is" and does not mean "end".
		}
		return 256;
	}

	uint8_t DriverArchitectureATMDS4::GetFirstUnusedSequenceIndex(
		const DriverInfo& di, const Emulation::IMemoryRandomReadAccess& mem ) const noexcept
	{
		auto sc = GetSequenceUsageCount( di, mem );
		for ( int i{}; i < sc.size(); ++i )
			if ( sc[ i ] == 0 ) return i;
		return 0x60;
	}

	uint8_t
	DriverArchitectureATMDS4::GetFirstEmptySequenceIndex( const DriverInfo&							di,
														  const Emulation::IMemoryRandomReadAccess& mem ) const noexcept
	{
		// so what is an empty sequence??? I'd say anything containing: dur,pause,end or dur,off,end
		auto&	 md = di.GetMusicData();
		uint16_t s0 = md.m_Sequence00Address;
		uint8_t	 tmp[ 3 ];
		for ( int s{}; s < md.m_SequenceCount; ++s ) {
			mem.GetData( s0 + md.m_SequenceSize * s, tmp, 3 );
			// Mask out duration value (using 0xc0 to receive 0x80 for dur, and masking
			// the reset-indicator on the pause to get a pause/gate difference)
			if ( ( tmp[ 0 ] & 0xc0 ) == 0x80	/* DUR masked out */
				 && ( tmp[ 1 ] / 0xfd ) == 0xfc /* mask away the reset bit to receive a pause */
				 && tmp[ 2 ] == 0xff )
				return s;
		}
		return 0xff;
	}

	uint8_t DriverArchitectureATMDS4::GetHighestSequenceIndexUsed(
		const DriverInfo& di, const Emulation::IMemoryRandomReadAccess& mem ) const noexcept
	{
		auto sc = GetSequenceUsageCount( di, mem );
		for ( int i = sc.size() - 1; i >= 0; --i )
			if ( sc[ i ] > 0 ) return i;
		return 0xff;
	}

	uint8_t DriverArchitectureATMDS4::GetHighestInstrumentIndexUsed(
		const DriverInfo& di, const Emulation::IMemoryRandomReadAccess& mem ) const noexcept
	{
		uint8_t ins = 0xff;
		auto&	md	= di.GetMusicData();
		auto	sc	= GetSequenceUsageCount( di, mem );
		for ( int i = sc.size() - 1; i > 0; --i )
			if ( sc[ i ] > 0 ) { // check all used sequences
				uint16_t s0 = md.m_Sequence00Address + md.m_SequenceSize * i;
				for ( int l = 0; l < md.m_SequenceSize; ++l ) {
					const auto C = mem.GetByte( s0 + l );
					if ( C == 0xff ) l = md.m_SequenceSize;
					else if ( C >= 0xf6 && C < 0xfb ) ++l; // Commands with additional parameters
					else if ( C >= 0x60 && C < 0x80 ) ++l; // which could be 0xff's
					else if ( C >= 0xc0 && C < 0xe0 ) {
						if ( ins == 0xff ) ins = C & 0x1f;
						else ins = std::min( ins, uint8_t( C & 0x1f ) );
					}
				}
			}
		return ins;
	}

	uint8_t
	DriverArchitectureATMDS4::GetHighestCommandIndexUsed( const DriverInfo&							di,
														  const Emulation::IMemoryRandomReadAccess& mem ) const noexcept
	{ return m_SectorEventDef.m_SequenceCommands.size() - 1; }

} // namespace Editor
