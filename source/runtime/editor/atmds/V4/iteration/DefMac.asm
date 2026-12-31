#importonce
/**
 *  ATMDS-4-Iteration-4 - Definitions & Macros
 *  ==========================================
 *
 *  Definiert lediglich Konstanten … und die Macros.
 *	(teilw. als Labels, damit die Verfügbarkeit in RetroDebugger gewährleistet ist)
 *
 *	Legt den Frequenz-Cache beim ersten Durchlauf an, sodass ein "dump" problemlos ist
 */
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

/*
 *	Voice Engine Kontrollwerte:
 *	-------------------------*/
	//	->	Bits je Instrument, die besagen, welche Aktivitäten aktiv sind.
		.label HR_BIT			= %10000000
		.label IR_BIT			= %10000000
		.label OR_BIT			= %01000000
		.label FX_RST			= %00100000
		.label XX_RST			= %00010000

	//	->	Order Interpretation:	positive values are SequenceIDs,
	//								$FF is the LOP marker, in between are transpositions
		.label ORD_LOP			= $ff
		.label ORD_TRP_MIN		= $80
		.label ORD_TRP_MAX		= ORD_LOP-1
		.label TRP_MAX			= ( ( (ORD_TRP_MAX - ORD_TRP_MIN) / 2 )	) & $ff		// 3f
		.label ORD_TRP_CTR		= ( ORD_TRP_MAX - TRP_MAX				) & $ff		// bf
		.label TRP_MIN			= ( TRP_MAX - (ORD_TRP_MAX - ORD_TRP_MIN) ) & $ff	// c1
		.label ORD_TRP_ADD		= ( $100 + TRP_MAX - ORD_TRP_MAX ) & $ff			// 41

	//	->	Sequence Interpretation: leading Bits:
		.label SEQ_NoHR			= %10000000
		.label SEQ_CMD			= %01000000
		.label SEQ_NoFRQ		= %00100000
	//	->	Sequence Interpretation: packing
		.label INS_BANK			= %00100000
		.label DUR_BITS			= %00011111
		.label SEQ_CTD0			= %10111111		// seq: byte0 "content" (as cmd always means 2 bytes)
/*
 *	Funktionen zur Berechnung der erweiterten Frequenztabelle:
 *	--------------------------------------------------------*/
.function calcFrq( id, A4 ) {	// this calc makes C-0 == FrqID( 0 ), but allows for negative IDs
	.var SF = A4 * pow( 2.0, ( (id - 9.0) / 12.0 ) - 4.0 )
	.return ( SF > 65536 ? 65535 : SF )
}
.function generateFrqCache( SIDfreq, frequencies, startNote )
{
	.var c = List()
	.for ( var frqId = startNote; frqId < frequencies + startNote; frqId++ ) {
		.eval c.add( calcFrq( frqId, SIDfreq ) )
	}
	.return c
}

.macro InsertFreqTable()
{
	.var m = *
	.var l = FreqTableCache.size()
	.if ( (l > 0) && (FreqTablesInserted < 2) && ( (<m) < <(1-l) ) ) {
		.print "inserting SID frequency table " + List().add("low","high").get(FreqTablesInserted) + " @$" + toHexString( m )
		.if ( FreqTablesInserted > 0 )	{@_frq_hi: .fill FreqTableCache.size(), >( FreqTableCache.get( i ) )}
		else 						{@_frq_lo: .fill FreqTableCache.size(), <( FreqTableCache.get( i ) )}
		.eval FreqTablesInserted++
	}
}

/**
 *	dieser Code wird bei Inklusion assembliert:
 *	- Erstellung eines Frequenz-Caches als Konstante
 */
	.const A4_in_Hz						= 432.0
	.const clk 							= 985248.0	// for NTSC use 1022727.0
	.const SIDfreq 						= A4_in_Hz * pow( 256, 3 ) / clk
	.const FreqTableCache 				= generateFrqCache( SIDfreq, 128, -32 ).lock()
	.var FreqTablesInserted				= 0	// reset every time, so the macro can use it
	.print "SID frequency table calculation: minimum value = " + toHexString( FreqTableCache.get(0), 4 ) + ", max = " + toHexString( FreqTableCache.get(127), 4 )

#if DEFINE_COMMANDS
// Command-Defines (damit wird von vorn herein ein "weglassen können" eingeplant)
	#define _has_AD
	#define _has_SR
	#define _has_ADSR
	#define _has_ARP
	#define _has_FFX
	#define _has_NFX
	#define _has_OCI
	#define _has_MFX
	#define _has_OXI
	#define _has_MSC
	#define _has_KMR
	#define _has_VOL
	#define _has_SPD
#endif
