/**
 * @file	serial.c
 * @brief	Keyboard & RS-232C Interface
 *
 * 関連：pit.c, sysport.c
 */

#include	"compiler.h"
#include	"cpucore.h"
#include	"commng.h"
#include	"pccore.h"
#include	"iocore.h"
#include	"keystat.h"
#include	"bios/bios.h"


// ---- Keyboard

void keyboard_callback(NEVENTITEM item) {

	if (item->flag & NEVENT_SETEVENT) {
		if ((keybrd.ctrls) || (keybrd.buffers)) {
			if (!(keybrd.status & 2)) {
				keybrd.status |= 2;
				if (keybrd.ctrls) {
					keybrd.ctrls--;
					keybrd.data = keybrd.ctr[keybrd.ctrpos];
					keybrd.ctrpos = (keybrd.ctrpos + 1) & KB_CTRMASK;
				}
				else if (keybrd.buffers) {
					keybrd.buffers--;
					keybrd.data = keybrd.buf[keybrd.bufpos];
					keybrd.bufpos = (keybrd.bufpos + 1) & KB_BUFMASK;
				}
//				TRACEOUT(("recv -> %02x", keybrd.data));
			}
			pic_setirq(1);
			nevent_set(NEVENT_KEYBOARD, keybrd.xferclock,
										keyboard_callback, NEVENT_RELATIVE);
		}
	}
}

static void IOOUTCALL keyboard_o41(UINT port, REG8 dat) {

	if (keybrd.cmd & 1) {
//		TRACEOUT(("send -> %02x", dat));
		keystat_ctrlsend(dat);
	}
	else {
		keybrd.mode = dat;
	}
	(void)port;
}

static void IOOUTCALL keyboard_o43(UINT port, REG8 dat) {

//	TRACEOUT(("out43 -> %02x %.4x:%.8x", dat, CPU_CS, CPU_EIP));
	if ((!(dat & 0x08)) && (keybrd.cmd & 0x08)) {
		keyboard_resetsignal();
	}
	if (dat & 0x10) {
		keybrd.status &= ~(0x38);
	}
	keybrd.cmd = dat;
	(void)port;
}

static REG8 IOINPCALL keyboard_i41(UINT port) {

	(void)port;
	keybrd.status &= ~2;
	pic_resetirq(1);
//	TRACEOUT(("in41 -> %02x %.4x:%.8x", keybrd.data, CPU_CS, CPU_EIP));
	return(keybrd.data);
}

static REG8 IOINPCALL keyboard_i43(UINT port) {

	(void)port;
//	TRACEOUT(("in43 -> %02x %.4x:%.8x", keybrd.status, CPU_CS, CPU_EIP));
	return(keybrd.status | 0x85);
}


// ----

static const IOOUT keybrdo41[2] = {
					keyboard_o41,	keyboard_o43};

static const IOINP keybrdi41[2] = {
					keyboard_i41,	keyboard_i43};


void keyboard_reset(const NP2CFG *pConfig) {

	ZeroMemory(&keybrd, sizeof(keybrd));
	keybrd.data = 0xff;
	keybrd.mode = 0x5e;

	(void)pConfig;
}

void keyboard_bind(void) {

	keystat_ctrlreset();
	keyboard_changeclock();
	iocore_attachsysoutex(0x0041, 0x0cf1, keybrdo41, 2);
	iocore_attachsysinpex(0x0041, 0x0cf1, keybrdi41, 2);
}

void keyboard_resetsignal(void) {

	nevent_reset(NEVENT_KEYBOARD);
	keybrd.cmd = 0;
	keybrd.status = 0;
	keybrd.ctrls = 0;
	keybrd.buffers = 0;
	keystat_ctrlreset();
	keystat_resendstat();
}

void keyboard_ctrl(REG8 data) {

	if ((data == 0xfa) || (data == 0xfc)) {
		keybrd.ctrls = 0;
	}
	if (keybrd.ctrls < KB_CTR) {
		keybrd.ctr[(keybrd.ctrpos + keybrd.ctrls) & KB_CTRMASK] = data;
		keybrd.ctrls++;
		if (!nevent_iswork(NEVENT_KEYBOARD)) {
			nevent_set(NEVENT_KEYBOARD, keybrd.xferclock,
										keyboard_callback, NEVENT_ABSOLUTE);
		}
	}
}

