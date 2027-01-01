/**
 *	SIDFactoryII driver architecture interface
 *	==========================================
 *	This is how a driver explains itself and makes it's C64 counterpart
 *	generate music with a set of data.
 *
 *	It describes the translation layer between Editor Events and actual
 *	driver data encoding and placement.
 *
 *	-	Initialize the architecture itself
 *	-	Read (unpack) / Write (Pack) special data pakets:
 *		-	OrderLists
 *		-	Sequences
 *	-	Query data structure:
 *		-	Sequence / Order count
 *		-	Sequence / Order termination
 *		-
 */

#pragma once

#include "ievent_definition.h"
#include <vector>

namespace Emulation
{
	class CPUMemory;
	class IMemoryRandomReadAccess;
} // namespace Emulation

#define DRIVER_UTIL_PARAMS const DriverInfo&, const Emulation::IMemoryRandomReadAccess&

namespace Editor
{
	class DriverState;
	class DriverInfo;
	class IDataSourceEvents;
	class IOptimizer;

	class IDriverArchitecture
	{
	  public:
		enum class AdditionalFeatures { VirtualDataTables };

		/** TODO: This does not belong into the architecture itself.  It rather needs a more
			abstracted interface definition that any architecture can extend to fit its own needs. */
		struct PlayMarkerInfo
		{
			unsigned char m_OrderListIndex;	  // position in order list
			unsigned char m_CurrentSequence;  //
			unsigned char m_CurrentTranspose; // Order Readings …
			unsigned char m_SequenceIndex;	  // position inside sequence
			unsigned char m_CurrentSequenceEventDuration;
			unsigned char m_TickCounters;		   // do they count up or down?
			unsigned char m_NextInstrumentAddress; // rather an index, I think.
			bool		  m_SequenceInUse;		   // I don't understand
		};
		/**
		 *	This way a derived CTor can do the Event-Description init. → See SF2 arch for details.
		 *	Using this basic Event-Description and the default SF2 "N x Order→Sequence" Music Transport Layer,
		 *	further abstraction within the driver architecture is possible.
		 */
		IDriverArchitecture( FieldDefinition::SemanticInit&& Oparam, FieldDefinition::SemanticInit&& Ocommand,
							 FieldDefinition::SemanticInit&& Opayload, FieldDefinition::SemanticInit&& Sparam,
							 FieldDefinition::SemanticInit&& Scommand, FieldDefinition::SemanticInit&& Spayload )
			: m_OrderEvents( std::move( Oparam ), std::move( Ocommand ), std::move( Opayload ) )
			, m_SequenceEvents( std::move( Sparam ), std::move( Scommand ), std::move( Spayload ) )
		{}
		virtual ~IDriverArchitecture() {}
		// Static constants cannot be made inherited. So we give it another virtual …
		virtual uint8_t GetID() const noexcept { return 0xff; }

		// Correct Interface:	give CPUmemory, let DriverArchitecture decide actions, receive result
		// e.g.: initEmpty to create an empty data set with a single song initialized to loop silence.
		//		 initSong to create the data needed for another song and return ID of song created, or OOM.
		using CPU													   = Emulation::CPUMemory;

		virtual bool			   InitializeEmpty( CPU* inCPUMemory ) = 0;
		virtual uint8_t			   InitializeSong( CPU* inCPUMemory )  = 0;

		// unified order / sequence operations
		virtual bool			   MayPushData( IDataSourceEvents&, const DriverInfo&, const DriverState& )	  = 0;
		virtual EventsPackResult   PackEvents( const IDataSourceEvents& inData, uint8_t* ouTernalBuffer )	  = 0;
		virtual EventsUnpackResult UnpackEvents( IDataSourceEvents& outData, uint8_t* inTernalBuffer )		  = 0;
		virtual EventsPackedRowPos GetNextIndexPackedPosition( const IDataSourceEvents& inSource, int inEventPosition,
															   uint8_t* m_Data, uint16_t m_PackedSize ) const = 0;
		// enhancement to the original interface
		virtual bool			   Supports( AdditionalFeatures feat ) const noexcept { return false; }

		// Drivers using tables that should be managed by the Editor (e.g. their Architecture) - use virtual
		// tables.  This functionality is for "keeping up" in both directions.
		virtual void			   ReadVirtualTablesFromMem( DriverInfo&, Emulation::CPUMemory& ) noexcept {}
		// not really sure if we need this.  The above is for "initial sync", anything else gets triggered thru
		// data sources …
		virtual bool WriteVirtualTablesToMem( DriverInfo&, Emulation::CPUMemory& ) noexcept { return true; }

