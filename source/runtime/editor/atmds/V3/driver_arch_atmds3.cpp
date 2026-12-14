#include "driver_arch_atmds3.h"

#include "runtime/editor/driver/driver_info.h"
#include "runtime/emulation/cpumemory.h"
#include "runtime/editor/auxilarydata/auxilary_data_collection.h"
#include "runtime/editor/auxilarydata/auxilary_data_table_text.h"

#include "foundation/base/assert.h"

#include <algorithm>
#include <map>
#include <regex>

namespace Editor
{
#define SN SentinelType::NoSentinel

	ATMDS3TrackEvents::ATMDS3TrackEvents()
		: IEventDefinition( { { -0x20, 0x1f, 0xa0, 0x00 },
							  { { SentinelType::Empty, 0x00, "  " },
								{ SentinelType::Loop, 0xfe, "loop" },
								{ SentinelType::Stop, 0xff, "stop" },
								{ SentinelType::Start, 0xf0, "song" } } },
							{ { 0, 0x3f, 0, 0x7f }, { { SentinelType::Empty, 0x7f, "--" } } },
							{ { 0x00, 0x5f, 0x00, 0x00 }, {} } )
	{}

	int ATMDS3TrackEvents::GetTrackCommandIndex( const ATMDS3TrackCmd& cmd ) const noexcept
	{
		const uint16_t v = cmd.m_c0 | ( cmd.m_c1 << 8 );
		for ( int res = 0; res < m_OrderCommands.size(); ++res )
			if ( auto c = m_OrderCommands[ res ]; v == ( c.m_c0 | ( c.m_c1 << 8 ) ) ) return res;
		return -1;
	}

	EventsPackResult ATMDS3TrackEvents::Pack( const IDataSourceEvents& inData, uint8_t* od ) const noexcept
	{
		int				   out{}, trp{};
		std::vector< int > rowStarts( 1, out );

		for ( int index = 0; index < inData.GetLength(); ++index ) {
			// Finde Kommando, falls eines Referenziert wurde:
			if ( inData.HasCommand( index ) ) {
				const auto cid = inData.GetCommand( index );
				const auto cmd = m_OrderCommands[ cid ];
				if ( uint8_t( cmd.m_c0 ) & uint8_t( ATMDS3_CMD::uses_V ) ) od[ out++ ] = ( cmd.m_c0 & 0x0f ) | 0xe0;
				if ( uint8_t( cmd.m_c0 ) & uint8_t( ATMDS3_CMD::uses_S ) ) od[ out++ ] = ( cmd.m_c1 & 0x1f ) | 0x60;
			}
			// Untersuchung nach Steuerung vs. Transposition
			if ( inData.HasParameter( index ) ) {
				const auto p = inData.GetParameter( index );
				if ( trp != p ) { // uses the actual parameter range 0x80…0xbf
					trp			= p;
					od[ out++ ] = ( p >= 0 ? p | 0xa0 : 0x80 - p - 1 ); // 2er-Komplement bei negativen Werten!
				}
				// Da es keinen Sentinel als Parameter gab, gibt es eine Sequenz
				od[ out++ ] = inData.GetValue( index, Semantic::Payload );
				rowStarts.push_back( out );
				// Hier müssten jetzt die Repeat's eingepflegt werden - als einfaches RLE … allerdings machen
				// Repeats den Song unübersichtlich und sind deshalb in der Edit-Phase nicht wirklich nützlich.
				// Später vielleicht … Stichwort: Optimizer
			} else {
				const auto X = inData.GetPayload( index );
				switch ( inData.GetSentinel( index, Semantic::Parameter ) ) {
					case SentinelType::Loop:
						od[ out++ ] = 0xfe;
						od[ out++ ] = rowStarts[ X ];
						break;
					case SentinelType::Stop: od[ out++ ] = 0xff; break;
					case SentinelType::Start: od[ out++ ] = 0xf0 | X; break;
					default: // SentinelType::Empty
						od[ out++ ] = X;
						rowStarts.push_back( out );
						break;
				}
			}
		}
		// Create a buffer of the exact size of the packed data and copy the data into it
		if ( out < MAX_ORDER_PACKED_SIZE ) {
			uint8_t* pd = new uint8_t[ out ];
			memcpy( pd, od, out );
			return { pd, out };
		} else return {}; // error state.
	}

