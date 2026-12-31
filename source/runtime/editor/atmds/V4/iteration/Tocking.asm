#importonce
/**
 *  ATMDS-4-Iteration-4-Tocking
 *  ===========================
 *
 */
	.memblock "Ticking Engine - dispatch attack operations"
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
		tick_it:			lda tick: #0			// (2)		// This is the master tick counter for all tracks
							bne no_tock				// 2→(5)	// If zero, it's time to take a cached event.
							jmp do_tock				//→(7)
				to_engines:	jmp play_engines

			/** INSERTION:	TakeDown - no attack + no ins selected */
			no_take_down:	ora #$40							// set CMD bit, so we can simply compare
							cmp #$e0							// Pause or Tie?
							bcs notd_pause
							and #0								// Tie-Notes have single duration
				notd_pause:	asr #%00001110						// get duration extension, C==0 afterwards
							adc seq_dur,x
							jmp td_set_dur

			td_no_ins_sel:	ldy ins,x
							bpl td_testHR
			/** INSERTION */

				no_tock:							// (5)
							ldy tocks,x				// 4		// Duration of currently running event already counted down?
							bne to_engines			// 2→(12)	// NO: enough time left for everything

							cmp #1					// 2		// one tick before an event happens the HardRestart:
							bne to_engines			// 2→(16)	// called the takedown-tick
	.memblock "Ticking Engine - Takedown Tick: HardRestart + OSC-Reset"
		//	---------------------------------------------------------------------------------------
		//	The TakedownTick is supposed to make sure the oscillator has its hull curve down.
		//	---------------------------------------------------------------------------------------
		//	To achieve this, there are multiple options. First off: the GAT bit must be cleared at
		//	the end of this function block, how else would the hull curve go down?
		//
		//	There are options for the musician to choose from:
		//	- 	HR - HardRestart
		//	- 	OR - OscillatorReset
		//
		//	The OR-option simply sets the RST bit at the end of the turn when clearing the osci's
		//	GAT bit (options can be combined). Its primary use is to reset internal oscillator
		//	phase, so the instrument starts "always in the same phase" - otherwise, the osci may
		//	be in any phase when attacking the sound.
		//
		//	HR enables the new generation hard restart. The approach taken is pretty simple: we
		//	omit the bug-trigger completely DUE TO OUR KNOWLEDGE OF THE CURRENT HULL CURVE PHASE:
		//
		// 	Step #1 is reading the last CTRL register's state combined with the track-global gate
		//	mask to determine current phase of the hull curve generator.
		//	→	GAT is already cleared:
		//		- set AD=FE to cover up the following short GAT=1 phase
		//		- set GAT to leave the release phase of the HCG, so following SR:=00 does not trigger
		//		- join path with "GAT is set" …
		//	→	GAT is set:
		//		this means, the HCG is either inside attack, decay or sustain phase. It is safe
		//		right now to change the release rate!
		//		- set SR=00 to make sure the hull curve goes down within 6ms
		//		- clear GAT (end of function block)
		//
		//	Optimum side-effect: changing SR when initializing the instrument now cannot trigger the
		//	bug again, as it is a change upwards of the current phase's parameter or no change at all.
		//	And changing AD upwards right before attacking also should not cause a trigger, as phase
		//	"release" should be active.
		//	---------------------------------------------------------------------------------------
		//	The secondary tasks in this section are:
		//	- prepare a following attack-tock by reading instrument parameters and command overrides
		//	- in case of a Pause, simply process optional commands
		//	- determine Filter Track Content priority
		//	---------------------------------------------------------------------------------------
		//	Filter Track Content Priorities:
		//	================================
		//	In case the Filter Track attacks its own sound, it is "already overridden".  Other
		//	tracks may only route themselves into or around the filter in this case.
		//
		//	The other cases involve the Filter either "holding" at the moment, e.g. running a Pause
		//	or being "inside" a pause, or "playing a tied note".
		//
		//	In case the Filter Track Ties a note:
		//	-	Meaning: the note played on the filter track is overridden by it
		//		→ other Track attacking instrument becomes the base instrument:
		//		- its XI becomes Filter:INS
		//		- change from Tie to Attacked Note, in case the Flags require it
		//
		//	In case the Filter Track plays a pause:
		//	-	Meaning: other Track overrides the filter
		//		- record filter pause duration for event
		//		→ other Track attacking instrument becomes the base instrument:
		//		- its XI becomes Filter:INS
		//		- set to Tied or Attacked Note, according to the Flags
		//
		//	BAD case: the filter has "tocks left" → SPIKE ALARM
		//	Problem at Hand: the tracking engine may already have read the following event cache.
		//	Thus, when "simply overwriting" it, the content gets lost.
		//	But it actually needs to be perfectly preserved - and restored upon next tracking access.
		//	This requires a lot of variable lifting, thus succeptible to becoming a hard spike …
		//
		take_down:
							lda nxt_evt,x
							bmi no_take_down

							lda nxt_ins,x
							bmi td_no_ins_sel
							sta ins,x
							tay
							lda _ins_par0,y		// 4		// overwrite any modifications by prev. cmds
							sta ins_p0,x		// 5		// on filters: different interpretation! (IR)
							lda _ins_par1,y		// 4		// on filters: routing override
							sta ins_p1,x		// 5
							lda _ins_xi,y		// 4
							sta ins_xi,x		// 5
							lda _ins_ti,y		// 4
							sta ins_ti,x		// 5
							lda _ins_fx,y		// 4
							sta ins_fx,x		// 5
							lda frq_id,x		// 4		// already remember last played note, here
							sta last_frqid,x	// 5		// 9 cycles here, better than 20 in the next tick

				td_testHR:	cpx #21				// 2		// the filter does no hard restart
							bcs td_CSdone		// 2→()		// short-out on filter attacks - branch dist to much

							lda _ins_flags,y	// 4		// check instrument flags
							tay					// 2		// save value (needed again)
							bpl td_noHR			// 2→(44,45) // no hard restart

							// commit a hard restart
							lda ctrl,x			// 4		// First: test which hull curve phase
							and gate,x			// 4		// is currently running by checking
							lsr					// 2		// the last gate state
							bcs hr_noReGate		// 2→3		// omit re-gating if gate was on
							lda #$fe			// 2		// Set AD to shadow the following short rise of the hull curve,
							sta SID_ad,x		// 5		// then switch gate on to manually enter attack phase.
							sta gate,x			// 5		// That is our ungate-value, so it has a double-use, here ;)
							lda ctrl,x			// 4		// Set CTRL+GAT, so it is safe to reduce SR to 00
							ora #1				// 2
							sta SID_ct,x		// 5		// 		The gate is not reset right away to save computation
				hr_noReGate:lda #0				// 2		//		time. Further down the code path, the CTRL register
							sta SID_sr,x		// 5		// 		is written, again, reinstating currently lost state.
							tya					// 4		// retrieve instrument flags
				td_noHR:
							and #$40			// 2		// Oscillator Reset?
							beq td_noOR			// 2
							lda #8				// 2		// set up the RST enabler
							sta reset,x			// 5		// the following 5 cycles make this also jump to cmds
				td_noOR:
							tya					// 2		// retrieve ins flags, again
							ldy ins_xi,x		// 4		// check if this instrument overrides the filter
							bmi td_NEdone		// 2→()	// unfiltered …
		//
		//	This point in code is only reached by attacking notes on non-filter tracks. Here, we have to check and provide
		//	for any filter overrides, as this is one-tick-before-exec.  There are several states, the filter track may be
		//	in:
		//		→ tocks left:		filter is in wait phase - filter event cache needs to be kept
		//		→ no tocks left: 	having an event at the same time - overrideability depends on filter event
		//
							and #XX_RST			// 2		// Restart only if instrument selected?
							bne !+				// 2→3
							lda nxt_ins,x		// 4
							bmi td_fo_noRestart	// 2→3		// Not a restart, but maybe a TIE?
						!:	lda tocks+21		// 3		// Is the FilterTrack busy?
							beq td_fo_selfEvt	// 2→3		// The FilterTrack itself awaits an event!

			// In this case, the FilterTrack is waiting, it has "tocks left".  Thus, we know "we are the first override".
			// 	→ leads to a Filter Event using the instrument selected by XI and the same event, as ours, but with an
			// 	  event duration of filter-tocks reduced by one.
			//	→ NEEDS preservation of the filter event cache and dispatch
							sec
							sbc #1
							sta evt_dur+21					// Take duration rest as new event duration
							and #0							// reduce Tocks, so event "fires"
							sta tocks+21

							lda nxt_evt+21					// Assuming that "on a TD" the filter cache reached consistency
							sta flt_cache_evt				// we save the complete cache so it can be restored on tock
							lda nxt_ins+21					// This leads to another "dispatch": flt_restore,
							sta flt_cache_ins				// which must be set after tocking the filter instead of
							lda nxt_cmd+21					// read_order or read_sequence.
							sta flt_cache_cmd
							lda #$ff
							sta nxt_cmd+21
							lda #DP_RESTORE
							sta flt_tock_override
							bne td_AF_Pause					// Copies this Track's nxt_evt and runs Filter-ST-tasks

			td_flt_noFakeTie:
							lda nxt_evt+21					// Check filter event:
							cmp #$e0						//	→ Filter will play some Note
							bcc td_flt_done					//  	… no override possible.
							lda nxt_evt,x					// So, all cases where no frqId-Override via nxt_evt is
							ora bit_7: #$80					// possible were ruled out, use "our event" as TIEnote
							sta nxt_evt+21					// to override the filter. (using its own event duration)
				td_CSdone:	bcs td_flt_done					// done overriding the filter.

			td_fo_noRestart:								// no Filter instrument restart → check for frqId-override
							lda tocks+21					// Check if busy
							beq td_flt_noFakeTie			// Filter waits → frqId-Update must be done on tock
							sta flt_tock_tied
				td_NEdone:	bne td_flt_done
			td_fo_selfEvt:									// Check the FilterTrack's event for overridability
							lda nxt_evt+21					// Check filter event
							bpl td_flt_done					// filter is already overridden - NO ACTION!
							cmp #$e0
							bcs td_AF_Pause					// filter plays a Pause
							and #$7f						// Filter plays a Tied Note, but our Track should
							bpl !+							// make it attack that note → modify nxt_evt-value!
				td_AF_Pause:// Filter plays a Pause: uses already calculated event duration of the filter
							lda nxt_evt,x					// simply overwrites event with ours
						!:	sta nxt_evt+21					// which makes it a filter attack

			td_fo_initInsY:	sty nxt_ins+21					// that also needs its silent tick activities …
							sty ins+21						// like setting up the "we know selected" INS
							lda _ins_par0,y			// 4	// overwrite any modifications by prev. cmds
							sta ins_p0+21			// 4
							lda _ins_par1,y			// 4
							sta ins_p1+21			// 4
							lda _ins_xi,y			// 4
							sta ins_xi+21			// 4
							lda _ins_ti,y			// 4
							sta ins_ti+21			// 4
							lda _ins_fx,y			// 4
							sta ins_fx+21			// 4
			// Instrument selection happened, as well as Voice-Track-specific HR and ST handling.
			td_flt_done:
							lda seq_dur,x					// does no harm on filter overrides!
			td_set_dur:		sta evt_dur,x

	.memblock "Ticking Engine - command processing"
		//
		// Takedown itself, containing filter overriding, is finished at this point.
		// Further overrides come from commands …
		//
		// Command execution is strategically placed, here:
		//	-	on attacking events, a command needs to be executed during takeDown
		//	-	on pausing/pitching, it needs to be executed during tock.
		// By making it the last task of each invocation, successfully executed commands
		// finish up the tocking engine task by returning to play_engines.
		//
		process_command:	ldy nxt_cmd,x
							bmi pc_none

							lda _cmd_id,y
							sta cmdjmp
							lda _cmd_param,y
							clv
							bvc cmdjmp: pc_none
		cmd0:
		.namespace CMD {
			#if _has_AD
							jmp exec_AD ; .label AD = * - cmd0 - 3
			#endif
			#if _has_SR
							jmp exec_SR ; .label SR = * - cmd0 - 3
			#endif
			#if _has_ADSR
							jmp exec_ADSR ; .label ADSR = * - cmd0 - 3
			#endif
			#if _has_ARP
							jmp exec_ARP ; .label ARP = * - cmd0 - 3
			#endif
			#if _has_FFX
							jmp exec_FFX ; .label FFX = * - cmd0 - 3
			#endif
			#if _has_NFX
							jmp exec_NFX ; .label NFX = * - cmd0 - 3
			#endif
			#if _has_OCI
							jmp exec_OCI ; .label OCI = * - cmd0 - 3
			#endif
			#if _has_MFX
							jmp exec_MFX ; .label MFX = * - cmd0 - 3
			#endif
			#if _has_OXI
							jmp exec_OXI ; .label OXI = * - cmd0 - 3
			#endif
			#if _has_MSC
							jmp exec_MSC ; .label MSC = * - cmd0 - 3
			#endif
			#if _has_KMR
							jmp exec_KMR ; .label KMR = * - cmd0 - 3
			#endif
			#if _has_VOL
							jmp exec_VOL ; .label VOL = * - cmd0 - 3
			#endif
			#if _has_SPD
							jmp exec_SPD ; .label SPD = * - cmd0 - 3
			#endif
		}	pc_none:		jmp play_engines

	.memblock "Ticking Engine - Tock: note/pause start tick"
		//
		//	finally, make the cached values current! ==> !TOCK!
		//	===============================================================
		//	→ Use cached event, prepare cache for next read operation
		//
			tock_tie:		// tie-notes do not change any CTRL bits, they switch base frq id, C==0
							// no routing changes except if given though commands (same as with pauses)
							ldy frq_id,x
							adc ord_trp,x					// add transposition
							and #$7f						// clamp note value into range
							sta frq_id,x					// → set up new frqId
							cpx #21
							tya
							sta last_frqid,x				// → transfer old frqId
							bpl tock_NAdur					// frqIds must be positive! → BRA

			tock_noAttack:	cmp #$c0						// test if a tie-note or a pause is up
							bcc tock_tie					// TIE
			tock_pause:		lsr								// Shift GAT into C
							and #8							// unmask RST
							sta reset,x						// → transfer to RESET-enabler
							lda #$7f						// prepare gate mask
							rol								// rotate GAT into mask
							cpx #21							// FILTER MUST NOT
							bcs tock_NAdur					// ACCESS GATE VARIABLE
							sta gate,x						// → transfer GAT-mask [C is now CLEAR!]
			tock_NAdur:		lda evt_dur,x					// The duration was already calculated in TD
							sta tocks,x						// → transfer event duration
							bcc process_command				// process command on non-filter tracks
			tock_flt_testrst:
							lda flt_tock_override: #0		// Filter restoration path
							beq tf_no_ovr					// → on tock override:
							sta dispatch,x					// 	set dispatch to restore route
							and #0
							sta flt_tock_override			//  remove override
				tf_no_ovr:	lda nxt_evt+21					// check for (no)attack, again
							bmi process_command				// run command (pause/tie)
							jmp tock_init_flt				// process actual filter tock

		do_tock:			dec tocks,x						// →[5] 6
							bpl pc_none						// 2 → [14]

			tock_tick:		ldy seq_id,x
							lda seq_pos,x					// Sequence at end?
							cmp _seq_size,y
							lda #DP_FETCH_SEQ			// prepare default: read_sequence
							bcc !+
							lda #DP_FETCH_ORDER				// end of sequence: request = read_order
							clc								// save those two cycles if possible
						!:	sta dispatch,x					// set dispatch for next round.

							lda nxt_evt,x					// find out, what's up to do
							bmi tock_noAttack				// go handle pause and tie notes

			tock_Attack:	// This is the "we try to squeeze the load into multiple calls"-path.
							// TD already handled much of the initialization, here we do the rest.
							adc ord_trp,x					// C==0 due to prev code
							sta frq_id,x					// previous value already saved

							lda #0
							sta reset,x						// clear the reset indicator
							sta ct_delay,x					// make CTRL progress next call
							lda ins_ti,x					// Init Control Table:
							sta ct_pos,x					// must be a CTRL-Line at start!

							// initialize FX if configured:
							lda ins_fx,x					// FX-ID (unset if negative → used as unrouted)
							bmi tock_noFX					// as tock_NoFX needs something negative in A …
							ldy ins,x
							lda _ins_flags,y				// test for restart necessity
							and #FX_RST						// restart only if ins-selected?
							bne tock_FXalways
							lda nxt_ins,x					// check if ins was selected
							bmi tock_noFXroute				// nope → keep anything running
			tock_FXalways:	ldy ins_fx,x
							jsr init_fx						// initialize effect in Y, returning route in A
			tock_noFX:		sta route_mod,x					// route receives a negative value for "NoFX".
			tock_noFXroute:
							cpx #21							// Split path here: Filter vs. Osci
							bcs tock_flt_testrst			// Filter shall test if a cache restore has to be done

		tock_Oszi:			lda #$ff
							sta gate,x
							// init ADSR from preconfigured/overwritten instrument values
			tock_adsr:		lda ins_p0,x
							sta SID_ad,x
							lda ins_p1,x
							sta SID_sr,x
							// Filter override active? Check if the filter route is overridden this tick!
							lda flt_overrouted: #$ff		// To the point: in case the filter was overrouted,
							beq tock_no_flt_routing			// it must have received an attack of its own!
							// Check, if this instrument overrides the Filter
							ldy ins_xi,x
							bmi tock_DelFilter				// remove OSC from FLT_ROUTE, as it's not filtered
							// Now, the only thing left to check is if the filter track may receive a fake tie.
							lda flt_tock_tied: #$ff			// no Tie-overwrite ?
							bne tock_AddFilter				// ATTN: flt_tock_tied gets reset by the ticker

							lda frq_id+21
							sta last_frqid+21

							lda nxt_evt,x					// current event == note untransposed
							adc ord_trp+21					// adjust with filter track transpose
							and #$7f
							sta frq_id+21					// Fake-Tie completed.
							bpl tock_AddFilter

			tock_init_flt:	ldy ins+21						// JumpBackInto: this is filter tock!
							lda _ins_flags,y				// FX / Modificator already initialized,
							bpl tock_if_nIR					// overrides:
							ldy ins_p0+21					// initial resonance
							sty flt_reso
							sta route_mod+21				// unroute resonance computation using a negative route value
				tock_if_nIR:asl								// next bit please …
							bpl tock_if_nER					// no explicit routing …
							ldy ins_p1+21
							sty flt_route					// explicit filter route override
							inc flt_overrouted				// mark as such!
				tock_if_nER:and #%00100000					// check the XX_RST - flag (hopefully only used in case XI is set)
							bne tock_if_XRST				// if set, there is an effect and it needs a restart
							lda ins_xi+21
							bmi tock_if_nXI					// break out if there is no XI
							lda nxt_ins+21
							bmi tock_no_flt_routing			// no fx attack, so do not modify route!
				tock_if_XRST:
							ldy ins_xi+21
							jsr init_fx
				tock_if_nXI:sta route_frq+21				// update frq route (should never be zero)
							bne tock_no_flt_routing			// return to attacking path

			tock_AddFilter:	lda flt_route
							ora voice_filter,x
							bne tock_RouteFlt
			tock_DelFilter:	lda flt_route
							and voice_unfilter,x
			tock_RouteFlt:	sta flt_route
			tock_no_flt_routing:
