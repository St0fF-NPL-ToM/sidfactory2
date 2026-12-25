//
// Basic Player 4.0 Builder
//
// First build the Driver in the "Driver" segment
#import "ATPLR_4-0.3.0-sgl.asm"

#if ASSEMBLE_RUNNABLE
	BasicUpstart2( RestartPlayer )
	#import "test.asm"
	.segmentout "Player"
#elif ASSEMBLE_SF2_DRIVER
	#import "SF2_driverBase.asm"

	.label driver_descriptor = $ad
	.segment Dry [start=$f80,virtual]
	SF2_driverCalls( 0, 0 )
	.print "determined driver size: $" + toHexString( Driver_Size )

	// prepend the driver
	.segment Driver [ start=$1000 - Driver_Size ]
	SF2_driverCalls( player_init, player_play )
	.segmentout [segments="Player"]

	// Prepare our Driver Descriptions:
	.namespace TABLE_IDS {
		.label ORDER = 0
		.label SONG = 1
		.label GROOVE = 2
		.label COMMAND = 3
		.label EFFECT = 4
		.label PARAMETER = 5
		.label INIT = 6
		.label INSTRUMENT = 7
		.label CONTROL = 8
		.label ARP = 9
		.label SWEEP = 10
	}

	// Driver-Commons
	.const DB = DriverBlock( "Driver", $1000 - Driver_Size, player_code_end, "", $1a00, $d000,
		initAddress, stopAddress, updateAddress, SIDchannelOffsetAddress, DriverStateAddress,
		tocks, ord_pos, seq_id, 0, seq_pos, ord_trp, seq_dur, ins, nxt_cmd, nxt_evt, 0,
		evt_dur, cache_state, 0
	)
	// Table-Definitions
	// Type, ID, Name, TextFieldWidth, DataLayout, Properties, InsDelID, CrActID, ColorID, Address, Columns, Rows, visRows
	.const Tables = List().add(
		//DriverTable( Generic_Table,     ORDER,      "SongOrders",           0,  RowMajor,       0,                      $ff, $ff, $ff, _orders, 8, 8, 4 ),
		DriverTable( Generic_Table,     TABLE_IDS.SONG,         "Song",                 32, ColumnMajor,    0,                      $ff, $ff, $ff, _init, 4, 8, 4 ),
		DriverTable( Instrument_Table,  TABLE_IDS.INSTRUMENT,	"Instruments",          32, ColumnMajor,    LayoutAddVertically,    $ff, $ff, $ff, _ins_flags, 6, 64, 8 ),
		DriverTable( Generic_Table,     TABLE_IDS.GROOVE,       "Tempo/Groove",         0,  RowMajor,    	0,                      $ff, $ff, $ff, _groove, 160, 1, 8 ),
		DriverTable( Command_Table,     TABLE_IDS.COMMAND, 	  	"Commands",    			16, RowMajor,       0,    					$ff, $ff, $ff, _cmd_id, 2, 128, 8 ),
		DriverTable( Generic_Table,     TABLE_IDS.CONTROL,      "ControlTable",         0,  ColumnMajor,    0,                      $ff, $ff, $ff, _control_c0, 3, 256, 10 ),
		DriverTable( Generic_Table,     TABLE_IDS.ARP,      	"Arpeggios",            0,  ColumnMajor,    0,                      $ff, $ff, $ff, _arp_c0, 2, 256, 10 ),
		DriverTable( Generic_Table,     TABLE_IDS.SWEEP,     	"SweepTable",           0,  ColumnMajor,    0,                      $ff, $ff, $ff, _sweep_c0, 3, 256, 10 ),
		DriverTable( Generic_Table,     TABLE_IDS.EFFECT,  	  	"FX-Confix",            0,	ColumnMajor,    0,                      $ff, $ff, $ff, _effect_c0, 2, 128, 10 ),
		DriverTable( Generic_Table,     TABLE_IDS.PARAMETER, 	"CMD-Params",           0,	ColumnMajor,    0,                      $ff, $ff, $ff, _params_c0, 2, 128, 10 )
	)
	.const InstrumentInfos = List().add( "FLG", "TI", "FX", "XI", "P0", "P1" )
	.const MusicData = MusicData( 4, _ord_lo, _ord_hi, 128, _seq_lo, _seq_hi, 256, _order0, 256, _seq0	)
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
		InstrumentData( TABLE_IDS.CONTROL, 1, $ff, 0, 0, 0, 1, 0, $90, 1 ),
		InstrumentData( TABLE_IDS.EFFECT, 2, $7f, 0, $20, $20, 0, 0, 0, 0 ),
		InstrumentData( TABLE_IDS.EFFECT, 3, $7f, 0, $10, $10, 0, 0, 0, 0 )
	)

	SF2_driver( "ATMDS-4-0.3.0", driver_descriptor, "0.3.0", DB, Tables, InstrumentInfos, MusicData, ColorRules, InsDelRules, ActionRules, DriverInstrumentDataDescriptor )

#else
	.file [name="ATPLR_4-0.3.0-sgl.prg", segments="Player"]
#endif
/*
	Konzeptionelle Speicherumstellung:
	- 	wenn normal bei $1000 begonnen und bei $1020-$103f Text stehen soll ...
	- 	wäre es fast doof, nicht mit den Frequenztabellen zu beginnen und die Player-Variablen daran
		anzuschliessen.
	- 	aber irgendwie sind mir die 3 Zyklen für den Play-Jump zuwider.  Klar... man kann dann Player
		Play direkt anspringen und diese 3 Zyklen sparen ... wer angepasst ist, macht das auch.
		32 - 6 = 26 Bytes zu verwursten.  21 davon wären der Konstantenblock mit den Masken, und
		ggf. nicht in der ZP verteilte Filtervariablen.
		Dann der Text, 2 Frequenztabellen -> $1100, dann die Variablen - alles OK.
	=>	Nachgangsprüfung:
		-> 	RetroDebugger zeigt sehr schön, wo bei Branches die Page Boundaries überquert werden. Sehr
			nützlich!  Leider sind ein paar haarsträubende PB's drin, aber es wird schon gehen.
*/
