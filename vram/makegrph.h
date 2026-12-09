
enum {
	GRPHXMAX	= 80,
	GRPHYMAX	= 400
};


#ifdef __cplusplus
extern "C" {
#endif

void makegrph_initialize(void);
void VRAMCALL makegrph(int page, int alldraw);
void makegrph_scanline(int page, UINT y, UINT8 *dst);

#ifdef __cplusplus
}
#endif