void keyboard_send(REG8 data) {

	if (keybrd.buffers < KB_BUF) {
		keybrd.buf[(keybrd.bufpos + keybrd.buffers) & KB_BUFMASK] = data;
		keybrd.buffers++;
		if (!nevent_iswork(NEVENT_KEYBOARD)) {
			nevent_set(NEVENT_KEYBOARD, keybrd.xferclock,
										keyboard_callback, NEVENT_ABSOLUTE);
		}
	}
	else {
		keybrd.status |= 0x10;
	}
}

void keyboard_changeclock(void) {

	keybrd.xferclock = pccore.realclock / 1920;
}



// ---- RS-232C

	COMMNG	cm_rs232c = NULL;

#define RS232C_HOST_SIZE 4096
#define RS232C_HOST_WRITE_MAX 1024
#define RS232C_FIFO_SIZE 16
#define RS232C_IRQ_TX 1
#define RS232C_IRQ_RX 2
#define RS232C_IRQ_RXEND 4

static struct {
	UINT8 rxhost[RS232C_HOST_SIZE];
	UINT8 txhost[RS232C_HOST_SIZE];
	UINT rxhr, rxhw, rxhn;
	UINT txhr, txhw, txhn;
	UINT8 rx[RS232C_FIFO_SIZE];
	UINT8 tx[RS232C_FIFO_SIZE];
	UINT rxr, rxw, rxn;
	UINT txr, txw, txn;
	UINT8 shift;
	UINT8 shifting;
	UINT8 hostpending;
	UINT8 rxidle;
	UINT8 txsignals;
	UINT8 rxirqwait;
	UINT8 modem;
	UINT8 modemdelta;
	UINT8 modemvalid;
} uart;

#if defined(SUPPORT_RS232C_FIFO)
static void rs232c_sample_modem(void);
#endif

static BOOL rs232c_fifomode(void) {
#if defined(SUPPORT_RS232C_FIFO)
	return (rs232cfifo.port138 & 1) != 0;
#else
	return FALSE;
#endif
}

static UINT rs232c_capacity(void) {
	return rs232c_fifomode() ? RS232C_FIFO_SIZE : 1;
}

static BOOL rs232c_rx_irq_enabled(void) {
	if (!(rs232c.cmd & 4)) return FALSE;
//#if defined(SUPPORT_RS232C_FIFO)
//	if (rs232c_fifomode()) return TRUE;
//#endif
	return (sysport.c & 1) != 0;
}

static BOOL rs232c_ctsblocked(void) {
#if defined(_WINDOWS)
	if (cm_rs232c && cm_rs232c->connect == COMCONNECT_SERIAL) {
		return cm_rs232c->msg(cm_rs232c, COMMSG_GETCTS, 0) < 0;
	}
#endif
	return FALSE;
}

static void rs232c_update_status(void) {
	// FIFOのTxRDYはFIFOが空で送信待ちの時に立てる
	rs232c.result &= ~7;
	if (!uart.txn) rs232c.result |= 1;
	if (uart.rxn) {
		rs232c.result |= 2;
		rs232c.data = uart.rx[uart.rxr];
	}
	if (!uart.shifting && (!rs232c_fifomode() || !uart.txn)) rs232c.result |= 4;
}

#if defined(SUPPORT_RS232C_FIFO)
static UINT rs232c_rxtrigger(void) {
	static const UINT trigger[4] = {1, 4, 8, 14};
	return trigger[(rs232cfifo.port138 >> 6) & 3];
}
#endif

