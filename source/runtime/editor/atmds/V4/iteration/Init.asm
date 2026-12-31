#importonce
/**
 *  ATMDS-4-Iteration-4 - Init
 *  ==========================
 *
 *  - Anpassung an "single order tracking"
 *  - neues _song Tabellenformat:
 *		+2:	order_ptr_lo, order_ptr_hi,
 *		+2:	loop_order_ptr_lo, loop_order_ptr_hi
 *		+1: groove_table_index
 */
player_init:
driver_run_init:			.memblock "Driver Initialization"
							and #15             		// let's have up to 16 tunes inside
							asl ; asl ; asl
							tay                 		// Y = index into song table

							lda #0						// clear all driver variables loop
							tax							// install initial "zero-state"
						!:  sta driver_vars1-1,x		// there will be 2 blocks of variables
		.if ( driver_vars2_end > driver_vars2 ) {
							cpx #driver_vars2_end-driver_vars2
							bcs !+						// unless given 30 bytes of zeropage …
							sta driver_vars2,x			// which requires another driver base impl.
		};				!:	inx
							cpx #driver_vars1_end+1-driver_vars1
							bcc !--

							sta stb_pos					// disable filter sweep table B (selfModVar)
							lda _song,y					// the targets became self-modified code
							sta ord_ptr					// due to the single order approach
							ldx _song+1,y
							stx ord_ptr+1
#if ASSEMBLE_RUNNABLE
							sta obase
							stx obase+1
#endif
							lda _song+2,y
							sta loop_lo
							ldx _song+3,y
							stx loop_hi
#if ASSEMBLE_RUNNABLE
							sta loop
							stx loop+1
#endif
							ldx _song+4,y				// init ticking engine
							stx spd_tbl_index			// for current value
							lda _groove,x				// get base set of tick/tock
							sta tick					// further current values
							dex							// start after loop needs to be ( -1 )
							stx spd_tbl_start			// read and save

							ldx #21						// Init-Loop: set up initial states
						!:	lda _song+5,y				// spread uptick count to all tracks
							sta tocks,x
							lda bit_3: #8				// during uptick, enable engine
							sta reset,x					// override (better: jumpPast) via RST
							lda #DP_FETCH_ORDER			// dispatch to order_read
							sta dispatch,x				// on all tracks
							lda #$ff
							sta route_mod,x				// set mod and frq unrouted
							sta route_frq,x
							sta cum_in,x				// cumulator input = none	→disabled
							sta tg_id,x					// TriGen target id = none	→disabled
							sta nxt_cmd,x				// cmds reset themselves →initialize
			//
			// a few words about "maybe missing init values":
			// - even keeping dispatch at #0 should work, but would indeed create a Spike at the
			//	 start when all tracks access the order. So better have upticks of time to fill
			//	 the cache step by step.
			// - maybe missing: routes?
			//
							txa							// Default frqId-route: ARP
							sta route_frqId,x			// → equals 0 + track_offset
							sbx #7
			bit_4:			bpl !-

							lda _song+6,y
							sta gain					// song initial global volume
							lda _song+7,y				// return multispeed-value in A (0=single)
							rts
