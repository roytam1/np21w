
#ifndef SCRNCALL
#define	SCRNCALL
#endif

enum {
	SURFACE_WIDTH		= 1024,
	SURFACE_HEIGHT		= 800,
	SURFACE_SIZE		= (SURFACE_WIDTH * SURFACE_HEIGHT),

	START_PALORG		= 0x0a,
	START_PAL			= 0x10
};


#ifdef __cplusplus
extern "C" {
#endif

extern	UINT8	renewal_line[SURFACE_HEIGHT];
extern	UINT8	np2_tram[SURFACE_SIZE];
extern	UINT8	np2_vram[2][SURFACE_SIZE];

void scrndraw_initialize(void);
BOOL scrndraw_scanline_begin(void);
void scrndraw_scanline_capture(UINT y);
void scrndraw_scanline_end(void);
void scrndraw_scanline_release(void);
void scrndraw_changepalette(void);
UINT8 scrndraw_draw(UINT8 update);
void scrndraw_redraw(void);
void scrndraw_updateallline(void);

#ifdef __cplusplus
}
#endif

