/**
 * @file	pccore.c
 * @brief	emluration core
 *
 * @author	$Author: yui $
 * @date	$Date: 2011/02/23 10:11:44 $
 */

#include	"compiler.h"
#include	"strres.h"
#include	"dosio.h"
#include	"soundmng.h"
#include	"sysmng.h"
#include	"timemng.h"
#include	"mousemng.h"
#include	"cpucore.h"
#include	"pccore.h"
#include	"iocore.h"
#include	"npclipio.h"
#include	"gdc_sub.h"
#include	"cbuscore.h"
#include	"pc9861k.h"
#include	"mpu98ii.h"
#if defined(SUPPORT_SMPU98)
#include	"smpu98.h"
#endif
#include	"amd98.h"
#include "bios/bios.h"
#include "bios/biosmem.h"
#include	"vram.h"
#include	"scrndraw.h"
#include	"dispsync.h"
#include	"palettes.h"
#include	"maketext.h"
#include	"maketgrp.h"
#include	"makegrph.h"
#include	"makegrex.h"
#include	"sound.h"
#include	"fmboard.h"
#ifdef SUPPORT_SOUND_SB16
#include	"ct1741.h"
#endif
#include	"cs4231.h"
#include	"beep.h"
#include	"s98.h"
#include	"tms3631.h"
#include	"fdd/diskdrv.h"
#include	"diskimage/fddfile.h"
#include	"fdd/fdd_mtr.h"
#include	"fdd/sxsi.h"
#include	"font/font.h"
#if defined(SUPPORT_HOSTDRV)
#include	"hostdrv.h"
#endif
#if defined(SUPPORT_HOSTDRVNT)
#include	"hostdrvnt.h"
#endif
#if defined(SUPPORT_HOSTDRV9X)
#include	"hostdrv9x.h"
#endif
#include	"np2ver.h"
#include	"calendar.h"
#include	"timing.h"
#include	"keystat.h"
#include	"debugsub.h"
#if defined(SUPPORT_WAB)
#include	"wab/wab.h"
#endif
#if defined(SUPPORT_WAB_NPDISP)
void npdisp_dd_vsync(void);
#endif
#if defined(SUPPORT_CL_GD5430)
#include	"wab/cirrus_vga_extern.h"
#endif
#if defined(SUPPORT_IDEIO)
#include	"ideio.h"
#include	"atapicmd.h"
#endif
#if defined(SUPPORT_GPIB)
#include	"cbus/gpibio.h"
#endif
#if defined(CPUCORE_IA32)
#include	"ia32/cpu.h"
#if defined(SUPPORT_MOVSP_IRQ_DELAY)
#include	"ia32/inst_table.h"
#endif
#include	"ia32/instructions/fpu/fp.h"
#else
#define	CPU_VENDOR		"GenuineIntel"
#define	CPU_FAMILY	2
#define	CPU_MODEL	1
#define	CPU_STEPPING	1
#define	CPU_FEATURES		(0)
#define	CPU_FEATURES_EX		(0)
#define	CPU_BRAND_STRING	"Intel(R) 80286 Processor "
#define	CPU_FEATURES_ECX	(0)
#define	CPU_FEATURES_EX_ECX	(0)
#define	CPU_BRAND_ID_AUTO	(0xffffffff)
#define	CPU_EFLAGS_MASK		(0)
#endif
#if defined(SUPPORT_IA32_HAXM)
#include	"i386hax/haxfunc.h"
#include	"i386hax/haxcore.h"
#include	"dmax86.h"
#endif
#if defined(SUPPORT_IA32_WHPX)
#include	"i386whpx/whpxfunc.h"
#include	"i386whpx/whpxcore.h"
#include	"dmax86.h"
#endif


const OEMCHAR np2version[] = OEMTEXT(NP2VER_CORE);

#if defined(_WIN32_WCE)
#define	PCBASEMULTIPLE	2
#else
#define	PCBASEMULTIPLE	20
#endif


	NP2CFG	np2cfg = {
				0, 1, 0, 32, 1, 0, 0, 0x40,
				0, 0, 0, 0,
				{0x3e, 0x73, 0x7b}, 0,
				0, 0, {1, 1, 6, 1, 8, 1},
				128, 0x00, 1, 
#if defined(SUPPORT_ASYNC_CPU)
				0, 0,
#endif
				1,
#if defined(SUPPORT_IDEIO)
				0xD8,
#endif

				OEMTEXT("VX"), PCBASECLOCK25, PCBASEMULTIPLE, 1,
				{0x48, 0x05, 0x04, 0x00, 0x01, 0x00, 0x00, 0x6e},
				1, 13, 2, 1, 0x000000, 0xffffff,
				44100, 150, 4, 0,
				{0, 0, 0}, 0xd1, 0x7f, 0xd1, 0, 0, 1, 
				
				0x0188, 0x80, 3, 12, 12, 0xff, 0, // 118

				0x70, 1, 3, // Mate-X PCM

				0x0188, 3, 12, 1, 1, // WaveStar

#if defined(SUPPORT_SOUND_SB16)
				0xd2, 3, 5, 0,
#endif	/* SUPPORT_FMGEN */

				3, {0x0c, 0x0c, 0x08, 0x06, 0x03, 0x0c}, 100, 64, 64, 64, 64, 128, 128,
				1, 0x82, 0,
#if defined(SUPPORT_SMPU98)
				0, 0x82, 0,
#endif	/* SUPPORT_SMPU98 */
				0, {0x17, 0x04, 0x1f}, {0x0c, 0x0c, 0x02, 0x10, 0x3f, 0x3f},
#if defined(SUPPORT_FMGEN)
				1, 1, 41,
#endif	/* SUPPORT_FMGEN */
				3, 0, 50,
#if defined(SUPPORT_FDDSNDDEV)
				OEMTEXT(""), OEMTEXT(""), 100, 100,
#endif
				0, 0, 1, 0,

				0, {OEMTEXT(""), OEMTEXT(""), OEMTEXT(""), OEMTEXT("")},
#if defined(SUPPORT_IDEIO)
				{OEMTEXT(""), OEMTEXT(""), OEMTEXT(""), OEMTEXT("")}, 
				{SXSIDEV_HDD, SXSIDEV_HDD, SXSIDEV_CDROM, SXSIDEV_HDD}, 
				{OEMTEXT(""), OEMTEXT(""), OEMTEXT(""), OEMTEXT("")},
				0, 1, 0, 0, 0, 0, 0, 0, 0,
#else
				{OEMTEXT(""), OEMTEXT("")},
#endif
#if defined(SUPPORT_SCSI)
				{OEMTEXT(""), OEMTEXT(""), OEMTEXT(""), OEMTEXT("")},
#endif
				OEMTEXT(""), OEMTEXT(""), OEMTEXT(""),
#if defined(SUPPORT_NET)
				OEMTEXT(""), 0,
#endif
#if defined(SUPPORT_LGY98)
				0, 0x10D0, 5, {0x00, 0x40, 0x26, 0x12, 0x34, 0x56},
#endif
#if defined(SUPPORT_WAB)
				0,
#endif
#if defined(SUPPORT_CL_GD5430)
				0, 0x5B, 0, CIRRUS_MELCOWAB_OFS_DEFAULT, 0, 
#endif
#if defined(SUPPORT_WAB_NPDISP)
				0, NPDISP_ACCEL_DIRECT3D, 1, 0, NPDISP_D3D_QUALITY_ACCURATE,
#endif
#if defined(SUPPORT_WAB_GA1280A)
				0,
#endif
#if defined(SUPPORT_VGA_MODEX)
				0,
#endif
#if defined(SUPPORT_GPIB)
				0, 12, 1, 0, 0, 
#endif
#if defined(SUPPORT_PCI)
				0, 0, 0,
#endif
				0, 0xff00, 
				0, 0, 0,
				1,
				CPU_VENDOR, CPU_FAMILY, CPU_MODEL, CPU_STEPPING, CPU_FEATURES, CPU_FEATURES_EX, CPU_BRAND_STRING, OEMTEXT(""), OEMTEXT(""), CPU_BRAND_ID_AUTO, CPU_FEATURES_ECX, CPU_FEATURES_EX_ECX, CPU_EFLAGS_MASK,
				FPU_TYPE_SOFTFLOAT,
#if defined(SUPPORT_FAST_MEMORYCHECK)
				1,
#endif
				0, 1,
				1, 0,
#if defined(SUPPORT_GAMEPORT)
				0, 0,
#endif
				0, 0, 0, 0,
				0,
#if defined(SUPPORT_NP2SCSI)
				1,
#endif
				100,
				TEXT(""),
				0, 1,
#if defined(SUPPORT_MOVSP_IRQ_DELAY)
				0,
#endif
				0, 
				0,
	};

	PCCORE	pccore = {	PCBASECLOCK25, PCBASEMULTIPLE,
						0, PCMODEL_VX, 0, 0, {0x3e, 0x73, 0x7b}, 0,
						SOUNDID_NONE, 0,
						PCBASECLOCK25 * PCBASEMULTIPLE};
	PCSTAT	pcstat = {3, TRUE, FALSE, FALSE};

