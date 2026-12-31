#importonce
.cpu _6502
/**
 *  ATMDS-4-Iteration-4-DriverAssembly
 *  ==================================
 *
 *  in dieser Datei wird der ATPLR-4-subver zusammen gesetzt.
 */

// erst einmal Definitionen, Macros und Frequenztabelle importieren …
#import "DefMac.asm"

// Hinsichtlich Nomenklatur der Versionierung:
// 	Major: bleibt Major
// 	Minor: SID-Anzahl
// 	Patch: actual minor version
// 	Tweak: actual patch version

.segment Player [start=$1000]
.memblock "ATplayer " + main_verstr

	.label @pointer 				= $a3			// earlier ATMDS-drivers did
	.label @ptr_lo					= pointer		// shadow ZP-usage. But that
	.label @ptr_hi					= pointer + 1	// only costs extra cycles …

init:						jmp driver_run_init
play:						jmp driver_run_tick

//	---------------------------------------------------------------------------
//	Variablen, die sich entweder sehr häufig ändern, oder vom Editor leicht zu-
//	gänglich sein sollten, sowie die Bitmasken für die Stimmfilterung.
//
//		Platz: 32-6 = 26 Bytes → Bedarf: 5x4 + 2x3 Variablen == 26 Bytes :)
//	---------------------------------------------------------------------------
	tocks:					.byte 0
	nxt_evt:				.byte 0
	nxt_ins:				.byte 0
	nxt_cmd:				.byte 0
	ct_frqid:				.byte 0				// currently played base-frqid
	voice_filter:			.byte %00000001
	voice_unfilter:			.byte %00000110 ; .fill 5, 0
							.byte %00000010,%00000101 ; .fill 5, 0
							.byte %00000100,%00000011 ; .fill 5, 0
	.label bit_0 			= voice_filter
	.label bit_1 			= voice_filter+7
	.label bit_2 			= voice_filter+14
	// bit_3 kommt an ein #imm:$08|%00001000	☑ [Init]
	// bit_4 steht vor einem bpl				☑ [Init]
	// bit_5 #$20|%00100000						☑ [Tracking]
	// bit_6 #$40|%01000000						☑ [Tracking]
	// bit_7 #$80|%10000000						☑ [Tocking]
//	---------------------------------------------------------------------------
//	Der traditionelle Player-ID-String ...
//	---------------------------------------------------------------------------
	.encoding "screencode_mixed"
	.memblock "Driver ID-String"
							.text "!driver by st0ff & music by you!"
							.align $40,' '	// In case text is too short
//	---------------------------------------------------------------------------
//	Der erste Block an Player-Variablen:(nötige Initialwerte sind eingetragen!)
//	---------------------------------------------------------------------------
driver_vars1:.memblock "Driver Variables - Block #1"

	dispatch:				.byte 0		// Tracking-dispatch: (a branch-offset!)
	ord_trp:				.byte 0		// current transpose value from order
	seq_id:					.byte 0		// currently playing sequence id
	seq_pos:				.byte 0		// index/position inside sequence
	nxt_byte1:				.byte 0		// cache for the 2nd row byte
	reset:					.byte 8		// all tracks - track is off
	ctrl:					.fill (4*7)-6,0// table-cache: CTRLregister value
	// 64 + 28 Bytes = 92 Bytes

	frq_id:					.byte 0		// currently attacked note
	last_frqid:				.byte 0		// previously attacked note (if any)
	evt_dur:				.byte 0		// event duration cache (valid ticks: 1,0)
	seq_insbase:			.byte 0
	seq_frqbase:			.byte 0		//	sequence base decoding values
	seq_cmdbase:			.byte 0
	seq_dur:				.fill (4*7)-6,0
	// +28 Bytes = 120 Bytes

	ins:					.byte 0		// last selected and current instrument
	ins_ti:					.byte 0
	ins_fx:					.byte 0		// current instrument parameter cache for
	ins_xi:					.byte 0		// command overwriting
	ins_p0:					.byte 0
	ins_p1:					.byte 0
	cum_in:					.fill (4*7)-6,0	// cumulator-input route
	// +28 Bytes = 148 Bytes

	ct_pos:					.byte 0
	ct_delay:				.byte 0
	at_pos:					.byte 0
	at_delay:				.byte 0
	route_mod:				.byte 0
	route_frqId:			.byte 0
	route_frq:				.fill (4*7)-6,0
	// +28 Bytes = 176 Bytes

    // dies sind die Ergebnisvariablen der 3 Main-Generatoren je Spur - hieraus werden
    // Routing-Offsets berechnet!
    RDVB:

	at_offs:				.byte 0
	tg_lo:					.byte 0
	tg_hi:					.byte 0
	cum_lo:					.byte 0
	cum_hi:					.byte 0
	const_l:				.byte 0
	const_h:				.fill (4*7)-6,0	// [204 B]

	st_lo:					.byte 0
	st_hi:					.byte 0
	st_cnt:					.byte 0
	st_pos:					.byte 0
	tg_addl:				.byte 0
	tg_addh:				.byte 0
	gate:					.byte $fe	// track-gate-mask: needed only 3 times
							.fill (3*7)-1,0	// [231 B]

	tg_id:					.byte 0		// 231 + 21 = 252 → PASST!
	tg_cnt:					.byte 0
	tg_delay:				.byte 0
	tg_dir:					.byte 0
    stb_lo:					.byte 0
    stb_hi:					.byte 0
	stb_delay:				.byte 0		// [234 B]
	.fill (3*7)-3,0

	// Build routing-constants: we need differences for those pointers to be
	// used as input routes. Starting index is RDVB (read variable value base).

	.const route_ARP		= at_offs 	- RDVB
	.const route_TRI		= tg_lo 	- RDVB
	.const route_STE		= st_lo 	- RDVB
	.const route_CUM		= cum_lo	- RDVB
	.const route_CST		= const_l	- RDVB
	.const route_STB		= stb_lo	- RDVB

