/*
 *	ATMDS 4 - Driver|Player 0.3.0-single
 *	====================================
 *	Dies ist die erste Variante von 0.3 - eigentlich ja 1.3, weil single SID, aber solange
 *	noch keine Version einen Ton ausgespuckt hat, bleiben wir bei Minor-0.
 */
#importonce
/*
	Restrukturierung und Ideologiewechsel?
	-	eine explizite "Filter Engine" macht mglw. gar keinen Sinn.
	-	stattdessen ist der Filter ebenso wie ein Track zu behandeln, denn es ist eine Einheit des Chips,
		die einen Frequenz-Wert und ein (paar) Kontrollregister besitzt.  Selbst Resonanz könnte man mit
		der PWM gleichsetzen!  Dann fehlt dem Filter nur ADSR.  "OFF" wäre ebenso möglich durch frq==0.
*/
.cpu _6502
.encoding "screencode_mixed"
#import "ATPLR_4-0.3.0-Definitions.asm"
#import "ATPLR_4-0.3.0-Macros.asm"
//
//	=> Wohin soll der Player assembliert werden? / Where to put the player in memory?
.segment Player [start=$1000]
.memblock "ATplayer 4.0.3.0"
//	-----------------------------------------------------------------------------------------------
//	Soll das Editor-Speicherlayout kompiliert werden?
#define EDITOR_LAYOUT
//	-----------------------------------------------------------------------------------------------
//	-----------------------------------------------------------------------------------------------
//	=> Frequenztabelle initialisieren / initialize frequency table
//	=> Zeropage-Variablen deklarieren
//	=> weitere Konstanten festlegen
:produce_assembler_constants( 0.3, 432.0, "PAL", $a3, 3, "!player by st0ff & music by you!" )
//	-----------------------------------------------------------------------------------------------
//	Player_Load_Address+0: INIT
//	Player_Load_Address+3: PLAY
//	-----------------------------------------------------------------------------------------------
player_init:			jmp player_perform_init
player_play:			jmp player_perform_play
//	-----------------------------------------------------------------------------------------------
//	Player-Konstanten:	werden bei der Init beschrieben oder sind unveränderlich an sich.
//	-----------------------------------------------------------------------------------------------
	ord_ptr_lo:			.byte 0
	ord_ptr_hi:			.byte 0
	seq_id:				.byte 0
	nxt_evt:			.byte 0
	nxt_ins:			.byte 0
	voice_filter:		.byte %00000001
	voice_unfilter:		.byte %00000110 ; .fill 5, 0
						.byte %00000010,%00000101 ; .fill 5, 0
						.byte %00000100,%00000011 ; .fill 5, 0
	.label bit_0 = voice_filter
	.label bit_1 = voice_filter+7
	.label bit_2 = voice_filter+14
	// bit_3 kommt an ein #imm:$08|%00001000	☑
	// bit_4 steht vor einem bpl				☑
	// bit_5 #$20|%00100000						☑
	// bit_6 #$40|%01000000						☑
	// bit_7 #$80|%10000000
//	-----------------------------------------------------------------------------------------------
//	6 + 21 + 5 = 32 Bytes gefüllt :)
//	-----------------------------------------------------------------------------------------------
//	Der traditionelle Player-ID-String ...
//	-----------------------------------------------------------------------------------------------
	.encoding "screencode_mixed"
	.memblock "Player ID-String"
						.text player_ID_string
	.align $40,' '	// In case text is too short
//	-----------------------------------------------------------------------------------------------
//	Player-Variablen einsetzen
//	->	beim ersten Durchsehen des entstandenen Players im Monitor ist mir aufgefallen, dass gar
//		einige "mostly taken" Branches über Page Boundaries hinüber gehen.  Das ist nicht fein,
//		weil das sehr sehr regelmäßige "and Ones" sind.  Ich werde hier von den Macros wieder ab-
//		weichen und die Variablen in Blöcken im Speicher verteilen.
//	-----------------------------------------------------------------------------------------------
.memblock "Player Variables"
	player_variables:
	:produce_assembler_variables_first()
	.fill dataCount, 0
	end_player_variables:
	.memblock "ADSR Command"
		/* ADSR Command Insert for reducing driver space requirements / unused space */
		commandId_06:	tay					// I do not believe ADSR make sense on the Filter,
						lda _params_c0,y	// although for creating some interesting override-
						sta ins_p0,x		// spike it would indeed make sense.
						lda _params_c1,y	// ALSO: ADSR only makes sense when attacking a note
						sta ins_p1,x		// to completely override the setting e.g. for Accents
						jmp play_engines	// so neither direct apply, nor tick-checking!
//	-----------------------------------------------------------------------------------------------
//	Frequenztabellen einsetzen … das geht jetzt hier nicht mehr, weil die Tabelle nun eine ganze
//	Page lang ist.  Dennoch - vorerst ...
//	-----------------------------------------------------------------------------------------------
.align $100	// Table resides on Page 1 of the Driver
.memblock "Player Frequency Tables"
	:InsertFreqTable()
	:InsertFreqTable()
//==================================================================================================
//	Eine Initialisierung wäre auch wichtig ;)
//	=========================================
//	Der Initialisierung zu Grunde liegende Daten:	Song-Table, Groove-Table, Input-A (Song Nummer)
//
.memblock "Player Init"
player_perform_init:	.break
#if EDITOR_LAYOUT
						and #7
						asl
						asl
						adc #4
#else
						and #7				// let's allow up to 8 songs?
						asl
						asl
						asl
						adc #7				// let y point to the last order hi
#endif
						tay					// save song table index in Y

						and #0				// reset all variables to zero
						tax					// this also resets the "demo marker"
					!:	sta player_variables-1,x
						cpx #dataCount
						inx
						bcc !-
						ldx #player_perform_play-varBlock2-1
					!:	sta varBlock2,x		// there are 2 block of variables,
						dex					// so they don't span pages
		bit_4:			bpl !-
#if EDITOR_LAYOUT
						lda _init-2,y
						sta ini_tcs
						ldx #21				// Editor layout receives two distinct song tables:
                    !:  dey
                    	lda _ord_hi,y		// _orders 	→ 8x8: ptrL,ptrH,…
                        sta ord_ptr_hi,x	// _init	→ 8x4: tempoIndex, volume, init ticks, cpf
                        lda _ord_lo,y
                        sta ord_ptr_lo,x
                        lda ini_tcs: #0
                        sta tocks,x
                        lda #E_read_order
						sta cache_state,x
						lda bit_3: #8
						sta reset,x
						txa
						sbx #7
						bmi init_doneVars

                        lda #%11110110
						sta gate,x
						bmi !-
		init_doneVars:
				// init ticking engine (Y is back @ start of table row)
						ldx _init,y     	// song tempo table start index
						stx spd_tbl_index
				// get base set of tick/tock
						lda _groove,x
						sta tick			// further current values
						dex					// start after loop needs to be ( -1 )
						stx spd_tbl_start	// read and save

						lda _init+1,y
						sta SID_gain		// song initial global volume
						lda _init+3,y	    // return multispeed-value in A (0=single)
						rts
