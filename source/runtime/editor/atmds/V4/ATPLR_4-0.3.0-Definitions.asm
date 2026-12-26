//	===============================================================================================
//	Definition file for AcidTracker 4's basic player
//	===============================================================================================
//
//	SIDLabels:
//
#importonce
		.label 	SID_fl	=	$d400
		.label 	SID_fh	=	$d401
		.label 	SID_pl	=	$d402
		.label 	SID_ph	=	$d403
		.label 	SID_ct	=	$d404
		.label 	SID_ad	=	$d405
		.label 	SID_sr	=	$d406
		.label 	SID_ffl	=	$d415
		.label 	SID_ffh	=	$d416
		.label 	SID_rf	=	$d417
		.label 	SID_mv	=	$d418

	.const editor_data_start = $2800
	.segmentdef Editor_Data [start=editor_data_start, allowOverlap]
//
//	Voice Engine Kontrollwerte:
//	---------------------------
	//	->	Bits, welche Aktionen nötig sind
		.const E_read_order		=	%10000000
		.const E_init_sequence	=	%01000000
		.const E_interpret		=	%00100000
		.const E_read_sequence	=	%00010000
		.const E_finish_init	=	%00001000

	//	->	Kommandofestlegungen: diese Kommandos stehen bisher fest, die IDs können noch wechseln.
		.label cmd_AD			=	0
		.label cmd_SR			=	3
		.label cmd_ADSR			=	6
		.label cmd_ARP			=	9
		.label cmd_MFX			=	12
		.label cmd_MSC			=	15
		// globale Kommandos:
		.label cmd_VOL			=	18
		.label cmd_SPD			=	21

	//	->	Bits je Instrument, die besagen, welche Aktivitäten aktiv sind.
		.label HR_BIT			= %10000000
		.label IR_BIT			= %10000000
		.label OR_BIT			= %01000000
		.label FX_RST			= %00100000
		.label XX_RST			= %00010000
	//	->	Sequence Interpretation: leading Bits:
		.label SEQ_NoHR			= %10000000
		.label SEQ_CMD			= %01000000
		.label SEQ_NoFRQ		= %00100000

//
//	Player-Variablen:
//	- die ursprüngliche Idee der unterschiedlichen Zuordnung der Variablen durch PreProcessor bzw.
//	  Javascript ist im Grunde genommen viel zu verkomplizierender Zucker.
//	- die Grundanforderung an einen Driver ist, in sich geschlossen zu sein und die minimale Menge
//	  an Zeropage zu nutzen.  Dabei bleiben wir:
//		- 2 zp's direkt benachbart - NO SHADOWING - do it yourself!
//		- Player-Variablen nach Bedarf, Anordnung aligned …

//
//	Illegale Opcodes:
//	Der Driver gewinnt ein paar Zyklen durch die Nutzung stabiler illegaler Opcodes an
//	verschiedenen Stellen.  Folgende Befehle sind "gern genutzt:"
//
//		$cb: SBX #imm		X:= (A & X)-imm, C=wie nach cpx #imm
//		$6b: ARR #imm		A:= (A & imm)>>1, C:=A(0)[7]
//		$4b: ASR #imm 		A:= (A & imm)>>1, C:=A(0)[0]
//		$80: DOP #imm 		NOP fetching 2nd byte before progressing
//		$0c: TOP abs		NOP fetching full address before progressing
//
// Für die Prüfung, welche "illegals" verwendet wurden, muss für jeden "gefundenen" op
// ein Pseudo-Kommando angelegt werden, damit der Assembler zum Nächsten "springt".
// .pseudocommand dop {	.byte $80	}
// .pseudocommand top {	.byte $0c	}
// .pseudocommand sbx imm {.byte $cb, imm.getValue()	}
// .print "illegals as .pseudocommand: 'sbx'"

.print "no illegals were '.pseudocommand'ed."
