#importonce
/**
 *  ATMDS-4-Iteration-4-Engines
 *  ===========================
 *
 */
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
						lda st_lo,x          	// 4
						adc _sweep_c1,y    		// 4
						sta st_lo,x          	// 5
						lda st_hi,x          	// 4
						adc _sweep_c2,y    		// 4
						sta st_hi,x          	// 5=(44,63,76)    // Spike Alarm
		st_disabled:   	// →(7,37,44,63,76)

		.memblock "Voice Modulators: TriangleWave generator"
						ldy tg_id,x             // 4    // Negativer index schaltet einfach ab.
						bmi tg_disabled         // 2→(7)
						lda tg_cnt,x            // 4
						bmi tg_flipdir          // 2→(13)

						clc                     // 2
						lda tg_lo,x           // 4
						adc tg_addl,x           // 4
						sta tg_lo,x           // 5
						lda tg_hi,x           // 4
						adc tg_addh,x           // 4
						sta tg_hi,x           // 5
						dec tg_cnt,x            // 6
						jmp tg_disabled         // 3→(49)

		tg_done_single: lda #$ff                //←(22)
						sta tg_id,x             // 5
						bmi tg_disabled         //→(30)
		tg_single:      sta tg_delay,x          //←(40)
						bne tg_not1st           //→(43)

		tg_flipdir:     lda tg_delay,x          //←(17)
						bmi tg_done_single      // 2→(20)
						sta tg_cnt,x            // 5
						lda tg_dir,x            // 4
						bpl tg_not1st           // 2→(31)
						bit bit_5               // 4
						bne tg_single           // 2→(35)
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
		ctrl_table_done:cpx #21
						beq !+
						and gate,x		//mit Gate verknüpfen, dann wird das Controlregister beschrieben
						sta SID_ct,x;!:	//... und die Stimme ist fertig. Reset springt direkt hier her!
		//	---------------------------------------------------------------------------------------
		//	Abschlussbemerkungen:
		//	=====================
		//	Die Filter-Spur hat lediglich ihren Modifikator und den frqId-Offset berechnet bisher.
		//	Finale Frequenzberechnungen am Filter werden ans Ende verlegt, um ggf. gesetzten Über-
		//	schreibungen Respekt zu zollen.
		//	---------------------------------------------------------------------------------------
