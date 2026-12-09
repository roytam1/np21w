#include	"compiler.h"
#include	"cpucore.h"
#include	"pccore.h"
#include	"iocore.h"
#include	"bios.h"
#include	"biosmem.h"
#include	"rsbios.h"
#if defined(SUPPORT_IA32_HAXM)
#include	"i386hax/haxfunc.h"
#include	"i386hax/haxcore.h"
#endif
#if defined(SUPPORT_IA32_WHPX)
#include	"i386whpx/whpxfunc.h"
#include	"i386whpx/whpxcore.h"
#endif


static const UINT rs_speed[] = {
						// 5MHz
						0x0800, 0x0400, 0x0200, 0x0100,
						0x0080, 0x0040, 0x0020, 0x0010,
						0x0008, 0x0004, 0x0002, 0x0001,
						// 4MHz
						0x0680, 0x0340, 0x01a0, 0x00d0,
						0x0068, 0x0034, 0x001a, 0x000d};


static struct {
	BOOL active;
	UINT8 function;
	UINT16 cs, ss, workseg, workoff;
	UINT32 ip, sp, start, limit;
#if defined(_WINDOWS)
	int tickmode;
#endif
} rsbioswait;

void rsbios_waitreset(void) {
	rsbioswait.active = FALSE;
}

static BOOL rsbios_waitmatch(UINT16 dseg, UINT16 doff) {
	return rsbioswait.active && rsbioswait.function == CPU_AH &&
		rsbioswait.cs == CPU_CS && rsbioswait.ip == CPU_EIP &&
		rsbioswait.ss == CPU_SS && rsbioswait.sp == CPU_ESP &&
		rsbioswait.workseg == dseg && rsbioswait.workoff == doff;
}

static void rsbios_waitcancel(UINT16 dseg, UINT16 doff) {
	if (rsbios_waitmatch(dseg, doff)) {
		rsbios_waitreset();
	}
}

static BOOL rsbios_wait(UINT16 dseg, UINT16 doff, UINT8 timeout) {
	UINT32 now;
#if defined(_WINDOWS)
	int tickmode = GetTickCounterMode();
#endif

	// 割り込みからの再入で元の待機状態を上書きしない。
	if (rsbioswait.active && !rsbios_waitmatch(dseg, doff)) {
		return FALSE;
	}
	now = (UINT32)GETTICK();
	if (!rsbioswait.active
#if defined(_WINDOWS)
		|| rsbioswait.tickmode != tickmode
#endif
		) {
		rsbioswait.active = TRUE;
		rsbioswait.function = CPU_AH;
		rsbioswait.cs = CPU_CS;
		rsbioswait.ip = CPU_EIP;
		rsbioswait.ss = CPU_SS;
		rsbioswait.sp = CPU_ESP;
		rsbioswait.workseg = dseg;
		rsbioswait.workoff = doff;
		rsbioswait.start = now;
		rsbioswait.limit = (UINT32)timeout * 500;
#if defined(_WINDOWS)
		rsbioswait.tickmode = tickmode;
#endif
	}
	if ((UINT32)(now - rsbioswait.start) >= rsbioswait.limit) {
		rsbios_waitreset();
		return FALSE;
	}
	if (pit_rs232c_clockrunning() && !nevent_iswork(NEVENT_RS232C)) {
		pit_rs232c_rearm();
	}
	CPU_STI;
	CPU_IP--;
	CPU_REMCLOCK = -1;
	return TRUE;
}