#else
				// get sequence pointers, init variables that need special starting values
						ldx #21
						lda song_table,y
						sta ord_ptr_lo,x
						iny
						lda song_table,y
						sta ord_ptr_hi,x
					!:	lda #E_read_order
						sta cache_state,x
						txa
						sbx #7
						bmi init_doneVars
						iny
						lda song_table,y
						sec
						adc ord_ptr_lo+7,x
						sta ord_ptr_lo,x
						lda ord_ptr_hi+7,x
						adc #0
						sta ord_ptr_hi,x

						lda #%11110110
						sta gate,x
						lda bit_3: #8
						sta test,x
						bpl !-
		init_doneVars:
				// init ticking engine
						ldx song_table+1,y	// song init table start index
						stx spd_tbl_index	// for current value
				// get base set of tick/tock
						lda groove_table,x
						sta tick			// further current values
						dex					// start after loop needs to be ( -1 )
						stx spd_tbl_start	// read and save

						lda song_table+2,y
						sta gain			// song initial global volume
						lda song_table+3,y	// return multispeed-value in A (0=single)
						rts
#endif
/*===========================================================================================================
	Player - Variables: 4 Tracks mean all blocks are 28 Bytes - we've go too many and need to split up …   */
	.memblock "Player Variables 2nd block"
	varBlock2:
	produce_assembler_variables_second()
/*===========================================================================================================
	Play ... das Herz des Players - Spaghetti-Code vom Feinsten zur Wegoptimierung von Unterfunktionsaufrufen
			 soweit möglich.
	*/
	.memblock "Player Play"