	EventsUnpackResult ATMDS3TrackEvents::Unpack( IDataSourceEvents& o, uint8_t* str ) const noexcept
	{
		// Lies den Eingabestrom eines Tracks … ACHTUNG: Repeat nicht vergessen!
		unsigned			 index{}, repeat{}, pos{};
		int					 vol{ -1 }, spd{ -1 };
		std::map< int, int > rowStarts;
		bool				 cmdErr{ false }, trpC{ true }; // always tell SF2 to start with TRP #0
		rowStarts[ 0 ] = 0;
		EventsUnpackResult r{ .m_LastCommandSet = 0xff };

		do {
			uint8_t C = str[ pos++ ];
			if ( C == 0xff ) { // STOP
				o.SetSentinel( index, SentinelType::Stop, Semantic::Parameter );
				break;
			} else if ( C == 0xfe ) {
				o.SetSentinel( index, SentinelType::Loop, Semantic::Parameter );
				o.SetValue( rowStarts[ str[ pos++ ] ], index, Semantic::Payload );
				break;
			} else if ( C >= 0xf0 && C < 0xf4 ) {
				o.SetSentinel( index, SentinelType::Start, Semantic::Parameter );
				o.SetValue( C & 3, index, Semantic::Payload );
				break;
			} else if ( C >= 0xe0 ) {
				vol = C & 0x0f;
			} else if ( C >= 0xc0 ) {
				repeat = C & 0x1f;
			} else if ( C >= 0x80 ) {
				const auto nt		 = C >= 0xa0 ? C & 0x1f : 0xa0 - C;
				trpC				 = nt != r.m_LastParameterSet;
				r.m_LastParameterSet = nt;
			} else if ( C >= 0x60 ) {
				spd = C & 0x1f;
			} else {								   // eine Sequenz - also ein Event …
				auto& evt	  = o.ClearEvent( index ); // sollte überall "Empty" Sentinels setzen …
				// Sequenz selbst
				evt.m_Payload = C;
				// Transpose-Änderung?
				if ( trpC ) o.SetValue( r.m_LastParameterSet, index, Semantic::Parameter ), trpC = false;
				// Kommando zusammenbauen?
				if ( vol >= 0 || spd >= 0 ) {
					ATMDS3TrackCmd tc;
					if ( vol >= 0 ) tc.set( ATMDS3_CMD::uses_V, vol );
					if ( spd >= 0 ) tc.set( ATMDS3_CMD::uses_S, spd );
					const auto id = GetTrackCommandIndex( tc );
					if ( id >= 0 ) evt.m_Command = r.m_LastCommandSet = id;
					else cmdErr = true;
				}
				++index;
				for ( int i = 0; i < repeat; ++i, ++index ) o[ index ] = evt;
				repeat = 0;
			}
		} while ( pos < MAX_ORDER_PACKED_SIZE );

		r.m_PackedSize		  = pos;
		r.m_Length			  = index + 1;
		r.m_PackingErrorState = ( pos >= MAX_ORDER_PACKED_SIZE ) || cmdErr;
		return r;
	}

