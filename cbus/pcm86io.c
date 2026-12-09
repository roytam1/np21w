#include	"compiler.h"
#include	"cpucore.h"
#include	"pccore.h"
#include	"iocore.h"
#include	"pcm86io.h"
#include	"sound.h"
#include	"fmboard.h"

#if 0
#undef	TRACEOUT
#define	TRACEOUT(s)	(void)(s)
static void trace_fmt_ex(const char* fmt, ...)
{
	char stmp[2048];
	va_list ap;
	va_start(ap, fmt);
	vsprintf(stmp, fmt, ap);
	strcat(stmp, "\n");
	va_end(ap);
	OutputDebugStringA(stmp);
}
#define	TRACEOUT(s)	trace_fmt_ex s
#endif	/* 1 */


extern	PCM86CFG	pcm86cfg;

extern UINT64 datawriteirqwait;

static const UINT8 pcm86bits[] = {1, 1, 1, 2, 0, 0, 0, 1};
static const SINT32 pcm86rescue[] = {PCM86_RESCUE * 32, PCM86_RESCUE * 24,
									 PCM86_RESCUE * 16, PCM86_RESCUE * 12,
									 PCM86_RESCUE *  8, PCM86_RESCUE *  6,
									 PCM86_RESCUE *  4, PCM86_RESCUE *  3};

static const UINT8 s_irqtable[8] = {0xff, 0xff, 0xff, 0xff, 0x03, 0x0a, 0x0d, 0x0c};

void IOOUTCALL pcm86_oa460(UINT port, REG8 val)
{
//	TRACEOUT(("86pcm out %.4x %.2x", port, val));
	g_pcm86.soundflags = (g_pcm86.soundflags & 0xfe) | (val & 1);
	fmboard_extenable((REG8)(val & 1));
	(void)port;
}

void IOOUTCALL pcm86_oa466(UINT port, REG8 val) {

//	TRACEOUT(("86pcm out %.4x %.2x", port, val));
	if ((val & 0xe0) == 0xa0 || (g_nSoundID == SOUNDID_PC_9801_73 && (val & 0xe0) == 0x80)) {
		sound_sync();
		g_pcm86.vol5 = (~val) & 15;
		g_pcm86.volume = pcm86cfg.vol * g_pcm86.vol5;
	}
	(void)port;
}

void IOOUTCALL pcm86_oa468(UINT port, REG8 val) {

	REG8	xchgbit;
	UINT64 curclk = CPU_CLOCK + CPU_BASECLOCK - CPU_REMCLOCK;

//	TRACEOUT(("86pcm out %.4x %.2x", port, val));
	sound_sync();
	xchgbit = g_pcm86.fifo ^ val;
	// バッファリセット判定
	if (xchgbit & 8)
	{
		if (val & 8)
		{
#if defined(SUPPORT_MULTITHREAD)
			pcm86cs_enter_criticalsection();
#endif
			// WORKAROUND: FIFOリセット後に何もデータを書かずに再生開始した場合はリセット前のデータを再生
			if (!(g_pcm86.fifo & 0x80) && !(val & 0x80)) {
				if (g_pcm86.realbuf > 0 && g_pcm86.virbuf > 0) {
					g_pcm86.reset_readpos = g_pcm86.readpos;
					g_pcm86.reset_wrtpos = g_pcm86.wrtpos;
					g_pcm86.reset_realbuf = g_pcm86.realbuf;
					g_pcm86.reset_virbuf = g_pcm86.virbuf;
				}
			}
			else {
				g_pcm86.reset_realbuf = 0;
			}
			// バッファリセット
			g_pcm86.wrtpos = 0;
			g_pcm86.readpos = 0;
			g_pcm86.realbuf = 0;
			g_pcm86.virbuf = 0;
			g_pcm86.lastclock = CPU_CLOCK + CPU_BASECLOCK - CPU_REMCLOCK;
			g_pcm86.lastclock <<= 6;
			g_pcm86.lastclockforwait = curclk;
#if defined(SUPPORT_MULTITHREAD)
			pcm86cs_leave_criticalsection();
#endif
		}
	}
	// WORKAROUND: FIFOリセット後に何もデータを書かずに再生開始した場合はリセット前のデータを再生
	if ((xchgbit & 0x80) && (val & 0x80)) {
#if defined(SUPPORT_MULTITHREAD)
		pcm86cs_enter_criticalsection();
#endif
		if (g_pcm86.reset_realbuf > 0) {
			if (!(val & 8)) {
				g_pcm86.readpos = g_pcm86.reset_readpos;
				g_pcm86.wrtpos = g_pcm86.reset_wrtpos;
				g_pcm86.realbuf = g_pcm86.reset_realbuf;
				g_pcm86.virbuf = g_pcm86.reset_virbuf;
				if (g_pcm86.virbuf > g_pcm86.fifosize) {
					g_pcm86.irqflag = 0;
				}
				g_pcm86.reqirq = 1;
			}
			g_pcm86.reset_realbuf = 0;
		}
#if defined(SUPPORT_MULTITHREAD)
		pcm86cs_leave_criticalsection();
#endif
	}
	// 割り込み消去
	if ((!(val & 0x10)))
	{
		g_pcm86.irqflag = 0;
		if (g_pcm86.virbuf == 0) {
			// WORKAROUND: 割り込みクリア時にバッファが空の状態だったら、長めの割り込み待ちを入れる
			g_pcm86.lastclockforwait = CPU_CLOCK + CPU_BASECLOCK - CPU_REMCLOCK;
		}
	}
	// 割り込み条件を満たしていれば強制的に割り込む　ポリスノーツ用
	if (g_pcm86.virbuf <= g_pcm86.fifosize)
	{
		g_pcm86.irqflag = 1;
		//g_pcm86.reqirq = 1;
	}
	// サンプリングレート変更
	if (xchgbit & 7) {
		g_pcm86.rescue = pcm86rescue[val & 7] << g_pcm86.stepbit;
		pcm86_setpcmrate(val);
	}
	g_pcm86.fifo = val;
	if ((xchgbit & 0x80) && (val & 0x80)) {
		g_pcm86.lastclock = CPU_CLOCK + CPU_BASECLOCK - CPU_REMCLOCK;
		g_pcm86.lastclock <<= 6;
	}
	if (g_pcm86.reqirq)
	{
		pcm86_setnextintr();
	}
	(void)port;
}

void IOOUTCALL pcm86_oa46a(UINT port, REG8 val) {
	
//	TRACEOUT(("86pcm out %.4x %.2x", port, val));
	sound_sync();
	if (g_pcm86.fifo & 0x20) {
#if 1
		if (val != 0xff) {
			g_pcm86.fifosize = (UINT16)((val + 1) << 7);
		}
		else {
			g_pcm86.fifosize = 0x7ffc;
		}
#else
		if (!val) {
			val++;
		}
		g_pcm86.fifosize = (WORD)(val) << 7;
#endif
	}
	else {
		if ((val & 0xf) == 0xf)
		{
			return; // WORKAROUND: WinNT 3.5向け　異常設定値を弾く
		}
		g_pcm86.dactrl = val;
		g_pcm86.stepbit = pcm86bits[(val >> 4) & 7];
		g_pcm86.stepmask = (1 << g_pcm86.stepbit) - 1;
		g_pcm86.rescue = pcm86rescue[g_pcm86.fifo & 7] << g_pcm86.stepbit;
	}
	if (g_pcm86.reqirq)
	{
		pcm86_setnextintr();
	}
	(void)port;
}

