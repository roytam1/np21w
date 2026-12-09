/**
 * @file	cmserial.h
 * @brief	シリアル クラスの宣言およびインターフェイスの定義をします
 */

#pragma once

#include "cmbase.h"

#define SERIAL_OVERLAP_COUNT	4
#define SERIAL_BLOCKBUFFER_SIZE_MAX	128
#define SERIAL_RELIABLE_WRITE_MAX	1024

/**
 * 速度テーブル
 */
const UINT32 cmserial_speed[] = {110, 300, 600, 1200, 2400, 4800,
							9600, 14400, 19200, 28800, 38400, 57600, 115200};

/**
 * @brief commng シリアル デバイス クラス
 */
class CComSerial : public CComBase
{
public:
	static CComSerial* CreateInstance(UINT nPort, UINT8 cParam, UINT32 nSpeed, UINT8 fixedspeed, UINT8 DSRcheck);

protected:
	CComSerial();
	virtual ~CComSerial();
	virtual UINT Read(UINT8* pData);
	virtual UINT Write(UINT8 cData);
	virtual UINT WriteRetry();
	virtual UINT LastWriteSuccess(); // 最後の書き込みが成功しているかチェック
	virtual UINT8 GetStat();
	virtual UINT8 IsImm();
	virtual INTPTR Message(UINT nMessage, INTPTR nParam);
	virtual void BeginBlockTransfer();
	virtual void EndBlockTransfer();

private:
	HANDLE m_hSerial;		/*!< シリアル ハンドル */
	
	OVERLAPPED m_writeovl[SERIAL_OVERLAP_COUNT];	/*!< 書き込みOVERLAPPED */
	OVERLAPPED m_readovl;	/*!< 読み込みOVERLAPPED */
	bool m_writeovl_pending[SERIAL_OVERLAP_COUNT];	/*!< 書き込みOVERLAPPED待機中 */
	UINT8 m_writeovl_buf[SERIAL_OVERLAP_COUNT][SERIAL_BLOCKBUFFER_SIZE_MAX];	/*!< Buffer owned by each pending overlapped write */
	bool m_readovl_pending;	/*!< 読み込みOVERLAPPED待機中 */
	UINT8 m_readovl_buf;	/*!< 読み込みOVERLAPPEDバッファ */
	
	bool m_blocktransfer;			/*!< ブロック単位書き込みモード */
	UINT8 m_blockbuffer[SERIAL_BLOCKBUFFER_SIZE_MAX];		/*!< ブロックバッファ */
	int m_blockbuffer_pos;		/*!< ブロックバッファ書き込み位置 */
	int m_blockbuffer_size;		/*!< ブロックバッファサイズ */

	UINT8 m_reliablewrite_buf[SERIAL_RELIABLE_WRITE_MAX];
	bool m_reliable; // 新方式
	UINT m_reliablewrite_pos;	// 送信完了済みのバイト数
	UINT m_reliablewrite_size;	// 保留中のブロックサイズ
	UINT ReliableWriteBlock(const UINT8 *data, UINT size);
	UINT ReliableWriteRetry();
	bool m_fixedspeed;	/*!< 通信速度固定 */
	UINT8 m_lastdata; // 最後に送ろうとしたデータ
	UINT8 m_lastdatafail; // データを送るのに失敗していたら0以外
	DWORD m_lastdatatime; // データを送るのに失敗した時間（あまりにも失敗し続けるようなら無視する）

	UINT8 m_errorstat; // エラー状態 (bit0: パリティ, bit1: オーバーラン, bit2: フレーミング)

	// 通信設定や信号線状態の変更保留用
	DWORD m_pendingSpeed;
	UINT8 m_pendingMode;
	bool m_speedPending;
	bool m_modePending;
	UINT8 m_command;
	bool m_commandValid;
	bool m_breakOutput;
	DWORD m_breakTick;

	void ApplyConfig();
	void ApplyCommand(UINT8 cmd);
	bool Initialize(UINT nPort, UINT8 cParam, UINT32 nSpeed, UINT8 fixedspeed, UINT8 DSRcheck);
	void CheckCommError(DWORD errorcode);
};