void bios0x19(void) {

	UINT8	speed;
	UINT8	mode;
	RSBIOS	rsb;
	UINT16	doff;
	UINT16	cnt;
	UINT16	dseg;
	UINT8	flag;

	if (CPU_AH < 2) {
		rsbios_waitreset();
		// 通信速度…
		mode = CPU_CH | 0x02;
		speed = CPU_AL;
		if (speed >= 8) {
			speed = 4;						// 1200bps
		}
		if (mem[MEMB_BIOS_FLAG1] & 0x80) {	// 4MHz?
			speed += 12;
		}

		// 64倍クロックモードではPITの分周値を1/4にする。
		// 4MHz系の4800bps以上では16倍クロックモードを使用する。
		if (mode & 1) {
			if (speed < (12 + 6)) {
				speed += 2;
			}
			else {
				mode &= ~1;
			}
		}
		// 8251をリセットし、モードワードとコマンドワードを設定する。
		iocore_out8(0x32, 0x00);		// dummy instruction
		iocore_out8(0x32, 0x00);		// dummy instruction
		iocore_out8(0x32, 0x00);		// dummy instruction
		iocore_out8(0x32, 0x40);		// reset
		iocore_out8(0x32, mode);		// mode
		iocore_out8(0x32, CPU_CL);	// cmd
		// PITカウンタ2の通信クロック設定
		iocore_out8(0x77, 0xb6);
		iocore_out8(0x75, (UINT8)rs_speed[speed]);
		iocore_out8(0x75, (UINT8)(rs_speed[speed] >> 8));
		rs232c_applyconfig();

		ZeroMemory(&rsb, sizeof(rsb));
		rsb.FLAG = (CPU_AH << 4);
		rsb.CMD = CPU_CL;
		sysport.c &= ~7;
		if (!(CPU_CL & RCMD_IR)) {
			rsb.FLAG |= RFLAG_INIT;
			if (CPU_CL & RCMD_RXE) {
				sysport.c |= 1;
				pic.pi[0].imr &= ~PIC_RS232C;
			}
		}

		rs232c_irq_enable_changed();

		rsb.STIME = CPU_BH;
		if (!rsb.STIME) {
			rsb.STIME = 0x02;
		}
		rsb.RTIME = CPU_BL;
		if (!rsb.RTIME) {
			// 文献では1Ehだが実機では3Ch。
			rsb.RTIME = 0x3c;
		}
		doff = CPU_DI + sizeof(RSBIOS);
		STOREINTELWORD(rsb.HEADP, doff);
		STOREINTELWORD(rsb.PUTP, doff);
		STOREINTELWORD(rsb.GETP, doff);
		doff += CPU_DX;
		STOREINTELWORD(rsb.TAILP, doff);
		cnt = CPU_DX >> 3;
		STOREINTELWORD(rsb.XOFF, cnt);
		cnt += CPU_DX >> 2;
		STOREINTELWORD(rsb.XON, cnt);

		// ポインタ～
		SETBIOSMEM16(MEMW_RS_CH0_OFST, CPU_DI);
		SETBIOSMEM16(MEMW_RS_CH0_SEG, CPU_ES);
		MEMR_WRITES(CPU_ES, CPU_DI, &rsb, sizeof(rsb));

		CPU_AH = 0;
	}
	else if (CPU_AH < 7) {
		doff = GETBIOSMEM16(MEMW_RS_CH0_OFST);
		dseg = GETBIOSMEM16(MEMW_RS_CH0_SEG);
		if ((!doff) && (!dseg)) {
			rsbios_waitreset();
			CPU_AH = 1;
			return;
		}
		flag = MEMR_READ8(dseg, doff + R_FLAG);
		if (!(flag & RFLAG_INIT)) {
			rsbios_waitreset();
			CPU_AH = 1;
			return;
		}
		switch(CPU_AH) {
			case 0x02:
				CPU_CX = MEMR_READ16(dseg, doff + R_CNT);
				break;

			case 0x03:
				// TxRDY待ち
				if (!(iocore_inp8(0x32) & 1)) {
					if (rsbios_wait(dseg, doff, MEMR_READ8(dseg, doff + R_STIME))) {
						return;
					}
					CPU_AH = 3;
					return;
				}
				rsbios_waitcancel(dseg, doff);
				iocore_out8(0x30, CPU_AL);
				break;

			case 0x04:
				cnt = MEMR_READ16(dseg, doff + R_CNT);
				if (cnt) {
					UINT16	pos;
					BOOL	xon;

					rsbios_waitcancel(dseg, doff);
					xon = ((flag & RFLAG_XOFF) &&
						(cnt - 1 <= MEMR_READ16(dseg, doff + R_XOFF)));

					// データ引き取り
					pos = MEMR_READ16(dseg, doff + R_GETP);
					CPU_CX = MEMR_READ16(dseg, pos);

					// 次のポインタをストア
					pos += 2;
					if (pos >= MEMR_READ16(dseg, doff + R_TAILP)) {
						pos = MEMR_READ16(dseg, doff + R_HEADP);
					}
					MEMR_WRITE16(dseg, doff + R_GETP, pos);

					// カウンタをデクリメント
					cnt--;
					MEMR_WRITE16(dseg, doff + R_CNT, cnt);

					// XONを送信？
					if (xon && (rs232c.cmd & RCMD_TXEN) && (iocore_inp8(0x32) & 1)) {
						iocore_out8(0x30, RSCODE_XON);
						flag &= ~RFLAG_XOFF;
					}
					CPU_AH = (flag & RFLAG_BOVF) ? 2 : 0;
					flag &= ~(RFLAG_BFULL | RFLAG_BOVF);
					MEMR_WRITE8(dseg, doff + R_FLAG, flag);
				}
				else {
					if (flag & RFLAG_BOVF) {
						rsbios_waitcancel(dseg, doff);
						MEMR_WRITE8(dseg, doff + R_FLAG, (UINT8)(flag & ~RFLAG_BOVF));
						CPU_AH = 2;
					}
					else {
						if (rsbios_wait(dseg, doff, MEMR_READ8(dseg, doff + R_RTIME))) {
							return;
						}
						CPU_AH = 3;
					}
				}
				return;

			case 0x05:
				// 文献ではCL入力とされているが実機ではAL入力。
				iocore_out8(0x32, CPU_AL);
				if (CPU_AL & RCMD_IR) {
					rsbios_waitreset();
					flag &= ~RFLAG_INIT;
					MEMR_WRITE8(dseg, doff + R_FLAG, flag);
					sysport.c &= ~1;
					pic.pi[0].imr |= PIC_RS232C;
				}
				else if (!(CPU_AL & RCMD_RXE)) {
					sysport.c &= ~1;
					pic.pi[0].imr |= PIC_RS232C;
				}
				else {
					sysport.c |= 1;
					pic.pi[0].imr &= ~PIC_RS232C;
				}
				rs232c_irq_enable_changed();
				MEMR_WRITE8(dseg, doff + R_CMD, CPU_AL);
				break;

			case 0x06:
				CPU_CH = iocore_inp8(0x32);
				CPU_CL = iocore_inp8(0x33);
				break;
		}
		CPU_AH = 0;
		if (flag & RFLAG_BOVF) {
			MEMR_WRITE8(dseg, doff + R_FLAG, (UINT8)(flag & (~RFLAG_BOVF)));
			CPU_AH = 2;
		}
	}
	else {
		CPU_AH = 0;
	}
}