void IOOUTCALL pcm86_oa46c(UINT port, REG8 val) {
	
	UINT64 addClock = 0;

//	TRACEOUT(("86pcm out %.4x %.2x", port, val));
#if defined(SUPPORT_MULTITHREAD)
	pcm86cs_enter_criticalsection();
#endif
	g_pcm86.reset_realbuf = 0;
#if 1
	if (g_pcm86.virbuf < PCM86_LOGICALBUF) {
		g_pcm86.virbuf++;
	}
	g_pcm86.buffer[g_pcm86.wrtpos] = val;
	g_pcm86.wrtpos = (g_pcm86.wrtpos + 1) & PCM86_BUFMSK;
	g_pcm86.realbuf++;
	// バッファオーバーフローの監視
	if (g_pcm86.realbuf >= PCM86_REALBUFSIZE) {
#if 1
		g_pcm86.realbuf -= 4;
		g_pcm86.readpos = (g_pcm86.readpos + 4) & PCM86_BUFMSK;
#else
		g_pcm86.realbuf &= 3;				// align4決めウチ
		g_pcm86.realbuf += PCM86_REALBUFSIZE - 4;
#endif
	}
//	g_pcm86.write = 1;
	g_pcm86.reqirq = 1;

	// WORKAROUND: ウェイト時間はfifosizeに比例するものとする 根拠なし　元のdatawriteirqwaitは8192の場合の実験値
	if (g_pcm86.fifosize < 8192) {
		addClock = datawriteirqwait - datawriteirqwait * g_pcm86.fifosize / 8192;
	}
	// WORKAROUND: バッファがFIFO割り込みサイズの2倍以上満たされているか、フル状態か、FIFO割り込みサイズが小さいなら割り込みウェイトはかけないことにする 根拠なし
	// 上の「ウェイト時間はfifosizeに比例する」だけあればOK？？
	if (g_pcm86.virbuf > g_pcm86.fifosize * 2 || g_pcm86.virbuf >= PCM86_LOGICALBUF) {
		addClock = datawriteirqwait;
	}
	g_pcm86.lastclockforwait = CPU_CLOCK + CPU_BASECLOCK - CPU_REMCLOCK + addClock;
#else
	if (g_pcm86.virbuf < PCM86_LOGICALBUF) {
		g_pcm86.virbuf++;
		g_pcm86.buffer[g_pcm86.wrtpos] = val;
		g_pcm86.wrtpos = (g_pcm86.wrtpos + 1) & PCM86_BUFMSK;
		g_pcm86.realbuf++;
		// バッファオーバーフローの監視
		if (g_pcm86.realbuf >= PCM86_REALBUFSIZE) {
			g_pcm86.realbuf &= 3;				// align4決めウチ
			g_pcm86.realbuf += PCM86_REALBUFSIZE - 4;
		}
//		g_pcm86.write = 1;
		g_pcm86.reqirq = 1;
	}
#endif
#if defined(SUPPORT_MULTITHREAD)
	pcm86cs_leave_criticalsection();
#endif
	(void)port;
}

REG8 IOINPCALL pcm86_ia460(UINT port)
{
	(void)port;
	return g_pcm86.soundflags;
}