	EventsPackedRowPos ATMDS3TrackEvents::GetNextIndexPackedPosition( int inOrder, int inIndex, uint8_t* m_Data,
																	  uint16_t m_PackedSize ) const noexcept
	{
		for ( uint8_t pos{}, trp{}, seq{}, row{}, rep{}; pos < m_PackedSize; ) {
			// get "next" always means find "end of row"
			auto C = m_Data[ pos++ ];
			if ( C > 0x5f ) { // all commands are no sectors. But may be ends…
				if ( ( C >= 0x80 ) && ( C < 0xc0 ) ) {
					// Transpose command - I'm not sure to trust C++ uint8 math, though …
					trp = C - 0xa0 >= 0 ? C - 0xa0 : 0x80 - C;
				} else if ( ( C >= 0xc0 ) && ( C < 0xe0 ) ) {
					rep = C & 0x1f;		  // Repeat Command
				} else if ( C >= 0xf0 ) { // End Of Order markers …
					// End Song:
					if ( C == 0xfe ) pos = m_Data[ pos ]; // a loop simply loops on
					else break;
				}
				C = m_Data[ pos++ ];
			} else { // Sequence data: row ends here.
				seq = C;
				if ( row == inIndex || row + rep + 1 > inIndex )
					return { true, pos < m_PackedSize && m_Data[ pos ] >= 0xfe, pos, seq, trp };
				row += 1 + rep;
				rep = 0;
			}
		}
		return { false, false, 0, 0, 0 };
	}


	ATMDS3SectorEvents::ATMDS3SectorEvents()
		: IEventDefinition( { { 0x00, 0x1f, 0xc0 },
							  { { SentinelType::Empty, 0x80, "  " },
								{ SentinelType::Legato, 0xfb, "**" },
								{ SentinelType::Stop, 0xff, "  " } } },
							{ { 0x00, 0x3f, 0x00 }, { { SentinelType::Empty, 0xfe, "  " } } },
							{ { 0x00, 0x5f, 0x00 },
							  { { SentinelType::Empty, 0xfe, "---" },
								{ SentinelType::Gate, 0xfd, "+++" },
								{ SentinelType::Mark, 0xfc, "ooo" } } } )
	{}

	int ATMDS3SectorEvents::GetSectorCommandIndex( const ATMDS3SectorCmd& cmd ) const noexcept
	{
		for ( int res = 0; res < m_SequenceCommands.size(); ++res )
			if ( auto* c = &m_SequenceCommands[ res ]; memcmp( c, &cmd, sizeof( ATMDS3SectorCmd ) ) == 0 ) return res;
		return -1; // should never reach here!
	}