//	UINT8	screenupdate = 3;
//	int		screendispflag = 1;
	UINT8	soundrenewal = 0;
//	BOOL	drawframe;
	UINT	drawcount = 0;
//	BOOL	hardwarereset = FALSE;
	

#ifdef SUPPORT_ASYNC_CPU
int asynccpu_lateflag = 0;
int asynccpu_fastflag = 0;
LARGE_INTEGER asynccpu_lastclock = {0};
LARGE_INTEGER asynccpu_clockpersec = {0};
LARGE_INTEGER asynccpu_clockcount = {0};
#endif

// ---------------------------------------------------------------------------

void getbiospath(OEMCHAR *path, const OEMCHAR *fname, int maxlen) {

const OEMCHAR	*p;

	p = np2cfg.biospath;
	if (p[0]) {
		file_cpyname(path, p, maxlen);
		file_setseparator(path, maxlen);
		file_catname(path, fname, maxlen);
	}
	else {
		file_cpyname(path, file_getcd(fname), maxlen);
	}
}


// ----

static void pccore_set(const NP2CFG *pConfig)
{
	UINT8	model;
	UINT32	multiple;
#if defined(SUPPORT_LARGE_MEMORY)
	UINT16	extsize;
#else
	UINT8	extsize;
#endif

	ZeroMemory(&pccore, sizeof(pccore));
	model = PCMODEL_VX;
	if (!milstr_cmp(pConfig->model, str_VM)) {
		model = PCMODEL_VM;
	}
	else if (!milstr_cmp(pConfig->model, str_EPSON)) {
		model = PCMODEL_EPSON | PCMODEL_VM;
	}
	pccore.model = model;

	if (np2cfg.baseclock >= ((PCBASECLOCK25 + PCBASECLOCK20) / 2))
	{
		pccore.baseclock = PCBASECLOCK25;			// 2.5MHz
		pccore.cpumode = 0;
	}
	else
	{
		pccore.baseclock = PCBASECLOCK20;			// 2.0MHz
		pccore.cpumode = CPUMODE_8MHZ;
	}
	multiple = pConfig->multiple;
	if (multiple == 0)
	{
		multiple = 1;
	}
	else if (multiple > CPU_MULTIPLE_MAX)
	{
		multiple = CPU_MULTIPLE_MAX;
	}
	pccore.multiple = multiple;
	pccore.maxmultiple = pccore.multiple;
	pccore.realclock = pccore.baseclock * multiple;

	// HDDの接続 (I/Oの使用状態が変わるので..
	if (pConfig->dipsw[1] & 0x20)
	{
		pccore.hddif |= PCHDD_IDE;
#if defined(SUPPORT_IDEIO)
		sxsi_setdevtype(0x00, np2cfg.idetype[0]==SXSIDEV_CDROM ? SXSIDEV_CDROM : SXSIDEV_NC);
		sxsi_setdevtype(0x01, np2cfg.idetype[1]==SXSIDEV_CDROM ? SXSIDEV_CDROM : SXSIDEV_NC);
		sxsi_setdevtype(0x02, np2cfg.idetype[2]==SXSIDEV_CDROM ? SXSIDEV_CDROM : SXSIDEV_NC);
		sxsi_setdevtype(0x03, np2cfg.idetype[3]==SXSIDEV_CDROM ? SXSIDEV_CDROM : SXSIDEV_NC);
#endif
	}
	else
	{
		sxsi_setdevtype(0x02, SXSIDEV_NC);
		sxsi_setdevtype(0x03, SXSIDEV_NC);
	}

	// 拡張メモリ
	extsize = 0;
	if (!(pConfig->dipsw[2] & 0x80))
	{
		extsize = np2cfg.EXTMEM;
#if defined(CPUCORE_IA32)
		extsize = min(extsize, MEMORY_MAXSIZE);
#else
		extsize = min(extsize, 13);
#endif
	}
	pccore.extmem = extsize;
	CopyMemory(pccore.dipsw, pConfig->dipsw, 3);

	// サウンドボードの接続
	pccore.sound = (SOUNDID)pConfig->SOUND_SW;

	// その他CBUSの接続
	pccore.device = 0;
	if (pConfig->pc9861enable)
	{
		pccore.device |= PCCBUS_PC9861K;
	}
#if defined(SUPPORT_SMPU98)
	if (pConfig->smpuenable)
	{
		pccore.device |= PCCBUS_SMPU98;
	}
	else 
#endif
	if (pConfig->mpuenable)
	{
		pccore.device |= PCCBUS_MPU98;
	}
}


// --------------------------------------------------------------------------

#if !defined(DISABLE_SOUND)
static void sound_init(void)
{
	UINT rate;

	rate = soundmng_getrate(np2cfg.samplingrate);
	if (sound_create(rate, np2cfg.delayms) != SUCCESS)
	{
		rate = 0;
	}
	fddmtrsnd_initialize(rate);
	beep_initialize(rate);
	beep_setvol(np2cfg.BEEP_VOL);
	tms3631_initialize(rate);
	tms3631_setvol(np2cfg.vol14);
	opngen_initialize(rate);
	opngen_setvol(np2cfg.vol_fm * np2cfg.vol_master / 100);
	psggen_initialize(rate);
	psggen_setvol(np2cfg.vol_ssg * np2cfg.vol_master / 100);
	rhythm_initialize(rate);
	rhythm_setvol(np2cfg.vol_rhythm * np2cfg.vol_master / 100);
	adpcm_initialize(rate);
	adpcm_setvol(np2cfg.vol_adpcm * np2cfg.vol_master / 100);
	ymzadpcm_initialize(rate);
	ymzadpcm_setvol(np2cfg.vol_adpcm * np2cfg.vol_master / 100);
	pcm86gen_initialize(rate);
	pcm86gen_setvol(np2cfg.vol_pcm * np2cfg.vol_master / 100);
	cs4231_initialize(rate);
#ifdef SUPPORT_SOUND_SB16
	ct1741_initialize(rate);
#endif
	amd98_initialize(rate);
	oplgen_initialize(rate);
	oplgen_setvol(np2cfg.vol_fm * np2cfg.vol_master / 100);
}

static void sound_term(void) {

	soundmng_stop();
	// Stop the render worker before releasing audio generator resources.
	sound_destroy();
	amd98_deinitialize();
	rhythm_deinitialize();
	beep_deinitialize();
	fddmtrsnd_deinitialize();
}

#if defined(_WIN32)
void pccore_soundreopen(void)
{
	const UINT oldRate = soundcfg.rate;
	// The caller has suspended guest execution; leave guest device state intact.
	sound_term();
	if (soundmng_reopen())
	{
		sound_init();
		if (soundcfg.rate != oldRate)
		{
			fmboard_soundratechange(soundcfg.rate);
		}
		fddmtrsnd_bind();
		fmboard_bind();
		soundmng_play();
	}
}
#endif
#endif

#if defined(SUPPORT_IA32_HAXM)
int pccore_mem_malloc_virtualalloc = 0;
void pccore_mem_malloc(void) {
	if(!mem){
		mem = (UINT8*)_aligned_malloc(0x200000, 4096);
	}
	if(!vramex || vramex==vramex_base){
		vramex = (UINT8*)_aligned_malloc(0x80000, 4096);
		memset(vramex, 0, 0x80000);
	}
}
void pccore_mem_free(void) {
	if(mem){
		_aligned_free(mem);
		mem = NULL;
	}
	if(vramex && vramex!=vramex_base){
		_aligned_free(vramex);
		vramex = vramex_base;
	}
}
#endif
#if defined(SUPPORT_IA32_WHPX)
int pccore_mem_malloc_virtualalloc = 0;
void pccore_mem_malloc(void) {
	if(!mem){
		mem = (UINT8*)_aligned_malloc(0x200000, 4096);
	}
	if(!vramex || vramex==vramex_base){
		vramex = (UINT8*)_aligned_malloc(0x80000, 4096);
		memset(vramex, 0, 0x80000);
	}
}
void pccore_mem_free(void) {
	if(mem){
		_aligned_free(mem);
		mem = NULL;
	}
	if(vramex && vramex!=vramex_base){
		_aligned_free(vramex);
		vramex = vramex_base;
	}
}
#endif
	
void pccore_init(void) {
	
#if defined(SUPPORT_MULTITHREAD)
	nevent_initialize();
	pcm86cs_initialize();
	cs4231cs_initialize();
	ct1741cs_initialize();
#endif
	
#if defined(SUPPORT_IA32_HAXM)
	i386hax_check();
	np2hax.enable = 1;
	i386hax_initialize();
#endif
#if defined(SUPPORT_IA32_WHPX)
	np2whpx.enable = (i386whpx_check() == SUCCESS);
	i386whpx_initialize();
#endif
	
#if defined(SUPPORT_IA32_HAXM)
	pccore_mem_malloc();
#endif
#if defined(SUPPORT_IA32_WHPX)
	pccore_mem_malloc();
#endif

	CPU_INITIALIZE();
#if defined(SUPPORT_MOVSP_IRQ_DELAY)
#if defined(CPUCORE_IA32)
	insttable_set_movsp_irq_delay(np2cfg.movspirqdelay);
#endif
#endif
	
	pic_initialize();

	pal_initlcdtable();
	pal_makelcdpal();
	pal_makeskiptable();
	dispsync_initialize();
	sxsi_initialize();

	font_initialize();
	font_load(np2cfg.fontfile, TRUE, np2cfg.fontface);
	maketext_initialize();
	makegrph_initialize();
	gdcsub_initialize();
	fddfile_initialize();

#if !defined(DISABLE_SOUND)

	fmboard_construct();
	sound_init();
#endif

	rs232c_construct();
	mpu98ii_construct();
#if defined(SUPPORT_SMPU98)
	smpu98_construct();
#endif
	pc9861k_initialize();

	iocore_create();

#if defined(SUPPORT_IDEIO)
	ideio_initialize();
#endif

#if defined(SUPPORT_HOSTDRV)
	hostdrv_initialize();
#endif

#if defined(SUPPORT_HOSTDRVNT)
	hostdrvNT_initialize();
#endif

#if defined(SUPPORT_GPIB)
	gpibio_initialize();
#endif
}

void pccore_term(void) {
	
#if defined(SUPPORT_GPIB)
	gpibio_shutdown();
#endif

#if defined(SUPPORT_HOSTDRVNT)
	hostdrvNT_deinitialize();
#endif

#if defined(SUPPORT_HOSTDRV)
	hostdrv_deinitialize();
#endif

#if !defined(DISABLE_SOUND)
	sound_term();
	fmboard_destruct();
#endif

	fdd_eject(0);
	fdd_eject(1);
	fdd_eject(2);
	fdd_eject(3);
	
#if defined(SUPPORT_IDEIO)
	ideio_deinitialize();
#endif

#if defined(SUPPORT_NPCLIP)
	npclipio_set_available(FALSE);
#endif
	iocore_destroy();

	pc9861k_deinitialize();
#if defined(SUPPORT_SMPU98)
	smpu98_destruct();
#endif
	mpu98ii_destruct();
	rs232c_destruct();
	
	printif_finalize();

	sxsi_alltrash();
	
	pic_deinitialize();

	CPU_SETEXTSIZE(0); // メモリ解放
	CPU_DEINITIALIZE();
	
#if defined(SUPPORT_IA32_HAXM)
	i386hax_deinitialize();
#endif
#if defined(SUPPORT_IA32_WHPX)
	i386whpx_deinitialize();
#endif
	
#if defined(SUPPORT_IA32_HAXM)
	pccore_mem_free();
#endif
#if defined(SUPPORT_IA32_WHPX)
	pccore_mem_free();
#endif
	
#if defined(SUPPORT_MULTITHREAD)
	pcm86cs_shutdown();
	cs4231cs_shutdown();
	ct1741cs_shutdown();
	nevent_shutdown();
#endif
}


void pccore_cfgupdate(void) {

	BOOL	renewal;
	int		i;

	renewal = FALSE;
	for (i=0; i<8; i++)
	{
		if (np2cfg.memsw[i] != mem[MEMX_MSW + i*4])
		{
			np2cfg.memsw[i] = mem[MEMX_MSW + i*4];
			renewal = TRUE;
		}
	}
	for (i=0; i<3; i++)
	{
		if (np2cfg.dipsw[i] != pccore.dipsw[i])
		{
			np2cfg.dipsw[i] = pccore.dipsw[i];
			renewal = TRUE;
		}
	}
	if (renewal) {
		sysmng_update(SYS_UPDATECFG);
	}
}

/**
 * Reset the virtual machine
 */