static void rs232c_irq_update(void) {
	UINT8 txsignals = 0;
	BOOL rxenabled = rs232c_rx_irq_enabled();
	BOOL rx = rxenabled && (rs232c.result & 2);
	if (rs232c.cmd & 1) {
		if ((sysport.c & 4) && (rs232c.result & 1) &&
			(rs232c_fifomode() || !rs232c_ctsblocked())) txsignals |= 4;
		if ((sysport.c & 2) && (rs232c.result & 4)) txsignals |= 2;
	}
#if defined(SUPPORT_RS232C_FIFO)
	if (rs232c_fifomode()) {
		if (!rxenabled) {
			rs232cfifo.irqflag &= ~(RS232C_IRQ_RX | RS232C_IRQ_RXEND);
			uart.rxirqwait = 0;
		}
		else if (!rx) {
			// FIFOが空になっても受信終了通知は136hで確認されるまで保持
			rs232cfifo.irqflag &= ~RS232C_IRQ_RX;
			uart.rxirqwait = 0;
		}
		else {
			// 新たな受信が始まったら前の空状態の通知は無効
			rs232cfifo.irqflag &= ~RS232C_IRQ_RXEND;
			// 閾値未満の受信も04hで通知　06hは従来の受信終了通知限定
			if (!uart.rxirqwait && (uart.rxn >= rs232c_rxtrigger() || uart.rxidle >= 4)) {
				rs232cfifo.irqflag |= RS232C_IRQ_RX;
			}
		}
		// TxRDY/TxEMPは独立
		if (txsignals & ~uart.txsignals) rs232cfifo.irqflag |= RS232C_IRQ_TX;
		if (!txsignals) rs232cfifo.irqflag &= ~RS232C_IRQ_TX;
		uart.txsignals = txsignals;
		if (rs232cfifo.irqflag) pic_setirq(4);
		else pic_resetirq(4);
		return;
	}
#endif
	if (rx || txsignals) pic_setirq(4);
	else pic_resetirq(4);
}

void rs232c_irq_enable_changed(void) {
	rs232c_irq_update();
}

static void rs232c_rx_reset(BOOL host) {
	uart.rxr = uart.rxw = uart.rxn = 0;
	uart.rxidle = 0;
	uart.rxirqwait = 0;
	if (host) uart.rxhr = uart.rxhw = uart.rxhn = 0;
#if defined(SUPPORT_RS232C_FIFO)
	rs232cfifo.irqflag &= ~(RS232C_IRQ_RX | RS232C_IRQ_RXEND);
#endif
	rs232c_update_status();
}

static void rs232c_tx_reset(void) {
	// FIFOリセットは未送信の保持レジスタだけ破棄
	// 送信シフトレジスタおよびホストのバッファデータはそのまま送る
	uart.txr = uart.txw = uart.txn = 0;
	uart.txsignals = 0;
#if defined(SUPPORT_RS232C_FIFO)
	rs232cfifo.irqflag &= ~RS232C_IRQ_TX;
#endif
	rs232c_update_status();
}

void rs232c_construct(void) {
	if (cm_rs232c) commng_destroy(cm_rs232c);
	cm_rs232c = NULL;
}

void rs232c_destruct(void) {
	commng_destroy(cm_rs232c);
	cm_rs232c = NULL;
}

void rs232c_open(void) {
	if (cm_rs232c == NULL) {
		cm_rs232c = commng_create(COMCREATE_SERIAL, FALSE);
		if (cm_rs232c) {
			if (rs232c.pos >= 2 || ((pit.ch + 2)->flag & PIT_FLAG_I)) {
				pit_setrs232cspeed((pit.ch + 2)->value);
			}
#if defined(SUPPORT_RS232C_FIFO)
			rs232c_vfast_setrs232cspeed(rs232cfifo.vfast);
#endif
			cm_rs232c->msg(cm_rs232c, COMMSG_SETCOMMAND, (INTPTR)&rs232c.cmd);
		}
	}
}

static void rs232c_host_receive(void) {
	UINT i;
	if (!cm_rs232c || !(rs232c.cmd & 4)) return;
	for (i = 0; i < 64 && uart.rxhn < RS232C_HOST_SIZE; i++) {
		if (!cm_rs232c->read(cm_rs232c, &uart.rxhost[uart.rxhw])) break;
		uart.rxhw = (uart.rxhw + 1) % RS232C_HOST_SIZE;
		uart.rxhn++;
	}
}

BOOL rs232c_host_tx_pending(void) {
	return uart.txhn != 0 || uart.hostpending != 0;
}

