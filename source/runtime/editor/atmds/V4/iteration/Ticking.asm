#importonce
/**
 *  ATMDS-4-Iteration-4-Ticking
 *  ===========================
 *
 */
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
							and #0
							sta flt_tock_tied			// needs to be reset after the "full tock"
							sta flt_overrouted
	no_tocktick:
