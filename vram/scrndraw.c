#include	"compiler.h"
#include	"scrnmng.h"
#include	"pccore.h"
#include	"iocore.h"
#include	"scrndraw.h"
#include	"sdraw.h"
#include	"dispsync.h"
#include	"palettes.h"
#include	"makegrph.h"
#include	"maketext.h"
#ifdef SUPPORT_WAB
#include	"wab/wab.h"
#endif


	UINT8	renewal_line[SURFACE_HEIGHT];
	UINT8	np2_tram[SURFACE_SIZE];
	UINT8	np2_vram[2][SURFACE_SIZE];
	UINT8	redrawpending = 0;

/* このバッファはReal Scanlinesが有効な場合にだけ確保する。 */
static UINT8 *scanline_vram = NULL;
static UINT8 *scanline_tram = NULL;
static UINT8 scanline_ready = 0;

BOOL scrndraw_scanline_begin(void) {
	if (!scanline_vram) {
		scanline_vram = (UINT8 *)_MALLOC(SURFACE_SIZE, "real scanlines");
		if (!scanline_vram) {
			return(FALSE);
		}
	}
	if (!scanline_tram) {
		scanline_tram = (UINT8 *)_MALLOC(SURFACE_SIZE, "real scanlines text");
		if (!scanline_tram) {
			scrndraw_scanline_release();
			return(FALSE);
		}
	}
	ZeroMemory(scanline_vram, SURFACE_SIZE);
	ZeroMemory(scanline_tram, SURFACE_SIZE);
	maketext_scanline_begin();
	scanline_ready = 0;
	return(TRUE);
}

void scrndraw_scanline_capture(UINT y) {
	if (!scanline_vram || y >= SURFACE_HEIGHT) {
		return;
	}
	if (scanline_tram) {
		maketext_scanline_capture(y, scanline_tram + y * SURFACE_WIDTH);
	}
	if ((gdcs.grphdisp & GDCSCRN_ENABLE) && (gdc.mode1 & 0x80)) {
		UINT8 *dst = scanline_vram + y * SURFACE_WIDTH;
		makegrph_scanline(gdcs.disp, y, dst);
		if ((gdc.mode1 & 0x02) && (gdcs.textdisp & GDCSCRN_ENABLE)) {
			maketext_scanline_mono(y, dst);
		}
	}
	renewal_line[y] |= 0x80;
}

void scrndraw_scanline_end(void) {
	if (scanline_vram) {
		scanline_ready = 1;
	}
}

void scrndraw_scanline_release(void) {
	if (scanline_vram) {
		scanline_ready = 0;
		_MFREE(scanline_vram);
		scanline_vram = NULL;
	}
	if (scanline_tram) {
		_MFREE(scanline_tram);
		scanline_tram = NULL;
	}
}



static void updateallline(UINT32 update) {

	UINT	i;

	for (i=0; i<SURFACE_HEIGHT; i+=4) {
		*(UINT32 *)(renewal_line + i) |= update;
	}
}

void scrndraw_updateallline(void) {
	redrawpending = 1;
}

// ----

void scrndraw_initialize(void) {

	scrndraw_scanline_release();

	ZeroMemory(np2_tram, sizeof(np2_tram));
	ZeroMemory(np2_vram, sizeof(np2_vram));
	updateallline(0x80808080);
	scrnmng_allflash();
}

void scrndraw_changepalette(void) {

#if defined(SUPPORT_8BPP)
	if (scrnmng_getbpp() == 8) {
		scrnmng_palchanged();
		return;
	}
#endif
	updateallline(0x80808080);
}

static UINT8 rasterdraw(SDRAWFN sdrawfn, SDRAW sdraw, int maxy) {

	RGB32		pal[16];
	SINT32		clk;
	PAL1EVENT	*event;
	PAL1EVENT	*eventterm;
	int			nextupdate;
	int			y;

	//TRACEOUT(("rasterdraw: maxy = %d", maxy));
	CopyMemory(pal, palevent.pal, sizeof(pal));
	clk = maxy - 2;
	clk += np2cfg.realpal;
	clk -= 32;
	clk *= gdc.rasterclock;
	event = palevent.event;
	eventterm = event + palevent.events;
	nextupdate = 0;
	for (y=2; y<maxy; y+=2) {
		if (event >= eventterm) {
			break;
		}
		// お弁当はあった？
		if (clk < event->clock) {
			if (!(np2cfg.LCD_MODE & 1)) {
				pal_makeanalog(pal, 0xffff);
			}
			else {
				pal_makeanalog_lcd(pal, 0xffff);
			}
			if (np2cfg.skipline) {
				np2_pal32[0].d = np2_pal32[NP2PAL_SKIP].d;
#if defined(SUPPORT_16BPP)
				np2_pal16[0] = np2_pal16[NP2PAL_SKIP];
#endif
			}
			(*sdrawfn)(sdraw, y);
			nextupdate = y;
			// お弁当を食べる
			while(clk < event->clock) {
				((UINT8 *)pal)[event->color] = event->value;
				event++;
				if (event >= eventterm) {
					break;
				}
			}
		}
		clk -= 2 * gdc.rasterclock;
	}
	if (nextupdate < maxy) {
		if (!(np2cfg.LCD_MODE & 1)) {
			pal_makeanalog(pal, 0xffff);
		}
		else {
			pal_makeanalog_lcd(pal, 0xffff);
		}
		if (np2cfg.skipline) {
			np2_pal32[0].d = np2_pal32[NP2PAL_SKIP].d;
#if defined(SUPPORT_16BPP)
			np2_pal16[0] = np2_pal16[NP2PAL_SKIP];
#endif
		}
		(*sdrawfn)(sdraw, maxy);
	}
	if (palevent.vsyncpal) {
		return(2);
	}
	else if (nextupdate) {
		for (y=0; y<nextupdate; y+=2) {
			*(UINT16 *)(renewal_line + y) |= 0x8080;
		}
		return(1);
	}
	else {
		return(0);
	}
}

