#importonce
/**
 *  ATMDS-4-Iteration-4-Tracking
 *  ============================
 *
 *  Überarbeitung der Tracking / Caching Engine:
 *  - bisher kostet allein Dispatch zu viel Zeit
 *  - während die 6/11 Zyklen "vor Arbeitsbeginn" recht selten genutzt werden
 *    können, braucht "nichts tun" eine halbe Rasterzeile - gar nicht gut!
 *
 *  → constant time dispatch!  Wir arbeiten eh mit "cache_state" - das wird
 *    zu "dispatch" umbenannt.
 */
.memblock "Driver Music Transport - Tracking Engine"
			rso_trp:		adc #($fe-$80)/2				//←(24)
							sta ord_trp,x					// 5
							inc ord_ptr						// 7
							bne !+							// 2→(39)
							inc ord_ptr+1					// 7
							jmp done_tracking				//→(42,48)	→ stay on same dispatch!

			rso_seq:		sta seq_id,x					//←(23,48)
							inc ord_ptr						// 7
							bne !+							// 2→(33,58)
							inc ord_ptr+1					// 7
						!:	tay								// 2←(33,58)
							lda _seq_insdur,y				// 4
							and #$20						// 2
							sta seq_insbase,x				// 5
							lda #read_seqbegin-trk_jmptb	// 2
							bne trk_dispatchA				//→(51,57,76)	→ switch to seq start

		flt_restore:		// restore saved filter track event - we can assume X being equal 21
							lda flt_cache_evt: #0
							sta nxt_evt+21
							lda flt_cache_ins: #0
							sta nxt_ins+21
							lda flt_cache_cmd: #0
							sta nxt_cmd+21
							lda #0										// dispatch to "ready"
							beq trk_dispatchA

			rso_loop:		lda loop_lo: #0					//←(26)
							sta ord_ptr						// 4
							lda loop_hi: #0					// 2
							sta ord_ptr+1					// 4		→ directly continue after loop,
															// 			the resulting spike is acceptable!
		read_sord:			lda ord_ptr: $2000				//←(15,40)
							bpl rso_seq						// 2→(18,43)
							cmp #$fe						// 2
							bcc rso_trp						// 2→(22,57)
							bne rso_loop					// 2→(24)
			trk_2eng:		jmp play_engines				//→(26)		→ keep dispatch using this path

		more_seqbegin:		ldy seq_id,x					// 4←(13)
							lda _seq_cmdbase,y				// 4	// init missing bases
							sta seq_cmdbase,x				// 5
							lda _seq_frqbase,y				// 4
							sta seq_frqbase,x				// 5
							lda _seq_insdur,y				// 4
							and #31							// 2	// at the same time
							sta seq_dur,x					// 5	// as initializing the bases
							bpl trk_go_inter				//→(52)

		read_seqbegin:		ldy seq_id,x					//←17
							lda _seq_lo,y					// 4
							sta ptr_lo						// 3
							lda _seq_hi,y					// 4
							sta ptr_hi						// 3
							lda #1							// 2
							sta seq_pos,x					// 5
							tay								// 2
							lda ( pointer ),y				// 5
							sta nxt_byte1,x					// 5
							dey								// 2
							lda ( pointer ),y				// 5
							sta nxt_evt,x					// 5 (62)
							bmi seqbegin_done				// 2→(65)
							and #%00111111					// 2
							cmp #%00100000					// 2
							bcc seqbegin_ins				// 2→(74)
							lda #$ff						// 2
			seqbegin_ins:	eor seq_insbase,x				// 4←(74)
			seqbegin_done:	sta nxt_ins,x					// 5←(65)
							lda #more_seqbegin-trk_jmptb	// 2
			trk_dispatchA:	sta dispatch,x					// 5←(51,56,57,76)
			trk_finished:	jmp done_tracking				//→(59,64,65,80,84)
