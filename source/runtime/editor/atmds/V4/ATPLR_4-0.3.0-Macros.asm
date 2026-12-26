//	===============================================================================================
//	Definition file for AcidTracker 4's basic player - MACROS
//	===============================================================================================
#importonce
//
//	Frequenztabelle: wie war die nochmal zu berechnen?
//	==================================================
//	- zuerst werden die Noten-Nummern definiert => linear von 0 bis ..($5f); C0 = 0
//	- dann die Notenfrequenz anhand der Rechenformel festlegen:
//		"die Frequenz verdoppelt sich jede Oktave"
//	   ... C0 = 0, A4 = 57, A4-C4 = 9	=>		(	( 57 - 9 ) / 12 ) - 4 = 0
//	NotenFrequenz = BasisFrequenz_von_A4_in_Hz * 2^( ( ( NotenNummer - 9 ) / 12 ) - 4 )
//	- schlussendlich sollte die NotenFrequenz mit der Taktfrequenz, mit der ja der SID seine Werte
//	  fortschreibt, synchronisiert werden
//		SIDfreq = NotenFrequenz * 256^3 / ClockFreq
//				= (BasisFrequenz_von_A4_in_Hz * 256^3 / ClockFreq )
//				  * 2^( ( ( NotenNummer - 9 ) / 12 ) - 4 )
//
//	===============================================================================================
//
//	Player-Variablen:
//	=================
//	-	ich habe es so eingerichtet, dass die Player-Variablen anhand der "erübrigbaren" Zeropage-
//		Adressen automatisiert angelegt werden.
//	-	bei einigen Operationen gibt es entsprechend bedingte Assembly, je nachdem, ob etwas in der
//		Zeropage liegend einfacher behandelt werden kann.  Beispielsweise iny:sty zp,x ist eine
//		sehr gute Player-Optimierung für Positionszeiger/Indices.  Diese werden auch zuerst in der
//		Zeropage angelegt, sofern genügend Platz geliefert wird
//	-	Minimum sind natürlich 2 aneinander liegende ZP-Adressen - darunter geht es nicht!
//
.pseudocommand styx trg {
	.errorif ( trg.getType() != AT_ABSOLUTEX ), "styx needs to be abs,X"
	.if ( trg.getValue() < $100 ) {
			sty <trg.getValue(),x
	} else {
			tya
			sta trg
	}
}
.function calcFrq( id, A4 ) {	// this calc makes C-0 == FrqID( 0 ), but allows for negative IDs
	.return A4 * pow( 2.0, ( (id - 9.0) / 12.0 ) - 4.0 )
}
.function generateFrqCache( SIDfreq, frequencies )
{
	// Zuerst: bestimme die höchste darstellbare Note
	.var max_note = ceil( (log( 65535/SIDfreq ) / log( 2 ) + 4 ) * 12.0 ) + 9.0
	.print "calcFreq max_note: " + max_note + ", freq = " + calcFrq( max_note, SIDfreq )
	// nun: haben wir die Basis und können so viele Werte erstellen
	.var c = List()
	.for( var i=0; i<frequencies; i++ ) {
		.eval c.add( calcFrq( max_note-frequencies+i, SIDfreq ) )
	}
	.return c
}
.macro produce_assembler_constants( current_version, A4_in_Hz, pal_ntsc, zp_start, zp_amount, id_str )
{
	.const @player_ID_string			= id_str
	.const @version						= "ATplayer 4." + current_version
	.const @verFloat					= current_version
	.var clk 							= 985248.0
	.if (pal_ntsc != "PAL") .eval clk 	= 1022727.0
	.const SIDfreq = A4_in_Hz * pow( 256, 3 ) / clk
	.var @FreqTablesCount 				= 0			//Bei jedem Pass zurücksetzen,
	.var @FreqTableCache 				= List()
	.if ( current_version < 0.3 ) {
		// Fülle den Cache von C-0 bis der SID gesprengt wird.  Die erste Sprengung wird als $ffff ge-
		// speichert und damit eine Abbruchbedingung geschaffen (Und etwas, was ein Player nutzen kann).
		.var note = -32
		.var SID_Note_Frequency = note
		.while ( SID_Note_Frequency < 65535.0 ) {
			.eval SID_Note_Frequency = SIDfreq * pow( 2.0, ( (note - 9.0) / 12.0 ) - 4.0 )
			.if (SID_Note_Frequency > 65535.0 ) .eval SID_Note_Frequency = 65535.0
				else 							.eval note++
			.eval FreqTableCache.add( SID_Note_Frequency )
		}
	} else {
		.eval FreqTableCache = generateFrqCache( SIDfreq, 128 )
	}
	.print "SID frequency table calculation: created " + FreqTableCache.size() + " entries."
	.eval FreqTableCache.lock()

	.errorif ( zp_amount < 2 ), "AcidTrackPlayer 4 braucht mindestens 2 Zeropage-Adressen!"
	.errorif ( zp_start + zp_amount > $100 ), "Alle Zeropage-Adressen sollten < $0100 sein!"
	// Deklariere die Zeropage Adressen und Variablen:
	.const	@ZP = zp_start
	.const	@zpCount 	=	zp_amount
	.const	@zpVars  	=	zp_amount - 2
}
.macro produce_assembler_variables_first()
{	// Zero Page - mindestens 2, unshadowed - do it yourself!
	.label @pointer 				= ZP
	.label @ptr_lo					= pointer
	.label @ptr_hi					= pointer + 1
    .var   @cur 					= *
    // current transport state / track globals
	.label @ctrl 					= cur++
	.label @gate 					= cur++
	.label @reset 					= cur++
	.label @tocks 					= cur++
	.label @cache_state 			= cur++
	.label @ord_pos 				= cur++
	.label @ord_trp 				= cur++
	.eval cur += 21
	.label @seq_dur					= cur++
	.label @seq_insbase 			= cur++
	.label @seq_cmdbase 			= cur++
	.label @seq_frqbase 			= cur++
	.label @seq_pos 				= cur++
	.label @nxt_byte1 				= cur++
	.label @nxt_cmd 				= cur++
	.eval cur += 21
    // dies sind die Ergebnisvariablen der 3 Main-Generatoren je Spur - hieraus werden
    // Routing-Offsets berechnet!
    .label @RDVB                     = cur
	.label @at_offs					= cur++
	.label @tg_vall					= cur++
	.label @tg_valh					= cur++
	.label @cum_lo					= cur++
	.label @cum_hi					= cur++
	.label @const_l				    = cur++
	.label @const_h				    = cur++
	.eval cur += 21
	.label @st_vall					= cur++
	.label @st_valh					= cur++
	.label @st_cnt					= cur++
	.label @st_pos					= cur++
	.label @route_mod				= cur++
	.label @route_frqId				= cur++
	.label @route_frq				= cur++
	.eval cur += 21
    .label @stb_lo = cur++
    .label @stb_hi = cur++

	.label @ins						= cur++
	.label @ins_p0					= cur++
	.label @ins_p1					= cur++
	.label @ins_ti					= cur++
	.label @ins_fx					= cur++
	.label @ins_xi					= cur++
	.label @evt_dur 				= cur++
	.eval cur += 21
	.label @frq_id					= cur++
	.label @last_frqid				= cur++
	.label @ct_frqid				= cur++
	.label @tg_id					= cur++
	.label @tg_delay				= cur++
	.label @tg_cnt					= cur++
	.label @tg_dir					= cur++
	.eval cur += 21
    .label @stb_delay = cur++
    .label @stb_pos = cur++
    .const @dataCount = cur - ctrl

    // Berechnung der Routing-Offsets:
    .const @route_ARP = at_offs - RDVB
    .const @route_STE = st_vall - RDVB
    .const @route_TRI = tg_vall - RDVB
    .const @route_CUM = cum_lo - RDVB
    .const @route_CON = const_l - RDVB
    .const @route_STB = stb_lo - RDVB
    .const @st_cnt_routed = route_STE + (st_cnt - st_vall)
    .const @st_pos_routed = route_STE + (st_pos - st_vall)
}
.macro produce_assembler_variables_second() {
	.const base = *
    .var cur = base
	.label @tg_addl					= cur++
	.label @tg_addh					= cur++
	.label @cum_in					= cur++
	.label @at_pos					= cur++
	.label @at_delay				= cur++
	.label @ct_pos					= cur++
	.label @ct_delay				= cur++
    // finally, update pc to jump over those variables.
	.const block2size				= (cur + 21) - base
    .fill block2size, 0
}
.macro InsertFreqTable()
{
	.var m = *
	.var l = FreqTableCache.size()
	.if ( (l > 0) && (FreqTablesCount < 2) && ( (<m) < <(1-l) ) ) {
		.print "inserting SID frequency table " + List().add("low","high").get(FreqTablesCount) + " @$" + toHexString( m )
		.if ( FreqTablesCount > 0 )	{@_frq_hi: .fill FreqTableCache.size(), >( FreqTableCache.get( i ) )}
		else 						{@_frq_lo: .fill FreqTableCache.size(), <( FreqTableCache.get( i ) )}
		.eval FreqTablesCount++
	}
}
//	===============================================================================================
