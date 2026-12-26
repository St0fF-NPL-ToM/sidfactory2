#pragma once

#include "runtime/editor/interfaces/idriver_architecture.h"

namespace Editor
{
	class DriverArchitectureSidFactory2 final : public IDriverArchitecture
	{
	  public:
		DriverArchitectureSidFactory2();
		static constexpr uint8_t Descriptor = 0x00;
		uint8_t					 GetID() const noexcept override { return Descriptor; }

		bool					 MayPushData( IDataSourceEvents&, const DriverInfo&, const DriverState& ) override;
		EventsPackResult		 PackEvents( const IDataSourceEvents& inData, uint8_t* ouTernalBuffer ) override;
		EventsUnpackResult		 UnpackEvents( IDataSourceEvents& outData, uint8_t* inTernalBuffer ) override;
		EventsPackedRowPos		 GetNextIndexPackedPosition( const IDataSourceEvents& inSource, int inEventPosition,
															 uint8_t* m_Data, uint16_t m_PackedSize ) const override;

		bool					 InitializeEmpty( CPU* inCPUMemory ) override;
		uint8_t					 InitializeSong( CPU* inCPUMemory ) override;
		void SetEmptySequence( Emulation::CPUMemory* inCPUMemory, unsigned short inAddress ) override;
		void SetEmptyOrderList( Emulation::CPUMemory* inCPUMemory, unsigned short inAddress ) override;
		void PostInitSetPlaybackIndices( std::vector< PlayMarkerInfo >& inPlayMarkerInfoList,
										 Emulation::CPUMemory*			inCPUMemory,
										 const DriverInfo&				inDriverInfo ) override;

		// Now, here comes the part SF2 was not regarding as driver interface, which indeed is, though.
		std::vector< uint16_t > GetOrderListsLength( DRIVER_UTIL_PARAMS ) const noexcept override;
		std::vector< int >		GetSequenceUsageCount( DRIVER_UTIL_PARAMS ) const noexcept override;
		uint16_t				GetEndOfMusicDataAddress( DRIVER_UTIL_PARAMS ) const noexcept override;
		uint16_t GetSequenceLength( uint8_t inSequenceIndex, DRIVER_UTIL_PARAMS ) const noexcept override;
		uint8_t	 GetFirstUnusedSequenceIndex( DRIVER_UTIL_PARAMS ) const noexcept override;
		uint8_t	 GetFirstEmptySequenceIndex( DRIVER_UTIL_PARAMS ) const noexcept override;
		uint8_t	 GetHighestSequenceIndexUsed( DRIVER_UTIL_PARAMS ) const noexcept override;
		uint8_t	 GetHighestInstrumentIndexUsed( DRIVER_UTIL_PARAMS ) const noexcept override;
		uint8_t	 GetHighestCommandIndexUsed( DRIVER_UTIL_PARAMS ) const noexcept override;

		bool	 GetOptimizer( DriverInfo& di, std::unique_ptr< IOptimizer >& tgt ) const noexcept override;
	};
} // namespace Editor