void rs232c_host_transmit(void) {
	UINT i;
	UINT limit = 64;
	if (!cm_rs232c) return;
#if defined(COMMNG_SUPPORT_WRITEBLOCK)
	if (cm_rs232c->connect == COMCONNECT_SERIAL) limit = RS232C_HOST_WRITE_MAX;
#endif
	// バックエンドに渡したデータの送信完了まで次のデータは渡さない。
	if (uart.hostpending) {
		cm_rs232c->writeretry(cm_rs232c);
		if (!cm_rs232c->lastwritesuccess(cm_rs232c)) return;
		uart.hostpending = 0;
	}
	for (i = 0; i < limit && uart.txhn;) {
		UINT size = 1;
#if defined(COMMNG_SUPPORT_WRITEBLOCK)
		INTPTR accepted = 0;
		if (cm_rs232c->connect == COMCONNECT_SERIAL) {
			COMWRITEBLOCK block;
			// リングバッファの連続領域をそのまま渡す。
			block.data = &uart.txhost[uart.txhr];
			block.size = RS232C_HOST_SIZE - uart.txhr;
			if (block.size > uart.txhn) block.size = uart.txhn;
			if (block.size > limit - i) block.size = limit - i;
			accepted = cm_rs232c->msg(cm_rs232c, COMMSG_WRITEBLOCK, (INTPTR)&block);
			if (accepted < 0) {
				uart.hostpending = 1;
				break;
			}
			if (accepted > 0) size = (UINT)accepted;
		}
		if (!accepted)
#endif
		{
			if (i >= 64) break;
			cm_rs232c->write(cm_rs232c, uart.txhost[uart.txhr]);
		}
		uart.txhr = (uart.txhr + size) % RS232C_HOST_SIZE;
		uart.txhn -= size;
		i += size;
		if (!cm_rs232c->lastwritesuccess(cm_rs232c)) {
			uart.hostpending = 1;
			break;
		}
	}
}

static void rs232c_tx_start(void) {
	if (!uart.shifting && uart.txn && (rs232c.cmd & 1) &&
		(rs232c_fifomode() || !rs232c_ctsblocked())) {
		uart.shift = uart.tx[uart.txr];
		uart.txr = (uart.txr + 1) % RS232C_FIFO_SIZE;
		uart.txn--;
		uart.shifting = 1;
	}
}

// 通信設定の適用
void rs232c_applyconfig(void) {
#if defined(_WINDOWS)
#if defined(SUPPORT_RS232C_FIFO)
	if (!(rs232cfifo.vfast & 0x80))
#endif
	{
		if ((pit.ch[2].ctrl & PIT_CTRL_RL) == PIT_RL_ALL && (pit.ch[2].flag & PIT_FLAG_W)) return;
	}
	if (cm_rs232c && cm_rs232c->connect == COMCONNECT_SERIAL) {
		cm_rs232c->msg(cm_rs232c, COMMSG_APPLYCONFIG, 0);
	}
#endif
}

// 1文字時間ごとに呼ばれる
void rs232c_callback(void) {
	rs232c_open();
	rs232c_applyconfig();
#if defined(SUPPORT_RS232C_FIFO)
	if (rs232c_fifomode()) rs232c_sample_modem();
#endif
	rs232c_host_receive();
	rs232c_host_transmit();
	if (uart.rxirqwait) uart.rxirqwait--;
	if ((rs232c.cmd & 4) && uart.rxhn && uart.rxn < rs232c_capacity()) {
		uart.rx[uart.rxw] = uart.rxhost[uart.rxhr];
		uart.rxw = (uart.rxw + 1) % RS232C_FIFO_SIZE;
		uart.rxn++;
		uart.rxhr = (uart.rxhr + 1) % RS232C_HOST_SIZE;
		uart.rxhn--;
		uart.rxidle = 0;
	}
	else if (uart.rxn && uart.rxidle < 255) {
		uart.rxidle++;
	}
	if (uart.shifting && uart.txhn < RS232C_HOST_SIZE) {
		uart.txhost[uart.txhw] = uart.shift;
		uart.txhw = (uart.txhw + 1) % RS232C_HOST_SIZE;
		uart.txhn++;
		uart.shifting = 0;
	}
	rs232c_tx_start();
	rs232c_host_transmit();
	rs232c_update_status();
	rs232c_irq_update();
}

UINT8 rs232c_stat(void) {
	rs232c_open();
	return cm_rs232c ? cm_rs232c->getstat(cm_rs232c) : 0xf1;
}

UINT8 rs232c_geterror(void) {
	UINT8 errorcode = 0;
	if (cm_rs232c) cm_rs232c->msg(cm_rs232c, COMMSG_GETERROR, (INTPTR)&errorcode);
	return errorcode;
}