REG8 IOINPCALL pcm86_ia466(UINT port) {

	UINT64	cur;
	UINT64	past;
	UINT64  pastCycle;
	UINT64	cnt;
	UINT64	stepclock;
	REG8	ret;
	int smpsize[0x8] = { 0, 2, 2, 4, 0, 1, 1, 2 };

	stepclock = g_pcm86.stepclock;

	pastCycle = (UINT64)UINT_MAX << 6;
	cur = CPU_CLOCK + CPU_BASECLOCK - CPU_REMCLOCK;
	cur <<= 6;
	past = (cur + pastCycle - g_pcm86.lastclock) % pastCycle;
	if (past > pastCycle / 2)
	{
		// 負の値になってしまっているとき
		if (past < pastCycle - stepclock * 4)
		{
			// かなり小さいならリセットをかける
			past = 1;
			g_pcm86.lastclock = cur - 1;
		}
		else
		{
			// 小さいなら様子見で0扱いとする
			past = 0;
		}
	}
	if (past >= g_pcm86.stepclock)
	{
		cnt = past / stepclock;
		g_pcm86.lastclock = (g_pcm86.lastclock + cnt * stepclock) % pastCycle;
		past -= cnt * stepclock;
		if (g_pcm86.fifo & 0x80)
		{
			RECALC_NOWCLKWAIT(cnt);
		}
	}
	ret = ((past << 1) >= stepclock) ? 1 : 0;
	if (g_pcm86.virbuf >= PCM86_LOGICALBUF) {			// バッファフル
		ret |= 0x80;
	}
	else if ((g_pcm86.fifo & 0xc0) == 0x40) {
		// WORKAROUND: PCM停止中のFIFO読み戻しでは完全に空になったときだけEMPTYとする
		if (g_pcm86.virbuf == 0) {
			ret |= 0x40;
		}
	}
	else if (g_pcm86.virbuf <= g_pcm86.stepmask) {						// バッファ０ stepmask以下のときも実質空
		ret |= 0x40;								// ちと変…
	}
	(void)port;
//	TRACEOUT(("86pcm in %.4x %.2x", port, ret));
	return(ret);
}

REG8 IOINPCALL pcm86_ia468(UINT port) {

	REG8	ret;
	
	ret = g_pcm86.fifo & (~0x10);
#if 1
	if (pcm86gen_intrq(0)) {
		ret |= 0x10;
	}
#elif 1		// むしろこう？
	if (g_pcm86.fifo & 0x20) {
		sound_sync();
		if (g_pcm86.virbuf <= g_pcm86.fifosize) {
			if (g_pcm86.write) {
				g_pcm86.write = 0;
			}
			else {
				ret |= 0x10;
			}
		}
	}
#else
	if ((g_pcm86.write) && (g_pcm86.fifo & 0x20)) {
//		g_pcm86.write = 0;
		sound_sync();
		if (g_pcm86.virbuf <= g_pcm86.fifosize) {
			g_pcm86.write = 0;
			ret |= 0x10;
		}
	}
#endif
	(void)port;
//	TRACEOUT(("86pcm in %.4x %.2x", port, ret));
	return(ret);
}

REG8 IOINPCALL pcm86_ia46a(UINT port) {
	
	(void)port;
//	TRACEOUT(("86pcm in %.4x %.2x", port, g_pcm86.dactrl));
	return(g_pcm86.dactrl);
}

static REG8 IOINPCALL pcm86_ia46c(UINT port) {

	REG8 ret = 0;

#if defined(SUPPORT_MULTITHREAD)
	pcm86cs_enter_criticalsection();
#endif
	// PCM停止中のFIFO読み戻し
	if ((g_pcm86.fifo & 0xc0) == 0x40) {
		if (g_pcm86.realbuf > 0 && g_pcm86.virbuf > 0) {
			ret = g_pcm86.buffer[g_pcm86.readpos];
			g_pcm86.readpos = (g_pcm86.readpos + 1) & PCM86_BUFMSK;
			g_pcm86.realbuf--;
			g_pcm86.virbuf--;
		}
	}
#if defined(SUPPORT_MULTITHREAD)
	pcm86cs_leave_criticalsection();
#endif
	(void)port;
	return ret;
}

static REG8 IOINPCALL pcm86_inpdummy(UINT port) {

	(void)port;
	return(0);
}

// for PC-9801-73

static REG8 IOINPCALL pcm73_ia462(UINT port) {

	(void)port;
	return 0x08; // 常にDSP write ready
}

static void IOOUTCALL pcm73_oa462(UINT port, REG8 val) {

	// 不明のため無視
	(void)port;
	(void)val;
}

