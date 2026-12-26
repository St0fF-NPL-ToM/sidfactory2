#include "driver_architecture_sidfactory2.h"

#include "editor/global_constants.h"
#include "runtime/editor/driver/driver_info.h"
#include "runtime/emulation/cpumemory.h"
#include "runtime/editor/optimize/optimizer.h"
#include "runtime/editor/auxilarydata/auxilary_data_collection.h"
#include "runtime/editor/auxilarydata/auxilary_data_songs.h"

#include "foundation/base/assert.h"

namespace Editor
{
	DriverArchitectureSidFactory2::DriverArchitectureSidFactory2()
		: IDriverArchitecture(						   // Order Data Definition:
			  { { -0x20, 0x1f, 0xa0 },				   // Orders: Transposition Range
				{ { SentinelType::Empty, 0x7f, "  " }, // Order Transpose Value Empty
				  { SentinelType::Loop, 0xff, "loop" },
				  { SentinelType::Stop, 0xfe, "stop" } } },
			  { {}, {} },			 // no commands used at all in Orders
			  { { 0, 127, 0 }, {} }, // Payload: Sequence IDs
			  // Sequence Data Definition:
			  { { 0x00, 0x1f, 0xa0 }, { { SentinelType::Empty, 0x80, "  " }, { SentinelType::Legato, 0x90, "**" } } },
			  { { 0x00, 0x3f, 0xc0 }, { { SentinelType::Empty, 0x80, "  " } } },
			  { { 0x00, 0x5f, 0x01 },
				{ { SentinelType::Empty, 0x00, "---" },
				  { SentinelType::Gate, 0x7e, "+++" },
				  { SentinelType::Stop, 0x7f, "   " } } } )
	{}
	bool DriverArchitectureSidFactory2::GetOptimizer( DriverInfo&					 di,
													  std::unique_ptr< IOptimizer >& tgt ) const noexcept
	{
		tgt = std::make_unique< Optimizer >( di );
		return ( bool ) tgt;
	}

	bool DriverArchitectureSidFactory2::InitializeEmpty( CPU* inCPUMemory )
	{
		FOUNDATION_ASSERT( inCPUMemory != nullptr );
		FOUNDATION_ASSERT( inCPUMemory->IsLocked() );

		return true;
	}
	uint8_t DriverArchitectureSidFactory2::InitializeSong( CPU* inCPUMemory )
	{
		FOUNDATION_ASSERT( inCPUMemory != nullptr );
		FOUNDATION_ASSERT( inCPUMemory->IsLocked() );

		return 0xff;
	}

	void DriverArchitectureSidFactory2::SetEmptySequence( Emulation::CPUMemory* inCPUMemory, unsigned short inAddress )
	{
		FOUNDATION_ASSERT( inCPUMemory != nullptr );
		FOUNDATION_ASSERT( inCPUMemory->IsLocked() );

		unsigned char empty_sequence_data[] = { 0x80, 0x00, 0x7f };
		inCPUMemory->SetData( inAddress, empty_sequence_data, sizeof( empty_sequence_data ) );
	}


	void DriverArchitectureSidFactory2::SetEmptyOrderList( Emulation::CPUMemory* inCPUMemory, unsigned short inAddress )
	{
		FOUNDATION_ASSERT( inCPUMemory != nullptr );
		FOUNDATION_ASSERT( inCPUMemory->IsLocked() );

		unsigned char empty_orderlist_data[] = { 0xa0, 0x00, 0xff };
		inCPUMemory->SetData( inAddress, empty_orderlist_data, sizeof( empty_orderlist_data ) );
	}

	void DriverArchitectureSidFactory2::PostInitSetPlaybackIndices( std::vector< PlayMarkerInfo >& inPlayMarkerInfoList,
																	Emulation::CPUMemory*		   inCPUMemory,
																	const DriverInfo&			   inDriverInfo )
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

