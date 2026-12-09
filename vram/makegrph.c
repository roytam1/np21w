#include	"compiler.h"
#include	"cpucore.h"
#include	"pccore.h"
#include	"iocore.h"
#include	"vram.h"
#include	"scrndraw.h"
#include	"dispsync.h"
#include	"makegrph.h"
#include	"makegrph.mcr"
#include	"maketext.h"


typedef struct {
	UINT32	*vm;
	UINT	liney;
//	UINT	pitch;
	UINT	lr;
} _MKGRPH, *MKGRPH;


#if (!defined(MEMOPTIMIZE)) || (MEMOPTIMIZE == 0)

	UINT32	grph_table[4*256*2];

void makegrph_initialize(void) {

	int		i, j;
	UINT8	bit;
	UINT32	tmp;

	tmp = 0;
	for (i=0; i<256; i++) {
#if defined(BYTESEX_LITTLE)
		for (bit=1; bit<0x10; bit<<=1)
#else
		for (bit=8; bit; bit>>=1)
#endif
		{
			tmp <<= 8;
			if (i & bit) {
				tmp++;
			}
		}
		for (j=0; j<4; j++, tmp<<=1) {
			grph_table[j*512+i*2+1] = tmp;
		}
#if defined(BYTESEX_LITTLE)
		for (; bit; bit<<=1)
#else
		for (bit=0x80; bit & 0xf0; bit>>=1)
#endif
		{
			tmp <<= 8;
			if (i & bit) {
				tmp++;
			}
		}
		for (j=0; j<4; j++, tmp<<=1) {
			grph_table[j*512+i*2+0] = tmp;
		}
	}
}

#elif (MEMOPTIMIZE == 1)

	UINT32	grph_table1[256*2];

void makegrph_initialize(void) {

	int		i;
	UINT8	bit;
	UINT32	tmp;

	tmp = 0;
	for (i=0; i<256; i++) {
#if defined(BYTESEX_LITTLE)
		for (bit=1; bit<0x10; bit<<=1)
#else
		for (bit=8; bit; bit>>=1)
#endif
		{
			tmp <<= 8;
			if (i & bit) {
				tmp++;
			}
		}
		grph_table1[i*2+1] = tmp;
#if defined(BYTESEX_LITTLE)
		for (; bit; bit<<=1)
#else
		for (bit=0x80; bit & 0xf0; bit>>=1)
#endif
		{
			tmp <<= 8;
			if (i & bit) {
				tmp++;
			}
		}
		grph_table1[i*2+0] = tmp;
	}
}

#else

	UINT32	grph_table0[16];

void makegrph_initialize(void) {

	int		i;
	UINT8	bit;
	UINT32	tmp;

	tmp = 0;
	for (i=0; i<16; i++) {
#if defined(BYTESEX_LITTLE)
		for (bit=1; bit<0x10; bit<<=1)
#else
		for (bit=8; bit; bit>>=1)
#endif
		{
			tmp <<= 8;
			if (i & bit) {
				tmp++;
			}
		}
		grph_table0[i] = tmp;
	}
}
#endif


static BOOL grphput_indirty0(MKGRPH mkgrph, int gpos) {

	_MKGRPH	mg;
	UINT	vad;
	UINT	remain;
	UINT	pitch;
	UINT	mul;
	UINT	vc;
	UINT32	*p;
	UINT32	*pterm;

	mg = *mkgrph;
	vad = LOADINTELWORD(gdc.s.para + GDC_SCROLL + gpos + 0);
	vad = LOW15(vad << 1);
	remain = LOADINTELWORD(gdc.s.para + GDC_SCROLL + gpos + 2);
	pitch = gdc.s.para[GDC_PITCH];
	if (!(remain & (1 << 14))) {
		pitch <<= 1;
	}
	pitch &= 0xfe;
	remain = LOW14(remain) >> 4;
	mul = mg.lr;
	while(1) {
		if ((!(mg.liney & 1)) || (!(gdc.mode1 & 0x10))) {
			vc = vad;
			p = mg.vm;
			pterm = p + (TEXTXMAX * 2);
			do {
				if (vramupdate[vc] & 1) {
					renewal_line[mg.liney] |= 1;
					GRPHDATASET(p, vc);
				}
				vc = LOW15(vc + 1);
				p += 2;
			} while(p < pterm);
		}
		mg.liney++;
		if (mg.liney >= dsync.grphymax) {
			return(TRUE);
		}
		mg.vm += TEXTXMAX *2;
		remain--;
		if (!remain) {
			break;
		}
		mul--;
		if (!mul) {
			mul = mg.lr;
			vad = LOW15(vad + pitch);
		}
	}
	mkgrph->vm = mg.vm;
	mkgrph->liney = mg.liney;
	return(FALSE);
}