player_play:
driver_run_tick:			ldx #21
	driver_tick_loop:
    do_tracking:            lda dispatch,x					// 4
                            sta td							// 4
                            clv								// 2
                            bvc td: *						// 3→(13)
			trk_jmptb:
		read_seqbytes:		ldy seq_id,x					// 4←(13) 	[34B]
							lda _seq_lo,y					// 4
							sta ptr_lo						// 3
							lda _seq_hi,y					// 4
							sta ptr_hi						// 3
							ldy seq_pos,x					// 4
							lda ( pointer ),y				// 5
							sta nxt_evt,x					// 5
							iny								// 2
							lda ( pointer ),y				// 5
							sta nxt_byte1,x					// 5
							inc seq_pos,x					// 7
			trk_go_inter:	lda #interpret-trk_jmptb		// 2←(52)
							bne trk_dispatchA				//→(56,57)

			inter_NoHR:		// NoHR options: - CMD/noCMD, Tie/Pause 	[40B]
							cmp #$c0						//←(24)
							bcc inter_NoHrCmd				// 2→(27)

							lda nxt_byte1,x					// 4
							bpl !+							// 2→(33)
							and #$7f						// 2
							sta seq_cmdbase,x				// 5
						!:	sta nxt_cmd,x					// 5←(33)
							// with a command set, NoHR + CMD == %11Xnpnpn - a pause would already be
							// correct inside nxt_evt, but a note wouldn't!
							cpy #$e0						// 2
							tya								// 2
							bcs seq_done2Anxt				// 2→(45,51)
							adc seq_frqbase,x				// 4
							bmi seq_done2Anxt				//→(51,57)

			inter_NoHrCmd:	cmp #$a0						//←(29)		// check noFRQ
							bcs seq_pause					// 2→(32)	// oh, a pause!
							adc seq_frqbase,x				// 4
							bmi seq_doneAnxt				//→(38)
			seq_pause:		ora #$e0						//←(34)	// set upper bits for pause fixup
							bmi seq_doneAnxt				//→(37)	// done ...

			seq_in_HRnoFHCMD:								// ←(31) 	[22B]
							cmp #%00100000					// 2
							bcc seq_in_HRFRQ				// 2→(36)

							eor seq_insbase,x				// 4
							sta nxt_ins,x					// 5
							lda nxt_byte1,x					// 4
							bpl seq_done2Anxt				// 2→(51)
							and #$7f						// 2
							sta seq_frqbase,x				// 5
							bpl seq_done2Anxt				// →(60)

			seq_in_HRnoFH:	// not a full house!			//←(26)		[28B]	// continue interpretation!
							cmp #%01000000					// 2		// check CMD
							bcc seq_in_HRnoFHCMD			// 2→(31)
							// no full house, but command... PayloadA==FRQ, PayloadB==UPD+CMD
							lda nxt_byte1,x					// 4
							bpl !+							// 2 →(37)
							and #$7f						// 2
							sta seq_cmdbase,x				// 5
						!:	sta nxt_cmd,x					// 5 ←(37)
							tya								// 2
							and #$1f						// 2
							inc seq_pos,x					// 7

			seq_in_HRFRQ:	ora seq_frqbase,x				// 4←(36)
							bpl seq_doneAnxt				//→(43,60,66)

		interpret:			lda nxt_evt,x					//←(17)
							tay								// 2
							bmi inter_NoHR					// 2→(22)
							cmp #%01100000					// 2		// check full house
							bcc seq_in_HRnoFH				// 2→(26)	// anything else than a full house
							lda nxt_byte1,x					// 4
							asr #%11100000					// 2
							lsr								// 2
							lsr								// 2
							lsr								// 2
							lsr								// 2
							ora seq_cmdbase,x				// 4
							sta nxt_cmd,x					// 5
							tya								// 2
							and #$3f						// 2
							eor seq_insbase,x				// 4
							sta nxt_ins,x					// 5
							lda nxt_byte1,x					// 4
							and #$1f						// 2
							ora seq_frqbase,x				// 4
			seq_done2Anxt:	inc seq_pos,x					// 7←|(37,38,43,45,51,57,60,66)
			seq_doneAnxt:	sta nxt_evt,x					// 5←|()
							lda #E_finished					// 2
			trk_dispatchB:	sta dispatch,x					// 5
    done_tracking:											//←(42,48,59,64,65,80,84,85,90)

	.label E_read_order 	= read_sord-trk_jmptb
	.label E_read_seqbegin 	= read_seqbegin-trk_jmptb
	.label E_restoreFlt		= flt_restore-trk_jmptb
	.label E_more_seqbegin	= more_seqbegin-trk_jmptb
	.label E_read_sequence	= read_seqbytes-trk_jmptb
	.label E_interpret		= interpret-trk_jmptb
	.label E_finished		= trk_finished-trk_jmptb