driver_vars1_end:
//	---------------------------------------------------------------------------
//	most likely some code-insertion, if there is space left
//	---------------------------------------------------------------------------
//.align $100,NOP
.memblock "Driver Frequency Tables"
	:InsertFreqTable()
	:InsertFreqTable()
//	---------------------------------------------------------------------------
//	Der zweite Block an Player-Variablen:
//	---------------------------------------------------------------------------
driver_vars2:	.memblock "Driver Variables - Block #2"
driver_vars2_end:

//	---------------------------------------------------------------------------
//	Now import the pieces to build up a driver from them …
//	---------------------------------------------------------------------------

#import "Init.asm"
#import "Tracking.asm"
#import "Tocking.asm"
#import "Engines.asm"

		.memblock "Track Loop"
			//
			//	Ende der Bearbeitungsschleife für eine Spur ...
			//
							txa
							sbx #7
							bmi tracks_done
		branch_tick_loop:	jmp driver_tick_loop
		tracks_done:		//	CARRY-flag: CLEAR!

#import "Ticking.asm"
#import "FilterRouting.asm"
#import "Commands.asm"
#import "EffectInit.asm"
driver_code_end:	.print "Driver code end: 0x" + toHexString( *, 4 )
//	---------------------------------------------------------------------------
//	End of driver: the basic Editor Layout
//
//	Special features of this version:
//	-	single order design
//	-	16 tunes, 8 columns '_song' table
//	-	leaving order space behind sequences would be best, but SF2 does not
//		like this very much → 32 orders of a page for 8 songs was way too much
//		memory.  Now, with 8 more tunes but single order design, we should give
//		an order 2 pages, initially - but this should be managed dynamically:
//		- in case a new tune is created, distinguish:
//		  - is it created to provide a loop for the previous tune?
//			☑ try to pack this short order into the pages of that previous song
//			☒ align next song on page boundary following currently last song/
//			  loop-insert
//		- initial Space: 4k.
//	---------------------------------------------------------------------------
#if EDITOR_LAYOUT
	.const AllTableSizes = (
		128*(256 + 6) + 	// sequences
		128*4	+			// command / effect
		64*8	+			// instruments / cumInit
		256*10	+			// rest of tables
		16*8	+			// song table
		256*16				// space for dynamically allocated orders
	)
	.errorif ( ($d000 - AllTableSizes) < * ), "Driver too long"

	* = $1c00 "single empty song editor layout"
	.print "Editor Layout starting @" + toHexString( *, 4 )

	_seq_size:		.byte 1,1,1,2 ; .fill 124, 0
	_seq_insdur:	.byte 15,15,15,7 ; .fill 124, 0
	_seq_frqbase:	.fill 128, 0
	_seq_cmdbase:	.fill 128, 0
	_song:			.word _order0, _order0+4// order-ptr, loop-order-ptr
					.byte 0,1,15,0			// groove-id, upticks, vol, Mspd
					.fill 15*8,0
	_groove:		.byte $84 ; .fill 127, 0
	_cmd_id:		.fill 128, 0
	_cmd_param:		.fill 128, 0
	_ins_flags:		.fill 64, 0
	_ins_ti:		.fill 64, 0
	_ins_fx:		.fill 64, 0
	_ins_xi:		.fill 64, 0
	_ins_par0:		.fill 64, 0
	_ins_par1:		.fill 64, 0
	_cumInit_c0:	.fill 64, 0
	_cumInit_c1:	.fill 64, 0
	_effect_c0:		.fill 128, 0
	_effect_c1:		.fill 128, 0
	_seq_lo:		.fill 128, <(_seq0 + 256*i)
	_seq_hi:		.fill 128, >(_seq0 + 256*i)
	_params_c0:		.fill 256, 0
	_params_c1:		.fill 256, 0
	_arp_c0:		.fill 256, 0
	_arp_c1:		.fill 256, 0
	_sweep_c0:		.fill 256, 0
	_sweep_c1:		.fill 256, 0
	_sweep_c2:		.fill 256, 0
	_control_c0:	.byte 0, 	91	; .fill 254, 0		// simple low CTRL-Entry:
	_control_c1:	.byte 0, 	0	; .fill 254, 0		// 00 00 1f = all off, drum
	_control_c2:	.byte $1f, 	0	; .fill 254, 0		// frq:min, delay:max, stop
// selbst in diesem einfachen Falle schon funktioniert der Loop nicht mehr direkt!
// Track 4 ist zuletzt im "Dispatch order read" - somit muss die geloopte Zeile in
// der Erreichensreihenfolge erneut "hinten dran geschrieben" werden und auf diesen
// Punkt gesprungen.
	_order0:		.byte 3, 2, 1, 0, 2, 1, 0, 3, $ff
					.fill _order0 + $1000 - *, 0
	_seq0:			.byte $a0 ; .fill 255, 0
					.byte $a0 ; .fill 255, 0
					.byte $a0 ; .fill 255, 0
					.byte $a0, $b0 ; .fill 254, 0
					.fill 124 * 256, 0
	.print "Order_0 @ " + toHexString( _order0 )
	.print "Sequence_0 @ " + toHexString( _seq0 )

#else

	// without an editor layout, tables are not defined.
	// The driver won't compile unless data is provided.

#endif

#importif ASSEMBLE_RUNNABLE "DisplayDataFunc.asm"