void pccore_reset(void) {

	int		i;
	BOOL	epson;
	
#if defined(SUPPORT_IA32_HAXM)
	if(np2hax.enable){
		i386hax_createVM();
		i386hax_resetVMCPU();
	}
#endif
#if defined(SUPPORT_IA32_WHPX)
	if(np2whpx.enable){
		i386whpx_createVM();
		i386whpx_resetVMCPU();
	}
#endif

	soundmng_stop();
#if !defined(DISABLE_SOUND)
	if (soundrenewal) {
		soundrenewal = 0;
		sound_term();
		sound_init();
	}
#endif
	ZeroMemory(mem, 0x110000);
	FillMemory(mem + 0xC0000, 0xE8000 - 0xC0000, 0xff); // なぞ
	ZeroMemory(mem + VRAM1_B, 0x18000);
	ZeroMemory(mem + VRAM1_E, 0x08000);
	ZeroMemory(mem + FONT_ADRS, 0x08000);

	//メモリスイッチ
	for (i=0; i<8; i++)
	{
		mem[0xa3fe2 + i*4] = np2cfg.memsw[i];
	}
	
#if defined(CPUCORE_IA32)
	if(np2cfg.cpu_family == CPU_80386_FAMILY && np2cfg.cpu_model == CPU_80386_MODEL){
		strcpy(np2cfg.cpu_vendor, CPU_VENDOR_INTEL);
		strcpy(np2cfg.cpu_brandstring, CPU_BRAND_STRING_80386);
	}else if(np2cfg.cpu_family == CPU_I486SX_FAMILY && np2cfg.cpu_model == CPU_I486SX_MODEL){
		strcpy(np2cfg.cpu_vendor, CPU_VENDOR_INTEL);
		strcpy(np2cfg.cpu_brandstring, CPU_BRAND_STRING_I486SX);
	}else if(np2cfg.cpu_family == CPU_I486DX_FAMILY && np2cfg.cpu_model == CPU_I486DX_MODEL){
		strcpy(np2cfg.cpu_vendor, CPU_VENDOR_INTEL);
		strcpy(np2cfg.cpu_brandstring, CPU_BRAND_STRING_I486DX);
	}else if(np2cfg.cpu_family == CPU_PENTIUM_FAMILY && np2cfg.cpu_model == CPU_PENTIUM_MODEL && !(np2cfg.cpu_feature_ex & CPU_FEATURE_EX_3DNOW)){
		strcpy(np2cfg.cpu_vendor, CPU_VENDOR_INTEL);
		strcpy(np2cfg.cpu_brandstring, CPU_BRAND_STRING_PENTIUM);
	}else if(np2cfg.cpu_family == CPU_MMX_PENTIUM_FAMILY && np2cfg.cpu_model == CPU_MMX_PENTIUM_MODEL && !(np2cfg.cpu_feature_ex & CPU_FEATURE_EX_3DNOW)){
		strcpy(np2cfg.cpu_vendor, CPU_VENDOR_INTEL);
		strcpy(np2cfg.cpu_brandstring, CPU_BRAND_STRING_MMX_PENTIUM);
	}else if(np2cfg.cpu_family == CPU_PENTIUM_PRO_FAMILY && np2cfg.cpu_model == CPU_PENTIUM_PRO_MODEL && !(np2cfg.cpu_feature_ex & CPU_FEATURE_EX_3DNOW)){
		strcpy(np2cfg.cpu_vendor, CPU_VENDOR_INTEL);
		strcpy(np2cfg.cpu_brandstring, CPU_BRAND_STRING_PENTIUM_PRO);
	}else if(np2cfg.cpu_family == CPU_PENTIUM_II_FAMILY && np2cfg.cpu_model == CPU_PENTIUM_II_MODEL && !(np2cfg.cpu_feature_ex & CPU_FEATURE_EX_3DNOW)){
		strcpy(np2cfg.cpu_vendor, CPU_VENDOR_INTEL);
		strcpy(np2cfg.cpu_brandstring, CPU_BRAND_STRING_PENTIUM_II);
	}else if(np2cfg.cpu_family == CPU_PENTIUM_III_FAMILY && np2cfg.cpu_model == CPU_PENTIUM_III_MODEL && !(np2cfg.cpu_feature_ex & CPU_FEATURE_EX_3DNOW)){
		strcpy(np2cfg.cpu_vendor, CPU_VENDOR_INTEL);
		strcpy(np2cfg.cpu_brandstring, CPU_BRAND_STRING_PENTIUM_III);
	}else if(np2cfg.cpu_family == CPU_PENTIUM_M_FAMILY && np2cfg.cpu_model == CPU_PENTIUM_M_MODEL && !(np2cfg.cpu_feature_ex & CPU_FEATURE_EX_3DNOW)){
		strcpy(np2cfg.cpu_vendor, CPU_VENDOR_INTEL);
		strcpy(np2cfg.cpu_brandstring, CPU_BRAND_STRING_PENTIUM_M);
	}else if(np2cfg.cpu_family == CPU_PENTIUM_4_FAMILY && np2cfg.cpu_model == CPU_PENTIUM_4_MODEL && !(np2cfg.cpu_feature_ex & CPU_FEATURE_EX_3DNOW)){
		strcpy(np2cfg.cpu_vendor, CPU_VENDOR_INTEL);
		strcpy(np2cfg.cpu_brandstring, CPU_BRAND_STRING_PENTIUM_4);
	}else if(np2cfg.cpu_family == CPU_CORE_2_DUO_FAMILY && np2cfg.cpu_model == CPU_CORE_2_DUO_MODEL && !(np2cfg.cpu_feature_ex & CPU_FEATURE_EX_3DNOW)){
		strcpy(np2cfg.cpu_vendor, CPU_VENDOR_INTEL);
		strcpy(np2cfg.cpu_brandstring, CPU_BRAND_STRING_CORE_2_DUO);
	}else if(np2cfg.cpu_family == CPU_CORE_2_DUOW_FAMILY && np2cfg.cpu_model == CPU_CORE_2_DUOW_MODEL && !(np2cfg.cpu_feature_ex & CPU_FEATURE_EX_3DNOW)){
		strcpy(np2cfg.cpu_vendor, CPU_VENDOR_INTEL);
		strcpy(np2cfg.cpu_brandstring, CPU_BRAND_STRING_CORE_2_DUOW);
	}else if(np2cfg.cpu_family == CPU_CORE_I_FAMILY && np2cfg.cpu_model == CPU_CORE_I_MODEL && !(np2cfg.cpu_feature_ex & CPU_FEATURE_EX_3DNOW)){
		strcpy(np2cfg.cpu_vendor, CPU_VENDOR_INTEL);
		strcpy(np2cfg.cpu_brandstring, CPU_BRAND_STRING_CORE_I);

	}else if(np2cfg.cpu_family == CPU_AMD_K6_2_FAMILY && np2cfg.cpu_model == CPU_AMD_K6_2_MODEL){
		strcpy(np2cfg.cpu_vendor, CPU_VENDOR_AMD);
		strcpy(np2cfg.cpu_brandstring, CPU_BRAND_STRING_AMD_K6_2);
	}else if(np2cfg.cpu_family == CPU_AMD_K6_III_FAMILY && np2cfg.cpu_model == CPU_AMD_K6_III_MODEL){
		strcpy(np2cfg.cpu_vendor, CPU_VENDOR_AMD);
		strcpy(np2cfg.cpu_brandstring, CPU_BRAND_STRING_AMD_K6_III);
	}else if(np2cfg.cpu_family == CPU_AMD_K7_ATHLON_FAMILY && np2cfg.cpu_model == CPU_AMD_K7_ATHLON_MODEL){
		strcpy(np2cfg.cpu_vendor, CPU_VENDOR_AMD);
		strcpy(np2cfg.cpu_brandstring, CPU_BRAND_STRING_AMD_K7_ATHLON);
	}else if(np2cfg.cpu_family == CPU_AMD_K7_ATHLON_XP_FAMILY && np2cfg.cpu_model == CPU_AMD_K7_ATHLON_XP_MODEL){
		strcpy(np2cfg.cpu_vendor, CPU_VENDOR_AMD);
		strcpy(np2cfg.cpu_brandstring, CPU_BRAND_STRING_AMD_K7_ATHLON_XP);
	}else if(np2cfg.cpu_family == CPU_AMD_K8_ATHLON_64_FAMILY && np2cfg.cpu_model == CPU_AMD_K8_ATHLON_64_MODEL){
		strcpy(np2cfg.cpu_vendor, CPU_VENDOR_AMD);
		strcpy(np2cfg.cpu_brandstring, CPU_BRAND_STRING_AMD_K8_ATHLON_64);
	}else if(np2cfg.cpu_family == CPU_AMD_K8_ATHLON_64X2_FAMILY && np2cfg.cpu_model == CPU_AMD_K8_ATHLON_64X2_MODEL){
		strcpy(np2cfg.cpu_vendor, CPU_VENDOR_AMD);
		strcpy(np2cfg.cpu_brandstring, CPU_BRAND_STRING_AMD_K8_ATHLON_64X2);
	}else if(np2cfg.cpu_family == CPU_AMD_K10_PHENOM_FAMILY && np2cfg.cpu_model == CPU_AMD_K10_PHENOM_MODEL){
		strcpy(np2cfg.cpu_vendor, CPU_VENDOR_AMD);
		strcpy(np2cfg.cpu_brandstring, CPU_BRAND_STRING_AMD_K10_PHENOM);

	}else if(np2cfg.cpu_family == 0 && np2cfg.cpu_model == 0 && np2cfg.cpu_stepping == 0 && np2cfg.cpu_feature == 0){
		strcpy(np2cfg.cpu_vendor, CPU_VENDOR_NEKOPRO);
		strcpy(np2cfg.cpu_brandstring, CPU_BRAND_STRING_NEKOPRO2);
	}else{
		strcpy(np2cfg.cpu_vendor, CPU_VENDOR_NEKOPRO);
		strcpy(np2cfg.cpu_brandstring, CPU_BRAND_STRING_NEKOPRO);
	}
#if defined(CPUCORE_IA32)
	if(_tcslen(np2cfg.cpu_vendor_o)!=0){
		memset(np2cfg.cpu_vendor, 0, 12);
#ifdef UNICODE
		WideCharToMultiByte(CP_ACP, 0, np2cfg.cpu_vendor_o, -1, np2cfg.cpu_vendor, 12+1, NULL, NULL);
#else
		strcpy(np2cfg.cpu_vendor, np2cfg.cpu_vendor_o);
#endif
		// 字数が足りない時スペースで埋める
		for(i=0;i<12;i++){
			if(np2cfg.cpu_vendor[i] == '\0'){
				np2cfg.cpu_vendor[i] = ' ';
			}
		}
		np2cfg.cpu_vendor[12] = '\0';
	}
	if(_tcslen(np2cfg.cpu_brandstring_o)!=0){
		memset(np2cfg.cpu_brandstring, 0, 48);
#ifdef UNICODE
		WideCharToMultiByte(CP_ACP, 0, np2cfg.cpu_brandstring_o, -1, np2cfg.cpu_brandstring, 48+1, NULL, NULL);
#else
		strcpy(np2cfg.cpu_brandstring, np2cfg.cpu_brandstring_o);
#endif
		// 最後に1文字スペースを入れる
		strcat(np2cfg.cpu_brandstring, " ");
	}
#endif
	if(np2cfg.cpu_family == 0 && np2cfg.cpu_model == 0 && np2cfg.cpu_stepping == 0 && np2cfg.cpu_feature == 0 && np2cfg.cpu_feature_ex == 0){
		if(np2cfg.cpu_neko_vendor == CPU_NEKO_VENDOR_AMD){
			strcpy(np2cfg.cpu_vendor, CPU_VENDOR_AMD);
		}else if(np2cfg.cpu_neko_vendor == CPU_NEKO_VENDOR_INTEL){
			strcpy(np2cfg.cpu_vendor, CPU_VENDOR_INTEL);
		}
		// 設定に関係なく全部使えるようにする
		i386cpuid.cpu_family = CPU_FAMILY;
		i386cpuid.cpu_model = CPU_MODEL;
		i386cpuid.cpu_stepping = CPU_STEPPING;
		i386cpuid.cpu_feature = CPU_FEATURES_ALL;
		i386cpuid.cpu_feature_ex = CPU_FEATURES_EX_ALL;
		i386cpuid.cpu_feature_ecx = CPU_FEATURES_ECX_ALL;
		i386cpuid.cpu_feature_ex_ecx = CPU_FEATURES_EX_ECX_ALL;
		i386cpuid.cpu_eflags_mask = 0;
		i386cpuid.cpu_brandid = 0;
	}else{
		i386cpuid.cpu_family = np2cfg.cpu_family;
		i386cpuid.cpu_model = np2cfg.cpu_model;
		i386cpuid.cpu_stepping = np2cfg.cpu_stepping;
		i386cpuid.cpu_feature = CPU_FEATURES_ALL & np2cfg.cpu_feature;
		i386cpuid.cpu_feature_ex = CPU_FEATURES_EX_ALL & np2cfg.cpu_feature_ex;
		i386cpuid.cpu_feature_ecx = CPU_FEATURES_ECX_ALL & np2cfg.cpu_feature_ecx;
		i386cpuid.cpu_feature_ex_ecx = CPU_FEATURES_EX_ECX_ALL & np2cfg.cpu_feature_ex_ecx;
		i386cpuid.cpu_eflags_mask = (AC_FLAG) & np2cfg.cpu_eflags_mask;
		i386cpuid.cpu_brandid = np2cfg.cpu_brandid;
	}
	strcpy(i386cpuid.cpu_vendor, np2cfg.cpu_vendor);
	strcpy(i386cpuid.cpu_brandstring, np2cfg.cpu_brandstring);

	// BrandID自動設定（過去バージョンとの互換維持用）
	if(i386cpuid.cpu_brandid == CPU_BRAND_ID_AUTO){
		if(strncmp(i386cpuid.cpu_brandstring, CPU_BRAND_STRING_PENTIUM_III, 27)==0){
			CPU_EBX = 0x2;
		}else if(strncmp(i386cpuid.cpu_brandstring, CPU_BRAND_STRING_PENTIUM_M, 27)==0){
			CPU_EBX = 0x16;
		}else if(strncmp(i386cpuid.cpu_brandstring, CPU_BRAND_STRING_PENTIUM_4, 27)==0){
			CPU_EBX = 0x9;
		}else{
			CPU_EBX = 0;
		}
	}
	
	// mov cs,xx許可フラグ
	i386cpuid.allow_movCS = np2cfg.allowMOVCS;

	// FPU種類を設定 使えないなら別のタイプへ変更する
	i386cpuid.fpu_type = np2cfg.fpu_type;
#if !defined(SUPPORT_FPU_SOFTFLOAT) && !defined(SUPPORT_FPU_SOFTFLOAT3)
	if (i386cpuid.fpu_type == FPU_TYPE_SOFTFLOAT) {
		i386cpuid.fpu_type = FPU_TYPE_DOSBOX2;
	}
#elif !defined(SUPPORT_FPU_DOSBOX2)
	if (i386cpuid.fpu_type == FPU_TYPE_DOSBOX2) {
#if defined(SUPPORT_FPU_SOFTFLOAT) || defined(SUPPORT_FPU_SOFTFLOAT3)
		i386cpuid.fpu_type = FPU_TYPE_SOFTFLOAT;
#else
		i386cpuid.fpu_type = FPU_TYPE_DOSBOX;
#endif
	}
#elif !defined(SUPPORT_FPU_DOSBOX)
	if (i386cpuid.fpu_type == FPU_TYPE_DOSBOX) {
#if defined(SUPPORT_FPU_SOFTFLOAT) || defined(SUPPORT_FPU_SOFTFLOAT3)
		i386cpuid.fpu_type = FPU_TYPE_SOFTFLOAT;
#else
		i386cpuid.fpu_type = FPU_TYPE_DOSBOX2;
#endif
	}
#endif
	fpu_initialize(1);
#endif

	pccore_set(&np2cfg);
	nevent_allreset();

	CPU_RESET();
	CPU_SETEXTSIZE((UINT32)pccore.extmem);

	CPU_TYPE = 0;
	if (pccore.dipsw[2] & 0x80) {
		CPU_TYPE = CPUTYPE_V30;
	}

	epson = (pccore.model & PCMODEL_EPSON) ? TRUE : FALSE;
	if (epson || np2cfg.useram_d) {
		/* enable RAM (D0000-DFFFF) */
		CPU_RAM_D000 = 0xffff;
	}
	font_setchargraph(epson);
	
#if defined(SUPPORT_IA32_HAXM)
	if(np2hax.hVMDevice){
		i386hax_vm_allocmemory();
	}
#endif
#if defined(SUPPORT_IA32_WHPX)
	if(np2whpx.created){
		i386whpx_vm_allocmemory();
	}
#endif

	// HDDセット
	diskdrv_hddbind();
	// SASI/IDEどっち？
#if defined(SUPPORT_SASI)
	if (sxsi_issasi()) {
		pccore.hddif &= ~PCHDD_IDE;
		pccore.hddif |= PCHDD_SASI;
		TRACEOUT(("supported SASI"));
	}
#endif
#if defined(SUPPORT_SCSI)
	if (sxsi_isscsi()) {
		pccore.hddif |= PCHDD_SCSI;
		TRACEOUT(("supported SCSI"));
	}
#endif

	sound_changeclock();
	beep_changeclock();
	sound_reset();
	fddmtrsnd_bind();

	fddfile_reset2dmode();
	bios0x18_16(0x20, 0xe1);

	iocore_reset(&np2cfg);								// サウンドでpicを呼ぶので…
	cbuscore_reset(&np2cfg);
	fmboard_reset(&np2cfg, pccore.sound);

	MEMM_ARCH((epson) ? 1 : 0);
	iocore_build();
	iocore_bind();
	cbuscore_bind();
	fmboard_bind();

	fddmtr_initialize();
	calendar_initialize();
	vram_initialize();

	pal_change(1);

	bios_initialize();
	
	CS_BASE = 0xf0000;
	CPU_CS = 0xf000;
	CPU_IP = 0xfff0;

	CPU_CLEARPREFETCH();
	sysmng_cpureset();

#if defined(SUPPORT_HOSTDRV)
	hostdrv_reset();
#endif
#if defined(SUPPORT_HOSTDRVNT)
	hostdrvNT_reset();
#endif
#if defined(SUPPORT_HOSTDRV9X)
	hostdrv9x_reset();
#endif

	timing_reset();
	soundmng_play();
	
#if defined(SUPPORT_IA32_HAXM)
	if(np2hax.enable){
		if(np2hax.hVMDevice){
			i386hax_vm_setmemory();
			i386hax_vm_setbankmemory();
			i386hax_vm_setextmemory();
		
			i386hax_resetVMMem();

			np2haxcore.clockpersec = GetTickCounter_ClockPerSec();
			np2haxcore.lastclock = GetTickCounter_Clock();
			np2haxcore.clockcount = GetTickCounter_Clock();
			np2haxcore.I_ratio = 0;

			np2haxstat.update_regs = np2haxstat.update_fpu = 0;
		}else{
			np2hax.enable = 1;
		}
	}
#endif
#if defined(SUPPORT_IA32_WHPX)
	if(np2whpx.enable){
		if(np2whpx.created){
			i386whpx_vm_setmemory();
			i386whpx_vm_setbankmemory();
			i386whpx_vm_setextmemory();
		
			i386whpx_resetVMMem();

			np2whpxcore.clockpersec = GetTickCounter_ClockPerSec();
			np2whpxcore.lastclock = GetTickCounter_Clock();
			np2whpxcore.clockcount = GetTickCounter_Clock();
			np2whpxcore.I_ratio = 0;

			np2whpxstat.update_regs = np2whpxstat.update_fpu = 0;
		}else{
			np2whpx.enable = 1;
		}
	}
#endif
#ifdef SUPPORT_ASYNC_CPU
#if !defined(__LIBRETRO__) && !defined(NP2_SDL2) && !defined(NP2_X11)
	if(GetTickCounterMode()==TCMODE_PERFORMANCECOUNTER){
		asynccpu_clockpersec = GetTickCounter_ClockPerSec();
		asynccpu_lastclock = GetTickCounter_Clock();
		asynccpu_clockcount = GetTickCounter_Clock();
	}else{
		asynccpu_clockpersec.QuadPart = 0;
	}
	pccore_asynccpu_initialize();
	pccore_asynccpu_updatesettings(np2cfg.asynclvl);
#endif
#endif

	// エミュレーション速度セット
	if (np2cfg.emuspeed < 1) np2cfg.emuspeed = 1;
	timing_setspeed(np2cfg.emuspeed * 128 / 100);

	// マウスリセット
	mousemng_reset();

	// キーボードリセット
	keystat_initialize();
}

