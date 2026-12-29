#importonce
/**
 *  ATMDS-4-Iteration-4-FilterRouting
 *  =================================
 *
 */

		//
		//	zuletzt müssten die Filter und Lautstärke und so gesetzt werden
		//	---------------------------------------------------------------
		//
		.memblock "Filter Engine (Track #4): SweepTableB generator"
							lda reset+21			// reset deactivates freq gen!
							bne flt_reset
							ldy stb_pos: #0			// check secondary sweep table activity
							beq flt_nostb			// omit / calculate
							dec stb_delay
							bpl flt_stb_add
							iny
							lda _sweep_c0,y
							bpl flt_stb_row
							lda _sweep_c1,y
							tay
							lda _sweep_c0,y
			flt_stb_row:	and #$7f
							sta stb_delay
							sty stb_pos
			flt_stb_add:	clc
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
			flt_reset:		lda flt_reso:	#0
							and #$f0
							ora flt_route:	#0
							sta SID_rf
							lda flt_type:	#0
							ora gain:		#15
							sta SID_mv
		.break	;			rts
		.memblock "Filter Engine (Track #4): DRUM mode routing"
		//
		//	Filter Drum Mode
		//
		flt_hold_drm:   	clc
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