void rs232c_clearerror(void) {
	if (cm_rs232c) cm_rs232c->msg(cm_rs232c, COMMSG_CLRERROR, 0);
}

void rs232c_midipanic(void) {
	if (cm_rs232c) cm_rs232c->msg(cm_rs232c, COMMSG_MIDIRESET, 0);
}

static void IOOUTCALL rs232c_o30(UINT port, REG8 dat) {
	if (port == 0x130 && !rs232c_fifomode()) return;
	if (rs232c_fifomode() && !(rs232c.cmd & 1)) return;
	rs232c_open();
	if (!nevent_iswork(NEVENT_RS232C)) pit_rs232c_rearm();
	if (uart.txn >= rs232c_capacity()) return; // 未送信データを上書きしない
	uart.tx[uart.txw] = dat;
	uart.txw = (uart.txw + 1) % RS232C_FIFO_SIZE;
	uart.txn++;
	rs232c_tx_start();
	rs232c_update_status();
#if defined(SUPPORT_RS232C_FIFO)
	rs232cfifo.irqflag &= ~RS232C_IRQ_TX;
	// 送信データ追加
	uart.txsignals = 0;
	if (rs232c_fifomode() && !rs232cfifo.irqflag) pic_resetirq(4);
#endif
}

// I/O 32h モードセット,コマンドワード Write
static void IOOUTCALL rs232c_o32(UINT port, REG8 dat) {

	if (!(dat & 0xfd)) {
		rs232c.dummyinst++;
	}
	else {
		if ((rs232c.dummyinst >= 3) && (dat == 0x40)) {
			rs232c.pos = 0;
		}
		rs232c.dummyinst = 0;
	}
	switch(rs232c.pos) {
		case 0x00:			// reset
			rs232c_rx_reset(TRUE);
			uart.shifting = 0;
			rs232c_tx_reset();
			rs232c_clearerror();
			rs232c.pos++;
			break;

		case 0x01:			// mode
			rs232c.rawmode = dat;
			if (!(dat & 0x03)) {
				rs232c.mul = 10 * 16;
			}
			else {
				rs232c.mul = ((dat >> 1) & 6) + 10;
				if (dat & 0x10) {
					rs232c.mul += 2;
				}
				switch(dat & 0xc0) {
					case 0x80:
						rs232c.mul += 3;
						break;
					case 0xc0:
						rs232c.mul += 4;
						break;
					default:
						rs232c.mul += 2;
						break;
				}
				switch(dat & 0x03) {
					case 0x01:
						rs232c.mul >>= 1;
						break;
					case 0x03:
						rs232c.mul *= 32;
						break;
					default:
						rs232c.mul *= 8;
						break;
				}
			}
			pit_setrs232cspeed((pit.ch + 2)->value);
			pit_rs232c_rearm();
			rs232c.pos++;
			break;

		case 0x02:			// cmd
			if(dat & 0x40){
				// reset
				rs232c.pos = 1;
				rs232c_rx_reset(TRUE);
				uart.shifting = 0;
				rs232c_tx_reset();
				rs232c_clearerror();
			}
			if(dat & 0x10){
				rs232c_clearerror();
			}
			rs232c.cmd = dat;
			if (cm_rs232c) {
				cm_rs232c->msg(cm_rs232c, COMMSG_SETCOMMAND, (INTPTR)&rs232c.cmd);
			}
			if (!nevent_iswork(NEVENT_RS232C)) pit_rs232c_rearm();
			rs232c_irq_update();
			break;
	}
	(void)port;
}