		// Driver Utility architectural functionality (moved from several sites into the architecture):
		// → all these functions operate on driver byte data, so they are certainly driver_arch_dependent …
		// → all these functions operate on a certain driver state / driver info, thus the call signature will
		//	  always contain input memory and a driver info containing the current states.
		virtual std::vector< uint16_t > GetOrderListsLength( DRIVER_UTIL_PARAMS ) const noexcept			  = 0;
		virtual std::vector< int >		GetSequenceUsageCount( DRIVER_UTIL_PARAMS ) const noexcept			  = 0;
		virtual uint16_t				GetEndOfMusicDataAddress( DRIVER_UTIL_PARAMS ) const noexcept		  = 0;
		virtual uint16_t	  GetSequenceLength( uint8_t inSequenceIndex, DRIVER_UTIL_PARAMS ) const noexcept = 0;
		virtual uint8_t		  GetFirstUnusedSequenceIndex( DRIVER_UTIL_PARAMS ) const noexcept				  = 0;
		virtual uint8_t		  GetFirstEmptySequenceIndex( DRIVER_UTIL_PARAMS ) const noexcept				  = 0;
		virtual uint8_t		  GetHighestSequenceIndexUsed( DRIVER_UTIL_PARAMS ) const noexcept				  = 0;
		virtual uint8_t		  GetHighestInstrumentIndexUsed( DRIVER_UTIL_PARAMS ) const noexcept			  = 0;
		virtual uint8_t		  GetHighestCommandIndexUsed( DRIVER_UTIL_PARAMS ) const noexcept				  = 0;

		// Another missing abstraction.  The optimization algorithm depends heavily on the driver architecture
		// and the way it does its processing later on.  Sometimes a "wasted" byte here is better for performance
		// than a "saved" byte somewhere else … only the optimizer should know …
		// … and an optimizer should actually be mandatory, thus pure virtual.
		virtual bool		  GetOptimizer( DriverInfo&, std::unique_ptr< IOptimizer >& tgt ) const noexcept  = 0;

		// I am not sure the following functionality belongs into the architecture
		virtual void			   PostInitSetPlaybackIndices( std::vector< PlayMarkerInfo >& inPlayMarkerInfoList,
															   CPU*							  inCPUMemory,
															   const DriverInfo&			  inDriverInfo ) = 0;

		/** These functions are not used widely, only import utils and screen edit utils use them.
		 *	→ about the import path: actually, all that import is SF2 architecture, so probably like with the
		 *	  optimizer, an importer could become part of the interface.
		 *	- until then, those functions are kept, their replacements "InitializeEmpty" and "InitializeSong"
		 *	  are already part of the Interface
		 */
		virtual void			   SetEmptySequence( CPU* inCPUMemory, unsigned short inAddress )			 = 0;
		virtual void			   SetEmptyOrderList( CPU* inCPUMemory, unsigned short inAddress )			 = 0;

		// Most important: the differenciation between both levels of music transport …
		const EventDefinition m_OrderEvents;
		const EventDefinition m_SequenceEvents;
	};
} // namespace Editor

/* Above is still incomplete abstraction levels!

	- screen_edit_utils: still contains architecture dependent code!
		void PrepareSequenceData( Editor::DriverInfo& inDriverInfo, Emulation::CPUMemory& inCPUMemory )
		→ goal: make sure all sequences contain displayable data
			- e.g.: initialize non-existing sequences
		void PrepareSequencePointers( const Editor::DriverInfo& inDriverInfo, Emulation::CPUMemory& inCPUMemory )
		→ fill up the editor-layout sequence pointers lists.
	→ These functions are included to reduce save data upon work in progress, and restore the saved space after-
	  reloading. They can be "abused" by an empty driver for data table generation.

	So, formulating a fitting architectural function:

		bool PrepareMusicDataForEdit( const Editor::DriverInfo& inDriverInfo, Emulation::CPUMemory& inCPUMemory );

		Goals:
		- check CPUmemory data content for consistency
		- make sure all generated helper tables are created in CPUmem
		- chance to keep virtual tables up-to-date inside the architecture
		- returns true on consistency and editability established (e.g. ALL Sequences exist)
*/
