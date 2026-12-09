/**
 * @file	cmpipe.cpp
 * @brief	名前付きパイプ シリアル クラスの動作の定義を行います
 */

#include "compiler.h"
#include "cmpipe.h"

#if defined(SUPPORT_NAMED_PIPE)

/**
 * インスタンス作成
 * @param[in] nPort ポート番号
 * @param[in] pipename パイプの名前
 * @param[in] servername サーバーの名前
 * @param[in] reliable 新PIPE実装
 * @return インスタンス
 */
CComPipe* CComPipe::CreateInstance(LPCTSTR pipename, LPCTSTR servername, bool reliable)
{
	CComPipe* pSerial = new CComPipe;
	pSerial->m_reliable = reliable;
	if (!pSerial->Initialize(pipename, servername))
	{
		delete pSerial;
		pSerial = NULL;
	}
	return pSerial;
}

/**
 * コンストラクタ
 */
CComPipe::CComPipe()
	: CComBase(COMCONNECT_SERIAL)
	, m_hSerial(INVALID_HANDLE_VALUE)
	, m_isserver(false)
	, m_lastdata(0)
	, m_lastdatafail(0)
	, m_lastdatatime(0)
	, m_reliable(false)
{
}

/**
 * デストラクタ
 */
CComPipe::~CComPipe()
{
	if (m_hSerial != INVALID_HANDLE_VALUE)
	{
		if(m_isserver){
			DisconnectNamedPipe(m_hSerial);
		}
		::CloseHandle(m_hSerial);
		m_hSerial = INVALID_HANDLE_VALUE;
	}
}

/**
 * 初期化
 * @param[in] nPort ポート番号
 * @param[in] pipename パイプの名前
 * @param[in] servername サーバーの名前
 * @retval true 成功
 * @retval false 失敗
 */