player_perform_play:
						ldx #14					// NOT COUNTED, OUTSIDE LOOP
	//
	//	Die Voice Tracking Schleife ...
	//	===============================
	//
	.memblock "Voice Engine - Tracking Pipeline: order advance"
		player_loop_voices:
		//
		//	Orders = Tracks: 	00-7f .. Sequence
		//		  				80-fd .. Transpose +/- (je nachdem, wie herum es im Player am leichtesten
		//						ff    .. End			zu verarbeiten geht ...)
		//						fe	  .. Loop
		//								 => Sequence-ID folgt direkt!
			check_order_read:
						lda cache_state,x		// 4
						bpl check_sequence_init	// 2→(7)

						lda ord_ptr_lo,x		// 4
						sta ptr_lo				// 3
						lda ord_ptr_hi,x		// 4
						sta ptr_hi				// 3
						ldy ord_pos,x			// 4 = (24)
			O_doLOP:	lda (pointer),y			// 5←(24,49)
						bpl O_._SEQ				// 2→(32,57)
						iny						// 2
						cmp #$fe				// 2
						bcc O_TRP				// 2→(38,63)
						beq O_END				// 2→(40)
						lda (pointer),y			// 5
						tay						// 2
						bcs O_doLOP				// 3→(49)	// !BRA!
			O_TRP:		adc #$40 + ($ff-$fd)	// 2←(38,63)
						sta ord_trp,x			// 5
						lda (pointer),y			// 5
		O_:	.if ( ord_pos < $100 ) {
			_SEQ:		iny						// 2←(32,50,57,75)
						sty ord_pos,x			// 4=(38,56,63,81)
		} else {
						inc ord_pos,x			// 7←(50,75)
			_SEQ:		inc ord_pos,x			// 7←(32,57)
		}				sta seq_id,x			// 5←(38,39,56,63,64,81,89)
						tay						// 2
						lda _seq_insdur,y		// 4
						and #$20				// 2	// instrument bank is a pure selector!
						sta seq_insbase,x		// 5
						lsr cache_state,x		// 7	// shift once to indicate sequence reading
			// Order_read is the very first step in case it is necessary, thus no time pressure to
			// expect, so we don't even try to ask the ticking engine for extra actions.
			//
			// The funny thing about how O_END does exactly "nothing": in case this end is reached,
			// driver track state STAYS in "need order read", while ending each "order read" with
			// executing the instrument engines instead of further tracking or ticking.
			//
			O_END:		jmp play_engines		// 3→(66,67,84,91,109,117)	[60B]

		//
		//	Sequences - previously called "sectors" - now with at max 2 bytes per row:
		//	byte[0]: [noHR][CMD][noFRQ][5:payloadA]
		//	byte[1]: [BASE][7:payloadB]				| [3:cmd_offset][5:frqID_offset]
		//
		//	BUT: saving bits inside the payloads of a sequence requires deeper initialization.
		//	We do need ways to fill up the "missing" bits on one hand, also, experience shows we should
		//	omit "setting a duration per event" - instead, we should set up a "minimum duration" inside
		//	a sequence, and furthermore give the "no-op's" (e.g. pause variations) a duration multiplier
		//	for further reduction of SNR.
		//
		//	Sequence initialization block:
		//	byte[0]:	sequence length in bytes
		//	byte[1]:	sequence base initializer: [CMD_byte][3:frqId_3MSB][ins_bank][3:min_dur]
		//	[byte[2]]:	command base id - only saved in case CMD_byte == 1
		//
		.memblock "Voice Engine - Tracking Pipeline: sequence late init"
		seq_finish:		ldy seq_id,x			// 4←(26)
						lda _seq_cmdbase,y		// 4	// init missing bases
						sta seq_cmdbase,x		// 5
						lda _seq_frqbase,y		// 4
						sta seq_frqbase,x		// 5
						lda _seq_insdur,y		// 4
						and #31					// 2	// at the same time
						sta seq_dur,x			// 5	// as initializing the bases
		seq_rgi:		lda #E_interpret		// 2
						bne seq_2As				//→(64)	[27B]

		.memblock "Voice Engine - Tracking Pipeline: sequence quick prefetch"
		seq_read:		// the phase of quick prefetch
						ldy seq_id,x			// 4←(22)
						lda _seq_lo,y			// 4
						sta ptr_lo				// 3
						lda _seq_hi,y			// 4
						sta ptr_hi				// 3
						ldy seq_pos,x			// 4
						lda ( pointer ),y		// 5
						sta nxt_evt,x			// 5
						iny						// 2
						lda ( pointer ),y		// 5
						sta nxt_byte1,x			// 5
						styx seq_pos,x			// 7	// every row has at least one byte
						lda #$ff				// 2	// Interpret may not overwrite nxt_ins in
						sta nxt_ins,x			// 5	// case it is not set. Thus mus be done, now!
						bmi seq_rgi				// 7	// move to interpret

		check_sequence_init:					//←(7)
						asl						// 2
						bpl check_seq_interpret	// 2→(12)

		.memblock "Voice Engine - Tracking Pipeline: sequence interpret firstrow"
						ldy seq_id,x			// 4	// Do the actual sequence row caching the other
						lda _seq_lo,y			// 4	// way around, so instrument init can be done
						sta ptr_lo				// 3	// without wasting too many cycles.
						lda _seq_hi,y			// 4
						sta ptr_hi				// 3
						ldy #1					// 2 = (31)
						lda ( pointer ),y		// 5
						sta nxt_byte1,x			// 5
						dey						// 2
						lda ( pointer ),y		// 5
						sta nxt_evt,x			// 5
						bmi seq_init_done		// 2→(56)
						and #%00111111			// 2
						cmp #%00100000			// 2
						bcc seq_init_ins		// 2→3
						lda #$ff				// 2
						bne seq_init_done		//→3
			seq_init_ins:
						eor seq_insbase,x		// 4
			seq_init_done:
						sta nxt_ins,x			// 5
						lda #E_finish_init		// 2
			seq_2As:	jmp seq_Astate			//→(61,67,73)	[45B]

		check_seq_read:	asl						//←(19)
						bmi seq_read			// 2→(22)
						beq tick_it				// 2→(24)
						jmp seq_finish			//→(26)

		.memblock "Voice Engine - Tracking Pipeline: sequence interpret"
		seq_in_NoHR:	// NoHR options: - CMD/noCMD, Tie/Pause [64B]
						cmp #$c0				//←(27)
						bcc seq_in_NoHrCmd		// 2→(30)

						lda nxt_byte1,x			// 4
						bpl !+					// 2→(36)
						and #$7f				// 2
						sta seq_cmdbase,x		// 5
					!:	sta nxt_cmd,x			// 5←(36)
						// with a command set, NoHR + CMD == %11Xnpnpn - a pause would already be
						// correct inside nxt_evt, but a note wouldn't!
						cpy #$e0				// 2
						tya						// 2
						bcs seq_done2Anxt		// 2→(48,54)
						adc seq_frqbase,x		// 4
						bmi seq_done2Anxt		//→(54,60)

		seq_in_NoHrCmd:	cmp #$a0				//←(30)		// check noFRQ
						bcs seq_pause			// 2→(33)	// oh, a pause!
						adc seq_frqbase,x		// 4
						bmi seq_doneAnxt		//→(37)
		seq_pause:		ora #$e0				//←(35)	// set upper bits for pause fixup
						bmi seq_doneAnxt		//→(38)	// done ...

		seq_in_HRnoFHCMD:	// ←(34) [24B]
						cmp #%00100000			// 2
						bcc seq_in_HRFRQ		// 2→(39)

						eor seq_insbase,x		// 4
						sta nxt_ins,x			// 5
						lda nxt_byte1,x			// 4
						bpl seq_done2Anxt		// 2→(54)
						and #$7f				// 2
						sta seq_frqbase,x		// 5
						bpl seq_done2Anxt		// →(63)

		check_seq_interpret:
						asl						//←(14)
						bpl check_seq_read		// 2→(17)

		seq_interpret:
						lda nxt_evt,x			//←(20)
						tay						// 2		// save for reuse
						bmi seq_in_NoHR			// 2→(25)	// NoHR does no full house.
						cmp #%01100000			// 2		// check full house
						bcc seq_in_HRnoFH		// 2→(29)	// anything else than a full house
						lda nxt_byte1,x			// 4
						asl						// 2
						rol						// 2
						rol						// 2
						rol						// 2
						ora seq_cmdbase,x		// 4
						sta nxt_cmd,x			// 5
						tya						// 2
						eor seq_insbase,x		// 4
						and #$3f				// 2
						sta nxt_ins,x			// 5
						lda nxt_byte1,x			// 4
						and #$1f				// 2
						ora seq_frqbase,x		// 4
		seq_done2Anxt:	inc seq_pos,x			// 7←|(48,54,60,63)
		seq_doneAnxt:	sta nxt_evt,x			// 5←|(37,38,46,63,69)
		seq_done:		and #0					// 2
		seq_Astate:		sta cache_state,x		// 5←(61,67,73)→(49,50,58,66,67,73,75,78,79,81,82,91)

	.memblock "Ticking Engine - per-voice dispatch"
		//
		// Ticking engine ticking over ...
		// ===============================
		//	Previous drivers had 3 tracks, one per oscillator.  The new approach regards anything with a frequency-based
		//	register an "internal chip engine" and tries to unify access as far as possible.
		//
		//	Arrival cycles for every Track: (27,49,50,58,66,67,73,75,78,79,81,82,83,91)
		//	This makes up for a variance of up to 1 Rasterline per Track.
		//
		//	Cycle counting will be restarted @ the tick engine to get further overviews.
		//
		tick_it:		lda tick: #0			// (2)		// This is the master tick counter for all tracks
						bne no_tock				// 2→(5)	// If zero, it's time to take a cached event.
						jmp do_tock				//→(7)

		// INSERT due to branch distance problems
		seq_in_HRnoFH:	// not a full house!	//←(29)		// continue interpretation!
						cmp #%01000000			// 2		// check CMD
						bcc seq_in_HRnoFHCMD	// 2→(34)
						// no full house, but command... PayloadA==FRQ, PayloadB==UPD+CMD
						lda nxt_byte1,x			// 4
						bpl !+					// 2 →(40)
						and #$7f				// 2
						sta seq_cmdbase,x		// 5
					!:	sta nxt_cmd,x			// 5 ←(40)
						tya						// 2
						and #$1f				// 2
						inc seq_pos,x			// 7 (56,62)

		seq_in_HRFRQ:	ora seq_frqbase,x		// 4←(39)
						bpl seq_doneAnxt		//→(46,63,69)
		// END INSERT
		// NEXT INSERT: to better distribute the path
			st_noAttack:			// Here we can precalculate the following pause duration or prepare the
			//←(23)					// respective frequency id to be used.
						cmp #$c0			// 2		// test if a tie-note or a pause is up
						bcc st_nA_TIE		// 2→(28)	// TIE
						asr #%00001110		// 2		// unmask+shift extension, clear carry
						adc seq_dur,x		// 4←(32)	// add base dur
						sta evt_dur,x		// 5		// event duration fixed.
						bpl to_engines		//→3
			st_nA_TIE:	cpx #21				//←(30)		// check filter overriding on tie note
						beq st_nAT_sd		// 2→(33)	// filter track ties itself
						ldy ins_xi,x		// 4		// filtered instrument, that gets tied?
						bmi st_nAT_sd		// 2→(39)	// Nope - no override
						ldy tocks+21		// 3		// Filter waiting?
						bne st_nAT_reduce	// 2→(44)	// yes - overwrite event, reducing tocks and stuff
						ldy nxt_evt+21		// 3		// Filter Attacks or ties itself?
						cpy	#$e0			// 2
						bcc st_nAT_sd		// 2→(51)	// no overriding
						// Filter Pauses → we can simply switch the payload from pause to tie note, as the
						// filter pause duration was already calculated.
						sta nxt_evt+21
						bcs st_nAT_sd
			st_nAT_reduce:	// Reduce the filter's waiting by sending it our tie note
						sta nxt_evt+21		// 4	// make filter event the same tie note
						dey					// 2	// got filter remaining dur (+1) in Y
						sty evt_dur+21		// 4	// make nxt filter evt duration that long
						and #0				// 2	// make the filter track trigger tie note next tick
						sta tocks+21		// 4	// (although it didn't know about it before)
			st_nAT_sd:	lda seq_dur,x		// 4	// read and
						sta evt_dur,x		// 5	// set own event duration
			to_engines:	jmp play_engines	// 3→(19,42,44)
		// END INSERT
			no_tock:							// (5)
						ldy tocks,x				// 4		// Duration of currently running event already counted down?
						bne to_engines			// 2→(12)	// NO: enough time left for everything

						cmp #1					// 2		// one tick before an event happens the HardRestart:
						bne to_engines			// 2→(16)	// called the takedown-tick
	.memblock "Voice Engine - Takedown Tick: HardRestart + OSC-Reset"
		//	The TakedownTick is supposed to make sure the oscillator has its hull curve down.
		//
		//	To achieve this, there are multiple options. First off: the GAT bit must be cleared at
		//	the end of this function block, how else would the hull curve go down?
		//
		//	There are options for the musician to choose from:
		//	- HR - HardRestart
		//	- OR - OscillatorReset
		//
		//	The OR-option simply sets the RST bit at the end of the turn when clearing the GAT
		//	bit, so both options can be combined. Its primary use is to reset internal oscillator
		//	phase, so the instrument starts "always in the same phase" - otherwise, the osci may
		//	be in any phase when attacking the sound.
		//
		//	HR enables the new generation hard restart. The approach taken is pretty simple: we
		//	omit the bug-trigger completely due to our knowledge of the current hull curve phase.
		// 	Step #1 is reading the last CTRL register's state combined with the track-global gate
		//	mask to determine current phase of the hull curve generator.
		//	GAT is already cleared:
		//	- set AD=FE to cover up the following short GAT=1 phase
		//	- set GAT to leave the release phase of the HCG
		//	- join path with "GAT is set" …
		//	GAT is set:	this means, the HCG is either inside attack, decay or sustain phase. It is
		//	safe right now to change the release rate!
		//	- set SR=00 to make sure the hull curve goes down within 6ms
		//	- clear GAT (end of function block)
		//
		//	Optimum side-effect: changing SR when initializing the instrument now cannot trigger the
		//	bug again, as it is a change upwards of the current phase's parameter or no change at all.
		//	And changing AD upwards right before attacking also should not cause a trigger, as phase
		//	"release" should be active.
		//
		//	---------------------------------------------------------------------------------------
		//	The secondary tasks in this section are:
		//	- prepare a following attack-tock by reading instrument parameters and command overrides
		//	- in case of a Pause, simply process optional commands
		//	- determine Filter Track Content priority
		//
		//	Filter Track Content Priorities:
		//	================================
		//	In case the Filter Track attacks its own sound:
		//	- if Filter does not choose instrument, override with first filtered instrument's XI
		//
		//	In case the Filter Track Ties a note:
		//	Override Filter Track behaviour according to restart policy of overriding instrument:
		//	- it should be either an attack, or simply stay the tied note
		//

		takedown_tick:
						lda nxt_evt,x		// (20)	// Pause / TieNotes do something different
						bmi st_noAttack		// 2→(23)

						lda nxt_ins,x		// 4	// new instrument selected?
						bpl !+				// 2→3
						ldy ins,x			// 4	// no, take last
						bpl st_testHR		//→3
					!:	sta ins,x			// 5
						tay					// 2

						lda _ins_par0,y		// 4	// overwrite any modifications by prev. cmds
						sta ins_p0,x		// 5	// on filters: different interpretation! (IR)
						lda _ins_par1,y		// 4	// on filters: routing override
						sta ins_p1,x		// 5
						lda _ins_xi,y		// 4
						sta ins_xi,x		// 5
						lda _ins_ti,y		// 4
						sta ins_ti,x		// 5
						lda _ins_fx,y		// 4
						sta ins_fx,x		// 5
						lda frq_id,x		// 4	// already remember last played note, here
						sta last_frqid,x	// 5	// 9 cycles here, better than 20 in the next tick

						cpx #21				// 2	// prepare C-Flag == Filter
						bcs st_bplaf		// 2→3

			st_testHR:	lda _ins_flags,y	// 4	// check instrument flags
						tay					// 2	// save value (needed again)
						bpl st_noHR			// 2→(44,45) // no hard restart

						// commit a hard restart
						lda ctrl,x			// 4	// First: test which hull curve phase
						and gate,x			// 4	// is currently running by checking
						lsr					// 2	// the last gate state
						bcs hr_noReGate		// 2→3	// omit re-gating if gate was on
						lda #$fe			// 2	// Set AD to shadow the following short rise of the hull curve,
						sta SID_ad,x		// 5	// then switch gate on to manually enter attack phase, so it
						sta gate,x			// 5	// ungate, so it actually happens ;)
						lda ctrl,x			// 4	// is safe to reduce SR to 00, which is done last.
						ora #1				// 2
						sta SID_ct,x		// 5	// 		The gate is not reset right away to save computation
			hr_noReGate:lda #0				// 2	//		time. Further down the code path, the CTRL register
						sta SID_sr,x		// 5	// 		is written, again, reinstating currently lost state.
						tya					// 4
			st_noHR:
						and #$40			// 2	// Oscillator Reset?
						beq st_noOR			// 2
						lda #8				// 2	// set up the RST enabler
						sta reset,x			// 5	// the following 5 cycles make this also jump to cmds
			st_noOR:
						tya					// 2	// retrieve the bit mask again
						ldy ins_xi,x		// 4	// check if this instrument overrides the filter
						bmi st_A_finish		// 2→3	// unfiltered …

						and #XX_RST			// 2	// Restart only if instrument selected?
						bne !+				//
						lda nxt_ins,x		// 4
						bmi st_fo_noRestart	// 2→3	// Not a restart, but maybe a TIE?
					!:	// Here starts the double-init! The Filter Track itself does never run this path. Only on
						// filtered Instruments it gets overridden.
						lda tocks+21		// 3	// Is the FilterTrack busy?
						beq st_fo_selfEvt	// 2→3	// The FilterTrack itself awaits an event!
						// In this case, the FilterTrack is waiting, it has "tocks left".  Thus, we
						// know "we are the first override".
						// → leads to a Filter Event using the instrument selected by XI and the same
						// 	  event, as ours, but with an event duration of filter-tocks reduced by one
						sec
						sbc #1
						sta evt_dur+21				// Take duration rest as new event duration
						and #0						// reduce Tocks, so event "fires"
						sta tocks+21
						beq st_AF_Pause				// Copies this Track's nxt_evt and runs Filter-ST-tasks
			st_fo_noRestart:						// no Filter instrument restart → check for frqId-override
						lda tocks+21				// Check if busy
						bne st_A_finish				// Filter waits → frqId-Update will be done on tock
						lda nxt_evt+21				// Check filter event:
						cmp #$e0					//	→ Filter will play some Note
						bcc st_A_finish				//  	… no override possible.
						lda nxt_evt,x				// So, all cases where no frqId-Override via nxt_evt is
						ora #$80					// possible were ruled out, use "our event" as TIEnote
						sta nxt_evt+21				// to override the filter. (using its own event duration)
						bmi st_A_finish				// done overriding the filter.
			st_fo_selfEvt:
						// Check the FilterTrack's event for overridability
						lda nxt_evt+21				// Check filter event
			st_bplaf:	bpl st_A_finish				// filter is already overridden - NO ACTION!
						cmp #$e0
						bcs st_AF_Pause				// filter plays a Pause
						and #$7f					// Filter plays a Tied Note, but our Track should
						bpl !+						// make it attack that note → modify nxt_evt-value!
			st_AF_Pause:// Filter plays a Pause: uses already calculated event duration of the filter
						lda nxt_evt,x				// simply overwrites event with ours
					!:	sta nxt_evt+21				// which makes it a filter attack
			st_AF_initIns:
						sty nxt_ins+21				// that also needs its silent tick activities …
						sty ins+21					// like setting up the "we know selected" INS
						lda _ins_par0,y		// 4	// overwrite any modifications by prev. cmds
						sta ins_p0+21		// 4
						lda _ins_par1,y		// 4
						sta ins_p1+21		// 4
						lda _ins_xi,y		// 4
						sta ins_xi+21		// 4
						lda _ins_ti,y		// 4
						sta ins_ti+21		// 4
						lda _ins_fx,y		// 4
						sta ins_fx+21		// 4
			// Instrument selection happened, as well as Voice-Track-specific HR and ST handling.
			st_A_finish:
						lda seq_dur,x
						sta evt_dur,x
			// So, actually, only command execution would be left to do. By this design it is also
			// possible to exec commands on Attacks one tick earlier, while executing on pauses and
			// tie notes exactly on tock.
		.memblock "Voice Engine - Command processing"
			st_test_command:
						ldy nxt_cmd,x
						bmi st_noCommand
						lda _cmd_id,y
						sta cmdJmp
						lda _cmd_param,y
						clc
						bcc cmdJmp: *+2
			// Command jump table - all commands finish by jumping to play_engines
						jmp commandId_00
						jmp commandId_03
						jmp commandId_06
						jmp commandId_09
						jmp commandId_0c
						jmp commandId_0f
						jmp commandId_12
						jmp commandId_15
						jmp commandId_18
		comandId_1b:
		st_noCommand:	jmp play_engines
		/* AD */
		commandId_00:	cpx #21
						bcs ADfltRES
						ldy tick
						beq ADdirect
						sta ins_p0,x
						jmp play_engines
			ADdirect:	sta SID_ad,x
						jmp play_engines
			ADfltRES:	sta flt_reso				// may also be some 4:4 value
		/* SR */		jmp play_engines
		commandId_03:	cpx #21
						bcs SRfltRO					// this would be a route override on the filter
						ldy tick
						beq SRdirect
						sta ins_p1,x
						jmp play_engines
			SRdirect:	sta SID_sr,x
						jmp play_engines
			SRfltRO:	and #$7
						sta flt_route
						jmp play_engines
		/* TI */
		commandId_09:	sta ins_ti,x
		/* FX */		jmp play_engines
		commandId_0c:	sta ins_fx,x
		/* FI */		jmp play_engines
		commandId_0f:	sta ins_xi,x
						jmp play_engines
		commandId_12:
						jmp play_engines
		commandId_15:
						jmp play_engines
		commandId_18:
		go_engines:		jmp play_engines

	.memblock "Voice Engine - Tock: note/pause start tick"
		//
		//	finally, make the cached values current! ==> !TOCK!
		//	===============================================================
		//	→ Use cached event, prepare cache for next read operation
		//
		tock_tie:		// tie-notes do not change any CTRL bits, they switch base frq id, C==0
						// no routing changes except if given though commands (same as with pauses)
						ldy frq_id,x
						and #$7f
						adc ord_trp,x
						sta frq_id,x
						tya
						sta last_frqid,x
						bmi tock_NAdur
		tock_noAttack:	cmp #$c0				// test if a tie-note or a pause is up
						bcc tock_tie			// TIE
		tock_pause:		lsr						// Shift GAT into C
						tay						// Save counter
						and #8					// unmask RST
						sta reset,x				// RESET-enabler
						lda #$7f				// prepare gate mask
						rol						// rotate GAT into mask
						sta gate,x				// C is now CLEAR!
		tock_NAdur:		lda evt_dur,x
						sta tocks,x				// event duration fixed.
						jmp st_test_command		// re-run commands (pause/tie)

		do_tock:		dec tocks,x				// →[5] 6
						bpl go_engines			// 2 → [14]

		tock_tick:		ldy seq_id,x
						lda seq_pos,x			// Sequence at end?
						cmp _seq_size,y
						lda #E_read_sequence		// prepare default: read_sequence
						bcc !+
						lda #E_read_order		// end of sequence request: read_order
						clc						// save those two cycles if possible
					!:	sta cache_state,x		// set cache state for next round.

						lda nxt_evt,x			// find out, what's up to do
						bmi tock_noAttack		// go handle pause and tie notes

		tock_Attack:	// This is the "we try to squeeze the load into multiple calls"-path.
						// ST already handled much of the initialization, here we do the rest.
						adc ord_trp,x			// C==0 due to prev code
						sta frq_id,x			// previous value already saved
						lda #0					// clear the reset indicator
						sta reset,x

						// Init Control Table - must be a CTRL-Line at start!
						lda ins_ti,x
						sta ct_pos,x
						and #0
						sta ct_delay,x

						// initialize FX if configured:
						lda ins_fx,x			// FX-ID (unset if negative → used as unrouted)
						bmi tock_noFX			// as tock_NoFX needs something negative in A …
						ldy ins,x
						lda _ins_flags,y		// test for restart necessity
						and #FX_RST				// restart only if ins-selected?
						bne tock_FXalways
						lda nxt_ins,x			// check if ins was selected
						bmi tock_noFXroute		// nope → keep anything running
		tock_FXalways:	ldy ins_fx,x
						jsr init_fx				// initialize effect in Y, returning route in A
		tock_noFX:		sta route_mod,x			// route receives a negative value for "NoFX".
		tock_noFXroute:
						cpx #21					// Split path here:
						bcc tock_Oszi			// Apply additional Instrument Parameters

		tock_Filter:	// Note-Attack on the filter track!  Fx already initialized.
						// This break-out path shall init the additional optionals
						lda _ins_flags,y
						bpl tock_AFnoIR
						lda ins_p0+21
						sta flt_reso
						lda _ins_flags,y
		tock_AFnoIR:	asl
						bpl tock_AFnoRO
						lda ins_p1+21
						sta flt_route
						sta flt_overrouted
		tock_AFnoRO:	ldy ins_xi+21
						bmi tock_AFnoXI
						and #$20
						beq flt_xi_always
						lda nxt_ins+21
						bmi tock_AFnoXI
		flt_xi_always:
						jsr init_fx
						sta route_frq+21
		tock_AFnoXI:	inc flt_overridden
						beq tock_NoUnfilter

		tock_Oszi:		lda #$ff
						sta gate,x
						// init ADSR from preconfigured/overwritten instrument values
		tock_adsr:		lda ins_p0,x
						sta SID_ad,x
						lda ins_p1,x
						sta SID_sr,x
						// Check, if this instrument overrides the Filter
						ldy ins_xi,x
						bmi tock_NoFilter

						// This is a global Variable - Filter Track is processed, first, so
						// clear filter override priorities are "given by design".
						lda flt_overridden: #$ff
						beq tock_FalreadyO
						// Filter-Überschreibung:
						// - Filter-Overrides, die möglich waren, wurden angewendet
						// - Hier bleibt bei "keiner Filteraktivität", die gespielte frqId zu
						//	übertragen.  Alles Weitere wurde schon getan.
						lda frq_id+21
						sta last_frqid+21
						lda frq_id,x
						sta frq_id+21
		tock_FalreadyO:
						lda flt_overrouted: #$ff	// is a manual filter route override active?
						beq tock_NoUnfilter			// p.s. the selfmod is in the spike path to
						lda flt_route				// save that cycle, here
						ora voice_filter,x
						bne tock_RouteFlt
		tock_NoFilter:	lda flt_overrouted			// is a manual filter route override active?
						beq tock_NoUnfilter
						lda flt_route
						and voice_unfilter,x
		tock_RouteFlt:	sta flt_route
		tock_NoUnfilter:
	//	-------------------------------------------------------------------------------------------
	.memblock "Voice Modulators"
		//	---------------------------------------------------------------------------------------
		//	Instrumente spielen - der Kern der ganzen Geschichte ...
		//	---------------------------------------------------------------------------------------
		//	-> Modulatoren rechnen lassen
		//	-> Modifikatoren ausrechnen und schreiben
		//	-> Control-Table interpretieren / halten
		//	-> Frequenzen ausrechnen und schreiben
		//	Das Test/Reset-Bit übergeht das ControlTable Handling und
		//	somit jegliches Processing der jeweiligen Spur.
		//	Auch beim Filter - so kann eine FilterProgression via o-o
		//	komplett angehalten werden (auch um ggf. Rasterzeit zu sparen)
		play_engines:
						lda reset,x
						beq	!+
						jmp ctrl_table_done

		.memblock "Voice Modulators: TableSweep generator"
					!:	ldy st_pos,x           	// 4
						beq st_disabled       	// 2→(7)

						dec st_cnt,x            // 7
						bpl st_work             // 2→(16)
						iny                     // 2
						lda _sweep_c0,y    		// 4
						bpl st_noloop           // 2→(24)
						lda _sweep_c1,y    		// 4
						sta st_pos,x            // 5
						tay                     // 2
						beq st_disabled         // 2→(37)
						lda _sweep_c0,y    		// 4
						bpl !+                  //→(43)
		st_noloop:     	inc st_pos,x           	//←(30)
					!:  sta st_cnt,x           	// 5←(43)
		st_work:       	clc                     //←(18,37,50)
						lda st_vall,x          	// 4
						adc _sweep_c1,y    		// 4
						sta st_vall,x          	// 5
						lda st_valh,x          	// 4
						adc _sweep_c2,y    		// 4
						sta st_valh,x          	// 5=(44,63,76)    // Spike Alarm
		st_disabled:   	// →(7,37,44,63,76)

		.memblock "Voice Modulators: TriangleWave generator"
						ldy tg_id,x             // 4    // Negativer index schaltet einfach ab.
						bmi tg_disabled         // 2→(7)
						lda tg_cnt,x            // 4
						bmi tg_flipdir          // 2→(13)

						clc                     // 2
						lda tg_vall,x           // 4
						adc tg_addl,x           // 4
						sta tg_vall,x           // 5
						lda tg_valh,x           // 4
						adc tg_addh,x           // 4
						sta tg_valh,x           // 5
						dec tg_cnt,x            // 6
						jmp tg_disabled         // 3→(49)

		tg_done_single: lda #$ff                //←(22)
						sta tg_id,x             // 5
						bmi tg_disabled         //→(30)
		tg_single:      sta tg_delay,x          //←(40)
						bmi tg_not1st           //→(43)

		tg_flipdir:     lda tg_delay,x          //←(17)
						bmi tg_done_single      // 2→(20)
						sta tg_cnt,x            // 5
						lda tg_dir,x            // 4
						bpl tg_not1st           // 2→(31)
						cmp #$e0                // 2
						bcs tg_single           // 2→(35)
						asl tg_delay,x          // 6
		tg_not1st:      asl                     // 2←(31,43)
						sec                     // 2
						bmi tg_buildsub         // 2→(38,47,50)

						lda _frq_lo+1,y         // 4
						sbc _frq_lo,y           // 4
						sta tg_addl,x           // 5
						lda _frq_hi+1,y         // 4
						sbc _frq_hi,y           // 4
						sta tg_addh,x           // 5
						lda #$40                // 2
						bpl tg_retbuild         //→(68,77,80)

		tg_buildsub:    lda _frq_lo,y           // 4←(38,47,50)
						sbc _frq_lo+1,y         // 4
						sta tg_addl,x           // 5
						lda _frq_hi,y           // 4
						sbc _frq_hi+1,y         // 4
						sta tg_addh,x           // 5
						lda #0                  // 2
		tg_retbuild:
						sta tg_dir,x            // 5→(71,72,80,82,83,85)
		tg_disabled:    //→(7,30,49,71,72,80,82,83,85)

		.memblock "Voice Modulators: Kumulator engine"
						ldy cum_in,x			// zieht das Ergebnis einer Engine
						bmi cum_disabled		// muss deshalb eine Route haben
						clc
						lda cum_lo,x
						adc RDVB,y
						sta cum_lo,x
						lda cum_hi,x
						adc RDVB+1,y
						sta cum_hi,x
		cum_disabled:

		.memblock "Voice Modulators: Modificator routing"
		//	---------------------------------------------------------------------------------------
		// 	Modulator-Routing
		// 	Die Ergebnisse der Modulatoren liegen direkt benachbart im Variablenspeicher.
		// 	Damit sollte ein Routing mit relativ geringem Aufwand via Y-Register möglich sein.
		//	---------------------------------------------------------------------------------------
						ldy route_mod,x			// read route
						bmi mod_ignore			// break away in case of "unrouted"
						lda RDVB+1,y			// to access the engine result again (hi)
						cpx #21
						bcc mod_pulse
			mod_res:	sta flt_reso
						bcs mod_ignore
			mod_pulse:	sta SID_ph,x
						lda RDVB,y
						sta SID_pl,x
		mod_ignore:

	//	-------------------------------------------------------------------------------------------
	.memblock "Voice Modulators: CTRL Table Engine"
						dec ct_delay,x          // Decrement row delay
						bpl ct_hold_line        // hold the last line unless done

						ldy ct_pos,x            // next table position
						lda _control_c0,y       // is it a command row?
						cmp #$90
						beq ct_lop              // LOP cmd
						bcc ct_nxt_line         // no cmd
		ct_end:         lda #8                  // END cmd
						sta reset,x             // stop controlling the voice means "reset it"
						jmp ctrl_table_done
						// CTRL-LOP:
		ct_lop:         lda _control_c1,y       // LOP entry:
		ct_start_sub:   sta ct_pos,x            // read, store, transfer next position
						tay
						lda _control_c0,y       // assume a CTRL-row @ target position

		ct_nxt_line:    sta ctrl,x              // remember current control value
						lda _control_c2,y       // get row-control bits and delay
						lsr                     // pull out drum mode, shift delay right
						bcs ct_nxt_drum         // split path: DRUM MODE

						and #%00111111          // ARP MODE:
						sta ct_delay,x          // set up delay
						lda _control_c2,y       // need sign bit again for Tremolo-Info
						bmi ct_last
						lda frq_id,x
						bpl ct_curr
		ct_last:        lda last_frqid,x        // set up base note
		ct_curr:        sta ct_frqid,x          // cache for current line
						lda at_pos,x			// checking for an override thru ARP, omit setting
						bne !+                  // the value in case AT is active
						lda _control_c1,y       // use table transpose value for arp result, and by
						sta at_offs,x
					!:  lda route_frqId,x       // in case previous row was drum mode, mask that
						and #$7f                // out to restore original routing
						bpl ct_progress         // done here, please progress table index

		ct_nxt_drum:    and #%00001111          // less bits for delay in drum mode
						sta ct_delay,x
						lda #$80                // override frqId - Route to "unrouted"
						ora route_frqId,x       // but keep routing behind that MSB correct
		ct_progress:    sta route_frqId,x
						inc ct_pos,x
		ct_hold_line:   // above was all about progression and reading / interpreting the current row
						// Now, we'd have to finish the path generating Values from the Table info
						ldy route_frqId,x       // as two routes need to be combined.
						bmi ct_hold_drm         // unrouted → Drum Mode

						ldy at_pos,x            // in case it is activated:
						beq at_done             // run the ARP engine
						dec at_delay,x
						bne at_done
						iny
						lda _arp_c0,y
						bpl at_no_loop
						lda _arp_c1,y
		at_initA:       tay
		at_initY:       lda _arp_c0,y
		at_no_loop:     sta at_delay,x
						tya
						sta at_pos,x
						lda _arp_c1,y
						sta at_offs,x
		at_done:
						cpx #21
						beq ct_finalize         // postpone filter routing till the end!

						ldy route_frqId,x
						lda RDVB+1,y             // Read upper input 8:8
						adc ct_frqid,x          // add note (C should still be 0 from building index)
						adc #$20				// add C-0 offset
						and #$7f                // restrict frqId into range
						tay                     // frqId in Y
						lda route_frq,x         // read frq route for combining the right sources
						stx ptr_lo              // Sadly, here we cannot keep 'track_offs' inside X
						tax
						lda _frq_lo,y         // combine ARPed FrqId(Y)
						adc RDVB,x             // with Modulator Source(X)
						sta ptr_hi
						lda _frq_hi,y
						adc RDVB+1,x
						ldx ptr_lo              // retrieving the track-offset also sets up the following
						bpl ct_frq_zA           // !BRA!
		ct_no_drum_route:
						ldy ct_pos,x
						lda _control_c1-1,y		// it does not matter at all. either PBC
						sta SID_fh,x			// or a "dey" up front - 2 cycles lost
						lda _control_c2-1,y
						bcs ct_frql_A
		ct_hold_drm:    cpx #21
						beq ct_finalize         // postpone filter routing till the end!
						ldy route_frq,x         // Route
						bmi ct_no_drum_route    // any other route is a "given route"
						lda RDVB,y             // this is an offset like given by a track detune command
						ldy ct_pos,x
						adc _control_c2-1,y
						sta ptr_hi
						lda _control_c2-1,y      // or it was zero-initialized, or another sweep should
						ldy route_frq,x         // Route
						adc RDVB+1,y             // update that value
		ct_frq_zA:      sta SID_fh,x
						lda ptr_hi
		ct_frql_A:      sta SID_fl,x
		ct_finalize:
						lda ctrl,x
		ctrl_table_done:and gate,x		//mit Gate verknüpfen, dann wird das Controlregister beschrieben
						sta SID_ct,x	//... und die Stimme ist fertig. Reset springt direkt hier her!
		//	---------------------------------------------------------------------------------------
		//	Abschlussbemerkungen:
		//	=====================
		//	Die Filter-Spur hat lediglich ihren Modifikator und den frqId-Offset berechnet bisher.
		//	Finale Frequenzberechnungen am Filter werden ans Ende verlegt, um ggf. gesetzten Über-
		//	schreibungen Respekt zu zollen.
		//	---------------------------------------------------------------------------------------

	.memblock "Voice Loop"
		//
		//	Ende der Bearbeitungsschleife für eine Stimme ...
		//
						txa
						sbx #7
						bmi voices_done
						jmp player_loop_voices
		voices_done:	//	CARRY-flag: CLEAR!
	.memblock "Ticking Engine: advance TempoTable"
		//	Ticking Engine
		//
						dec tick
						bpl no_tocktick
						ldy spd_tbl_index:	#0
						lda _groove,y
						bpl !+
						ldy spd_tbl_start:	#$ff
						and #$7f
				!:		sta tick
						iny
						sty spd_tbl_index
						lda #$ff					// reset filter override markers
						sta flt_overridden
						sta flt_overrouted
				no_tocktick:

		//
		//	zuletzt müssten die Filter und Lautstärke und so gesetzt werden
		//	---------------------------------------------------------------
		//
	.memblock "Filter Engine (Track #4): SweepTableB generator"
						ldy stb_pos				// check secondary sweep table activity
						beq flt_nostb			// omit / calculate
						dec stb_delay
						bpl flt_stb_add
						iny
						lda _sweep_c0,y
						bpl flt_stb_row
						lda _sweep_c1,y
						tay
						lda _sweep_c0,y
			flt_stb_row:and #$7f
						sta stb_delay
						sty stb_pos
			flt_stb_add:
						clc
						lda stb_lo
						adc _sweep_c2,y
						sta stb_lo
						lda stb_hi
						adc _sweep_c1,y
						sta stb_hi
		.memblock "Filter Engine (Track #4): ARP mode routing"
			flt_nostb:	// now all filter-engines have calculated, time for routing!
						ldy route_frqId+21       // as two routes need to be combined.
						bmi flt_hold_drm         // unrouted → Drum Mode
						clc
						lda RDVB+1,y            // Read upper input 8:8
						adc ct_frqid+21         // add note (C should still be 0 from building index)
						and #$7f                // restrict frqId into range
						tay                     // frqId in Y
						ldx route_frq+21        // read frq route for combining the right sources
						lda _frq_lo,y         	// combine ARPed FrqId(Y)
						adc RDVB,x              // with Modulator Source(X)
						sta ptr_lo				// Self-Mod takes a byte more, but same cycles
						lda _frq_hi,y			// Stack-op would take a cycle more. ZP is free...
		flt_finishFrq:	adc RDVB+1,x
						sta SID_ffh
						lda ptr_lo
		flt_finishFrqA:	asl ; rol ; rol ; rol
						sta SID_ffl
		//
		//	Kombiniere die anderen Filterparameter
		//
		.memblock "Filter Engine (Track #4): CTRL + Mod output"
						lda flt_reso:	#0
						and #$f0
						ora flt_route:	#0
						sta SID_rf
						lda flt_type:	#0
						ora SID_gain:	#15
						sta SID_mv
						rts
		.memblock "Filter Engine (Track #4): DRUM mode routing"
		//
		//	Filter Drum Mode
		//
		flt_hold_drm:   clc
						ldy ct_pos+21
						dey
						ldx route_frq+21        // Route
						bmi flt_no_drum_route   // any other route is a "given route"
						lda _control_c2,y
						adc RDVB,x              // this is an offset like given by a track detune command
						sta ptr_lo
						lda _control_c1,y	    // or it was zero-initialized, or another sweep should
						jmp flt_finishFrq

		flt_no_drum_route:
						lda _control_c1,y
						sta SID_ffh
						lda _control_c2,y
						jmp flt_finishFrqA
