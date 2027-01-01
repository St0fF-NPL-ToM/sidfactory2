//
// Basic Player 4.0 Builder
//
// First build the Driver in the "Driver" segment

#define DEFINE_COMMANDS

#import "iteration/Version.asm"
.const main_stem = "ATMDS-4-" + main_verstr
.label driver_descriptor = $ad

#import "iteration/Main.asm"

#if ASSEMBLE_SF2_DRIVER
	// prepare extra Labels to be exported to SF2 CPP sources as a single source of truth:
	.namespace ORD_PARAM {	.label TRPL = $80	;	.label LOP = $ff	}
	.namespace SEQ_PARAM {	.label EMPTY = $80	;	.label LEGATO = $f0	;	.label STOP = $ff	}
	.namespace SEQ_COMND {	.label EMPTY = $80	}
	.namespace SEQ_PAYLD {	.label GATE = $ff	;	.label EMPTY = $fe	;	.label MARK = $fd	;	.label MARK2 = $fc	}

	// now build SF2 headers etc.
	#import "SF2_driverBase.asm"

	.segment Dry [start=$f80,virtual]
	SF2_driverCalls( 0, 0 )
	.print "determined driver size: $" + toHexString( Driver_Size )

	// prepend the driver
	.segment Driver [ start=$1000 - Driver_Size ]
	SF2_driverCalls( player_init, player_play )
	.segmentout [segments="Player"]

	// Prepare our Driver Descriptions:
	.enum { ORDER = 0, SONG = 1, GROOVE = 2, COMMAND = 3, EFFECT = 4, PARAMETER = 5, INIT = 6, INSTRUMENT = 7, CONTROL = 8, ARP = 9, SWEEP = 10 };

	// Driver-Commons:
	// m_InitAddress, 				m_StopAddress, 			m_UpdateAddress, 		m_SIDChannelOffsetAddress,	m_DriverStateAddress,		m_TickCounterAddress,
	// m_OrderListIndexAddress, 	m_SequenceIndexAddress, m_SequenceInUseAddress, m_CurrentSequenceAddress,	m_CurrentTransposeAddress, 	m_CurrentSequenceEventDurationAddress,
	// m_NextInstrumentAddress, 	m_NextCommandAddress,	m_NextNoteAddress,		m_NextNoteIsTiedAddress,	m_TempoCounterAddress,		m_TriggerSyncAddress,
	// m_NoteEventTriggerSyncValue,	m_ReservedByte,			m_ReservedWord
	.const DB = DriverBlock( "Driver", $1000 - Driver_Size, driver_code_end, "", $1c00, $d000,
		initAddress, stopAddress, updateAddress, SIDchannelOffsetAddress, DriverStateAddress,
		tocks, ord_ptr, seq_id, 0, seq_pos, ord_trp, evt_dur, nxt_ins, nxt_cmd, nxt_evt, nxt_evt,
		tick, dispatch, DISPATCHED // ←dispatch done (maybe triggerSync?)
	)
	// Table-Definitions
	// Type, ID, Name, TextFieldWidth, DataLayout, Properties, InsDelID, CrActID, ColorID, Address, Columns, Rows, visRows
	.const Tables = List().add(
		//DriverTable( Generic_Table,     ORDER,      "SongOrders",           0,  RowMajor,       0,                      $ff, $ff, $ff, _orders, 8, 8, 4 ),
		DriverTable( Generic_Table,     SONG,       "Song",                 32, ColumnMajor,    0,                      $ff, $ff, $ff, _song, 8, 16, 4 ),
		DriverTable( Instrument_Table,  INSTRUMENT,	"Instruments",          32, ColumnMajor,    LayoutAddVertically,    $ff, $ff, $ff, _ins_flags, 6, 64, 8 ),
		DriverTable( Generic_Table,     GROOVE,     "Tempo/Groove",         0,  RowMajor,    	0,                      $ff, $ff, $ff, _groove, 160, 1, 8 ),
		DriverTable( Command_Table,     COMMAND, 	"Commands",    			16, RowMajor,       0,    					$ff, $ff, $ff, _cmd_id, 2, 128, 8 ),
		DriverTable( Generic_Table,     CONTROL,    "ControlTable",         0,  ColumnMajor,    0,                      $ff, $ff, $ff, _control_c0, 3, 256, 10 ),
		DriverTable( Generic_Table,     ARP,      	"Arpeggios",            0,  ColumnMajor,    0,                      $ff, $ff, $ff, _arp_c0, 2, 256, 10 ),
		DriverTable( Generic_Table,     SWEEP,     	"SweepTable",           0,  ColumnMajor,    0,                      $ff, $ff, $ff, _sweep_c0, 3, 256, 10 ),
		DriverTable( Generic_Table,     EFFECT,  	"FX-Confix",            0,	ColumnMajor,    0,                      $ff, $ff, $ff, _effect_c0, 2, 128, 10 ),
		DriverTable( Generic_Table,     PARAMETER, 	"CMD-Params",           0,	ColumnMajor,    0,                      $ff, $ff, $ff, _params_c0, 2, 128, 10 )
	)
	.const InstrumentInfos = List().add( "FLG", "TI", "FX", "XI", "P0", "P1" )
	// we do not have an order-list anymore … it is contained within the _song list!  But SF2 needs its "one order per track" …
	// So: the driver architecture handles virtual tables only for SF2 - Addresses @$cfc0, virtual Orders @$e000
	// 	m_TrackCount,					m_TrackOrderListPointersLowAddress,	m_TrackOrderListPointersHighAddress,	m_SequenceCount,
	//	m_SequencePointersLowAddress,	m_SequencePointersHighAddress,		m_OrderListSize,						m_OrderListTrack1Address,
	//	m_SequenceSize,					m_Sequence00Address
	.const MusicData = MusicData( 4, $cfc0, $cfe0, 128, _seq_lo, _seq_hi, 256, $e000, 256, _seq0 )

	.const ColorRules = List().add(

	)
	.const InsDelRules = List().add(

	)
	.const ActionRules = List().add(

	)
	// TableID, InstrumentDataPointerPosition, PointerAndValue, InstrumentDataConditionalValuePosition,
	// ConditionValueAndValue, ConditionEqualityValue, TableDataType, TableJumpMarkerValuePosition,
	// TableJumpMarkerValue, TableJumpDestinationIndexPosition
	.const DriverInstrumentDataDescriptor = List().add(
		InstrumentData( CONTROL, 1, $ff, 0, 0, 0, 1, 0, $90, 1 ),
		InstrumentData( EFFECT, 2, $7f, 0, $20, $20, 0, 0, 0, 0 ),
		InstrumentData( EFFECT, 3, $7f, 0, $10, $10, 0, 0, 0, 0 )
	)

	SF2_driver( main_stem, driver_descriptor, main_verstr, DB, Tables, InstrumentInfos, MusicData, ColorRules, InsDelRules, ActionRules, DriverInstrumentDataDescriptor )

#elif ASSEMBLE_RUNNABLE

	BasicUpstart2( RestartPlayer )
	#import "test.asm"

	.file [name=main_prg, segments="Default,Player,DisplayDriverDataFunc"]

#else

	.file [name=main_prg, segments="Player"]

#endif
