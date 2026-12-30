#pragma once
/**********************************************************************************************************************
 *  SF2 - Driver Architecture for ATMDS 4																			  *
 *  =====================================																			  *
 *  ATMDS 4 uses a new music transport definition compared to ATMDS 3.												  *
 *  As well as a completely different basic idea of how the SID and													  *
 *  instruments are interpreted.																					  *
 *																													  *
 *  The SID consist of 4 basic building blocks, each of which has:													  *
 *      - a frequency register																						  *
 *      - a control register																						  *
 *      - a sound modification register																				  *
 *      - additional domain specific parameters																		  *
 *																													  *
 *  Thus ATMDS 4 uses 4 Tracks per SID - 3 Voices and 1 Filter track.												  *
 *																													  *
 *  Also, most functionality other trackers pack into instrument des-												  *
 *  criptions, like a vibrato, is not to be found there, anymore.													  *
 *																													  *
 *  Any modulations not part of the basic instrument are regarded as												  *
 *  what they are - modulations: optional things to be done to update												  *
 *  the sound of the currently used instrument.																		  *
 *  To be initialized using a sequence command.																		  *
 **********************************************************************************************************************
 *	Current state: iteration 0.4																					  *
 *	- single order list approach:																					  *
 *		One order list acts as a "byte dispatcher": if it is called, it dumps										  *
 *		the next element - to whichever track just requested this element.											  *
 *																													  *
 *	As this is not to be made "pratically useable" with SF2, the driver architecture needs some enhancements! MASSIVE *
 *	-	SF2's data_sources receive a temporary representation														  *
 *	-	from this temporary representation it would even be possible to "compile" the whole driver into packed state …*
 *	→ first implementation goals:																					  *
 *		- "design" temporary representation																			  *
 *		- attach existing code paths to use it																		  *
 *		- make SF2 run ATMDS-4-1.0.4 and display the empty song.													  *
 *********************************************************************************************************************/
#include "ATMDS_4-DataDesign.h"
#include "runtime/editor/interfaces/idriver_architecture.h"
#include "runtime/editor/components/component_track.h"

#include <format>

namespace Editor
{
	class DriverArchitectureATMDS4 final : public IDriverArchitecture
	{
		using SI = ATMDS_4::PackedSequenceInformation;

	  public:
		// Static constants cannot be made inherited. So we give it another virtual …
		DriverArchitectureATMDS4();
		virtual ~DriverArchitectureATMDS4() = default;

		static constexpr uint8_t Descriptor = ATMDS_4::driver_descriptor;
		uint8_t					 GetID() const noexcept override { return Descriptor; }

		bool					 MayPushData( IDataSourceEvents&, const DriverInfo&, const DriverState& ) override;
		EventsPackResult		 PackEvents( const IDataSourceEvents& inData, uint8_t* ouTernalBuffer ) override;
		EventsUnpackResult		 UnpackEvents( IDataSourceEvents& outData, uint8_t* inTernalBuffer ) override;
		EventsPackedRowPos		 GetNextIndexPackedPosition( const IDataSourceEvents& inSource, int inEventPosition,
															 uint8_t* m_Data, uint16_t m_PackedSize ) const override;

		void SetEmptySequence( Emulation::CPUMemory* inCPUMemory, unsigned short inAddress ) override;
		void SetEmptyOrderList( Emulation::CPUMemory* inCPUMemory, unsigned short inAddress ) override;
		void PostInitSetPlaybackIndices( std::vector< PlayMarkerInfo >& inPlayMarkerInfoList,
										 Emulation::CPUMemory* inCPUMemory, const DriverInfo& inDriverInfo ) override;

		bool Supports( AdditionalFeatures feat ) const noexcept override;
		void ReadVirtualTablesFromMem( DriverInfo&, Emulation::CPUMemory& ) noexcept override;
		bool WriteVirtualTablesToMem( DriverInfo&, Emulation::CPUMemory& ) noexcept override;

		bool InitializeEmpty( CPU* inCPUMemory ) override;
		uint8_t					InitializeSong( CPU* inCPUMemory ) override;

		std::vector< uint16_t > GetOrderListsLength( DRIVER_UTIL_PARAMS ) const noexcept override;
		std::vector< int >		GetSequenceUsageCount( DRIVER_UTIL_PARAMS ) const noexcept override;
		uint16_t				GetEndOfMusicDataAddress( DRIVER_UTIL_PARAMS ) const noexcept override;
		uint16_t GetSequenceLength( uint8_t inSequenceIndex, DRIVER_UTIL_PARAMS ) const noexcept override;
		uint8_t	 GetFirstUnusedSequenceIndex( DRIVER_UTIL_PARAMS ) const noexcept override;
		uint8_t	 GetFirstEmptySequenceIndex( DRIVER_UTIL_PARAMS ) const noexcept override;
		uint8_t	 GetHighestSequenceIndexUsed( DRIVER_UTIL_PARAMS ) const noexcept override;
		uint8_t	 GetHighestInstrumentIndexUsed( DRIVER_UTIL_PARAMS ) const noexcept override;
		uint8_t	 GetHighestCommandIndexUsed( DRIVER_UTIL_PARAMS ) const noexcept override;

		bool GetOptimizer( DriverInfo&, std::unique_ptr< IOptimizer >& tgt ) const noexcept override { return false; }

	  private:
		SI					 PPSequence( const IDataSourceEvents& inData ) const noexcept;
		void				 InitSeqDataFromMemoryIfAvailable( const IDataSourceEvents& inData ) noexcept;
		std::vector< int >	 CreateSequenceUsageCount( const CPU* ) const noexcept;

		uint8_t				 m_LastSequenceChangePosition;
		ATMDS_4::MusicPacket m_Data;
	};
} // namespace Editor