// Real Scanlines用
static UINT scanline_y = 0;
static UINT scanline_height = 0;
static BOOL scanline_frame_active = FALSE;
static BOOL scanline_last_enabled = FALSE;

static BOOL scanline_supported(void) {
	if (np2cfg.SCANMODE != SCANMODE_SCANLINES || !pcstat.drawframe ||
		!((gdcs.grphdisp | gdcs.textdisp) & GDCSCRN_ENABLE) || !(gdc.mode1 & 0x80) ||
		!gdc.rasterclock) {
		return(FALSE);
	}
#if defined(SUPPORT_PC9821)
	if (gdc.analog & 2) {
		return(FALSE);
	}
#endif
#if defined(SUPPORT_CRT15KHZ)
	if (gdc.crt15khz & 2) {
		return(FALSE);
	}
#endif
#if defined(SUPPORT_WAB)
	if (np2wab.relay & 3) {
		return(FALSE);
	}
#endif
	if ((dsync.scrnymax == 0) || (dsync.scrnymax > SURFACE_HEIGHT) ||
		(dsync.scrnymax > (UINT)(gdc.dispclock / gdc.rasterclock))) {
		return(FALSE);
	}
	return(TRUE);
}

void scanline_event(NEVENTITEM item) {
	if (!scanline_frame_active || np2cfg.SCANMODE != SCANMODE_SCANLINES) {
		return;
	}
	scrndraw_scanline_capture(scanline_y++);
	if (scanline_y < scanline_height) {
		nevent_set(NEVENT_SCANLINE, gdc.rasterclock, scanline_event, NEVENT_RELATIVE);
	}
	(void)item;
}

