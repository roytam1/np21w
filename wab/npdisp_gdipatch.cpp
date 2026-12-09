/**
 * @file	npdisp_gdipatch.cpp
 * @brief	Implementation of the Neko Project II Display Adapter GDI Patch
 */

#include	"compiler.h"

#if defined(SUPPORT_WAB_NPDISP) && defined(SUPPORT_NPDISP_GDIPATCH)

#include	<map>
#include	<vector>
#include	<stdio.h>
#include	<stdarg.h>

#include	"pccore.h"
#include	"cpucore.h"
#include	"npdispdef.h"
#include	"npdisp.h"
#include	"npdisp_mem.h"
#include	"npdisp_gdipatch_api.h"

#if defined(CPUCORE_IA32) && !defined(SUPPORT_IA32_HAXM) && !defined(SUPPORT_IA32_WHPX)
#include	"npdisp_gdipatch_data.h"

#if 0
static void trace_fmt_gdipatch(const char* fmt, ...)
{
	char stmp[2048];
	va_list ap;
	va_start(ap, fmt);
	vsprintf(stmp, fmt, ap);
	if (!*stmp || stmp[strlen(stmp) - 1] != '\n') strcat(stmp, "\n");
	va_end(ap);
	OutputDebugStringA(stmp);
}
#else
static inline void trace_fmt_gdipatch(const char*, ...) {}
#endif
#define	TRACEOUTGDIPATCH(s)	trace_fmt_gdipatch s

// GDIコードのセレクタを実メモリから検証
static bool npdisp_gdipatch_segment(UINT32 entry, UINT32& base, UINT32& size)
{
    const UINT16 sel = (UINT16)(entry >> 16);
    if (!CPU_STAT_PM || CPU_STAT_VM86 || !(sel & 4) || !SEG_IS_VALID(&CPU_LDTR_DESC) ||
        !SEG_IS_PRESENT(&CPU_LDTR_DESC)) return false;
    const UINT32 index = sel & 0xfff8U;
    if (index + 7 > CPU_LDTR_LIMIT || CPU_LDTR_BASE > 0xffffffffUL - index - 7) return false;
    UINT8 desc[8];
    if (!npdisp_ram_transferLinearMemory(CPU_LDTR_BASE + index, desc, 8, false)) return false;
    // Present, S=1, executable, readable, D=0, G=0; Win16 LDT code only.
    if ((desc[5] & 0x9a) != 0x9a || (desc[6] & 0xe0) != 0 || (desc[6] & 0x0f) != 0) return false;
    base = (UINT32)desc[2] | ((UINT32)desc[3] << 8) | ((UINT32)desc[4] << 16) | ((UINT32)desc[7] << 24);
    size = ((UINT32)desc[0] | ((UINT32)desc[1] << 8)) + 1;
    return base && (entry & 0xffffU) < size && (UINT64)base + size <= 0x100000000ULL;
}

struct NPDISP_GDIPATCH_BYTE {
    UINT32 addr;
    UINT8* ram;
    UINT8 before, after;
};

// 置換範囲全体を1バイトずつ事前検証
static bool npdisp_gdipatch_prepare(std::vector<NPDISP_GDIPATCH_BYTE>& bytes, UINT32 base,
    const std::vector<UINT8>& snapshot, const npdisp_gdipatch::Match& match,
    const npdisp_gdipatch::Replacement& replacement)
{
    if (match.status != npdisp_gdipatch::ORIGINAL) return false;
    for (size_t i = 0; i < replacement.length; ++i) {
        const size_t offset = match.offset + i;
        if (offset >= snapshot.size()) return false;
        NPDISP_GDIPATCH_BYTE b;
        b.addr = base + (UINT32)offset;
        b.ram = npdisp_ram_linearPage(b.addr, true, false, true);
        b.before = snapshot[offset];
        b.after = replacement.bytes[i];
        if (!b.ram || *b.ram != b.before) return false;
        // 異なるセレクタが同じ物理アドレスを指す場合は拒否
        for (size_t j = 0; j < bytes.size(); ++j) if (bytes[j].ram == b.ram) return false;
        bytes.push_back(b);
    }
    return true;
}