static BOOL grphput_indirty1(MKGRPH mkgrph, int gpos) {

	_MKGRPH	mg;
	UINT	vad;
	UINT	remain;
	UINT	pitch;
	UINT	mul;
	UINT	vc;
	UINT32	*p;
	UINT32	*pterm;

	mg = *mkgrph;
	vad = LOADINTELWORD(gdc.s.para + GDC_SCROLL + gpos + 0);
	vad = LOW15(vad << 1);
	remain = LOADINTELWORD(gdc.s.para + GDC_SCROLL + gpos + 2);
	pitch = gdc.s.para[GDC_PITCH];
	if (!(remain & (1 << 14))) {
		pitch <<= 1;
	}
	pitch &= 0xfe;
	remain = LOW14(remain) >> 4;
	mul = mg.lr;
	while(1) {
		if ((!(mg.liney & 1)) || (!(gdc.mode1 & 0x10))) {
			vc = vad;
			p = mg.vm;
			pterm = p + (TEXTXMAX * 2);
			do {
				if (vramupdate[vc] & 2) {
					renewal_line[mg.liney] |= 2;
					GRPHDATASET(p, vc + VRAM_STEP);
				}
				vc = LOW15(vc + 1);
				p += 2;
			} while(p < pterm);
		}
		mg.liney++;
		if (mg.liney >= dsync.grphymax) {
			return(TRUE);
		}
		mg.vm += TEXTXMAX *2;
		remain--;
		if (!remain) {
			break;
		}
		mul--;
		if (!mul) {
			mul = mg.lr;
			vad = LOW15(vad + pitch);
		}
	}
	mkgrph->vm = mg.vm;
	mkgrph->liney = mg.liney;
	return(FALSE);
}

static BOOL grphput_all0(MKGRPH mkgrph, int gpos) {

	_MKGRPH	mg;
	UINT	vad;
	UINT	remain;
	UINT	pitch;
	UINT	mul;
	UINT	vc;
	UINT32	*p;
	UINT32	*pterm;

	mg = *mkgrph;
	vad = LOADINTELWORD(gdc.s.para + GDC_SCROLL + gpos + 0);
	vad = LOW15(vad << 1);
	remain = LOADINTELWORD(gdc.s.para + GDC_SCROLL + gpos + 2);
	pitch = gdc.s.para[GDC_PITCH];
	if (!(remain & (1 << 14))) {
		pitch <<= 1;
	}
	pitch &= 0xfe;
	remain = LOW14(remain) >> 4;
	mul = mg.lr;
	while(1) {
		if ((!(mg.liney & 1)) || (!(gdc.mode1 & 0x10))) {
			vc = vad;
			p = mg.vm;
			pterm = p + (TEXTXMAX * 2);
			do {
				GRPHDATASET(p, vc);
				vc = LOW15(vc + 1);
				p += 2;
			} while(p < pterm);
		}
		renewal_line[mg.liney] |= 1;
		mg.liney++;
		if (mg.liney >= dsync.grphymax) {
			return(TRUE);
		}
		mg.vm += TEXTXMAX *2;
		remain--;
		if (!remain) {
			break;
		}
		mul--;
		if (!mul) {
			mul = mg.lr;
			vad = LOW15(vad + pitch);
		}
	}
	mkgrph->vm = mg.vm;
	mkgrph->liney = mg.liney;
	return(FALSE);
}

static BOOL grphput_all1(MKGRPH mkgrph, int gpos) {

	_MKGRPH	mg;
	UINT	vad;
	UINT	remain;
	UINT	pitch;
	UINT	mul;
	UINT	vc;
	UINT32	*p;
	UINT32	*pterm;

	mg = *mkgrph;
	vad = LOADINTELWORD(gdc.s.para + GDC_SCROLL + gpos + 0);
	vad = LOW15(vad << 1);
	remain = LOADINTELWORD(gdc.s.para + GDC_SCROLL + gpos + 2);
	pitch = gdc.s.para[GDC_PITCH];
	if (!(remain & (1 << 14))) {
		pitch <<= 1;
	}
	pitch &= 0xfe;
	remain = LOW14(remain) >> 4;
	mul = mg.lr;
	while(1) {
		if ((!(mg.liney & 1)) || (!(gdc.mode1 & 0x10))) {
			vc = vad;
			p = mg.vm;
			pterm = p + (TEXTXMAX * 2);
			do {
				GRPHDATASET(p, vc + VRAM_STEP);
				vc = LOW15(vc + 1);
				p += 2;
			} while(p < pterm);
		}
		renewal_line[mg.liney] |= 2;
		mg.liney++;
		if (mg.liney >= dsync.grphymax) {
			return(TRUE);
		}
		mg.vm += TEXTXMAX *2;
		remain--;
		if (!remain) {
			break;
		}
		mul--;
		if (!mul) {
			mul = mg.lr;
			vad = LOW15(vad + pitch);
		}
	}
	mkgrph->vm = mg.vm;
	mkgrph->liney = mg.liney;
	return(FALSE);
}