#define PC_9801_73_CMDBUF	6 /* 6byteでコマンドには十分とする　足りなければ増やす */
static REG8 dsp73cmdbuf[PC_9801_73_CMDBUF] = { 0 };
static REG8 dsp73reply = 0x01; // 仕様不明なため適当

static REG8 IOINPCALL pcm73_ia464(UINT port) {

	REG8 ret = dsp73reply;
	dsp73reply = 0x01; // 戻す

	(void)port;
	return ret;
}

static void IOOUTCALL pcm73_oa464(UINT port, REG8 val) {

	static const REG8 pattern_echo[] = {
		0x38, 0x08
	};

	// 先頭を消してスライドし新しい値を入れる
	memmove(dsp73cmdbuf, dsp73cmdbuf + 1, sizeof(dsp73cmdbuf) - 1);
	dsp73cmdbuf[sizeof(dsp73cmdbuf) - 1] = val;

	// 後ろからパラメータを除く分を比較して一致するか確認
	if (memcmp(dsp73cmdbuf + sizeof(dsp73cmdbuf) - sizeof(pattern_echo) - 1, pattern_echo, sizeof(pattern_echo)) == 0) {
		// ECHO? 引数は1 そのまま値を返すだけ
		if (dsp73cmdbuf[sizeof(dsp73cmdbuf) - 1] != 0) {
			dsp73reply = dsp73cmdbuf[sizeof(dsp73cmdbuf) - 1];
		}
	}

	(void)port;
	(void)val;
}

// ----

/**
 * Reset
 * @param[in] cDipSw Dip switch
 */
void pcm86io_setopt(REG8 cDipSw)
{
	if (g_nSoundID == SOUNDID_PC_9801_73) {
		g_pcm86.soundflags = (cDipSw & 1) ? 0x20 : 0x30;
	}
	else {
		g_pcm86.soundflags = ((~cDipSw) >> 1) & 0x70;
	}
	g_pcm86.irq = s_irqtable[(cDipSw >> 2) & 7];
}

void pcm86io_bind(void) {

	sound_streamregist(&g_pcm86, (SOUNDCB)pcm86gen_getpcm);

	iocore_attachout(0xa460, pcm86_oa460);
	iocore_attachout(0xa466, pcm86_oa466);
	iocore_attachout(0xa468, pcm86_oa468);
	iocore_attachout(0xa46a, pcm86_oa46a);
	iocore_attachout(0xa46c, pcm86_oa46c);

	iocore_attachinp(0xa460, pcm86_ia460);
	if (g_nSoundID == SOUNDID_PC_9801_73) {
		iocore_attachout(0xa462, pcm73_oa462);
		iocore_attachout(0xa464, pcm73_oa464);
		iocore_attachinp(0xa462, pcm73_ia462);
		iocore_attachinp(0xa464, pcm73_ia464);
	}
	else {
		iocore_attachinp(0xa462, pcm86_inpdummy);
		iocore_attachinp(0xa464, pcm86_inpdummy);
	}
	iocore_attachinp(0xa466, pcm86_ia466);
	iocore_attachinp(0xa468, pcm86_ia468);
	iocore_attachinp(0xa46a, pcm86_ia46a);
	iocore_attachinp(0xa46c, pcm86_ia46c);
	iocore_attachinp(0xa46e, pcm86_inpdummy);
}

void pcm86io_unbind(void) {
	iocore_detachout(0xa460);
	iocore_detachout(0xa462);
	iocore_detachout(0xa464);
	iocore_detachout(0xa466);
	iocore_detachout(0xa468);
	iocore_detachout(0xa46a);
	iocore_detachout(0xa46c);

	iocore_detachinp(0xa460);
	iocore_detachinp(0xa462);
	iocore_detachinp(0xa464);
	iocore_detachinp(0xa466);
	iocore_detachinp(0xa468);
	iocore_detachinp(0xa46a);
	iocore_detachinp(0xa46c);
	iocore_detachinp(0xa46e);
}
