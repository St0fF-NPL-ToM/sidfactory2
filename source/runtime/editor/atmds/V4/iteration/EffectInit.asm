#importonce
/**
 *  ATMDS-4-Iteration-4-EffectInit
 *  ==============================
 *	Die Effekt-Initialisierung ist leider as Unterfunktion implementiert.
 *	Die zugehörigen 12 extra Zyklen für den Aufruf müssen leider akzeptiert
 *	werden, weil der Codezweig an sich zu viele eigene Pfade eröffnet,
 *	um ihn in einen Anderen Codezweig, der ebenso verzweigt ist, einzusetzen.
 */
	.memblock "Effect-Init: Constants-init"
		ifx_zero:		and #0
						sta const_l,x
						beq ifx_czback

		ifx_constants:	asl					// clears the Carry Flag!
						bpl ifx_zero

		ifx_constant:	lda _effect_c1,y
						tay
						lda _params_c1,y	// That way parameters can be read during plain table
						sta const_l,x		// edit.
						lda _params_c0,y
		ifx_czback:		sta const_h,x
						txa
						adc #route_CST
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
						sta tg_cnt,x            // kodieren. CNT negativ → 1. Spike sofort
						and #0
						sta tg_lo,x
						sta tg_hi,x
						beq ifx_got_route
		.memblock "Effect-Init: SweepTable routing decision"
		init_st:		txa						// sorry, here's a point where all regs are needed
						stx ptr_lo				// so save X:=trackOffs
						adc #route_STE - 1		// Carry is set!
						cmp #route_STE + 21		// Is it Filter-STE?
						bcs ist_STBchk			// secondary table init as a second path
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
						sta st_cnt,x     		// if using table position #0 as start:
						bcs st_initNone         // 'NoReset'
						lda #0                  // INIT IS NECESSARY, due to pos == 0 being
						sta RDVB,x           	// "disabled"
						beq st_initDone
		st_hasInit:     and #$3f                // REMARK: 1st and 2nd row should contain
						sta st_cnt,x     		// same counter value, as Init takes the first
		st_initVal:		lda _sweep_c1,y    		// (2 cycles saved wasting a whole byte)
						sta RDVB,x
						lda _sweep_c2,y
						iny
		st_initDone:    sta RDVB+1,x
		st_initNone:    tya
						sta st_pos,x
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

		.memblock "Effect-Init: SweepTableB extras"
		ist_STBchk:		cmp route_mod + 21		// STA already routed?
						bne ist_noSTBchk		// nope, use it.
						lda #route_STB			// otherwise init secondary engine
						sta ptr_hi
						tax
						lda _effect_c1,y
						tay
						lda _sweep_c0,y    		// first entry negative: initialize value
						bmi stB_hasInit          // otherwise, first entry already is adder
						cmp #$40
						and #$3f
						ldx ptr_hi
						sta stb_delay     		// if using table position #0 as start:
						bcs st_initNone         // 'NoReset'
						lda #0                  // INIT IS NECESSARY, due to pos == 0 being
						sta RDVB,x           	// "disabled"
						beq st_initDone
		stB_hasInit:    and #$3f                // REMARK: 1st and 2nd row should contain
						sta stb_delay     		// same counter value, as Init takes the first
						bpl st_initVal

		ifx_no_cum:		lda ptr_hi			// return route in Y
						rts