//	-----------------------------------------------------------------------------------------------
//	Effect-Id-Init.
//
	.memblock "Effect-Init: Constants-init"
		ifx_zero:		and #0
						sta const_l,x
						bcc ifx_czback

		ifx_constants:	asl					// clears the Carry Flag!
						bpl ifx_zero

		ifx_constant:	lda _effect_c1,y
						tay
						lda _params_c1,y	// That way parameters can be read during plain table
						sta const_l,x		// edit.
						lda _params_c0,y
		ifx_czback:		sta const_h,x
						txa
						adc #route_CON
						sta ptr_hi
						bcc ifx_got_route
	.memblock "Effect-Init: subfunction entry point"
	init_fx:	// Leider muss ich das erst einmal auslagern, denn ich habe keine bessere Idee, den
				// Codeberg erst einmal wachsen zu lassen.  Vielleicht läßt es sich einflechten …
						lda _effect_c0,y		// Zuerst: den zu konfigurierenden Effekt finden
						sta fx_cum				// save cumulator info
						bpl ifx_constants		// Konstanten bitte hinten rum (laufen weniger Spike-Gefahr)
						asl
						bpl init_st				// Sweep Table init

		.memblock "Effect-Init: TriangleGenerator init"
						txa						// Triangle Generator Init
						adc #route_TRI - 1		// Carry is currently set
						sta ptr_hi				// but now, it's cleared again.
						lda _effect_c1,y
						tay
		init_tg:		sec
						lda frq_id,x          	// aktuell gespielte Note (Basisnote zzgl. OrderTrp)
						sbc _params_c0,y    	// Tabellendistanz abziehen
						sta tg_id,x             // Targets < 0 gibt die Tabelle nicht her: disabled!
						lda _params_c1,y    	// Bitmaske und Viertelperiode einlesen
						tay                     // sichern spart 1 Byte
						and #$3f                // Viertelperiode extrahieren
						sta tg_delay,x          // und speichern
						tya                     // Bitmaske zurück holen
						and #$c0                // sollte ein gesetztes Carry aus der Subtraktion
						ror						// mitbringen
						sta tg_dir,x            // für den 1.Spike mitliefern und in Bit6 OneShot
						sta tg_cnt,x            // kodieren.
						and #0
						sta tg_vall,x
						sta tg_valh,x
						beq ifx_got_route
		.memblock "Effect-Init: SweepTable routing decision"
		init_st:		txa
						stx ptr_lo
						adc #route_STE - 1		// Carry is set!
						cmp #route_STE + 21		// Is it Filter-STE?
						bcc ist_noSTBchk
						cmp route_mod + 21		// STE already routed?
						bne ist_noSTBchk		// nope, use it.
						lda #route_STB			// otherwise init secondary engine
		.memblock "Effect-Init: SweepTable init"
		ist_noSTBchk:	sta ptr_hi
						tax
						lda _effect_c1,y
						tay
						lda _sweep_c0,y    		// first entry negative: initialize value
						bmi st_hasInit          // otherwise, first entry already is adder
						cmp #$40
						and #$3f
						ldx ptr_hi
						sta st_cnt_routed,x     // if using table position #0 as start:
						bcs st_initNone         // 'NoReset'
						lda #0                  // INIT IS NECESSARY, due to pos == 0 being
						sta RDVB,x           	// "disabled"
						beq st_initDone
		st_hasInit:     and #$3f                // REMARK: 1st and 2nd row should contain
						sta st_cnt_routed,x     // same counter value, as Init takes the first
						lda _sweep_c1,y    		// (2 cycles saved wasting a whole byte)
						sta RDVB,x
						lda _sweep_c2,y
						iny
		st_initDone:    sta RDVB+1,x
		st_initNone:    tya
						sta st_pos_routed,x
						ldx ptr_lo
		.memblock "Effect-Init: Cumulator init"
		ifx_got_route:	lda fx_cum: #0
						and #$3f
						beq ifx_no_cum
						tay
						lda _cumInit_c0,y
						sta cum_lo,x
						lda _cumInit_c1,y
						sta cum_hi,x
						lda ptr_hi
						sta cum_in,x
						txa ; clc
						adc #route_CUM
						rts

		ifx_no_cum:		lda ptr_hi			// return route in Y
						rts