bool CComPipe::Initialize(LPCTSTR pipename, LPCTSTR servername)
{
	TCHAR szName[MAX_PATH];
	if(pipename==NULL || _tcslen(pipename) == 0){
		// No pipe name
		return false;
	}
	if(_tcslen(pipename) + (servername!=NULL ? _tcslen(servername) : 0) > MAX_PATH - 16){
		// too long pipe name
		return false;
	}
	if(_tcschr(pipename, '\\') != NULL || (servername!=NULL && _tcschr(servername, '\\') != NULL)){
		// cannot use \ in pipe name
		return false;
	}
	if(servername && _tcslen(servername)!=0){
		wsprintf(szName, TEXT("\\\\%s\\pipe\\%s"), servername, pipename);
	}else{
		wsprintf(szName, TEXT("\\\\.\\pipe\\%s"), pipename);
	}

	if(m_hSerial != INVALID_HANDLE_VALUE){
		if(m_isserver){
			DisconnectNamedPipe(m_hSerial);
		}
		::CloseHandle(m_hSerial);
		m_hSerial = INVALID_HANDLE_VALUE;
	}

	m_isserver = false;
	// クライアント接続をトライ
	m_hSerial = CreateFile(szName, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (m_reliable && m_hSerial != INVALID_HANDLE_VALUE) {
		DWORD mode = PIPE_READMODE_BYTE | PIPE_NOWAIT;
		if (!SetNamedPipeHandleState(m_hSerial, &mode, NULL, NULL)) {
			CloseHandle(m_hSerial);
			m_hSerial = INVALID_HANDLE_VALUE;
		}
	}
	if (m_hSerial == INVALID_HANDLE_VALUE) {
		// サーバーで再トライ
		m_hSerial = CreateNamedPipe(szName, PIPE_ACCESS_DUPLEX, PIPE_TYPE_BYTE|PIPE_NOWAIT, 1, 1024, 1024, 500, NULL);
		if (m_hSerial == INVALID_HANDLE_VALUE) {
			return false;
		}
		m_isserver = true;
		//ConnectNamedPipe(m_hSerial, NULL); // With a nonblocking-wait handle, the connect operation returns zero immediately, and the GetLastError function returns ERROR_PIPE_LISTENING. とのことなので常時0
	}

	if (m_reliable && m_isserver) ConnectNamedPipe(m_hSerial, NULL);
	if (pipename != m_pipename) _tcscpy(m_pipename, pipename);
	if (servername != m_pipeserv) {
		if (servername) _tcscpy(m_pipeserv, servername);
		else m_pipeserv[0] = 0;
	}

	return true;
}

static bool IsPipeDisconnected(DWORD error)
{
	return error == ERROR_BROKEN_PIPE || error == ERROR_PIPE_NOT_CONNECTED ||
		error == ERROR_NO_DATA || error == ERROR_BAD_PIPE || error == ERROR_PIPE_LISTENING;
}

bool CComPipe::EnsureConnected(bool* disconnected)
{
	DWORD available = 0;
	if (disconnected) *disconnected = false;
	if (m_hSerial == INVALID_HANDLE_VALUE) {
		if (!Initialize(m_pipename, m_pipeserv)) {
			if (disconnected) *disconnected = true;
			return false;
		}
	}
	if (PeekNamedPipe(m_hSerial, NULL, 0, NULL, &available, NULL)) return true;
	DWORD err = GetLastError();
	bool noPeer = IsPipeDisconnected(err);
	if (m_isserver) {
		if (err == ERROR_BROKEN_PIPE || err == ERROR_NO_DATA) {
			DisconnectNamedPipe(m_hSerial);
		}
		if (ConnectNamedPipe(m_hSerial, NULL)) {
			if (PeekNamedPipe(m_hSerial, NULL, 0, NULL, &available, NULL)) return true;
		} else if (GetLastError() == ERROR_PIPE_CONNECTED) {
			return true;
		}
		if (disconnected) *disconnected = noPeer || IsPipeDisconnected(GetLastError());
		return false;
	}
	if (noPeer) Initialize(m_pipename, m_pipeserv);
	if (disconnected) *disconnected = noPeer;
	return false;
}

UINT CComPipe::FinishWrite()
{
	m_lastdatafail = 0;
	m_lastdata = 0;
	m_lastdatatime = 0;
	return 1;
}

UINT CComPipe::ReliableRead(UINT8* pData)
{
	DWORD count = 0;
	if (!EnsureConnected()) return 0;
	if (!PeekNamedPipe(m_hSerial, NULL, 0, NULL, &count, NULL) || !count) return 0;
	count = 0;
	return ::ReadFile(m_hSerial, pData, 1, &count, NULL) && count == 1;
}

UINT CComPipe::ReliableWriteRetry()
{
	DWORD count = 0;
	bool disconnected;
	if (!m_lastdatafail) return 1;
	if (!EnsureConnected(&disconnected)) {
		// 未接続なら送信データは虚空に消える
		return disconnected ? FinishWrite() : 0;
	}
	if (!::WriteFile(m_hSerial, &m_lastdata, 1, &count, NULL)) {
		if (IsPipeDisconnected(GetLastError())) return FinishWrite();
		return 0;
	}
	if (count != 1) return 0;
	return FinishWrite();
}


/**
 * 読み込み
 * @param[out] pData バッファ
 * @return サイズ
 */
UINT CComPipe::Read(UINT8* pData)
{
	if (m_reliable) return ReliableRead(pData);
	DWORD dwReadSize;
	if (m_hSerial == INVALID_HANDLE_VALUE) {
		return 0;
	}
	if (PeekNamedPipe(m_hSerial, NULL, 0, NULL, &dwReadSize, NULL)){
		if(dwReadSize > 0){
			if (::ReadFile(m_hSerial, pData, 1, &dwReadSize, NULL))
			{
				return 1;
			}
		}
	}else{
		DWORD err = GetLastError();
		if(m_isserver){
			if(err==ERROR_BROKEN_PIPE){
				DisconnectNamedPipe(m_hSerial);
				ConnectNamedPipe(m_hSerial, NULL);
			}
		}else{
			if(err==ERROR_PIPE_NOT_CONNECTED){
				Initialize(m_pipename, m_pipeserv);
			}
		}
	}
	return 0;
}

/**
 * 書き込み
 * @param[out] cData データ
 * @return サイズ
 */
UINT CComPipe::Write(UINT8 cData)
{
	if (m_reliable) {
		if (m_lastdatafail) return 0;
		m_lastdata = cData;
		m_lastdatafail = 1;
		return ReliableWriteRetry();
	}
	DWORD dwWrittenSize = 0;
	if (m_hSerial == INVALID_HANDLE_VALUE) return FinishWrite();
	BOOL result = ::WriteFile(m_hSerial, &cData, 1, &dwWrittenSize, NULL);
	if (!result && IsPipeDisconnected(GetLastError())) return FinishWrite();
	if (result && dwWrittenSize == 1) return FinishWrite();
	if (m_lastdatafail && GetTickCount() - m_lastdatatime > 1000) {
		return FinishWrite(); // バッファデータが減りそうにないならあきらめる
	}
	m_lastdatafail = 1;
	m_lastdata = cData;
	m_lastdatatime = GetTickCount();
	return 0;
}

/**
 * 書き込みリトライ
 * @return サイズ
 */
UINT CComPipe::WriteRetry()
{
	if (m_reliable) return ReliableWriteRetry();
	if (m_lastdatafail) {
		DWORD dwWrittenSize = 0;
		if (m_hSerial == INVALID_HANDLE_VALUE) return FinishWrite();
		BOOL result = ::WriteFile(m_hSerial, &m_lastdata, 1, &dwWrittenSize, NULL);
		if (!result && IsPipeDisconnected(GetLastError())) return FinishWrite();
		if (result && dwWrittenSize == 1) return FinishWrite();
		if (GetTickCount() - m_lastdatatime > 1000) {
			return FinishWrite(); // バッファデータが減りそうにないならあきらめる
		}
		return 0;
	}
	return 1;
}

/**
 * 最後の書き込みが成功しているかチェック
 * @return サイズ
 */
UINT CComPipe::LastWriteSuccess()
{
	if (m_reliable) return !m_lastdatafail;
	if(m_lastdatafail && GetTickCount() - m_lastdatatime > 3000){
		return 1; // 3秒間バッファデータが減りそうにないならあきらめる
	}
	if(m_lastdatafail){
		return 0;
	}
	return 1;
}

/**
 * ステータスを得る
 * bit 7: ~CI (RI, RING)
 * bit 6: ~CS (CTS)
 * bit 5: ~CD (DCD, RLSD)
 * bit 4: reserved
 * bit 3: reserved
 * bit 2: reserved
 * bit 1: reserved
 * bit 0: ~DSR (DR)
 * @return ステータス
 */
UINT8 CComPipe::GetStat()
{
	if (m_reliable) return EnsureConnected() ? 0x80 : 0xe1;
	UINT8 ret = 0xa0;
	DWORD dwReadSize;
	if (m_hSerial == INVALID_HANDLE_VALUE) {
		ret = 0xe1;
	}else if (!PeekNamedPipe(m_hSerial, NULL, 0, NULL, &dwReadSize, NULL)){
		DWORD err = GetLastError();
		if(err==ERROR_BAD_PIPE){
			ret = 0xe1;
		}else{
			if(m_isserver){
				if(err==ERROR_BROKEN_PIPE){
					ret = 0xe1;
				}
			}else{
				if(err==ERROR_PIPE_NOT_CONNECTED){
					ret = 0xe1;
				}
			}
		}
	}
	return ret;
}

/**
 * STROBEなしで即時書き込み？
 */
UINT8 CComPipe::IsImm()
{
	return 0;
}

/**
 * メッセージ
 * @param[in] nMessage メッセージ
 * @param[in] nParam パラメタ
 * @return リザルト コード
 */
INTPTR CComPipe::Message(UINT nMessage, INTPTR nParam)
{
	switch (nMessage)
	{
		case COMMSG_PURGE:
			{
				if (m_reliable) break; // 受信破棄要求で保留中の送信データを消さない
				m_lastdatafail = 0;
				m_lastdata = 0;
				m_lastdatatime = 0;
			}
			break;

		default:
			break;
	}
	return 0;
}

#endif