static void scanline_beginframe(void) {
	if (np2cfg.SCANMODE != SCANMODE_SCANLINES) {
		if (scanline_frame_active || scanline_last_enabled) {
			nevent_reset(NEVENT_SCANLINE);
			gdcs.textdisp |= GDCSCRN_ALLDRAW2;
			gdcs.grphdisp |= GDCSCRN_ALLDRAW2;
			pcstat.screenupdate |= 2;
			scanline_last_enabled = FALSE;
			scanline_frame_active = FALSE;
		}
		scrndraw_scanline_release();
		return;
	}
	scanline_frame_active = FALSE;
	nevent_reset(NEVENT_SCANLINE);
	if ((gdcs.textdisp | gdcs.grphdisp) & GDCSCRN_EXT) {
		if (dispsync_renewalvertical()) {
			gdcs.textdisp |= GDCSCRN_ALLDRAW2;
			gdcs.grphdisp |= GDCSCRN_ALLDRAW2;
		}
	}
	if (!scanline_supported() || !scrndraw_scanline_begin()) {
		if (scanline_last_enabled) {
			gdcs.textdisp |= GDCSCRN_ALLDRAW2;
			gdcs.grphdisp |= GDCSCRN_ALLDRAW2;
			pcstat.screenupdate |= 2;
			scanline_last_enabled = FALSE;
		}
		return;
	}
	scanline_height = dsync.scrnymax;
	scanline_y = 1;
	scanline_last_enabled = TRUE;
	scanline_frame_active = TRUE;
	scrndraw_scanline_capture(0); // screendisp直後を表示ライン0とする
	if (scanline_y < scanline_height) {
		nevent_set(NEVENT_SCANLINE, gdc.rasterclock, scanline_event, NEVENT_ABSOLUTE);
	}
}

static void drawscreen(void) {

	UINT8	timing;
	void	(VRAMCALL * grphfn)(int page, int alldraw);
	UINT8	bit;
	

	tramflag.timing++;
	timing = ((LOADINTELWORD(gdc.m.para + GDC_CSRFORM + 1)) >> 5) & 0x3e;
	if (!timing) {
		timing = 0x40;
	}
	if (tramflag.timing >= timing) {
		tramflag.timing = 0;
		tramflag.count++;
		tramflag.renewal |= (tramflag.count ^ 2) & 2;
		tramflag.renewal |= 1;
	}

	if (gdcs.textdisp & GDCSCRN_EXT) {
		gdc_updateclock();
	}

	if (!pcstat.drawframe) {
		return;
	}
#ifdef SUPPORT_WAB
	if(np2wab.relay & 0x3){
		if(!np2wabcfg.multiwindow){
			pcstat.screenupdate = scrndraw_draw((UINT8)(pcstat.screenupdate & 2));
			drawcount++;
			return;
		}else{
			pcstat.screenupdate = 1;
			drawcount++;
		}
	}
#endif
	if ((gdcs.textdisp & GDCSCRN_EXT) || (gdcs.grphdisp & GDCSCRN_EXT)) {
		if (dispsync_renewalvertical()) {
			gdcs.textdisp |= GDCSCRN_ALLDRAW2;
			gdcs.grphdisp |= GDCSCRN_ALLDRAW2;
		}
	}
	if (gdcs.textdisp & GDCSCRN_EXT) {
		gdcs.textdisp &= ~GDCSCRN_EXT;
		dispsync_renewalhorizontal();
		tramflag.renewal |= 1;
		if (dispsync_renewalmode()) {
			pcstat.screenupdate |= 2;
		}
	}
	if (gdcs.palchange) {
		gdcs.palchange = 0;
		pal_change(0);
		pcstat.screenupdate |= 1;
	}
	if (gdcs.grphdisp & GDCSCRN_EXT) {
		gdcs.grphdisp &= ~GDCSCRN_EXT;
		if (((gdc.clock & 0x80) && (gdc.clock != 0x83)) ||
			(gdc.clock == 0x03)) {
			gdc.clock ^= 0x80;
			gdcs.grphdisp |= GDCSCRN_ALLDRAW2;
		}
	}
	if (gdcs.grphdisp & GDCSCRN_ENABLE) {
		if (!(gdc.mode1 & 2)) {
			grphfn = makegrph;
			bit = GDCSCRN_MAKE;
			if (gdcs.disp) {
				bit <<= 1;
			}
#if defined(SUPPORT_PC9821)
			if (gdc.analog & 2) {
				grphfn = makegrphex;
				if (gdc.analog & 4) {
					bit = GDCSCRN_MAKE | (GDCSCRN_MAKE << 1);
				}
			}
#endif
			if (gdcs.grphdisp & bit) {
				(*grphfn)(gdcs.disp, gdcs.grphdisp & bit & GDCSCRN_ALLDRAW2);
				gdcs.grphdisp &= ~bit;
				pcstat.screenupdate |= 1;
			}
		}
		else {
			if (gdcs.textdisp & GDCSCRN_ENABLE) {
				if (!gdcs.disp) {
					if ((gdcs.grphdisp & GDCSCRN_MAKE) ||
						(gdcs.textdisp & GDCSCRN_MAKE)) {
						if (!(gdc.mode1 & 0x4)) {
							maketextgrph(0, gdcs.textdisp & GDCSCRN_ALLDRAW,
									gdcs.grphdisp & GDCSCRN_ALLDRAW);
						}
						else {
							maketextgrph40(0, gdcs.textdisp & GDCSCRN_ALLDRAW,
									gdcs.grphdisp & GDCSCRN_ALLDRAW);
						}
						gdcs.grphdisp &= ~GDCSCRN_MAKE;
						pcstat.screenupdate |= 1;
					}
				}
				else {
					if ((gdcs.grphdisp & (GDCSCRN_MAKE << 1)) ||
						(gdcs.textdisp & GDCSCRN_MAKE)) {
						if (!(gdc.mode1 & 0x4)) {
							maketextgrph(1, gdcs.textdisp & GDCSCRN_ALLDRAW,
									gdcs.grphdisp & (GDCSCRN_ALLDRAW << 1));
						}
						else {
							maketextgrph40(1, gdcs.textdisp & GDCSCRN_ALLDRAW,
									gdcs.grphdisp & (GDCSCRN_ALLDRAW << 1));
						}
						gdcs.grphdisp &= ~(GDCSCRN_MAKE << 1);
						pcstat.screenupdate |= 1;
					}
				}
			}else{
				// 白黒グラフィック
				grphfn = makegrph;
				bit = GDCSCRN_MAKE;
				if (gdcs.disp) {
					bit <<= 1;
				}
				if (gdcs.grphdisp & bit) {
					(*grphfn)(gdcs.disp, gdcs.grphdisp & bit & GDCSCRN_ALLDRAW2);
					gdcs.grphdisp &= ~bit;
					pcstat.screenupdate |= 1;
				}
			}
		}
	}
	if (gdcs.textdisp & GDCSCRN_ENABLE) {
		if (tramflag.renewal) {
			gdcs.textdisp |= maketext_curblink();
		}
		if ((cgwindow.writable & 0x80) && (tramflag.gaiji)) {
			gdcs.textdisp |= GDCSCRN_ALLDRAW;
		}
		cgwindow.writable &= ~0x80;
		if (gdcs.textdisp & GDCSCRN_MAKE) {
			if (!(gdc.mode1 & 0x4)) {
				maketext(gdcs.textdisp & GDCSCRN_ALLDRAW);
			}
			else {
				maketext40(gdcs.textdisp & GDCSCRN_ALLDRAW);
			}
			gdcs.textdisp &= ~GDCSCRN_MAKE;
			pcstat.screenupdate |= 1;
		}
	}
	if (pcstat.screenupdate) {
		pcstat.screenupdate = scrndraw_draw((UINT8)(pcstat.screenupdate & 2));
		drawcount++;
	}
}

#ifndef GDC_VSYNC_IRQ_ON_FALL
#define GDC_VSYNC_IRQ_ON_FALL 0
#endif