void VRAMCALL makegrph(int page, int alldraw) {

	_MKGRPH	mg;
	int		i;

//	mg.pitch = gdc.s.para[GDC_PITCH];
//	if (!(gdc.clock & 0x80)) {
//		mg.pitch <<= 1;
//	}
//	mg.pitch &= 0xfe;
	mg.lr = (gdc.s.para[GDC_CSRFORM] & 0x1f) + 1;
	mg.liney = dsync.grph_vbp;

	if (!page) {
		mg.vm = (UINT32 *)(np2_vram[0] + dsync.grphvad);
		if (!alldraw) {
			while(1) {
				if (grphput_indirty0(&mg, 0)) {
					break;
				}
				if (grphput_indirty0(&mg, 4)) {
					break;
				}
				if (np2cfg.uPD72020) {
					continue;
				}
				if (grphput_indirty0(&mg, 8)) {
					break;
				}
				if (grphput_indirty0(&mg, 12)) {
					break;
				}
			}
		}
		else {
			while(1) {
				if (grphput_all0(&mg, 0)) {
					break;
				}
				if (grphput_all0(&mg, 4)) {
					break;
				}
				if (np2cfg.uPD72020) {
					continue;
				}
				if (grphput_all0(&mg, 8)) {
					break;
				}
				if (grphput_all0(&mg, 12)) {
					break;
				}
			}
		}
		for (i=0; i<0x8000; i+=4) {
			*(UINT32 *)(vramupdate + i) &= ~0x01010101;
		}
	}
	else {
		mg.vm = (UINT32 *)(np2_vram[1] + dsync.grphvad);
		if (!alldraw) {
			while(1) {
				if (grphput_indirty1(&mg, 0)) {
					break;
				}
				if (grphput_indirty1(&mg, 4)) {
					break;
				}
				if (np2cfg.uPD72020) {
					continue;
				}
				if (grphput_indirty1(&mg, 8)) {
					break;
				}
				if (grphput_indirty1(&mg, 12)) {
					break;
				}
			}
		}
		else {
			while(1) {
				if (grphput_all1(&mg, 0)) {
					break;
				}
				if (grphput_all1(&mg, 4)) {
					break;
				}
				if (np2cfg.uPD72020) {
					continue;
				}
				if (grphput_all1(&mg, 8)) {
					break;
				}
				if (grphput_all1(&mg, 12)) {
					break;
				}
			}
		}
		for (i=0; i<0x8000; i+=4) {
			*(UINT32 *)(vramupdate + i) &= ~0x02020202;
		}
	}
}



/*
 * Real Scanlines: 指定した時点のGDCスクロール設定とVRAMから1ラインだけ生成する。
 * 従来のmakegrph()とvramupdate[]には触れない（通常描画への影響を避ける）。
 * 現段階では640x400系の通常16色プレーン表示で使用する。
 */
void makegrph_scanline(int page, UINT y, UINT8 *dst) {
	UINT line, top, lr, i, pos, vad, remain, pitch, delta, vc;
	UINT32 *p;

	ZeroMemory(dst, SURFACE_WIDTH);
	top = dsync.grph_vbp;
	if ((y < top) || (y >= dsync.grphymax)) {
		return;
	}
	line = top;
	lr = (gdc.s.para[GDC_CSRFORM] & 0x1f) + 1;
	/* uPD72020ではスクロール領域0,1だけを反復する。 */
	for (i = 0; (i < 512) && (line < dsync.grphymax); i++) {
		pos = (i & (np2cfg.uPD72020 ? 1 : 3)) * 4;
		vad = LOW15(LOADINTELWORD(gdc.s.para + GDC_SCROLL + pos) << 1);
		remain = LOADINTELWORD(gdc.s.para + GDC_SCROLL + pos + 2);
		pitch = gdc.s.para[GDC_PITCH];
		if (!(remain & (1 << 14))) {
			pitch <<= 1;
		}
		pitch &= 0xfe;
		remain = LOW14(remain) >> 4;
		if (!remain || remain > (dsync.grphymax - line)) {
			remain = dsync.grphymax - line;
		}
		if (y < line + remain) {
			delta = y - line;
			vad = LOW15(vad + (delta / lr) * pitch);
			vc = vad + (page ? VRAM_STEP : 0);
			p = (UINT32 *)dst;
			for (i = 0; i < TEXTXMAX; i++) {
				GRPHDATASET(p, vc);
				vc = (vc & ~0x7fff) | LOW15((vc & 0x7fff) + 1);
				p += 2;
			}
			return;
		}
		line += remain;
	}
}