// I/O 30h / 130h データレジスタ
static REG8 IOINPCALL rs232c_i30(UINT port) {
	UINT8 ret = rs232c.data;
	if (port == 0x130 && !rs232c_fifomode()) return 0xff;
	if (uart.rxn) {
		ret = uart.rx[uart.rxr];
		uart.rxr = (uart.rxr + 1) % RS232C_FIFO_SIZE;
		uart.rxn--;
		uart.rxidle = 0;
		uart.rxirqwait = 0;
		rs232c.data = ret;
		rs232c_update_status();
#if defined(SUPPORT_RS232C_FIFO)
		if (rs232c_fifomode()) {
			if (uart.rxn < rs232c_rxtrigger()) rs232cfifo.irqflag &= ~RS232C_IRQ_RX;
			// 最後の受信データを読み出した時だけ受信終了通知
			// 空のFIFOを再度読んでも再割り込みしない
			if (!uart.rxn && rs232c_rx_irq_enabled()) {
				rs232cfifo.irqflag |= RS232C_IRQ_RXEND;
				pic_setirq(4);
			}
			else if (!rs232cfifo.irqflag) {
				pic_resetirq(4);
			}
		}
		else
#endif
		if (!(rs232c.result & 2) && !((rs232c.cmd & 1) &&
			((sysport.c & 4 && rs232c.result & 1 && !rs232c_ctsblocked()) ||
			(sysport.c & 2 && rs232c.result & 4)))) pic_resetirq(4);
	}
	return ret;
}

static REG8 IOINPCALL rs232c_i32(UINT port) {
	UINT8 ret = rs232c.result | ((rs232c_geterror() & ((rs232c.rawmode & 3) ? 0x0f : 7)) << 3);
	(void)port;
	if (!(rs232c_stat() & 1)) ret |= 0x80;
	return ret;
}

#if defined(SUPPORT_RS232C_FIFO)
static REG8 IOINPCALL rs232c_i132(UINT port) {
	UINT8 ret = rs232c.result;
	(void)port;
	ret = ((ret >> 2) & 1) | ((ret << 1) & 6) | ((rs232c_geterror() << 3) & 0x78);
	if (!(rs232c_stat() & 1)) ret |= 0x80;
	return ret;
}

static void rs232c_sample_modem(void) {
	UINT8 stat = rs232c_stat();
	UINT8 now = 0;
	if (!(stat & 0x20)) now |= 0x80;
	if (!(stat & 0x80)) now |= 0x40;
	if (!(stat & 0x01)) now |= 0x20;
	if (!(stat & 0x40)) now |= 0x10;
	if (uart.modemvalid) uart.modemdelta |= (uart.modem ^ now) >> 4;
	uart.modem = now;
	uart.modemvalid = 1;
}

static REG8 IOINPCALL rs232c_i134(UINT port) {
	UINT8 ret;
	(void)port;
	rs232c_sample_modem();
	ret = uart.modem | uart.modemdelta;
	uart.modemdelta = 0;
	return ret;
}

static REG8 IOINPCALL rs232c_i136(UINT port) {
	UINT8 cause = 1;
	(void)port;
	rs232cfifo.port136 ^= 0x40;
	if (rs232cfifo.irqflag & RS232C_IRQ_RX) {
		cause = 4;
		rs232cfifo.irqflag &= ~RS232C_IRQ_RX;
		uart.rxirqwait = 4;
	}
	else if (rs232cfifo.irqflag & RS232C_IRQ_RXEND) {
		cause = 6;
		rs232cfifo.irqflag &= ~RS232C_IRQ_RXEND;
	}
	else if (rs232cfifo.irqflag & RS232C_IRQ_TX) {
		cause = 2;
		rs232cfifo.irqflag &= ~RS232C_IRQ_TX;
	}
	rs232cfifo.port136 = (rs232cfifo.port136 & 0xf0) | cause;
	pic_resetirq(4);
	if (rs232cfifo.irqflag) pic_setirq(4);
	return rs232cfifo.port136;
}

static void IOOUTCALL rs232c_o138(UINT port, REG8 dat) {
	BOOL changed = ((rs232cfifo.port138 ^ dat) & 1) != 0;
	(void)port;
	rs232cfifo.port138 = dat & ~6; // リセットビットは自動クリア
	if (changed || (dat & 2)) rs232c_rx_reset(FALSE);
	if (changed || (dat & 4)) rs232c_tx_reset();
	if ((dat & 1) && !nevent_iswork(NEVENT_RS232C)) pit_rs232c_rearm();
	rs232c_irq_update();
}

static REG8 IOINPCALL rs232c_i138(UINT port) {
	(void)port;
	return rs232cfifo.port138;
}

