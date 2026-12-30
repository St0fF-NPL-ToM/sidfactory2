#include "driver_arch_atmds4.h"

#include "utils/logging.h"
#include "runtime/editor/global_constants.h"
#include "runtime/editor/driver/driver_info.h"
#include "runtime/emulation/cpumemory.h"
#include "runtime/editor/auxilarydata/auxilary_data_collection.h"
#include "runtime/editor/auxilarydata/auxilary_data_table_text.h"

#include "foundation/base/assert.h"

#include <algorithm>
#include <set>

namespace Editor
{
#define SN		   SentinelType::NoSentinel
#define log( ... ) Utility::Logging::instance().Info( __VA_ARGS__ )

	void DriverArchitectureATMDS4::InitSeqDataFromMemoryIfAvailable( const IDataSourceEvents& inData ) noexcept
	{
		// this call should collect the whole "internal" sequence_info table
		const auto sz = inData.m_DriverInfo.GetMusicData().m_SequenceCount;
		for ( int i = 0; i < sz; ++i ) {
			auto& s		 = m_Data.m_sequences[ i ].;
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
		if ( ds.GetPlayState() != DriverState::PlayState::Stopped ) {
			//
			// Free interpretation of "triggerSyncAddress" and "noteEventTriggerSyncValue":
			// → the internal cache is done reading music transport until the next event happens. In case sequences
			//	 were changed, chances are high a direct replacement, maybe with a little ++/-- of seq_pos,x in the
			//	 driver works well. Anyhow, due to the nature of the packing algorithm really "safe" are only changes
			//	 happening in front of the current reading position. Other changes may work, or may not be possible to
			//	 get back into sync.
			//
			// Pushing fresh data is only possible, if all dispatches are "ready".
			// ˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜˜
			for ( int i{}; i < 4; ++i )
				if ( s.Peek( di.GetDriverCommon().m_TriggerSyncAddress + 7 * i )
					 != di.GetDriverCommon().m_NoteEventTriggerSyncValue )
					return false;
			// In case orders were manipulated, this should work during play, as the packing-internal reordering took
			// care of it all.
			if ( typeid( s ) == typeid( DataSourceOrderList ) ) return true;
			else
			// Regarding sequences: in case the changed sequence is currently being played back, it would be risky
			// in case the change was in front of the current sequence pointer - as that may put it off.  So, in
			// case sync is reached, sequences check internal position vs. changed from-position.  If internal is
			// less - MAYPUSHDATA! Test driver for current playback position. Sequence interpretation will fail if
			// changes are applied while reading behind the point of insertion. Orders may jump, but normally, if
			// inserting orders, playback is disabled.
			{
				if ( ds.GetPlayState() == DriverState::PlayState::Playing ) {
					const auto& dc = di.GetDriverCommon();
					const auto	id = s.GetId();
					const auto	sc = di.GetMusicData().m_SequenceCount;
					// check all tracks, if they're currently processing this sequence, and if so, check index
					for ( int i = 0; i < 4; ++i )
						if ( s.Peek( dc.m_CurrentSequenceAddress + 7 * i ) == id
							 && s.Peek( dc.m_SequenceIndexAddress + 7 * i ) >= m_LastSequenceChangePosition )
							return false;
					// The sequence is not currently processed, or processing has not yet reached the changes
					// → we can update sequence data as well as sequence info data.
					s.Poke( ATMDS_4::_seq_size + id, m_SequenceInfo[ id ].size );
					s.Poke( ATMDS_4::_seq_insdur + id,
							( m_SequenceInfo[ id ].minDur & 0x1f ) | ( m_SequenceInfo[ id ].insBank & 0x20 ) );
					s.Poke( ATMDS_4::_seq_frqbase + id, m_SequenceInfo[ id ].baseFrq );
					s.Poke( ATMDS_4::_seq_cmdbase + id, m_SequenceInfo[ id ].baseCmd );
				}
				return true;
			}
			return false; // if not already returned, pushing is not possible.
		} // in stopped stated there's everything ok.
		return true;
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
		if ( &o.m_EventDef == &m_OrderEvents ) {
			log( "unpack order #%x", o.GetSourceAddress() );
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
					D += ( ( b0 >> 1 ) & 7 );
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

	bool DriverArchitectureATMDS4::InitializeEmpty( CPU* inCPUMemory )
	{
		FOUNDATION_ASSERT( inCPUMemory != nullptr );
		FOUNDATION_ASSERT( inCPUMemory->IsLocked() );
		// What exactly does "empty" mean?  "Prepare an initial memory configuration", I'd say …
		// -> completely empty sequences: length == 0 - actually, we can zero all memory, first
		inCPUMemory->Set( 0x0, ATMDS_4::_seq_size, ATMDS_4::_seq0 + 128 * 256 - ATMDS_4::_seq_size );
		inCPUMemory->Set( 0x84, ATMDS_4::_groove, 1 ); // most likely maximum speed at pos #0
		return InitializeSong( inCPUMemory ) == 0;	   // but I guess one song should be initialized
	}

	uint8_t DriverArchitectureATMDS4::InitializeSong( CPU* inCPUMemory )
	{
		FOUNDATION_ASSERT( inCPUMemory != nullptr );
		FOUNDATION_ASSERT( inCPUMemory->IsLocked() );
		// Initialize the next song: as the initial memory setup is "all zeroed", we only need to
		//	check the _song Table for existing songs:
		//	_song-Table: orderAddr, loopAddr, GrooveId, Upticks, iniVol, MultiSPeed
		// → so the actual "song in use"-indicator is a set orderAddr.
		int		 song{};
		uint16_t lastOA{};
		while ( song < 8 && ( lastOA = inCPUMemory->GetWord( ATMDS_4::_song + 8 * song ) > 0 ) ) ++song;
		if ( song < 8 ) { // let's set up a new song with a decent speed.  This currently is a
						  // single-speed driver, so multispeed stays disabled.
			const uint16_t newOA = ( lastOA ? ( lastOA + 256 ) & 0xff00 : ATMDS_4::_order0 );
			// next order address found: error state in case "out of memory"!
			if ( newOA < ATMDS_4::_seq0 ) {
				// So, the strategy is as follows:
				// 	- there is no "empty sequence for everywhere"
				//	- init the tracks with the first unused sequences "made empty."
				//	- let the musician take his choices, but initially work on 4 fresh sequences.
				auto m_SequenceUsage = CreateSequenceUsageCount( inCPUMemory );
				int	 o1{ 0 };
				auto it = m_SequenceUsage.begin();
				while ( it != m_SequenceUsage.end() && *it > 0 ) ++it, ++o1;
				// prepare data for a "stopping" song.
				const uint8_t song_init[] = {
					uint8_t( newOA & 255 ), uint8_t( ( newOA >> 8 ) & 0xffu ), 0, 0, 0, 4, 15, 0 };
				const uint8_t sequences = ATMDS_4::SEQ_NoHR | ATMDS_4::SEQ_NoFRQ; // yes, one byte (+4 mgmtData)
				const uint8_t duration	= 0xf;

				if ( o1 + 3 < 128 ) { // cannot create an empty song without enough sequences left.
					// First: prepare init data (the same for all songs, adjustable in the editor.)
					inCPUMemory->SetData( ATMDS_4::_song + 8 * song, song_init, sizeof( song_init ) );
					// Now, prepare the orders and first empty sequences.
					for ( int track{ 3 }, i{}; track >= 0; --track, ++i ) {
						inCPUMemory->SetByte( newOA + i, o1 + track );
						// call also sets up mgmtData …
						SetEmptySequence( inCPUMemory, ATMDS_4::_seq0 + 256 * ( o1 + track ) );
					}
					inCPUMemory->SetByte( newOA + 4,
										  m_OrderEvents.GetSentinel( SentinelType::Stop, Semantic::Parameter ) );
				} else return 0xff;
				return song;
			}
		}
		return 0xff;
	}

	void DriverArchitectureATMDS4::SetEmptySequence( Emulation::CPUMemory* inCPUMemory, unsigned short inAddress )
	{
		FOUNDATION_ASSERT( inCPUMemory != nullptr );
		FOUNDATION_ASSERT( inCPUMemory->IsLocked() );

		// Empty as in "only has some pause" - but we don't get the "how long is empty"-value ... bad abstraction,
		// dudes! ATMDS-4-Solution: the minimum duration encountered inside a Sequence is kept inside mgmtData.
		// Thus, those sequences are a one-byte single pause with GAT off.
		const auto seqId = ( inAddress - ATMDS_4::_seq0 ) >> 8;
		auto&	   si	 = m_SequenceInfo[ seqId ];
		// Sequence taking a 16 bar pause (where that 16 dur will be encoded by N-1)
		si.ir			 = std::vector< SI::SEV >{ 1 }; // one empty SEV describes that pause
		// begin pumping that data into memory
		inCPUMemory->SetByte( ATMDS_4::_seq_size + seqId, si.size = 1 );
		inCPUMemory->SetByte( ATMDS_4::_seq_insdur + seqId, si.minDur = 15 );
		inCPUMemory->SetByte( ATMDS_4::_seq_frqbase + seqId, si.baseFrq = 0 );
		inCPUMemory->SetByte( ATMDS_4::_seq_cmdbase + seqId, si.baseCmd = 0 );
		// this is a sequence with one non-extending pause, using this minimum duration.
		inCPUMemory->SetByte( inAddress, ATMDS_4::SEQ_NoHR | ATMDS_4::SEQ_NoFRQ );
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

	void DriverArchitectureATMDS4::ReadVirtualTablesFromMem( DriverInfo& di, Emulation::CPUMemory& mem ) noexcept
	{
		/*
			The "virtual tables" - layer is the abstraction added to cope with "the new Design", where
		 	a driver doesn't play back what the musician "sees", rather what the musician "wants to hear".

			SF2's basic desing allows for displaying the final tables of any coleur, but some tables need
			to be generated, not edited.  Therefore, the driver architecture should actually be used for
			both: displaying also "derrived" tables, while keeping own management information inside this class.

			P.S.: until first official release of ATMDS 4 inside SF2, there won't be different driver versions.
				  Only a "normal single speed version".
			Planned versions:
				-	multispeed
				-	single_to_multi (multiple calls per frame, but only one SID-modifier-call to distribute
									 processing time more evenly)
				-	DualSID multispeed (as any "dual SID" configurations are non-standard for vanilla C64s,
										it is not to be expected to use such in Demos where above variations
										of a driver make more sense. Thus, multiSID == multiSpeed is a "req.")
		*/



		const auto sn = di.GetMusicData().m_SequenceCount;
		m_SequenceInfo.resize( sn );
		for ( int si = 0; si < sn; ++si ) {
			auto& i		 = m_SequenceInfo[ si ];
			i.size		 = mem.GetByte( ATMDS_4::_seq_size + si );
			i.baseFrq	 = mem.GetByte( ATMDS_4::_seq_frqbase + si );
			i.baseCmd	 = mem.GetByte( ATMDS_4::_seq_cmdbase + si );
			const auto c = mem.GetByte( ATMDS_4::_seq_insdur + si );
			i.minDur	 = c & 0x1f;
			i.insBank	 = c & 0x20;
			i.packable	 = i.size > 0 ? SI::Packed : SI::Packable;
		}
	}

	bool DriverArchitectureATMDS4::WriteVirtualTablesToMem( DriverInfo& di, Emulation::CPUMemory& mem ) noexcept
	{
		const auto sn = di.GetMusicData().m_SequenceCount;
		for ( int s = 0; s < sn; ++s )
			if ( const auto& si = m_SequenceInfo[ s ]; si.packable == SI::Packed ) { // only update packed infos.
				mem.SetByte( ATMDS_4::_seq_size + s, si.size );
				mem.SetByte( ATMDS_4::_seq_frqbase + s, si.baseFrq );
				mem.SetByte( ATMDS_4::_seq_cmdbase + s, si.baseCmd );
				mem.SetByte( ATMDS_4::_seq_insdur + s, si.insBank | si.minDur );
			}
		return true;
	}

	std::vector< int > DriverArchitectureATMDS4::CreateSequenceUsageCount( const CPU* mem ) const noexcept
	{
		std::vector< int > res( 128, 0 );
		uint8_t			   tmp[ 256 ];
		for ( int song = 0; song < 16; song++ ) {
			uint16_t onxt = mem->GetWord( ATMDS_4::_song + 8 * song );
			bool needOrder[ 4 ] = { true };	// initially, all tracks need order data
			if ( onxt ) { // song without order-address is undefined!
				/**
				 *	Now, the "single order approach" shows its "shortcomings", here.  We really have to note for
				 *	each sequence, which tock-length it has, as well as the duration of the last event of the
				 *	sequence to be able to determine order track access succession.  The only thing we know for
				 *	sure is the initial state: Track 4 will fetch first, followed by the other tracks in descending
				 *	order.
				 */
				for ( int track = 0; track < 4; track++ ) {
					// use the song track data pointer to retrieve the track address
					if ( addr ) { // is an order not "memorized, it does not yet exist."
						mem->GetData( addr, tmp, 256 );
						int endp{ 255 };
						while ( endp // if an order does not contain an end sentinel, it is undefined!
								&& tmp[ endp ] < m_OrderEvents.GetSentinel( SentinelType::Stop, Semantic::Parameter ) )
							endp--;
						for ( int pos = 0; pos < endp; pos++ ) {
							// Sector → reset row command
							if ( tmp[ pos ] <= m_OrderEvents.m_Payload.m_Value.m_Maximum ) res[ tmp[ pos ] ]++;
						}
					}
				}
			}
		}
		return res;
	}

	std::vector< int >
	DriverArchitectureATMDS4::GetSequenceUsageCount( const DriverInfo&						   di,
													 const Emulation::IMemoryRandomReadAccess& mem ) const noexcept
	{ return CreateSequenceUsageCount( static_cast< const CPU* >( &mem ) ); }

	uint16_t
	DriverArchitectureATMDS4::GetEndOfMusicDataAddress( const DriverInfo&						  di,
														const Emulation::IMemoryRandomReadAccess& mem ) const noexcept
	{
		const auto su = GetSequenceUsageCount( di, mem );
		int		   s  = su.size() - 1;
		for ( ; s >= 0; --s )
			if ( su[ s ] && m_SequenceInfo[ s ].packable == SI::Packed ) break;
		if ( s >= 0 ) return ATMDS_4::_seq0 + 256 * ( s ) + m_SequenceInfo[ s ].size;
		else return 0; // cannot figure out top addr.
	}

	uint16_t DriverArchitectureATMDS4::GetSequenceLength( uint8_t inSequenceIndex, const DriverInfo& di,
														  const Emulation::IMemoryRandomReadAccess& mem ) const noexcept
	{ return m_SequenceInfo[ inSequenceIndex ].size; }

	uint8_t DriverArchitectureATMDS4::GetFirstUnusedSequenceIndex(
		const DriverInfo& di, const Emulation::IMemoryRandomReadAccess& mem ) const noexcept
	{
		auto sc = GetSequenceUsageCount( di, mem );
		for ( int i{}; i < sc.size(); ++i )
			if ( sc[ i ] == 0 ) return i;
		return 0xff;
	}

	uint8_t
	DriverArchitectureATMDS4::GetFirstEmptySequenceIndex( const DriverInfo&							di,
														  const Emulation::IMemoryRandomReadAccess& mem ) const noexcept
	{
		// so what is an empty sequence???
		// Empty is either size==0, or a one-byter "$a0" as "sat up by makeEmptySeq"
		for ( int i = 0; i < 128; ++i ) {
			const auto b = mem.GetByte( ATMDS_4::_seq_size + i );
			if ( i < 2 ) return i;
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
		// ATMDS-4 interprets Filter-Instruments as Instruments as well, they have the same
		// byte-design for that matter, but get used quite differently:
		//	- a "standard" instrument on track 1,2,3 may refer a filter instrument
		//	  - in case it does, that filter instrument is also used, although it might never
		//		be "selected" on the filter track.
		//	So, the traversal needs to be done differently:
		//	- for all songs
		//	  - for all osc-tracks
		//	    - record instrument usage
		//		- upon instrument usage, also note played filter instruments
		//	  - filter-track: record instrument usage
		//	- sequences already visited need not be processed, twice.
		std::set< int > seq_done; // prep: seq-marker
		uint8_t			ins_max = 0x0;
		for ( int s = 0; s < 8; s++ ) {		// parse song
			for ( int v = 0; v < 4; ++v ) { // parse orders
				const auto oadr =			// read song order address table …
					mem.GetByte( ATMDS_4::_ord_lo + 4 * s + v ) | ( mem.GetByte( ATMDS_4::_ord_hi + 4 * s + v ) << 8 );
				int		opos{};
				uint8_t seq;
				while ( ( seq = mem.GetByte( oadr + opos ) )
						< m_OrderEvents.GetSentinel( SentinelType::Stop, Semantic::Parameter ) )
				{
					if ( ( seq < 128 ) && ( !seq_done.contains( seq ) ) ) {
						// parse sequence: retrieve ins_base and size
						const uint8_t insbank = mem.GetByte( ATMDS_4::_seq_insdur + seq ) & 0x20;
						const uint8_t seqsize = mem.GetByte( ATMDS_4::_seq_size + seq );
						int			  spos{};
						while ( spos < seqsize ) {
							uint16_t w	= mem.GetWord( ATMDS_4::_seq0 + spos );
							uint8_t	 b0 = w & 0xff, b1 = ( w >> 8 ) & 0xff;
							if ( b0 & ATMDS_4::SEQ_NoHR ) {			 // no instrument on non-attacks
								if ( b0 & ATMDS_4::SEQ_CMD ) ++spos; // take care of 2-byte-variants
							} else {
								if ( b0 & ATMDS_4::SEQ_NoFRQ ) {				 // Instrument is always given, first,
									const uint8_t ins = insbank | ( b0 & 0x1f ); // thus NoFRQ is its "indicator"
									ins_max			  = std::max( ins_max, ins );
									if ( v < 3 ) { // non-Filter Tracks: check Instrument's 'XI',
												   // which would be the Filter Instrument used.
										if ( const uint8_t xi = mem.GetByte( ATMDS_4::_ins_xi + ins ); xi < 128 )
											ins_max = std::max( ins_max, xi );
									}
									// all-in-all: SEQ_NoFRQ-Commands are Attacks, as such with a following byte
									++spos;
								} else // other 2-byte-attacks: have a command
									if ( b0 & ATMDS_4::SEQ_CMD ) ++spos;
							}
							++spos;
						}
					}
				}
			}
		}
		return ins_max;
	}

	uint8_t
	DriverArchitectureATMDS4::GetHighestCommandIndexUsed( const DriverInfo&							di,
														  const Emulation::IMemoryRandomReadAccess& mem ) const noexcept
	{
		std::set< int > seq_done; // prep: seq-marker
		uint8_t			cmd_max = 0x0;
		for ( int s = 0; s < 8; s++ ) {		// parse song
			for ( int v = 0; v < 4; ++v ) { // parse orders
				const auto oadr =			// read song order address table …
					mem.GetByte( ATMDS_4::_ord_lo + 4 * s + v ) | ( mem.GetByte( ATMDS_4::_ord_hi + 4 * s + v ) << 8 );
				int		opos{};
				uint8_t seq;
				while ( ( seq = mem.GetByte( oadr + opos ) )
						< m_OrderEvents.GetSentinel( SentinelType::Stop, Semantic::Parameter ) )
				{
					if ( ( seq < 128 ) && ( !seq_done.contains( seq ) ) ) {
						// parse sequence: retrieve cmd_base and size
						const uint8_t seqsize = mem.GetByte( ATMDS_4::_seq_size + seq );
						uint8_t		  cmdbase = mem.GetByte( ATMDS_4::_seq_cmdbase + seq );
						int			  spos{};
						while ( spos < seqsize ) {
							uint16_t w	= mem.GetWord( ATMDS_4::_seq0 + spos );
							uint8_t	 b0 = w & 0xff, b1 = ( w >> 8 ) & 0xff;
							if ( b0 & ATMDS_4::SEQ_CMD ) {
								uint8_t cmd = b1 & 0x7f; // get a "full command" just in case
								if ( ( b0 & ATMDS_4::SEQ_NoHR ) || ( ( b0 & ATMDS_4::SEQ_NoFRQ ) == 0 ) ) {
									if ( b1 & 0x80 ) cmdbase = cmd;
								} else { // adjust command, as only 3 bit are given in this row
									cmd = ( ( b1 & 0b11100000 ) >> 5 ) | cmdbase;
								}
								cmd_max = std::max( cmd_max, cmd );
								++spos;
							} else { // find other 2-byte-cases: ins + note
								if ( ( b0 & 0xe0 ) == ATMDS_4::SEQ_NoFRQ ) ++spos;
							}
							++spos;
						}
					}
				}
			}
		}
		return cmd_max;
	}

} // namespace Editor