UINT8 scrndraw_draw(UINT8 redraw) {

	UINT8		ret;
const SCRNSURF	*surf;
const SDRAWFN	*sdrawfn;
	_SDRAW		sdraw;
	UINT8		bit;
	int			i;
	int			height;
	

	if (redraw || redrawpending) {
		updateallline(0x80808080);
		redrawpending = 0;
	}
#if defined(SUPPORT_IA32_HAXM)
	gdcs.grphdisp |= GDCSCRN_ALLDRAW2;
#endif
#if defined(SUPPORT_IA32_WHPX)
	gdcs.grphdisp |= GDCSCRN_ALLDRAW2;
#endif

	ret = 0;
#ifdef SUPPORT_WAB
	if(np2wab.relay & 0x3){
		np2wab_drawframe(); 
		if(!np2wabwnd.multiwindow){
			// XXX: ウィンドウアクセラレータ動作中は内蔵グラフィックを描画しない
			ret = 1;
			return(ret);
		}
	}
#endif
	surf = scrnmng_surflock();
	if (surf == NULL) {
		goto sddr_exit1;
	}
#if defined(SUPPORT_PC9821)
	if (gdc.analog & 2) {
		sdrawfn = sdraw_getproctblex(surf);
	}
	else
#endif
	sdrawfn = sdraw_getproctbl(surf);
	if (sdrawfn == NULL) {
		goto sddr_exit2;
	}
	
	bit = 0x00;
	if (gdc.mode1 & 0x80) {						// ver0.28
		if (gdcs.grphdisp & GDCSCRN_ENABLE) {
#if defined(SUPPORT_PC9821)
			if ((gdc.analog & 6) == 6) {
				bit |= 0x01;
			}
			else
#endif
			bit |= (1 << gdcs.disp);
		}
		if (gdcs.textdisp & GDCSCRN_ENABLE) {
			bit |= 4;
		}
		else if (gdc.mode1 & 2) {
			//bit = 0; // nothing to do
		}
	}
	bit |= 0x80;
	for (i=0; i<SURFACE_HEIGHT; i++) {
		sdraw.dirty[i] = renewal_line[i] & bit;
		if (sdraw.dirty[i]) {
			renewal_line[i] &= ~bit;
		}
	}
	height = surf->height;
	do {
#if defined(SUPPORT_PC9821)
		if (gdc.analog & 2) {
			break;
		}
#endif
#if defined(SUPPORT_CRT15KHZ)
		if (gdc.crt15khz & 2) {
			sdrawfn += 12;
			height >>= 1;
			break;
		}
#endif
		if (gdc.mode1 & 0x10) {
			sdrawfn += 4;
			if (np2cfg.skipline) {
				sdrawfn += 4;
			}
		}
	} while(0);
	switch(bit & 7) {
		case 1:								// grph1
			sdrawfn += 2;
			sdraw.src = scanline_ready ? scanline_vram : np2_vram[0];
			break;

		case 2:								// grph2
			sdrawfn += 2;
			sdraw.src = scanline_ready ? scanline_vram : np2_vram[1];
			break;

		case 4:								// text
			sdrawfn += 1;
			sdraw.src = scanline_ready ? scanline_tram : np2_tram;
			break;

		case 5:								// text + grph1
			sdrawfn += 3;
			sdraw.src = scanline_ready ? scanline_vram : np2_vram[0];
			sdraw.src2 = scanline_ready ? scanline_tram : np2_tram;
			break;

		case 6:								// text + grph2
			sdrawfn += 3;
			sdraw.src = scanline_ready ? scanline_vram : np2_vram[1];
			sdraw.src2 = scanline_ready ? scanline_tram : np2_tram;
			break;
	}
	sdraw.dst = surf->ptr;
	sdraw.width = surf->width;
	sdraw.xbytes = surf->xalign * surf->width;
	sdraw.y = 0;
	sdraw.xalign = surf->xalign;
	sdraw.yalign = surf->yalign;
	if ((gdc.mode1 & 0x02) || ((gdc.analog & 3) != 1) || (palevent.events >= PALEVENTMAX)) {
		(*(*sdrawfn))(&sdraw, height);
	}
	else {
		ret = rasterdraw(*sdrawfn, &sdraw, height);
	}

sddr_exit2:
	scrnmng_surfunlock(surf);

sddr_exit1:
	scanline_ready = 0;
	return(ret);
}

void scrndraw_redraw(void) {

	scrnmng_allflash();
	pal_change(1);
	dispsync_renewalmode();
	scrndraw_updateallline();
	pcstat.screenupdate = 1;
	//scrndraw_draw(1);
}