			for ( int i = 0; i < music_data.m_TrackCount; ++i ) {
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

	unsigned char DriverArchitectureSidFactory2::GetHighestSequenceIndexUsed(
		const Editor::DriverInfo&				  inDriverInfo,
		const Emulation::IMemoryRandomReadAccess& inMemoryReader ) const noexcept
	{
		unsigned char highest_sequence_index = 0;

		if ( inDriverInfo.HasParsedHeaderBlock( DriverInfo::HeaderBlockID::ID_MusicData ) ) {
			// Get song count
			const unsigned char song_count = inDriverInfo.GetAuxilaryDataCollection().GetSongs().GetSongCount();

			// Get Music data descriptor
			const DriverInfo::MusicData& music_data	  = inDriverInfo.GetMusicData();

			// Find highest used sequence index
			unsigned short				 order_list_1 = music_data.m_OrderListTrack1Address;

			for ( unsigned char i = 0; i < music_data.m_TrackCount * song_count; ++i ) {
				unsigned short order_list_address =
					order_list_1 + static_cast< unsigned short >( i ) * music_data.m_OrderListSize;
				for ( unsigned short j = 0; j < music_data.m_OrderListSize; ++j ) {
					unsigned char value = inMemoryReader[ order_list_address + j ];
					if ( value < 0x80 ) {
						if ( value > highest_sequence_index ) highest_sequence_index = value;
					} else {
						if ( value == 0xff ) break;
					}
				}
			}
		}

		return highest_sequence_index;
	}


	std::vector< int > DriverArchitectureSidFactory2::GetSequenceUsageCount(
		const Editor::DriverInfo&				  inDriverInfo,
		const Emulation::IMemoryRandomReadAccess& inMemoryReader ) const noexcept
	{
		if ( inDriverInfo.HasParsedHeaderBlock( DriverInfo::HeaderBlockID::ID_MusicData ) ) {
			// Output collection
			const int		   SequenceCount = static_cast< int >( inDriverInfo.GetMusicData().m_SequenceCount );
			std::vector< int > usage_count( SequenceCount, 0 );

			// Get Music data descriptor
			const DriverInfo::MusicData& music_data	  = inDriverInfo.GetMusicData();

			// Find highest used sequence index
			unsigned short				 order_list_1 = music_data.m_OrderListTrack1Address;

			// Get song count
			const unsigned char song_count = inDriverInfo.GetAuxilaryDataCollection().GetSongs().GetSongCount();

			for ( unsigned char i = 0; i < music_data.m_TrackCount * song_count; ++i ) {
				unsigned short order_list_address =
					order_list_1 + static_cast< unsigned short >( i ) * music_data.m_OrderListSize;
				for ( unsigned short j = 0; j < music_data.m_OrderListSize; ++j ) {
					unsigned char value = inMemoryReader[ order_list_address + j ];

					if ( value < SequenceCount ) usage_count[ value ]++;
					else if ( value >= 0xfe ) break;
				}
			}
			return usage_count;
		}
		return std::vector< int >();
	}


	unsigned char DriverArchitectureSidFactory2::GetFirstUnusedSequenceIndex(
		const Editor::DriverInfo&				  inDriverInfo,
		const Emulation::IMemoryRandomReadAccess& inMemoryReader ) const noexcept
	{
		std::vector< int > sequence_usage_count = GetSequenceUsageCount( inDriverInfo, inMemoryReader );

		for ( size_t i = 0; i < sequence_usage_count.size(); ++i ) {
			if ( sequence_usage_count[ i ] == 0 ) return static_cast< unsigned char >( i );
		}
		return 0xff;
	}

	unsigned char DriverArchitectureSidFactory2::GetFirstEmptySequenceIndex(
		const Editor::DriverInfo&				  inDriverInfo,
		const Emulation::IMemoryRandomReadAccess& inMemoryReader ) const noexcept
	{
		if ( inDriverInfo.HasParsedHeaderBlock( DriverInfo::HeaderBlockID::ID_MusicData ) ) {
			const DriverInfo::MusicData& music_data			  = inDriverInfo.GetMusicData();
			const std::vector< int >	 sequence_usage_count = GetSequenceUsageCount( inDriverInfo, inMemoryReader );

			for ( unsigned short i = 0; i < static_cast< unsigned short >( sequence_usage_count.size() ); ++i ) {
				const unsigned short sequence_address = music_data.m_Sequence00Address + i * music_data.m_SequenceSize;

				const bool			 is_empty		  = inMemoryReader[ sequence_address ] == 0x80
														&& inMemoryReader[ sequence_address + 1 ] == 0x00
														&& inMemoryReader[ sequence_address + 2 ] == 0x7f;

				if ( is_empty && sequence_usage_count[ i ] == 0 ) return static_cast< unsigned char >( i );
			}
		}
		return 0xff;
	}


	unsigned char DriverArchitectureSidFactory2::GetHighestInstrumentIndexUsed(
		const Editor::DriverInfo&				  inDriverInfo,
		const Emulation::IMemoryRandomReadAccess& inMemoryReader ) const noexcept
	{
		unsigned char highest_instrument_index = 0;

		if ( inDriverInfo.HasParsedHeaderBlock( DriverInfo::HeaderBlockID::ID_MusicData ) ) {
			// Get Music data descriptor
			const DriverInfo::MusicData& music_data = inDriverInfo.GetMusicData();

			// Find highest used sequence index
			unsigned short				 sequence_0 = music_data.m_Sequence00Address;

			for ( unsigned char i = 0; i < music_data.m_SequenceCount; ++i ) {
				unsigned short order_list_address =
					sequence_0 + static_cast< unsigned short >( i ) * music_data.m_SequenceSize;

				for ( unsigned short j = 0; j < music_data.m_SequenceSize; ++j ) {
					const unsigned char value = inMemoryReader[ order_list_address + j ];
					if ( value >= 0x80 ) {
						if ( value >= 0xa0 && value < 0xc0 ) {
							const unsigned char instrument_index = value & 0x1f;
							if ( instrument_index > highest_instrument_index )
								highest_instrument_index = instrument_index;
						}
					} else {
						if ( value == 0x7f ) break;
					}
				}
			}
		}
		return highest_instrument_index;
	}


	unsigned char DriverArchitectureSidFactory2::GetHighestCommandIndexUsed(
		const Editor::DriverInfo&				  inDriverInfo,
		const Emulation::IMemoryRandomReadAccess& inMemoryReader ) const noexcept
	{
		unsigned char highest_command_index = 0;

		if ( inDriverInfo.HasParsedHeaderBlock( DriverInfo::HeaderBlockID::ID_MusicData ) ) {
			// Get Music data descriptor
			const DriverInfo::MusicData& music_data = inDriverInfo.GetMusicData();

			// Find highest used sequence index
			unsigned short				 sequence_0 = music_data.m_Sequence00Address;

			for ( unsigned char i = 0; i < music_data.m_SequenceCount; ++i ) {
				unsigned short order_list_address =
					sequence_0 + static_cast< unsigned short >( i ) * music_data.m_SequenceSize;

				for ( unsigned short j = 0; j < music_data.m_SequenceSize; ++j ) {
					const unsigned char value = inMemoryReader[ order_list_address + j ];
					if ( value >= 0x80 ) {
						if ( value >= 0xc0 ) {
							const unsigned char command_index = value & 0x3f;
							if ( command_index > highest_command_index ) highest_command_index = command_index;
						}
					} else {
						if ( value == 0x7f ) break;
					}
				}
			}
		}
		return highest_command_index;
	}


	std::vector< unsigned short > DriverArchitectureSidFactory2::GetOrderListsLength(
		const Editor::DriverInfo&				  inDriverInfo,
		const Emulation::IMemoryRandomReadAccess& inMemoryReader ) const noexcept
	{
		std::vector< unsigned short > order_list_length_list;

		if ( inDriverInfo.HasParsedHeaderBlock( DriverInfo::HeaderBlockID::ID_MusicData ) ) {
			// Get song count
			const unsigned char song_count = inDriverInfo.GetAuxilaryDataCollection().GetSongs().GetSongCount();

			// Get Music data descriptor
			const DriverInfo::MusicData& music_data	  = inDriverInfo.GetMusicData();

			// Find highest used sequence index
			unsigned short				 order_list_1 = music_data.m_OrderListTrack1Address;

			for ( unsigned char i = 0; i < music_data.m_TrackCount * song_count; ++i ) {
				unsigned short order_list_address =
					order_list_1 + static_cast< unsigned short >( i ) * music_data.m_OrderListSize;
				for ( int j = 0; j < music_data.m_OrderListSize; ++j ) {
					unsigned char value = inMemoryReader[ order_list_address + j ];
					if ( value == 0xff ) {
						// +2, because the value after $ff is used as the loop index of the order list!
						order_list_length_list.push_back( static_cast< unsigned short >( j ) + 2 );
						break;
					} else if ( value == 0xfe ) {
						order_list_length_list.push_back( static_cast< unsigned short >( j ) + 1 );
						break;
					}
				}
			}
		}

		return order_list_length_list;
	}


	unsigned short DriverArchitectureSidFactory2::GetSequenceLength(
		uint8_t									  inSequenceIndex,
		const Editor::DriverInfo&				  inDriverInfo,
		const Emulation::IMemoryRandomReadAccess& inMemoryReader ) const noexcept
	{
		FOUNDATION_ASSERT( inSequenceIndex < 0x7f );

		const unsigned short sequence_0_address = inDriverInfo.GetMusicData().m_Sequence00Address;
		const unsigned short sequence_address =
			sequence_0_address + inSequenceIndex * inDriverInfo.GetMusicData().m_SequenceSize;

		for ( unsigned short i = 0; i < inDriverInfo.GetMusicData().m_SequenceSize; ++i ) {
			if ( inMemoryReader[ sequence_address + static_cast< unsigned short >( i ) ] == 0x7f ) return i + 1;
		}

		return 0;
	}


	unsigned short DriverArchitectureSidFactory2::GetEndOfMusicDataAddress(
		const Editor::DriverInfo&				  inDriverInfo,
		const Emulation::IMemoryRandomReadAccess& inMemoryReader ) const noexcept
	{
		const unsigned char	 highest_sequence_index = GetHighestSequenceIndexUsed( inDriverInfo, inMemoryReader );

		// Get Music data descriptor
		const unsigned short sequence_data_address =
			inDriverInfo.GetMusicData().m_Sequence00Address
			+ ( inDriverInfo.GetMusicData().m_SequenceSize * ( highest_sequence_index + 1 ) );

		return sequence_data_address;
	}

	bool DriverArchitectureSidFactory2::MayPushData( IDataSourceEvents& inEvents, const DriverInfo& m_DriverInfo,
													 const DriverState& m_DriverState )
	{
		if ( !inEvents.m_EventDef.m_Command.IsUsed() ) return true; // no commands used by orders.

		const unsigned short current_sequence_index_address = m_DriverInfo.GetDriverCommon().m_CurrentSequenceAddress;
		const unsigned short current_sequence_cursor_position_address =
			m_DriverInfo.GetDriverCommon().m_SequenceIndexAddress;

		if ( m_DriverState.GetPlayState() == DriverState::PlayState::Playing ) {
			for ( int i = 0; i < m_DriverInfo.GetMusicData().m_TrackCount; ++i ) {
				// Read the driver inside the C64-Memory
				const unsigned char current_sequence_index = inEvents.Peek( current_sequence_index_address + i );
				const unsigned char current_sequence_cursor_position =
					inEvents.Peek( current_sequence_cursor_position_address + i );

				if ( current_sequence_index == inEvents.GetId() && current_sequence_cursor_position != 0 ) {
					int change_from = 256;

					for ( int j = 0; j < inEvents.GetDataSize(); ++j ) {
						const char new_data = inEvents.GetData( j );
						const char old_data = inEvents.Peek( inEvents.GetSourceAddress() + j );

						if ( ( new_data & 0xe0 ) == 0x80 || ( old_data & 0xe0 ) == 0x80 ) {
							if ( new_data != old_data ) {
								change_from = j;
								break;
							}
						}
					}

					return current_sequence_cursor_position < change_from;
				}
			}
		}

		return true;
	}

	EventsPackResult DriverArchitectureSidFactory2::PackEvents( const IDataSourceEvents& inData,
																uint8_t*				 ouTernalBuffer )
	{
		if ( !inData.m_EventDef.m_Command.IsUsed() ) { // Orders do not use commands - simple const decision
			int end_index  = -1;
			int end_marker = 0;
			int loop_index = -1;

			// Find end marker and loop index
			for ( int i = 0; i < MAX_ORDER_EVENTS; ++i ) {
				const unsigned char val = inData[ i ].m_Param;
				if ( val == 0xff || val == 0xfe ) {
					end_index  = i;
					end_marker = val;

					if ( val == 0xff ) loop_index = inData[ i ].m_Payload;

					break;
				}
			}

			// If end marker wasn't found, return with no content
			if ( end_index == -1 ) {
				// Orderlist was without end marker
				return EventsPackResult( nullptr, 0 );
			}

			unsigned char current_transposition = 0;
			int			  index					= 0;
			int			  packed_loop_index		= 0;

			// Pack order list
			for ( int i = 0; i < end_index; ++i ) {
				unsigned char transposition	 = inData[ i ].m_Param;
				unsigned char sequence_index = inData[ i ].m_Payload;

				// If transposition changed, or a loop index, add the transposition value to the order list
				if ( i == loop_index || transposition != current_transposition ) {
					if ( i == loop_index ) packed_loop_index = index;

					ouTernalBuffer[ index++ ] = transposition;
					current_transposition	  = transposition;
				}

				ouTernalBuffer[ index++ ] = sequence_index;
			}

			// Append the end marker
			FOUNDATION_ASSERT( end_marker >= 0 && end_marker < 0x100 );
			ouTernalBuffer[ index++ ] = static_cast< unsigned char >( end_marker );

			// .. and the loop point if the end marker is a loop mark
			if ( end_marker == 0xff ) {
				FOUNDATION_ASSERT( packed_loop_index >= 0 && packed_loop_index < 0x100 );
				ouTernalBuffer[ index++ ] = static_cast< unsigned char >( packed_loop_index );
			}

			// If packed data were produced, which is within the size limitations...
			if ( index > 0 && index < 0x100 ) {
				// Create a buffer for the data, copy and return
				unsigned char* packed_data = new unsigned char[ index ];

				for ( int i = 0; i < index; ++i ) packed_data[ i ] = ouTernalBuffer[ i ];

				return EventsPackResult( packed_data, index );
			}
		} else { // Sequence packing
			unsigned char m_LastCommandSet	  = 0xff;
			unsigned char m_LastInstrumentSet = 0xff;

			int			  packIndex			  = 0;
			int			  lastDuration		  = -1;

			for ( unsigned int i = 0; i < inData.GetLength(); ++i ) {
				unsigned char instrument = inData[ i ].m_Param;
				unsigned char command	 = inData[ i ].m_Command;
				unsigned char note		 = inData[ i ].m_Payload;

				// Look for next event
				int			  duration	 = 0;

				for ( unsigned int j = i + 1; j < inData.GetLength(); ++j ) {
					if ( inData[ j ].m_Param != 0x80 || inData[ j ].m_Command != 0x80 ) break;

					if ( note == 0 ) {
						if ( inData[ j ].m_Payload != 0 ) break;
					} else {
						if ( inData[ j ].m_Payload != 0x7e ) break;
					}

					duration++;

					if ( duration >= 0x0f ) break;
				}

				bool bTieNote = ( instrument == 0x90 );

				if ( command != 0x80 ) {
					ouTernalBuffer[ packIndex++ ] = command;
					m_LastCommandSet			  = command & 0x3f;
				}
				if ( instrument >= 0xa0 ) {
					ouTernalBuffer[ packIndex++ ] = instrument;
					m_LastInstrumentSet			  = instrument & 0x1f;
				}

				if ( lastDuration != duration || bTieNote ) {
					ouTernalBuffer[ packIndex++ ] =
						static_cast< unsigned char >( ( duration | 0x80 ) | ( bTieNote ? 0x10 : 0x00 ) );
					lastDuration = duration;
				}

				ouTernalBuffer[ packIndex++ ] = note;

				i += duration;
			}

			// Create a buffer of the exact size of the packed data and copy the data into it
			if ( !( !( packIndex > 0 && packIndex < 0xff ) ) ) {
				// Insert end mark
				ouTernalBuffer[ packIndex++ ] = 0x7f;

				unsigned char* packed_data	  = new unsigned char[ packIndex ];

				for ( int i = 0; i < packIndex; i++ ) packed_data[ i ] = ouTernalBuffer[ i ];

				return EventsPackResult( packed_data, packIndex );
			}
		}
		// .. otherwise return nothing
		return EventsPackResult( nullptr, 0 );
	}

	EventsUnpackResult DriverArchitectureSidFactory2::UnpackEvents( IDataSourceEvents& outData,
																	uint8_t*		   inTernalBuffer )
	{
		if ( !outData.m_EventDef.m_Command.IsUsed() ) { // Orders do not use commands - simple const decision
			int			  end_marker_index = -1;
			int			  entry_count	   = 0;
			unsigned char end_marker	   = 0;
			unsigned char loop_index	   = 0;
			// RESULTS:
			unsigned	  m_PackedSize{}, m_Length{};
			// Find end and possibly loop index
			for ( int i = 0; i < 0x100; ++i ) {
				unsigned char value = inTernalBuffer[ i ];

				if ( value == 0xff ) {
					end_marker_index = i;
					end_marker		 = value;
					loop_index		 = inTernalBuffer[ i + 1 ];

					++entry_count;

					m_PackedSize = i + 2;

					break;
				}
				if ( value == 0xfe ) {
					end_marker_index = i;
					end_marker		 = value;

					++entry_count;

					m_PackedSize = i + 1;

					break;
				}
				if ( value < 0x80 ) ++entry_count;
			}

			if ( end_marker_index == -1 || entry_count >= MAX_ORDER_EVENTS ) { return { m_PackedSize, m_Length = 0 }; }

			// Set order list length
			m_Length							= entry_count;

			// Unpack from data source
			unsigned char current_transposition = 0;
			int			  unpacked_loop_index	= 0;
			int			  index					= 0;

			for ( int i = 0; i < end_marker_index; ++i ) {
				// Get the packed value
				unsigned char value = inTernalBuffer[ i ];

				// If the current index of the packed data is the loop point, store the index of the unpacked data
				if ( i == loop_index ) unpacked_loop_index = index;

				// If the value is a transpotion value, update the current transposition value
				if ( value >= 0x80 ) current_transposition = value;
				else {
					//... otherwise, store the entry
					outData.SetParameter( index, current_transposition );
					outData.SetPayload( index, value );
					++index;
				}
			}

			// Append endmarker, and loop index
			FOUNDATION_ASSERT( unpacked_loop_index >= 0 && unpacked_loop_index < 0x100 );

			outData.SetSentinel( index, SentinelType::Loop, Semantic::Parameter );
			outData.SetPayload( index, static_cast< unsigned char >( unpacked_loop_index ) );
			return { m_PackedSize, m_Length };
		} else {
			int				   event_index = 0;
			int				   duration	   = 0;
			bool			   tie_note	   = false;

			EventsUnpackResult r{};

			for ( int i = 0; i < 0x100; ) {
				unsigned char value = inTernalBuffer[ i++ ];

				if ( value == 0x7f ) {
					r.m_PackedSize = i;
					break;
				}

				if ( value >= 0xc0 ) // Command
				{
					outData.SetCommand( event_index, value );
					r.m_LastCommandSet = value & 0x3f;
					value			   = inTernalBuffer[ i++ ];

					FOUNDATION_ASSERT( i < 0x100 );
				} else outData.SetSentinel( event_index, SentinelType::Empty, Semantic::Command );

				if ( value >= 0xa0 ) // Instrument
				{
					outData.SetParameter( event_index, value );
					r.m_LastParameterSet = value & 0x1f;
					value				 = inTernalBuffer[ i++ ];

					FOUNDATION_ASSERT( i < 0x100 );
				} else outData.SetSentinel( event_index, SentinelType::Empty, Semantic::Parameter );

				if ( value >= 0x80 ) {
					duration = value & 0x0f;

					tie_note = ( value & 0x10 ) != 0;

					if ( tie_note ) outData.SetSentinel( event_index, SentinelType::Legato, Semantic::Parameter );

					value = inTernalBuffer[ i++ ];

					FOUNDATION_ASSERT( i < 0x100 );
				}

				FOUNDATION_ASSERT( value < 0x80 );

				outData.SetPayload( event_index++, value );

				for ( int j = 0; j < duration; ++j ) {
					outData.ClearEvent( event_index );
					if ( value != 0x00 ) outData.SetSentinel( event_index, SentinelType::Gate, Semantic::Payload );
					event_index++;
				}
			}

			r.m_Length			  = event_index;
			r.m_PackingErrorState = false;
			return r;
		}
	}

	EventsPackedRowPos DriverArchitectureSidFactory2::GetNextIndexPackedPosition( const IDataSourceEvents& inSource,
																				  int inEventPosition, uint8_t* m_Data,
																				  uint16_t m_PackedSize ) const
	{
		if ( !inSource.m_EventDef.m_Command.IsUsed() ) { // Order checking

			int			  count		= 0;
			unsigned char transpose = 0;
			unsigned char sequence	= 0;

			for ( int i = 0; i < static_cast< int >( m_PackedSize ); ++i ) {
				if ( m_Data[ i ] < 0x80 ) {
					sequence = m_Data[ i ];

					++count;
					if ( count == inEventPosition + 1 ) {
						const unsigned char next_event = m_Data[ i + 1 ];
						const int return_index = next_event == 0xff
													 ? m_Data[ i + 2 ]
													 : ( i + 1 ); // If the next event is a loop mark, the next next
																  // event is the loop offset into the orderlist data.

						return { true, false, static_cast< unsigned char >( return_index ), sequence, transpose };
					}
				} else {
					int transpose_value = static_cast< int >( ( m_Data[ i ] & 0x7f ) - 0x20 );
					transpose			= static_cast< unsigned int >( transpose_value & 0xff );
				}
			}
		} else { // Sequence checking
			int			  event_position	 = 0;
			int			  index				 = 0;
			unsigned char current_delta_tick = 0;
			unsigned char current_instrument = 0;

			while ( index < static_cast< int >( m_PackedSize ) ) {
				if ( event_position >= inEventPosition )
					return { true,
							 m_Data[ index ] == 0x7f,
							 static_cast< unsigned char >( index ),
							 static_cast< unsigned char >( event_position - inEventPosition ),
							 current_delta_tick,
							 current_instrument };

				while ( m_Data[ index ] >= 0x80 ) {
					if ( m_Data[ index ] < 0xa0 ) current_delta_tick = m_Data[ index ] & 0x0f;
					else if ( m_Data[ index ] < 0xc0 ) current_instrument = m_Data[ index ];

					++index;
				}

				event_position += ( current_delta_tick + 1 );
				++index;
			}
		}
		return { false, false, 0, 0, 0 };
	}
} // namespace Editor