player_code_end:
//	-----------------------------------------------------------------------------------------------
//	das Editor-Speicherlayout soll kompiliert werden!
//	-----------------------------------------------------------------------------------------------
#if EDITOR_LAYOUT
	.const AllTableSizes = (
		128*(256 + 6) + 	// sequences
		32*(256 + 3) + 		// orders / init
		(256 - 12 * 8) + 	// groove
		128*4	+			// command / effect
		64*8	+			// instruments / cumInit
		256*10				// rest of tables
	)
	.errorif ( ($d000 - AllTableSizes) < * ), "Driver too long"

	* = ($d000 - AllTableSizes) "single empty song editor layout"

	_seq_size:		.byte 1,1,1,1 ; .fill 124, 0
	_seq_insdur:	.byte 15,15,15,15 ; .fill 124, 0
	_seq_frqbase:	.fill 128, 0
	_seq_cmdbase:	.fill 128, 0
	_ord_lo:		.fill 32, <(_order0 + $100 * i)
	_ord_hi:		.fill 32, >(_order0 + $100 * i)
	_init:			.byte 0,15,11,0 ; .fill 28, 0
	_groove:		.byte $85 ; .fill (256 - 12 * 8 - 1), 0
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
	_control_c0:	.fill 256, 0
	_control_c1:	.fill 256, 0
	_control_c2:	.fill 256, 0
	_order0:		.byte 0, $ff ; .fill 254, 0
					.byte 1, $ff ; .fill 254, 0
					.byte 2, $ff ; .fill 254, 0
					.byte 3, $ff ; .fill 254, 0
					.fill 28 * 256, 0
	_seq0:			.byte $a0 ; .fill 255, 0
					.byte $a0 ; .fill 255, 0
					.byte $a0 ; .fill 255, 0
					.byte $a0 ; .fill 255, 0
					.fill 124 * 256, 0
	.print "Order_0 @ " + toHexString( _order0 )
	.print "Sequence_0 @ " + toHexString( _seq0 )
#endif
