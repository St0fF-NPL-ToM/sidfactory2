/**
 *  ATMDS-4-Iteration-4-Commands
 *  ============================
 *	Those commands are executed by the ticking engine as a last step, thus their overall
 *	final jump goes to 'play_engines'.
 */
.memblock "Command: ADSR"
exec_ADSR:					tay					// I do not believe ADSR make sense on the Filter,
							lda _params_c0,y	// although for creating some interesting override-
							sta ins_p0,x		// spike it would indeed make sense.
							lda _params_c1,y	// ALSO: ADSR only makes sense when attacking a note
							sta ins_p1,x		// to completely override the setting e.g. for Accents
							jmp cmd_done		// so neither direct apply, nor tick-checking!
.memblock "Command: AD|RES"
exec_AD:					cpx #21
							bcs ADfltRES
							ldy tick
							beq ADdirect
							sta ins_p0,x
							bcc cmd_done
				ADfltRES:	sta flt_reso				// may also be some 4:4 value
							bcs cmd_done
				ADdirect:	sta SID_ad,x
				GOcmd_done:	bcc cmd_done
.memblock "Command: SR|ROU"
exec_SR:					cpx #21
							bcs SRfltRO					// this would be a route override on the filter
							ldy tick
							beq SRdirect
							sta ins_p1,x
							bcc cmd_done
				SRdirect:	sta SID_sr,x
							bcc cmd_done
				SRfltRO:	and #$7
							sta flt_route
							bcs cmd_done
.memblock "Command: ARP"
exec_ARP:					sta at_pos,x		// initiate ARP table
							lda #0				// make it read the line next tick
							sta at_delay,x		// as this belongs to default routing, no routing is changed
							sta route_frqId,x	// reset frqId-Route to default using ARP
							beq cmd_done
.memblock "Command: FFX [frequency fx]"
exec_FFX:					tay
							jsr init_fx
							sta route_frq,x
							bpl cmd_done
.memblock "Command: NFX [note fx]"
exec_NFX:					tay
							jsr init_fx
							sta route_frqId,x
							bpl cmd_done
.memblock "Command: OCI [override control index]"
exec_OCI:					sta ins_ti,x
							bvc cmd_done
.memblock "Command: OMX [override modificator fx]"
exec_MFX:					sta ins_fx,x
							bvc cmd_done
.memblock "Command: OXI [override extra index]"
exec_OXI:					sta ins_xi,x
							bvc cmd_done
.memblock "Command: MSC [modificator set const]"
exec_MSC:					tay								// save constant parameter index
							txa								// build the modificator route
							clc
							adc #route_CST
							sta route_mod,x					// set up modificator route
							lda _params_c1,y					// set up the constants
							sta const_l,x
							lda _params_c0,y
							sta const_h,x
							// unset FX using KMR, so this route is not altered this tock anymore
.memblock "Command: KMR [keep modificator running]"
exec_KMR:					lda #$80						// override FX as undefined:
							sta ins_fx,x					// → should leave mod route untouched
							bmi cmd_doneA80
.memblock "Command: VOL|DEMOMARK"
exec_VOL:					sta driver_vars1-1
							and #$0f
							sta gain
							bpl cmd_done

.memblock "Command: SPD [Speed: groove table index]"
exec_SPD:					tay
							sty spd_tbl_index
							dey
							sty spd_tbl_start
		cmd_done:			lda #$80
		cmd_doneA80:		sta nxt_cmd,x
							jmp play_engines
