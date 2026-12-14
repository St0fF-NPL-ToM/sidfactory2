#pragma once
/**
 *  SF2 event definition interface
 *  ==============================
 *  Here, we implement how a driver declares what types of events it is able to consume.
 */

#include <cstring>
#include <memory>
#include <cstdint>

namespace Editor
{
	struct EventsPackResult
	{
		EventsPackResult()
			: m_Data( nullptr )
			, m_DataLength( -1 )
		{}

		EventsPackResult( uint8_t* inData, int inDataLength )
			: m_Data( inData )
			, m_DataLength( inDataLength )
		{}

		std::shared_ptr< unsigned char > m_Data;
		int								 m_DataLength;
	};

	struct EventsUnpackResult
	{
		unsigned m_Length;
		unsigned m_PackedSize;
		uint8_t	 m_LastParameterSet;
		uint8_t	 m_LastCommandSet;
		bool	 m_PackingErrorState;
	};

	// interpretation of m_Results depends on derived type of IDataSourceEvents queried
	struct EventsPackedRowPos
	{
		bool	m_IsValid, m_NextIsEnd;
		uint8_t m_Index,	// OrderLists: Sequence,CurrentTranspose
			m_Results[ 3 ]; // Sequences: RemainingTicks,CurrentDurationValue,CurrentInstrument
	};


	struct IEvent
	{
		uint8_t m_Param, m_Command, m_Payload, m_Reserved{};
		IEvent() = default;
		IEvent( uint8_t a, uint8_t b )
			: m_Param( a )
			, m_Command( 0xff )
			, m_Payload( b )
		{}
		IEvent( uint8_t i, uint8_t c, uint8_t n )
			: m_Param( i )
			, m_Command( c )
			, m_Payload( n )
		{}
	}; // modern computers like sizes to be powers of 2

	enum class SentinelType : uint8_t { NoSentinel, Empty, Loop, Stop, Start, Legato, Gate, Mark, Mark2, Mark3, Mark4 };
	enum class Semantic : uint8_t { Parameter, Command, Payload };

	struct ValueContext
	{
		// a value has its range and possibly a storage offset and maybe a default value (if not the offset)
		int16_t m_Minimum, m_Maximum, m_Offset, m_Default{ INT16_MIN };

		// values are actually in use: m_Minimum < m_Maximum.
		bool	valid( uint16_t value ) const noexcept
		{
			if ( m_Minimum >= m_Maximum ) return true; // on unused fields any value is valid.
			return ( m_Minimum + m_Offset <= value && m_Maximum + m_Offset >= value );
		}
		ValueContext( std::initializer_list< int16_t >&& x )
		{
			auto z = x.begin();
			auto y = [ & ]( int16_t d = {} )
			{
				if ( z != x.end() ) return *z++;
				else return d;
			};
			m_Minimum = y();
			m_Maximum = y();
			m_Offset  = y();
			m_Default = y( INT16_MIN );
		}
	};

	struct SentinelDef
	{
		uint8_t		 m_Count{}, m_Values[ 7 ]{};
		SentinelType m_Reserved{}, m_Types[ 7 ]{};
		const char*	 m_Text[ 7 ];

		// let definition check if value is a sentinel
		SentinelType Which( uint8_t value ) const noexcept
		{
			for ( int i{}; i < m_Count; ++i )
				if ( m_Values[ i ] == value ) return m_Types[ i ];
			return SentinelType::NoSentinel;
		}
		int SentinelPos( SentinelType sen ) const noexcept
		{
			for ( int i{}; i < m_Count; ++i )
				if ( m_Types[ i ] == sen ) return i;
			return -1;
		}
		uint8_t GetSentinel( SentinelType sen ) const noexcept
		{
			if ( auto sp = SentinelPos( sen ); sp != -1 ) return m_Values[ sp ];
			return 0u;
		}
		SentinelDef( const SentinelDef& o ) { *this = o; }
		SentinelDef& operator=( const SentinelDef& o )
		{ return memcpy( ( void* ) this, &o, sizeof( SentinelDef ) ), *this; }

		// creation simplifier
		using SemanticSentinelInit = std::tuple< SentinelType, uint8_t, const char* >;
		using SemanticSentinels	   = std::initializer_list< SemanticSentinelInit >;
		SentinelDef( SemanticSentinels&& list )
		{
			for ( auto it: list ) {
				m_Types[ m_Count ]	= std::get< 0 >( it );
				m_Values[ m_Count ] = std::get< 1 >( it );
				m_Text[ m_Count ]	= std::get< 2 >( it );
				++m_Count;
			}
		}
	};

	struct FieldDefinition
	{
		ValueContext m_Value{};		// Context of the basic field value
		SentinelDef	 m_Sentinels{}; // Set of allowed sentinels in this field
		// For checking if this field actually participates …
		bool		 IsUsed() const noexcept
		{ return ( m_Value.m_Minimum < m_Value.m_Maximum ) && bool( m_Sentinels.m_Count ); }
		uint8_t GetDefault() const noexcept
		{
			if ( auto esp = m_Sentinels.SentinelPos( SentinelType::Empty ); esp != -1 )
				return m_Sentinels.m_Values[ esp ];
			else // explanation: in case there's no "empty" sentinel, the default will be used
				// and in case the default is unset, we'll fall back to the offset value.
				return m_Value.m_Default != INT16_MIN ? static_cast< uint8_t >( m_Value.m_Default ) : m_Value.m_Offset;
		}
		const char* GetSentinelText( SentinelType t ) const noexcept
		{
			const auto sp = m_Sentinels.SentinelPos( t );
			if ( sp == -1 ) return nullptr;
			return m_Sentinels.m_Text[ sp ];
		}