static void gdc_raise_vsync_irq(void) {
	if (gdc.vsyncint) {
		gdc.vsyncint = 0;
		pic_setirq(2);
	}
}

//   screenvsync             screendisp
//       ↓                       ↓   
// |||||||__VFP___         ___VBP___|||||||||･･･
//                |_VSync_|
//               ↑　　   ↑               
//   screenvsyncrise     screenvsyncfall     

void screenvsync(NEVENTITEM item) {

	UINT32 vfp, vsync, vbp;

	MEMWAIT_TRAM = np2cfg.wait[1];
	MEMWAIT_VRAM = np2cfg.wait[3];
	MEMWAIT_GRCG = np2cfg.wait[5];
	gdc.vblank = 0x20;
#if defined(SUPPORT_WAB_NPDISP)
	npdisp_dd_vsync();
#endif
	gdc_getvsyncclocks(&vfp, &vsync, &vbp);
	nevent_set(NEVENT_FLAMES, vfp, screenvsyncrise, NEVENT_RELATIVE);

	// drawscreenで pccore.vsyncclockが変更される可能性があります
	if (scanline_frame_active) {
		/* 最終ラインまで確定済みのバッファを転送する。 */
		scrndraw_scanline_end();
		pcstat.screenupdate |= 1;
		drawscreen();
	}
	else if (np2cfg.DISPSYNC) {
		drawscreen();
	}
	(void)item;
}

void screenvsyncrise(NEVENTITEM item) {

	UINT32 vfp, vsync, vbp;

	gdc.vsync = 0x20;
#if !GDC_VSYNC_IRQ_ON_FALL
	gdc_raise_vsync_irq();
#endif
	gdc_getvsyncclocks(&vfp, &vsync, &vbp);
	nevent_set(NEVENT_FLAMES, vsync, screenvsyncfall, NEVENT_RELATIVE);
	(void)item;
}

void screenvsyncfall(NEVENTITEM item) {

	UINT32 vfp, vsync, vbp;

	gdc_work(GDCWORK_MASTER);
	gdc.vsync = 0;
#if GDC_VSYNC_IRQ_ON_FALL
	gdc_raise_vsync_irq();
#endif
	gdc_getvsyncclocks(&vfp, &vsync, &vbp);
	nevent_set(NEVENT_FLAMES, vbp, screendisp, NEVENT_RELATIVE);
	(void)item;
}

void screendisp(NEVENTITEM item) {

	PICITEM		pi;

	gdc_work(GDCWORK_SLAVE);
	gdc.vsync = 0;
	gdc.vblank = 0;
	pcstat.screendispflag = 0;
#if !defined(SUPPORT_IA32_HAXM) && !defined(SUPPORT_IA32_WHPX)
	if (!np2cfg.DISPSYNC && !scanline_frame_active) {
		drawscreen();
	}
#endif
	pi = &pic.pi[0];
	if (pi->irr & PIC_CRTV) {
		pi->irr &= ~PIC_CRTV;
		gdc.vsyncint = 1;
	}
	(void)item;
}


// ---------------------------------------------------------------------------

// #define SINGLESTEPONLY

#if defined(TRACE)
static int resetcnt = 0;
static int execcnt = 0;
int piccnt = 0;
#endif

void pccore_postevent(UINT32 event) {	// yet!

	(void)event;
}

#if defined(SUPPORT_ASYNC_CPU)
ASYNCCPUSTAT pccore_asynccpustat = {0};
void pccore_asynccpu_initialize(void)
{
	pccore_asynccpustat.drawskip = 1;
	pccore_asynccpustat.nowait = 0;
	pccore_asynccpustat.lastTimingValue = 0;
	pccore_asynccpustat.asyncTarget = 0;
	pccore_asynccpustat.lastTimingValid = 0;
	pccore_asynccpustat.screendisp = 0;
	pccore_asynccpustat.threshold_down = 2;
	pccore_asynccpustat.threshold_up = 5;
	memset(pccore_asynccpustat.clockUpTbl, 0, sizeof(pccore_asynccpustat.clockUpTbl));
	memset(pccore_asynccpustat.clockDownTbl, 0, sizeof(pccore_asynccpustat.clockDownTbl));
}
void pccore_asynccpu_updatesettings(int asyncLevel)
{
	int i;
	int upBaseValue;
	int downBaseValue;

	if (asyncLevel < 0) asyncLevel = 0;
	if (asyncLevel > 100) asyncLevel = 100;
	pccore_asynccpustat.asyncTarget = asyncLevel;

	// 上げ下げの頻度を設定　安定性を考慮して最低1はつける
	pccore_asynccpustat.threshold_down = (6 * asyncLevel + 1 * (100 - asyncLevel)) / 100;
	pccore_asynccpustat.threshold_up = (1 * asyncLevel + 6 * (100 - asyncLevel)) / 100;
	if (pccore_asynccpustat.threshold_down < 1) pccore_asynccpustat.threshold_down = 1;
	if (pccore_asynccpustat.threshold_up < 1) pccore_asynccpustat.threshold_up = 1;

	// 現在のクロック倍率に対してどれだけクロック倍率を上げ下げするかのテーブル
	upBaseValue = (8 * asyncLevel + 4 * (100 - asyncLevel)) / 100; // ベース値はクロック倍率40に対してどれだけ上げるかの値とする
	downBaseValue = (10 * asyncLevel + 15 * (100 - asyncLevel)) / 100; // ベース値はクロック倍率40に対してどれだけ下げるかの値とする
	for (i = 1; i < ASYNCCPU_CLOCKTABLE_MAX; i++) {
		pccore_asynccpustat.clockUpTbl[i] = (upBaseValue * i + 39) / 40; // 最低1はつけたいので切り上げ
		pccore_asynccpustat.clockDownTbl[i] = (downBaseValue * i + 39) / 40; // 最低1はつけたいので切り上げ
		if (pccore_asynccpustat.clockDownTbl[i] > i - 1) {
			// クロック倍率0以下は不可
			pccore_asynccpustat.clockDownTbl[i] = i - 1;
		}
	}
	// クロック倍率0はあり得ないが念のため値は書いておく
	pccore_asynccpustat.clockDownTbl[0] = 0;
	pccore_asynccpustat.clockUpTbl[0] = 1;
}
static void pccore_asynccpu()
{
	// 非同期CPU処理
	static int latecount = 0;
	static int latecount2 = 0;
	static unsigned int hltflag = 0;
	if (np2cfg.asynccpu && !pccore_asynccpustat.nowait)
	{
		int remclkcnt = INT_MAX;

		if (latecount2 == 0)
		{
			if (latecount > 0)
			{
				//latecount--;
			}
			else if (latecount < 0)
			{
				latecount++;
			}
		}
		latecount2 = (latecount2 + 1) & 0x1fff;

#if defined(CPUCORE_IA32)
		if (CPU_STAT_HLT)
		{
			hltflag = pccore.multiple;
		}
#endif
		if (!asynccpu_fastflag && !asynccpu_lateflag)
		{
			UINT32 timimg = pccore_asynccpustat.lastTimingValue;
			UINT32 shdrawskip = 1 << TIMING_MSSHIFT;
			if (timimg > shdrawskip)
			{
				latecount++;
				if (latecount > pccore_asynccpustat.threshold_down)
				{
					if (pccore.multiple > 1)
					{
						UINT32 oldmultiple = pccore.multiple;
						UINT32 changeValue = pccore_asynccpustat.clockDownTbl[pccore.multiple < ASYNCCPU_CLOCKTABLE_MAX ? pccore.multiple : ASYNCCPU_CLOCKTABLE_MAX - 1];
						if (timimg > 2 * shdrawskip)
						{
							// そのまま
						}
						else if (timimg > 15 * shdrawskip / 10)
						{
							changeValue = (changeValue + 1) / 2; // 1/2
						}
						else if (timimg > 12 * shdrawskip / 10)
						{
							changeValue = (changeValue + 2) / 3; // 1/3
						}
						else
						{
							changeValue = (changeValue + 9) / 10; // 1/10
						}
						if (pccore.multiple > changeValue) {
							pccore.multiple -= changeValue;
						}
						else {
							pccore.multiple = 1;
						}
						pccore.realclock = pccore.baseclock * pccore.multiple;
						pcm86_changeclock(oldmultiple);
						nevent_changeclock(oldmultiple, pccore.multiple);
						S98_changeclock();

						sound_changeclock();
						beep_changeclock();
						mpu98ii_changeclock();
#if defined(SUPPORT_SMPU98)
						smpu98_changeclock();
#endif
						keyboard_changeclock();
						mouseif_changeclock();
						gdc_updateclock();
					}
					latecount = 0;
				}
				asynccpu_lateflag = 1;
			}
			else
			{
				if (!hltflag && pccore_asynccpustat.screendisp)
				{
					latecount--;
					if (latecount < -pccore_asynccpustat.threshold_up)
					{
						if (pccore.multiple < pccore.maxmultiple)
						{
							UINT32 oldmultiple = pccore.multiple;
							UINT32 changeValue = pccore_asynccpustat.clockUpTbl[pccore.multiple < ASYNCCPU_CLOCKTABLE_MAX ? pccore.multiple : ASYNCCPU_CLOCKTABLE_MAX - 1];
							if (timimg < 5 * shdrawskip / 10)
							{
								// そのまま
							}
							else if (timimg < 7 * shdrawskip / 10)
							{
								changeValue = (changeValue * 3 + 3) / 4; // 3/4
							}
							else if (timimg < 8 * shdrawskip / 10)
							{
								changeValue = (changeValue + 1) / 2; // 1/2
							}
							else
							{
								changeValue = (changeValue + 3) / 4; // 1/4
							}
							if (pccore.multiple + changeValue < pccore.maxmultiple) {
								pccore.multiple += changeValue;
							}
							else {
								pccore.multiple = pccore.maxmultiple;
							}
							pccore.realclock = pccore.baseclock * pccore.multiple;
							pcm86_changeclock(oldmultiple);
							nevent_changeclock(oldmultiple, pccore.multiple);
							S98_changeclock();

							sound_changeclock();
							beep_changeclock();
							mpu98ii_changeclock();
#if defined(SUPPORT_SMPU98)
							smpu98_changeclock();
#endif
							keyboard_changeclock();
							mouseif_changeclock();
							gdc_updateclock();
						}
						latecount = 0;
					}
					asynccpu_fastflag = 1;
				}
			}
		}
	}
	if (hltflag > 0) hltflag--;
}
#endif

