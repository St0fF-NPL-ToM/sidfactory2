#pragma once
/**
 *  SF2 - Driver Architecture for ATMDS 4
 *  =====================================
 *  ATMDS 4 uses a new music transport definition compared to ATMDS 3.
 *  As well as a completely different basic idea of how the SID and
 *  instruments are interpreted.
 *
 *  The SID consist of 4 basic building blocks, each of which has:
 *      - a frequency register
 *      - a control register
 *      - a sound modification register
 *      - additional domain specific parameters
 *
 *  Thus ATMDS 4 uses 4 Tracks per SID - 3 Voices and 1 Filter track.
 *
 *  Also, most functionality other trackers pack into instrument des-
 *  criptions, like a vibrato, is not to be found there, anymore.
 *
 *  Any modulations not part of the basic instrument are regarded as
 *  what they are - modulations: optional things to be done to update
 *  the sound of the currently used instrument.
 *  To be initialized using a sequence command.
 */
#include "ATMDS4_const.h"
#include "runtime/editor/interfaces/idriver_architecture.h"
#include "runtime/editor/interfaces/ievent_definition.h"
#include "runtime/editor/components/component_track.h"

#include <format>

namespace Editor
{
	struct ATMDS4OrderEvents : public IEventDefinition
	{
		ATMDS4OrderEvents();
		EventsPackResult   Pack( const IDataSourceEvents& inData, uint8_t* ouTernalBuffer ) const noexcept override;
		EventsUnpackResult Unpack( IDataSourceEvents& outData, uint8_t* inTernalBuffer ) const noexcept override;
		EventsPackedRowPos GetNextIndexPackedPosition( int inOrder, int inIndex, uint8_t* inData,
													   uint16_t inDataSize ) const noexcept override;
	};
	struct ATMDS4SequenceEvents : public IEventDefinition
	{
		ATMDS4SequenceEvents();
		EventsPackResult   Pack( const IDataSourceEvents& inData, uint8_t* ouTernalBuffer ) const noexcept override;
		EventsUnpackResult Unpack( IDataSourceEvents& outData, uint8_t* inTernalBuffer ) const noexcept override;
		EventsPackedRowPos GetNextIndexPackedPosition( int inSequence, int inIndex, uint8_t* inData,
													   uint16_t inDataSize ) const noexcept override;
		bool MayPushData( IDataSourceEvents&, const DriverInfo&, const DriverState& ) const noexcept override;

		struct SI
		{ // Sequence Information structure
			struct SEV : public IEvent
			{ bool one_byte{ true }, frq5{ false }, cmd3{ false }, set_base{ false }; };

			uint8_t size{}, insBank{}, minDur{}, baseFrq{ 0xff }, baseCmd{ 0xff };
			enum SPE : uint8_t { Packable, InstrumentBank, CommandRange, NoteRange, Packed } packable{};
			std::vector< SEV > ir;
		};
		SI						  PPSequence( const IDataSourceEvents& inData ) const noexcept;
		void					  InitSeqDataFromMemoryIfAvailable( const IDataSourceEvents& inData ) const noexcept;

		mutable std::vector< SI > m_SequenceInfo;
	};

	class DriverArchitectureATMDS4 final : public IDriverArchitecture
	{
		friend class ATMDS4OrderEvents;
		friend class ATMDS4SequenceEvents;

	  public:
		// Static constants cannot be made inherited. So we give it another virtual …
		DriverArchitectureATMDS4();
		virtual ~DriverArchitectureATMDS4() = default;

		uint8_t GetID() const noexcept override { return ATMDS_4::driver_descriptor; }

		void	SetEmptySequence( Emulation::CPUMemory* inCPUMemory, unsigned short inAddress ) override;
		void	SetEmptyOrderList( Emulation::CPUMemory* inCPUMemory, unsigned short inAddress ) override;
		void PostInitSetPlaybackIndices( std::vector< PlayMarkerInfo >& inPlayMarkerInfoList,
										 Emulation::CPUMemory* inCPUMemory, const DriverInfo& inDriverInfo ) override;

		bool Supports( AdditionalFeatures feat ) const noexcept override;
		void UpdateVirtualTableMemory( DriverInfo&, Emulation::CPUMemory& ) noexcept override;

		std::vector< uint16_t > GetOrderListsLength( DRIVER_UTIL_PARAMS ) const noexcept override;
		std::vector< int >		GetSequenceUsageCount( DRIVER_UTIL_PARAMS ) const noexcept override;
		uint16_t				GetEndOfMusicDataAddress( DRIVER_UTIL_PARAMS ) const noexcept override;
		uint16_t GetSequenceLength( uint8_t inSequenceIndex, DRIVER_UTIL_PARAMS ) const noexcept override;
		uint8_t	 GetFirstUnusedSequenceIndex( DRIVER_UTIL_PARAMS ) const noexcept override;
		uint8_t	 GetFirstEmptySequenceIndex( DRIVER_UTIL_PARAMS ) const noexcept override;
		uint8_t	 GetHighestSequenceIndexUsed( DRIVER_UTIL_PARAMS ) const noexcept override;
		uint8_t	 GetHighestInstrumentIndexUsed( DRIVER_UTIL_PARAMS ) const noexcept override;
		uint8_t	 GetHighestCommandIndexUsed( DRIVER_UTIL_PARAMS ) const noexcept override;

	  private:
		ATMDS4OrderEvents	 m_TrackEventDef;
		ATMDS4SequenceEvents m_SectorEventDef;
		std::vector< int >	 m_SequenceUsage{};
	};
} // namespace Editor