	EventsPackResult ATMDS3SectorEvents::Pack( const IDataSourceEvents& inData, uint8_t* ouTernalBuffer ) const noexcept
	{
		uint8_t	 dur{ 0xff }, ins{ 0xff }, ldur{ dur }, lins{ ins };
		bool	 legato_on{ false }, llegato_on{ false };
		uint8_t* tgt = ouTernalBuffer;

		for ( int i{}; i < inData.GetLength(); ++i ) {
			// Build an ATMDS3-Sector row from a SF2 editor row description
			const auto is = inData.GetSentinel( i, Semantic::Parameter );
			if ( SentinelType::Stop == is ) {
				if ( llegato_on ) *( tgt++ ) = 0xfb;
				*( tgt++ ) = 0xff;
			} else {
				// → find out duration of this row
				const auto evt = inData.GetSentinel( i, Semantic::Payload );
				if ( inData.GetLength() - i < 2 ) dur = 0; // catch the case where we cannot check further
				else {
					bool more = true;
					int	 j{};
					while ( more && j < 0x40 ) {
						// cases: - this is a note and the following is a wait
						//		  - this is some Sentinel and the following is the same
						auto nevt = inData.GetSentinel( i + ++j, Semantic::Payload );
						more	  = ( evt == SentinelType::NoSentinel && nevt == SentinelType::Empty )
									|| ( evt == nevt && evt != SentinelType::NoSentinel );
						more &= inData.GetSentinel( i + j, Semantic::Command ) == SentinelType::Empty;
					}
					dur = j - 1;
				}
				if ( dur != ldur ) *( tgt++ ) = 0x80 | dur; // store duration change

				// Check instrument column
				if ( is == SentinelType::NoSentinel ) { // instrument set
					ins = ( inData.GetValue( i, Semantic::Parameter ) & 0x1f );
					if ( ins != lins ) *( tgt++ ) = 0xc0 | ins, lins = ins;
				} else if ( is == SentinelType::Legato ) {
					if ( !llegato_on ) {   // Legato is a system state in ATMDS and not a "modifier", but
						*( tgt++ ) = 0xfb; // legated notes are a modifier/instrument sentinel in SF2
						legato_on  = true;
					}
				}
				// Check command column
				bool has_glide{ false };
				if ( inData.GetSentinel( i, Semantic::Command ) != SentinelType::Empty ) {
					const auto& cmd = m_SequenceCommands.at( inData.GetCommand( i ) );
					if ( cmd( ATMDS3_CMD::uses_AD ) ) {
						*( tgt++ ) = 0xfa;
						*( tgt++ ) = cmd.m_AD;
					}
					if ( cmd( ATMDS3_CMD::uses_SR ) ) {
						*( tgt++ ) = 0xf9;
						*( tgt++ ) = cmd.m_SR;
					}
					if ( cmd( ATMDS3_CMD::uses_FF ) ) {
						*( tgt++ ) = 0xf8;
						*( tgt++ ) = cmd.m_FF;
					}
					if ( cmd( ATMDS3_CMD::uses_PP ) ) {
						*( tgt++ ) = 0xf7;
						*( tgt++ ) = cmd.m_PP;
					}
					if ( cmd( ATMDS3_CMD::uses_FP ) ) {
						*( tgt++ ) = 0xf6;
						*( tgt++ ) = cmd.m_FP;
					}
					if ( cmd( ATMDS3_CMD::uses_G ) ) {
						has_glide  = true;
						*( tgt++ ) = 0x60 | cmd.m_G;
						*( tgt++ ) = cmd.m_T;
					}
				}
				// Finally, our payload
				if ( evt == SentinelType::NoSentinel ) {
					// we do play a note - special Handling for Legato / Glide is required!
					const auto pd = inData.GetPayload( i );
					// As legato is an osc state and not an event modifier, it needs
					// to get reset in case it was enabled and is not used, now.
					if ( !has_glide && llegato_on != legato_on ) {
						*( tgt++ ) = 0xfb;
						llegato_on = legato_on;
						legato_on  = false;
					}
					*( tgt++ ) = pd; // finally, write the note, concluding this row-set
				} else {
					*( tgt++ ) = inData.GetAllSentinels( Semantic::Payload ).GetSentinel( evt );
				}
				// end of row: need to jump "dur" elements (as dur is 0-based, this works even with
				i += dur; // the implicit positfix ++i inside the for loop)
			}
		}

		// Create a buffer of the exact size of the packed data and copy the data into it
		const int sz = tgt - ouTernalBuffer;
		if ( sz < MAX_SEQUENCE_PACKED_SIZE ) {
			uint8_t* pd = new uint8_t[ sz ];
			memcpy( pd, ouTernalBuffer, sz );
			return { pd, sz };
		} else return {}; // error state.
	}
	EventsUnpackResult ATMDS3SectorEvents::Unpack( IDataSourceEvents& outData, uint8_t* inTernalBuffer ) const noexcept
	{
		unsigned		dur{}, row{};
		uint8_t *		src{ inTernalBuffer }, D{}, lcs{ 0xff }, lis{ 0xff };
		bool			rowDone{ false }, leg{ false }, cmd{ false }, hasNote{ false }, cmdErr{ false };
		ATMDS3SectorCmd tmpCmd;

		outData.ClearEvent( row );
		do {
			D = *( src++ );
			if ( D < 0xff ) {
				if ( D > 0xfb ) { // pause …
					static const SentinelType dings[] = { SentinelType::Mark, SentinelType::Gate, SentinelType::Empty };
					outData.SetSentinel( row, dings[ D - 0xfc ], Semantic::Payload );
					// this marks the end of the row
					rowDone = true;
				} else if ( D == 0xfb ) {
					leg = !leg;
				} else if ( D > 0xf0 || ( ( D & 0xe0 ) == 0x60 ) ) { // any command
					cmd = true;
					if ( D < 0x80 ) {
						tmpCmd.set( ATMDS3_CMD::uses_G, D & 0x1f );
						tmpCmd.set( ATMDS3_CMD::none, *( src++ ) );
					} else if ( D == 0xf6 ) {
						tmpCmd.set( ATMDS3_CMD::uses_FP, *( src++ ) );
					} else if ( D == 0xf7 ) {
						tmpCmd.set( ATMDS3_CMD::uses_PP, *( src++ ) );
					} else if ( D == 0xf8 ) {
						tmpCmd.set( ATMDS3_CMD::uses_FF, *( src++ ) );
					} else if ( D == 0xf9 ) {
						tmpCmd.set( ATMDS3_CMD::uses_SR, *( src++ ) );
					} else if ( D == 0xfa ) {
						tmpCmd.set( ATMDS3_CMD::uses_AD, *( src++ ) );
					}
				} else if ( D >= 0xc0 ) {
					outData.SetValue( lis = ( D & 0x1f ), row, Semantic::Parameter );
				} else if ( D >= 0x80 ) dur = D & 0x3f;
				else if ( D < 0x60 ) {
					outData.SetValue( D, row, Semantic::Payload );
					rowDone = hasNote = true;
				}
				if ( rowDone ) {
					if ( cmd ) { // if there were commands - add unified item
						if ( auto lis = GetSectorCommandIndex( tmpCmd ); lis >= 0 )
							outData.SetValue( lis, row, Semantic::Command );
						else cmdErr = true;
						tmpCmd.clear();
						cmd = false;
					}
					if ( leg && hasNote ) outData.SetSentinel( row, SentinelType::Legato, Semantic::Parameter );
					for ( int n{}; n <= dur; ++n ) {
						outData.ClearEvent( ++row );
						if ( !hasNote
							 && D == 0xfc ) // "st0ff" is state as well as "empty", "+++" flips global gate state
							outData.SetSentinel( row, SentinelType::Mark, Semantic::Payload );
					}
					hasNote = rowDone = false;
				}
			}
			// the check makes sure we do not access memory behind our block.
		} while ( ( src - inTernalBuffer < MAX_SEQUENCE_PACKED_SIZE ) && ( *src != 0xff ) );
		outData.SetSentinel( row, SentinelType::Stop, Semantic::Parameter );
		const auto diff = src - inTernalBuffer;
		return { row, unsigned( diff + 1 ), lis, lcs, ( diff >= MAX_SEQUENCE_PACKED_SIZE ) || cmdErr };
	}
	EventsPackedRowPos ATMDS3SectorEvents::GetNextIndexPackedPosition( int inSequence, int inIndex, uint8_t* inData,
																	   uint16_t inDataSize ) const noexcept
	{
		unsigned		row{};
		uint8_t *		src{ inData }, dur{}, ins{ 0xff }, cmd{ 0xff }, D{};
		bool			rowDone{ false }, hasNote{ false }, hasCmd{ false };
		ATMDS3SectorCmd tmpCmd;

		do {
			D = *( src++ );
			if ( D < 0xff ) { // END does not count, pauses mark the end of the row
				if ( D > 0xfb ) rowDone = true;
				else if ( D > 0xf0 || ( ( D & 0xe0 ) == 0x60 ) ) { // any command or legato
					if ( D != 0xfb ) {
						hasCmd = true; // we need to return the last command set …
						if ( D < 0x80 ) {
							tmpCmd.set( ATMDS3_CMD::uses_G, D & 0x1f );
							tmpCmd.set( ATMDS3_CMD::none, *( src++ ) );
						} else if ( D == 0xf6 ) {
							tmpCmd.set( ATMDS3_CMD::uses_FP, *( src++ ) );
						} else if ( D == 0xf7 ) {
							tmpCmd.set( ATMDS3_CMD::uses_PP, *( src++ ) );
						} else if ( D == 0xf8 ) {
							tmpCmd.set( ATMDS3_CMD::uses_FF, *( src++ ) );
						} else if ( D == 0xf9 ) {
							tmpCmd.set( ATMDS3_CMD::uses_SR, *( src++ ) );
						} else if ( D == 0xfa ) {
							tmpCmd.set( ATMDS3_CMD::uses_AD, *( src++ ) );
						}
					}
				} else if ( D >= 0xc0 ) ins = D & 0x1f;
				else if ( D >= 0x80 ) dur = D & 0x3f;
				else if ( D < 0x60 ) rowDone = hasNote = true;
				if ( rowDone ) {
					if ( hasCmd ) {
						cmd = GetSectorCommandIndex( tmpCmd );
						tmpCmd.clear();
						hasCmd = false;
					}
					++row;
					hasNote = rowDone = false;
					row += dur;
				}
			}
		} while ( ( row <= inIndex ) && ( *src != 0xff ) );
		return { row > inIndex, *src == 0xff, uint8_t( src - inData ), ins, cmd };
	}
	bool ATMDS3SectorEvents::MayPushData( IDataSourceEvents&, const DriverInfo&, const DriverState& ) const noexcept
	{ return true; } // TODO: this actually is pretty wrong and will destabilize the player.