		// creation simplifier
		using SemanticInit = std::pair< std::initializer_list< int16_t >, SentinelDef::SemanticSentinels >;
		FieldDefinition( SemanticInit x )
			: m_Value( std::move( x.first ) )
			, m_Sentinels( std::move( x.second ) )
		{}
	};

	struct IDataSourceEvents;
	struct DriverState;
	struct DriverInfo;

	struct IEventDefinition
	{
		FieldDefinition m_Param; // basic value context and sentinels accepted by the parameter
		FieldDefinition m_Command;
		FieldDefinition m_Payload;
		IEventDefinition( FieldDefinition::SemanticInit&& param, FieldDefinition::SemanticInit&& command,
						  FieldDefinition::SemanticInit&& payload )
			: m_Param( param )
			, m_Command( command )
			, m_Payload( payload )
		{}

		virtual EventsPackResult   Pack( const IDataSourceEvents& inData, uint8_t* ouTernalBuffer ) const noexcept = 0;
		virtual EventsUnpackResult Unpack( IDataSourceEvents& outData, uint8_t* inTernalBuffer ) const noexcept	   = 0;
		virtual EventsPackedRowPos GetNextIndexPackedPosition( int inId, int inIndex, uint8_t* inData,
															   uint16_t inDataSize ) const noexcept				   = 0;
		virtual bool MayPushData( IDataSourceEvents&, const DriverInfo&, const DriverState& ) const noexcept
		{ return true; }

		// Functionality provided by "The Event Definition Interface":
		SentinelType WhichSentinel( uint8_t v, const FieldDefinition& f ) const noexcept
		{ return f.m_Sentinels.Which( v ); }

		const FieldDefinition& field( Semantic s ) const noexcept
		{
			switch ( s ) { // clang-format off
				case Semantic::Parameter: 	return m_Param;
				case Semantic::Command: 	return m_Command;
				case Semantic::Payload:		return m_Payload;
			} // clang-format on … the following is never reached …
			return m_Payload; // but another return is necessary to silence gcc/clang
		}

		bool IsParamSentinel( SentinelType s, const IEvent& inEvent ) const noexcept
		{ return WhichSentinel( inEvent.m_Param, m_Param ) == s; }
		bool IsCommandSentinel( SentinelType s, const IEvent& inEvent ) const noexcept
		{ return WhichSentinel( inEvent.m_Command, m_Command ) == s; }
		bool IsPayloadSentinel( SentinelType s, const IEvent& inEvent ) const noexcept
		{ return WhichSentinel( inEvent.m_Payload, m_Payload ) == s; }

		uint8_t GetSentinel( SentinelType sen, Semantic sem ) const noexcept
		{
			const auto& f = field( sem );
			if ( f.IsUsed() ) return f.m_Sentinels.GetSentinel( sen );
			return 0u;
		}
		IEvent MakeEmptyEvent() const noexcept
		{
			IEvent ev;
			ClearEvent( ev );
			return ev;
		}
		IEvent& ClearEvent( IEvent& evt ) const noexcept
		{
			evt.m_Param	  = m_Param.GetDefault();
			evt.m_Command = m_Command.GetDefault();
			evt.m_Payload = m_Payload.GetDefault();
			return evt;
		}
		bool HasParameter( const IEvent& e ) const noexcept
		{ return ( m_Param.IsUsed() && m_Param.m_Sentinels.Which( e.m_Param ) == SentinelType::NoSentinel ); }
		bool HasCommand( const IEvent& e ) const noexcept
		{ return ( m_Command.IsUsed() && m_Command.m_Sentinels.Which( e.m_Command ) == SentinelType::NoSentinel ); }
		bool HasPayload( const IEvent& e ) const noexcept
		{
			// When does an event have a payload?  Is a loop pointer payload?
			//	- a loop pointer is accompanying data to the loop parameter
			//	- an event cannot have a payload in case it is a loop or stop-event
			const auto ps = WhichSentinel( e.m_Param, m_Param );
			if ( ps != SentinelType::Loop && ps != SentinelType::Stop ) {
				// - if payload parameter itself is not a sentinel and valid
				return ( WhichSentinel( e.m_Payload, m_Payload ) == SentinelType::NoSentinel )
					   && m_Payload.m_Value.valid( e.m_Payload );
			}
			return false;
		}
		const char * GetSentinelText( SentinelType t, Semantic s ) const noexcept
		{
			const auto st = field( s ).GetSentinelText( t );
			if ( st == nullptr ) return s == Semantic::Payload ? "   " : "  ";
			else return st;
		}
		uint8_t GetMinimum( Semantic s ) const noexcept { return field( s ).m_Value.m_Minimum; }
		uint8_t GetMaximum( Semantic s ) const noexcept { return field( s ).m_Value.m_Maximum; }
		uint8_t GetOffset( Semantic s ) const noexcept { return field( s ).m_Value.m_Offset; }
		uint8_t GetDefault( Semantic s ) const noexcept { return field( s ).m_Value.m_Offset; }
	};

} // namespace Editor
