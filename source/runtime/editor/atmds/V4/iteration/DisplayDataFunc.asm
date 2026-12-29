#importonce
/**
 *	Eine neue Idee … wir haben da einen "RunnablePlayer".
 *	Aber es fehlt die Analyseschicht abseits der Rasterzeit-
 *	und init-Daten-Anzeige.
 *	Der RunnablePlayer wurde soeben um eine `DisplayDataFunc`
 *	ergänzt.  Ist diese < $200, so wird sie als ungesetzt
 *	interpretiert.  Ansonsten wird die Funktion nach dem Play-
 *	call und der Rasterzeitanzeige aufgerufen.
 */
#define HAS_DISPLAY_DATA_FUNC
.segment DisplayDriverDataFunc [start=$0c00,max=$0e40]
DisplayDataFunc:
	// order display: Zeile $0478
					ldx #stx-otx-1
				!:	lda otx,x
					sta $0478,x
					dex
					bpl !-
					lda #<$478+7
					ldx #>$478+7
					jsr init_hexout
	// vergleiche aktuelle order-pos vs. start - KEINE MULTIPAGE-ORDERS erlaubt!
					// lda ord_ptr+1
					// cmp obase+1
					// bne order_more_than_one_page
					lda ord_ptr
					sbc obase
					sta curO
					tax
					sbx #(40-7)/6			// how many o-pos before current?
					bpl all_order_entries
				!:	jsr out_space			// negative means empty elements
					jsr out_A				// until zero
					jsr out_A
					inx
					bne !-
	all_order_entries:
					clc
					lda curO: #0
					adc #(40-7)/6
					sta lstO
				!:	lda obase: _song,x
					jsr hexout
					inx
					cpx lstO: #0
					bcc !-

					dec $d021
					// Highlight current entry
					lda $0478 + 6 + (40-7)/2
					eor #$80
					sta $0478 + 6 + (40-7)/2
					lda $0478 + 7 + (40-7)/2
					eor #$80
					sta $0478 + 7 + (40-7)/2

					inc $d021
					rts

init_hexout:		sta HO
					stx HO+1
					rts
hexout:				tay
					lsr
					lsr
					lsr
					lsr
					jsr hexout_one
					tya
					and #$0f
					jsr hexout_one
	out_space:		lda #$20
					bne out_A
	hexout_one:		cmp #$0a
					bcc !+
					sbc #$09
					bcs out_A
				!:	ora #$30
	out_A:			sta HO: $0478
					inc HO
					bne !+
					inc HO+1
				!:	rts
.encoding "screencode_mixed"
otx: .text "order: "
stx:
loop:	.word 0