	DriverArchitectureATMDS3::DriverArchitectureATMDS3()
		: IDriverArchitecture( &m_TrackEventDef, &m_SectorEventDef )
	{}

	void DriverArchitectureATMDS3::SetEmptySequence( Emulation::CPUMemory* inCPUMemory, unsigned short inAddress )
	{
		FOUNDATION_ASSERT( inCPUMemory != nullptr );
		FOUNDATION_ASSERT( inCPUMemory->IsLocked() );

		unsigned char empty_sequence_data[] = { 0x8f, 0xfe, 0xff }; // dur=10,w8,end
		inCPUMemory->SetData( inAddress, empty_sequence_data, sizeof( empty_sequence_data ) );
	}


	void DriverArchitectureATMDS3::SetEmptyOrderList( Emulation::CPUMemory* inCPUMemory, unsigned short inAddress )
	{
		FOUNDATION_ASSERT( inCPUMemory != nullptr );
		FOUNDATION_ASSERT( inCPUMemory->IsLocked() );

		unsigned char empty_orderlist_data[] = { 0, 0xfe, 0 }; // as the others do it: empty seq, loop it.
		inCPUMemory->SetData( inAddress, empty_orderlist_data, sizeof( empty_orderlist_data ) );
	}

	void DriverArchitectureATMDS3::PostInitSetPlaybackIndices( std::vector< PlayMarkerInfo >& inPlayMarkerInfoList,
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

	int DriverArchitectureATMDS3::GetTrackCommandIndex( const ATMDS3TrackCmd& cmd ) const noexcept
	{ return m_TrackEventDef.GetTrackCommandIndex( cmd ); }

	int DriverArchitectureATMDS3::GetSectorCommandIndex( const ATMDS3SectorCmd& cmd ) const noexcept
	{ return m_SectorEventDef.GetSectorCommandIndex( cmd ); }


	std::vector< uint16_t >
	DriverArchitectureATMDS3::GetOrderListsLength( const DriverInfo&						 di,
												   const Emulation::IMemoryRandomReadAccess& mem ) const noexcept
	{
		std::vector< uint16_t > res;
		auto&					md = di.GetMusicData();
		uint16_t				t0 = md.m_OrderListTrack1Address;
		for ( int s = 0; s < 4; s++ )
			for ( int t = 0; t < md.m_TrackCount; ++t )
				for ( int l = 0; l < 256; ++l ) // Tracks / Orders are easy: may not contain FE/FF except at END
					if ( auto b = mem[ t0 + 256 * ( s * md.m_TrackCount + t ) + l ]; b >= 0xfe )
						res.push_back( l + ( b == 0xfe ? 2 : 1 ) ), l = 255;
		return res;
	}

	bool DriverArchitectureATMDS3::Supports( AdditionalFeatures feat ) const noexcept
	{ return ( feat == AdditionalFeatures::VirtualDataTables ); };

	void DriverArchitectureATMDS3::UpdateVirtualTableMemory( DriverInfo& di, Emulation::CPUMemory& mem ) noexcept
	{
		auto			it		  = std::find_if( di.GetTableDefinitions().begin(), di.GetTableDefinitions().end(),
												  [ & ]( const DriverInfo::TableDefinition& td )
												  { return ( td.m_ID == ( uint8_t ) ATMDS3::TableID::SONG ); } );
		const auto		song_list = it->m_Address;
		const auto		song_cols = it->m_ColumnCount;
		const auto		sa		  = di.GetMusicData().m_Sequence00Address;
		char			tmp[ 256 ], ts[ 256 ];

		ATMDS3TrackCmd	tcmd;
		ATMDS3SectorCmd scmd;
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
					if ( ( T > 0x60u ) && ( T < 0x80u ) ) tcmd.set( ATMDS3_CMD::uses_S, T & 0x1f );
					// VOL command?
					if ( ( T > 0xe0u ) && ( T < 0xf0u ) ) tcmd.set( ATMDS3_CMD::uses_V, T & 0x0f );
					// Sector
					if ( T < 0x60u ) {
						// find rowCmd, as row is finished with a sector id appearing - or push the new command
						if ( tcmd.m_c0 > 0 ) {
							auto id = m_TrackEventDef.GetTrackCommandIndex( tcmd );
							if ( id < 0 ) {
								m_TrackEventDef.m_OrderCommands.push_back( tcmd );
								tate.SetText( int( ATMDS3::TableID::TRACK_CMD ),
											  m_TrackEventDef.m_OrderCommands.size() - 1,
											  std::format( "{:s} - {}@{}", ( std::string ) tcmd, track, trow ) );
							} else {
								const auto& os = tate.GetText( int( ATMDS3::TableID::TRACK_CMD ), id );
								std::smatch ma;
								std::regex_match( os, ma, std::regex{ std::format( "{}@", track ) } );
								tate.SetText( int( ATMDS3::TableID::TRACK_CMD ), id,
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
									if ( scmd.m_Uses != ATMDS3_CMD::none ) {
										auto it = std::find( m_SectorEventDef.m_SequenceCommands.begin(),
															 m_SectorEventDef.m_SequenceCommands.end(), scmd );
										if ( it == m_SectorEventDef.m_SequenceCommands.end() ) {
											m_SectorEventDef.m_SequenceCommands.push_back( scmd );
											tate.SetText( int( ATMDS3::TableID::SECTOR_CMD ),
														  m_SectorEventDef.m_SequenceCommands.size() - 1,
														  std::format( "{:s} - {}@{}", ( std::string ) scmd, T, sr ) );
										} else {
											const auto	id = it - m_SectorEventDef.m_SequenceCommands.begin();
											const auto& os = tate.GetText( int( ATMDS3::TableID::SECTOR_CMD ), id );
											std::smatch ma;
											std::regex_match( os, ma, std::regex{ std::format( "{}@", T ) } );
											tate.SetText( int( ATMDS3::TableID::SECTOR_CMD ), id,
														  ma.ready() ? std::format( "{:s},@{}", os, sr )
																	 : std::format( "{:s}, {}@{}", os, T, sr ) );
										}
										scmd.clear();
									}
									sr++;					 // increment row (why?)
									if ( S == 0xffu ) break; // end of sequence marker?
								} else if ( S < 0x80u ) {	 // glide table index and target note
									scmd.set( ATMDS3_CMD::uses_G, S & 0x1f );
									scmd.set( ATMDS3_CMD::none, ts[ ++sp ] );
									// after the glide-fx, sp points to the respective note
								} else if ( S == 0xf6u ) scmd.set( ATMDS3_CMD::uses_FP, ts[ ++sp ] );
								else if ( S == 0xf7u ) scmd.set( ATMDS3_CMD::uses_PP, ts[ ++sp ] );
								else if ( S == 0xf8u ) scmd.set( ATMDS3_CMD::uses_FF, ts[ ++sp ] );
								else if ( S == 0xf9u ) scmd.set( ATMDS3_CMD::uses_SR, ts[ ++sp ] );
								else if ( S == 0xfau ) scmd.set( ATMDS3_CMD::uses_AD, ts[ ++sp ] );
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
			if ( t.m_ID == static_cast< uint8_t >( ATMDS3::TableID::TRACK_CMD ) )
				SET( t.m_Address, m_TrackEventDef.m_OrderCommands.data(), m_TrackEventDef.m_OrderCommands.size(),
					 sizeof( ATMDS3TrackCmd ) );
			else if ( t.m_ID == static_cast< uint8_t >( ATMDS3::TableID::SECTOR_CMD ) )
				SET( t.m_Address, m_SectorEventDef.m_SequenceCommands.data(),
					 m_SectorEventDef.m_SequenceCommands.size(), sizeof( ATMDS3SectorCmd ) );
		}
	}

	std::vector< int >
	DriverArchitectureATMDS3::GetSequenceUsageCount( const DriverInfo&						   di,
													 const Emulation::IMemoryRandomReadAccess& mem ) const noexcept
	{
		if ( m_SequenceUsage.empty() ) {
			// this should not happen, but the code pre-existed anyways
			auto&			   md = di.GetMusicData();
			std::vector< int > res( md.m_SequenceCount, 0 );
			auto			   it = std::find_if( di.GetTableDefinitions().begin(), di.GetTableDefinitions().end(),
												  [ & ]( const DriverInfo::TableDefinition& td )
												  { return ( td.m_ID == ( uint8_t ) ATMDS3::TableID::SONG ); } );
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
	DriverArchitectureATMDS3::GetEndOfMusicDataAddress( const DriverInfo&						  di,
														const Emulation::IMemoryRandomReadAccess& mem ) const noexcept
	{
		return 0xb4c0; // in case the sequence pointer tables are located in editor layout, they're behind the
					   // last seq
	}

	uint16_t DriverArchitectureATMDS3::GetSequenceLength( uint8_t inSequenceIndex, const DriverInfo& di,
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

	uint8_t DriverArchitectureATMDS3::GetFirstUnusedSequenceIndex(
		const DriverInfo& di, const Emulation::IMemoryRandomReadAccess& mem ) const noexcept
	{
		auto sc = GetSequenceUsageCount( di, mem );
		for ( int i{}; i < sc.size(); ++i )
			if ( sc[ i ] == 0 ) return i;
		return 0x60;
	}

	uint8_t
	DriverArchitectureATMDS3::GetFirstEmptySequenceIndex( const DriverInfo&							di,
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

	uint8_t DriverArchitectureATMDS3::GetHighestSequenceIndexUsed(
		const DriverInfo& di, const Emulation::IMemoryRandomReadAccess& mem ) const noexcept
	{
		auto sc = GetSequenceUsageCount( di, mem );
		for ( int i = sc.size() - 1; i >= 0; --i )
			if ( sc[ i ] > 0 ) return i;
		return 0xff;
	}

	uint8_t DriverArchitectureATMDS3::GetHighestInstrumentIndexUsed(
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
	DriverArchitectureATMDS3::GetHighestCommandIndexUsed( const DriverInfo&							di,
														  const Emulation::IMemoryRandomReadAccess& mem ) const noexcept
	{ return m_SectorEventDef.m_SequenceCommands.size() - 1; }

} // namespace Editor