static UINT16 npdisp_gdipatch_apply(UINT32 deleteObjectAddr, UINT32 createPatternBrushAddr, UINT32 notifySlotAddr)
{
    using namespace npdisp_gdipatch;

	// セグメント確認
    const bool hasPattern = createPatternBrushAddr != 0;
    UINT32 mainBase, mainSize, patternBase = 0, patternSize = 0, slotBase, slotSize;
    if (!npdisp_gdipatch_segment(deleteObjectAddr, mainBase, mainSize) ||
        (hasPattern && !npdisp_gdipatch_segment(createPatternBrushAddr, patternBase, patternSize)) ||
        !npdisp_gdipatch_segment(notifySlotAddr, slotBase, slotSize) ||
        (notifySlotAddr & 0xffffU) + NOTIFY_SLOT_SIZE > slotSize ||
        ((UINT64)slotBase < (UINT64)mainBase + mainSize &&
         (UINT64)mainBase < (UINT64)slotBase + slotSize) ||
        (hasPattern && (UINT64)slotBase < (UINT64)patternBase + patternSize &&
         (UINT64)patternBase < (UINT64)slotBase + slotSize)) {
		TRACEOUTGDIPATCH(("NPGDI PATCH INVALID_SEGMENT\n"));
        return 0;
    }

    // 補助領域が初期状態でない場合は適用不可
    slotBase += notifySlotAddr & 0xffffU;
    std::vector<UINT8> slot(NOTIFY_SLOT_SIZE);
    if (!npdisp_ram_transferLinearMemory(slotBase, &slot[0], NOTIFY_SLOT_SIZE, false)) {
        TRACEOUTGDIPATCH(("NPGDI PATCH CODE_NOT_RESIDENT\n"));
        return 0;
    }
    for (size_t i = 0; i < slot.size(); ++i) {
        if (slot[i] != 0xcc) {
            TRACEOUTGDIPATCH(("NPGDI PATCH NOTIFY_SLOT_IN_USE\n"));
            return 0;
        }
    }

    // 適用するパッチ選択
    std::vector<UINT8> mainCode(mainSize), patternCode(patternSize);
    if (!npdisp_ram_transferLinearMemory(mainBase, &mainCode[0], mainSize, false) ||
        (hasPattern && !npdisp_ram_transferLinearMemory(patternBase, &patternCode[0], patternSize, false))) {
        TRACEOUTGDIPATCH(("NPGDI PATCH CODE_NOT_RESIDENT\n"));
        return 0;
    }
    NotifyPlan plan;
    const UINT8* pattern = hasPattern ? &patternCode[0] : NULL;
    selectNotifyPlan(plan, ddbDefinitions, brushDefinitions, memdcDefinitions,
        &mainCode[0], mainSize,
        pattern, patternSize, notifySlotAddr);
    Plan& p = plan.patches;
    char log[256];
    sprintf(log, "NPGDI PATCH main=%08X size=%u pattern=%08X size=%u slot=%08X ready=%u DDB=%d/%04X BRUSH=%d/%04X MEMDC=%d/%04X\n",
        mainBase, mainSize, patternBase, patternSize, notifySlotAddr, p.ready, (int)p.pattern.status, (unsigned)p.pattern.offset,
        (int)p.brush.status, (unsigned)p.brush.offset, (int)p.memdc.status, (unsigned)p.memdc.offset);
	TRACEOUTGDIPATCH((log));
    if (!p.ready) return 0;

    // 補助コードのポインタ検証
    for (size_t i = 0; (p.ready & BRUSH_REUSE) && i < plan.farCount; ++i) {
        UINT32 base, size;
        if (!npdisp_gdipatch_segment((UINT32)plan.farAddr[i], base, size)) {
            TRACEOUTGDIPATCH(("NPGDI PATCH INVALID_KERNEL_ENTRY\n"));
            p.ready &= ~BRUSH_REUSE;
        }
    }
    if (!p.ready) return 0;

    const Match thunkMatch = { ORIGINAL, 0 };
    std::vector<NPDISP_GDIPATCH_BYTE> bytes;
    if (((p.ready & MEMDC_DELETE) &&
         !npdisp_gdipatch_prepare(bytes, slotBase, slot, thunkMatch, plan.thunk)) ||
        ((p.ready & BRUSH_REUSE) && !npdisp_gdipatch_prepare(bytes, mainBase, mainCode, p.brush, plan.brush)) ||
        ((p.ready & PATTERN_DDB) && !npdisp_gdipatch_prepare(bytes, patternBase, patternCode, p.pattern, plan.ddb)) ||
        ((p.ready & MEMDC_DELETE) && !npdisp_gdipatch_prepare(bytes, mainBase, mainCode, p.memdc, plan.memdc))) {
        TRACEOUTGDIPATCH(("NPGDI PATCH PREPARE_FAILED\n"));
        return 0;
    }
    // 先に全ページを再確認し、A/Dビットを設定
    for (size_t i = 0; i < bytes.size(); ++i) {
        if (npdisp_ram_linearPage(bytes[i].addr, true, true, true) != bytes[i].ram ||
            *bytes[i].ram != bytes[i].before) {
			TRACEOUTGDIPATCH(("NPGDI PATCH RAM_CHANGED\n"));
            return 0;
        }
    }
    // 実際に書き換え
    size_t changed = 0;
    for (size_t i = 0; i < bytes.size(); ++i) {
        if (bytes[i].before != bytes[i].after) {
            *bytes[i].ram = bytes[i].after;
            ++changed;
        }
    }
    for (size_t i = 0; i < bytes.size(); ++i) {
        if (*bytes[i].ram != bytes[i].after) {
            for (size_t j = 0; j < bytes.size(); ++j) *bytes[j].ram = bytes[j].before;
			TRACEOUTGDIPATCH(("NPGDI PATCH VERIFY_FAILED\n"));
            return 0;
        }
    }
    sprintf(log, "NPGDI PATCH result=%02X changed=%u\n", (unsigned)p.ready, (unsigned)changed);
	TRACEOUTGDIPATCH((log));
    return (UINT16)p.ready;
}
#endif