// V-FASTモード通信速度設定　関連: pit.c pit_setrs232cspeed
void rs232c_vfast_setrs232cspeed(UINT8 value) {
	if(value == 0) return;
	if(!(rs232cfifo.vfast & 0x80)) return; // V FASTモードでない場合はなにもしない
	if (cm_rs232c) {
		int speedtbl[16] = {
			0, 115200, 57600, 38400,
			28800, 0, 19200, 0,
			14400, 0, 0, 0,
			9600, 0, 0, 0,
		}; // V-FAST通信速度テーブル
		int newspeed;
		newspeed = speedtbl[rs232cfifo.vfast & 0xf];
		if (!newspeed) newspeed = 9600;
		cm_rs232c->msg(cm_rs232c, COMMSG_CHANGESPEED, (INTPTR)&newspeed);
	}
}

// V-FASTモードレジスタ
static void IOOUTCALL rs232c_o13a(UINT port, REG8 dat) {

	if((rs232cfifo.vfast & 0x80) && !(dat & 0x80)){
		PITCH	pitch;
		// V FASTモード解除
		rs232cfifo.vfast = dat;
		pitch = pit.ch + 2;
		pit_setrs232cspeed(pitch->value);
	}else{
		// V FASTモードセット
		rs232cfifo.vfast = dat;
		rs232c_vfast_setrs232cspeed(rs232cfifo.vfast);
	}
	pit_rs232c_rearm();
	(void)port;
}
static REG8 IOINPCALL rs232c_i13a(UINT port) {

	UINT8 ret = rs232cfifo.vfast;
	return(ret);
}
#endif



// ----

static const IOOUT rs232co30[2] = {
					rs232c_o30,	rs232c_o32};

static const IOINP rs232ci30[2] = {
					rs232c_i30,	rs232c_i32};

void rs232c_reset(const NP2CFG *pConfig) {

	rsbios_waitreset();

	commng_destroy(cm_rs232c);
	cm_rs232c = NULL;
	rs232c.result = 0x05;
	rs232c.data = 0xff;
	rs232c.send = 1;
	rs232c.pos = 0;
	rs232c.cmd = 0x27; // デフォルトで送受信許可
	rs232c.cmdvalid = 1; // ステートセーブ互換性維持用
	rs232c.reserved = 0;
	rs232c.dummyinst = 0;
	rs232c.mul = 10 * 16;
	rs232c.rawmode = 0;
	ZeroMemory(&uart, sizeof(uart));

#if defined(SUPPORT_RS232C_FIFO)
	ZeroMemory(&rs232cfifo, sizeof(rs232cfifo));
#endif
	
	if (cm_rs232c == NULL) {
		cm_rs232c = commng_create(COMCREATE_SERIAL, TRUE);
	}
	
	(void)pConfig;
}

void rs232c_bind(void) {

	iocore_attachsysoutex(0x0030, 0x0cf1, rs232co30, 2);
	iocore_attachsysinpex(0x0030, 0x0cf1, rs232ci30, 2);
	
#if defined(SUPPORT_RS232C_FIFO)
	iocore_attachout(0x130, rs232c_o30);
	iocore_attachinp(0x130, rs232c_i30);
	iocore_attachout(0x132, rs232c_o32);
	iocore_attachinp(0x132, rs232c_i132);
	//iocore_attachout(0x134, rs232c_o134);
	iocore_attachinp(0x134, rs232c_i134);
	//iocore_attachout(0x136, rs232c_o136);
	iocore_attachinp(0x136, rs232c_i136);
	iocore_attachout(0x138, rs232c_o138);
	iocore_attachinp(0x138, rs232c_i138);
	iocore_attachout(0x13a, rs232c_o13a);
	iocore_attachinp(0x13a, rs232c_i13a);
#endif

	// ステートセーブ互換性維持用
	if(!rs232c.cmdvalid){
		rs232c.cmd = 0x27; // デフォルトで送受信許可
		rs232c.cmdvalid = 1;
	}
}


void rs232c_afterload(void) {
	rsbios_waitreset();
	ZeroMemory(&uart, sizeof(uart));
	if (cm_rs232c) cm_rs232c->msg(cm_rs232c, COMMSG_SETCOMMAND, (INTPTR)&rs232c.cmd);
#if defined(SUPPORT_RS232C_FIFO)
	rs232cfifo.irqflag = 0;
#endif
	rs232c_update_status();
	rs232c_irq_update();
}