void pccore_exec(BOOL draw) {

	// ここでローカル変数を使うとsetjmp周りの最適化で破壊される可能性があるので注意
	static UINT32 baseclk = 0;
	//UINT32 lastclock;
	//UINT32 mflag = 0;

	pcstat.drawframe = (UINT8)draw;
//	keystat_sync();
	soundmng_sync();
	mouseif_sync();
	pal_eventclear();
	
#if defined(SUPPORT_IA32_HAXM)
	// HAXMの場合、先に描画
	if (!np2cfg.DISPSYNC && !scanline_frame_active) {
		drawscreen();
	}
#endif
#if defined(SUPPORT_IA32_WHPX)
	// WHPXの場合、先に描画
	if (!np2cfg.DISPSYNC && !scanline_frame_active) {
		drawscreen();
	}
#endif

	gdc.vsync = 0;
	gdc.vblank = 0;
	pcstat.screendispflag = 1;
	MEMWAIT_TRAM = np2cfg.wait[0];
	MEMWAIT_VRAM = np2cfg.wait[2];
	MEMWAIT_GRCG = np2cfg.wait[4];
	
	nevent_set(NEVENT_FLAMES, gdc.dispclock, screenvsync, NEVENT_RELATIVE);
	scanline_beginframe();

//	nevent_get1stevent();
	
	while(pcstat.screendispflag) {
		//lastclock = CPU_REMCLOCK;
#if defined(TRACE)
		resetcnt++;
#endif
#if defined(USE_TSC)
		CPU_MSR_TSC += CPU_BASECLOCK * pccore.maxmultiple / pccore.multiple;
		baseclk = CPU_BASECLOCK * pccore.maxmultiple / pccore.multiple;
#endif
		pic_irq();
#if defined(SUPPORT_IA32_HAXM)
		if (CPU_RESETREQ && (np2hax.emumode || !np2hax.enable || np2haxcore.ready_for_reset)) {
#endif
#if defined(SUPPORT_IA32_WHPX)
		if (CPU_RESETREQ && (np2whpx.emumode || !np2whpx.enable || np2whpxcore.ready_for_reset)) {
#endif
#if !defined(SUPPORT_IA32_HAXM) && !defined(SUPPORT_IA32_WHPX)
		if (CPU_RESETREQ) {
#endif
			CPU_RESETREQ = 0;
#if defined(SUPPORT_NPCLIP)
			npclipio_reset();
#endif
#if defined(SUPPORT_WAB)
			np2wab.relaystateint = np2wab.relaystateext = 0;
			np2wab_setRelayState(0); // XXX:
#endif
#if defined(SUPPORT_CL_GD5430)
			np2clvga.gd54xxtype = np2clvga.defgd54xxtype; // Auto Select用
			pc98_cirrus_vga_initVRAMWindowAddr();
			pc98_cirrus_vga_resetresolution();
#endif
#if defined(SUPPORT_IDEIO)
			ideio_basereset(); // XXX: Win9xの再起動で必要
#endif
#if defined(SUPPORT_HOSTDRV)
			hostdrv_reset(); // XXX: Win9xの再起動で必要
#endif
#if defined(SUPPORT_HOSTDRV9X)
			hostdrv9x_reset();
#endif
#if defined(SUPPORT_HOSTDRVNT)
			hostdrvNT_reset(); // XXX: Win9xの再起動で必要
#endif
#if defined(SUPPORT_PCI)
			pcidev_basereset(); // XXX: Win9xの再起動で必要
#endif
			// マウスリセット
			mousemng_reset();

#if defined(SUPPORT_IA32_HAXM)
			if (!np2hax.emumode && np2hax.enable) {
				i386hax_resetVMCPU();
				i386haxfunc_vcpu_setREGs(&np2haxstat.state);
				i386haxfunc_vcpu_setFPU(&np2haxstat.fpustate);
				ia32hax_copyregHAXtoNP2();
				i386hax_resetVMMem();
				np2haxstat.update_regs = np2haxstat.update_fpu = 1;
				np2haxstat.update_segment_regs = 1;
				np2haxstat.irq_reqidx_cur = np2haxstat.irq_reqidx_end = 0;
				pic_reset(&np2cfg);
				np2haxcore.hltflag = 0;
			}
#endif
#if defined(SUPPORT_IA32_WHPX)
			if (!np2whpx.emumode && np2whpx.enable) {
				i386whpx_resetVMCPU();
				i386whpxfunc_set_registers(&np2whpxstat.state);
				i386whpxfunc_set_fpu(&np2whpxstat.fpustate);
				ia32whpx_copyregWHPXtoNP2();
				i386whpx_resetVMMem();
				np2whpxstat.update_regs = np2whpxstat.update_fpu = 1;
				np2whpxstat.update_segment_regs = 1;
				np2whpxstat.irq_reqidx_cur = np2whpxstat.irq_reqidx_end = 0;
				pic_reset(&np2cfg);
				np2whpxcore.hltflag = 0;
			}
#endif
			CPU_SHUT();
		}
#if defined(SUPPORT_IA32_HAXM)
		if (np2hax.enable) {
			i386hax_vm_exec();
		}else
#endif
#if defined(SUPPORT_IA32_WHPX)
		if (np2whpx.enable) {
			i386whpx_vm_exec();
		}else
#endif
		{
#if !defined(SINGLESTEPONLY)
			if (CPU_REMCLOCK > 0) {
				if (!(CPU_TYPE & CPUTYPE_V30)) {
					CPU_EXEC();
				}
				else {
					CPU_EXECV30();
				}
			}
#else
			while(CPU_REMCLOCK > 0) {
				CPU_STEPEXEC();
			}
#endif
		}
#if defined(USE_TSC)
		CPU_MSR_TSC = CPU_MSR_TSC - baseclk + CPU_BASECLOCK * pccore.maxmultiple / pccore.multiple;
#endif
#if defined(SUPPORT_HRTIMER)
		upd4990_hrtimer_count();
#endif
#if defined(SUPPORT_IDEIO)
		atapi_dataread_asyncwait(0);
#endif
		nevent_progress();
#if defined(SUPPORT_ASYNC_CPU)
		pccore_asynccpu();
#endif
	}
#if defined(SUPPORT_ASYNC_CPU)
	asynccpu_lateflag = 0;
	asynccpu_fastflag = 0;
#endif
	artic_callback();
	mpu98ii_callback();
#if defined(SUPPORT_SMPU98)
	smpu98_callback();
#endif
	diskdrv_callback();
	calendar_inc();
	S98_sync();
	sound_sync();
	fdc_intdelay();	// FDC SEEK & RECALIBRATE, etc. np21w ver0.86 rev46

	if (pcstat.hardwarereset) {
		pcstat.hardwarereset = FALSE;
		pccore_cfgupdate();
		pccore_reset();
	}

#if defined(TRACE)
	execcnt++;
	if (execcnt >= 60) {
//		TRACEOUT(("resetcnt = %d / pic %d", resetcnt, piccnt));
		execcnt = 0;
		resetcnt = 0;
		piccnt = 0;
	}
#endif
}