UINT16 npdisp_gdipatch_command(const NPDISP_REQUEST& req)
{
    UINT16 retCode = NPDISP_RETCODE_FAILED;
#if defined(CPUCORE_IA32) && !defined(SUPPORT_IA32_HAXM) && !defined(SUPPORT_IA32_WHPX)
    if (CPU_STAT_PM && !CPU_STAT_VM86) {
        if (req.reserved == NPDISP_GDIPATCH_QUERY) {
            retCode = NPDISP_GDIPATCH_CAPABLE;
            TRACEOUTGDIPATCH(("NPGDI PATCH capability response=%04X", (unsigned int)retCode));
        } else if (req.reserved == NPDISP_GDIPATCH_APPLY) {
            TRACEOUTGDIPATCH(("NPGDI PATCH request main=%08X pattern=%08X", req.parameters.gdiPatch.deleteObjectAddr, req.parameters.gdiPatch.createPatternBrushAddr));
            const UINT16 applied = npdisp_gdipatch_apply(req.parameters.gdiPatch.deleteObjectAddr, req.parameters.gdiPatch.createPatternBrushAddr, req.parameters.gdiPatch.notifySlotAddr);
            if (applied) retCode = (NPDISP_GDIPATCH_APPLIED & 0xfff8) | applied;
        } else if (req.reserved >= 0x0101 && req.reserved <= 0x010e) {
            static const char* const steps[] = {
                "GetModuleHandle(GDI)", "GetProcAddress(DeleteObject)",
                "LockSegment(main)", "GetProcAddress(CreatePatternBrush)",
                "DuplicateSelector", "LockSegment(pattern)",
                "GetExePtr(self)", "GetModuleFileName(self)", "PathLength",
                "LoadLibrary(self)", "GetExePtr(loaded)/module comparison",
                "TouchCode(main)", "TouchCode(pattern)", "TouchCode(notify)"
            };
            TRACEOUTGDIPATCH(("NPGDI PATCH PREPARE_FAILED step=%s code=%04X value=%04X instance=%04X self=%04X loaded=%04X main=%08X pattern=%08X slot=%08X",
                steps[req.reserved - 0x0101], (unsigned int)req.reserved,
                (unsigned int)req.parameters.gdiPatch.diagnosticValue,
                (unsigned int)req.parameters.gdiPatch.diagnosticInstance,
                (unsigned int)req.parameters.gdiPatch.diagnosticModule,
                (unsigned int)req.parameters.gdiPatch.diagnosticLoadedModule,
                req.parameters.gdiPatch.deleteObjectAddr, req.parameters.gdiPatch.createPatternBrushAddr,
                req.parameters.gdiPatch.notifySlotAddr));
        }
    }
#else
    (void)req;
#endif
    return retCode;
}

#endif	/* SUPPORT_WAB_NPDISP && SUPPORT_NPDISP_GDIPATCH */
