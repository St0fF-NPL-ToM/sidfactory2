#pragma once
/**********************************************************************************************************************
 *  SF2 - intermediate Data Design for ATMDS 4																		  *
 *  ==========================================																		  *
 *********************************************************************************************************************/
#if linux
#	pragma GCC diagnostic push
#	pragma GCC diagnostic ignored "-Woverflow"
#endif
#include "ATMDS_4-const.h"
#if linux
#	pragma GCC diagnostic pop
#endif

#include "runtime/editor/global_constants.h"
#include "runtime/editor/interfaces/ievent_definition.h"
#include "runtime/editor/datasources/idatasource_events.h"
#include <array>
#include <vector>

namespace ATMDS_4
{
	// a template for collecting the necessary bit ranges for sequence encoding.
	template < int bits >
	struct BitRange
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

	struct PackedSequenceInformation
	{ // Sequence Information structure
		struct SEV : public Editor::Event
		{ bool one_byte{ true }, frq5{ false }, cmd3{ false }, set_base{ false }; };

		uint8_t size{}, insBank{}, minDur{}, baseFrq{ 0xff }, baseCmd{ 0xff };
		enum SPE : uint8_t { Packable, InstrumentBank, CommandRange, NoteRange, Packed } packable{};
		std::vector< SEV >						   ir;
		std::weak_ptr< Editor::IDataSourceEvents > ds;
	};

	struct ControlRow
	{
		uint8_t	 ctrl, delay;
		uint16_t payload;
		bool	 drum, prev, loop, stop;
	};

	struct Instrument
	{
		std::vector< ControlRow > CTRL;
		uint8_t					  mfx{ 0x80 }, xfx{ 0x80 }, par0, par1, flags;
		bool					  filterInstrument{ false };
	};

	// commands simply resemble the command table for now.
	struct Command
	{
		ATMDS_4::cmd type;
		uint8_t		 parameterId;
	};

	// The effect references a modulator engine to run and optionally a cumulator with or without initial value.
	struct Effect
	{
		enum class Modulator { MOD_ZERO, MOD_CONST, MOD_SWEEP, MOD_TRIGEN } modulator{ Modulator::MOD_ZERO };
		uint8_t cumInitId, paramId;
	};

	// the parameter list simply exists to provide packable space for init data of all kinds.  256x2
	struct Parameter
	{
		uint8_t par0{}, par1{};
		bool	usedByPrevious{ false }; // in case a Parameter is referenced by it previous row …
		bool	usesNextItem{ false };	 // in case a Parameter references its next row … kinda linked-list
	};

	struct Order
	{
		struct OrderEvent
		{
			int tock;
			struct
			{ // default init are "empty"-sentinels!
				uint8_t transpose{};
				uint8_t sequence{ 0xff };
			} track[ 4 ];
			enum class RowType : int { row, loop, stop } type{ RowType::stop };
		};
		std::vector< OrderEvent > events; // why limit size?
	};

	struct Song
	{
		Order		order;
		int			loop{ -1 }; // tock-index
		uint8_t		tempo_index, start_delay_ticks, initial_volume, frame_rate_id;
		// Auxiliary data
		std::string name;
	};

	// a complete intermediate packet of music - as used to with C64 music: there are hard restrictions
	// posed by the system and driver architectures.  Thus we use std::array for all elements with a
	// restricted count.
	struct MusicPacket
	{
		std::array< Instrument, 64 >				 instruments;
		std::array< Command, 128 >					 commands;
		std::array< Effect, 128 >					 effects;
		std::array< Parameter, 256 >				 parameters;
		std::array< uint16_t, 64 >					 cumulatorInit;
		// Sequences use instruments and commands - and they are EXACTLY what we get from SF2
		std::array< PackedSequenceInformation, 128 > sequences;
		// The list of songs connects all pieces together, as it provides the order
		std::array< Song, 16 >						 songs;
	};

} // namespace ATMDS_4
