/* GDIパッチの定義・候補選択・コード生成 */
#pragma once
#include "npdisp_gdipatch.h"
#include "npdisp_gdipatch_thunk.h"

namespace npdisp_gdipatch {
enum {
    NOTIFY_SLOT_SIZE = 256,
    NOTIFY_CALL_SIZE = 10,
    HANDLE_COPY_SIZE = 33,
    NO_SOURCE = 0xffff,
    NOTIFY_16 = 1,
    NOTIFY_32 = 2
};

struct HashRange {
    const unsigned char* hash;
    const unsigned char* mask;
    size_t length;
};

// パッチ項目ごとに必要な情報だけを保持する。
struct DdbDefinition {
    Signature signature;
    size_t equalWordA;
    size_t equalWordB;
    size_t relativeWord;
};

// 前段の短い分岐の変位位置と、主シグネチャ先頭からの分岐先。
struct ShortBranchCheck {
    size_t dispOffset;
    size_t targetOffset;
};

// 主シグネチャ直前の照合条件。中間部分は任意の候補と一致すればよい。
struct LeadingDefinition {
    HashRange prefix;
    const HashRange* bridges;
    size_t bridgeCount;
    const ShortBranchCheck* branches;
    size_t branchCount;
};

struct BrushDefinition {
    Signature signature;
    unsigned int notifyType; // MEMDC側と同じ呼び出し規約を要求する
    size_t relativeWord;
    const LeadingDefinition* leading;
};

struct MemdcDefinition {
    Signature signature;
    unsigned int notifyType;
    size_t listSource;
    unsigned int deviceListOffset;
    unsigned int nextDriverOffset;
    size_t lockSource;
    size_t unlockSource;
    size_t handleSource;
    size_t failureDisp;
};

static inline unsigned int readWord(const unsigned char* bytes)
{
    return bytes[0] | ((unsigned int)bytes[1] << 8);
}

static inline uint32_t readLE32(const unsigned char* bytes)
{
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
        ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

static inline void writeLE16(unsigned char* bytes, unsigned int value)
{
    bytes[0] = (unsigned char)value;
    bytes[1] = (unsigned char)(value >> 8);
}

static inline void writeLE32(unsigned char* bytes, uint32_t value)
{
    for (unsigned int i = 0; i < 4; ++i) {
        bytes[i] = (unsigned char)(value >> (i * 8));
    }
}

// マスクした相対変位の分岐先がセグメント内にあることを確認する。
static inline bool checkRelativeWord(const unsigned char* code, size_t size,
    size_t start, size_t relativeWord)
{
    if (relativeWord == NO_SOURCE) {
        return true;
    }
    const unsigned int target = (unsigned int)(start + relativeWord + 2 +
        readWord(code + start + relativeWord)) & 0xffffU;
    return target < size;
}

template <class Range>
static inline bool matchesRange(const unsigned char* bytes, const Range& sig)
{
    unsigned char hash[HASH_SIZE];
    maskedHash(hash, bytes, sig.mask, sig.length);
    return !memcmp(hash, sig.hash, HASH_SIZE);
}

// 前段、中間部分、主シグネチャの位置関係と分岐先を照合する。
static inline bool matchesLeading(const unsigned char* code, size_t anchor,
    const LeadingDefinition& leading)
{
    for (size_t i = 0; i < leading.bridgeCount; ++i) {
        const HashRange& bridge = leading.bridges[i];
        const size_t length = leading.prefix.length + bridge.length;
        if (anchor < length) {
            continue;
        }
        const size_t start = anchor - length;
        if (!matchesRange(code + start, leading.prefix) ||
            !matchesRange(code + start + leading.prefix.length, bridge)) {
            continue;
        }
        bool valid = true;
        for (size_t j = 0; j < leading.branchCount; ++j) {
            const ShortBranchCheck& branch = leading.branches[j];
            const size_t disp = start + branch.dispOffset;
            const ptrdiff_t target = (ptrdiff_t)disp + 1 + (int8_t)code[disp];
            if (target != (ptrdiff_t)(anchor + branch.targetOffset)) {
                valid = false;
                break;
            }
        }
        if (valid) {
            return true;
        }
    }
    return false;
}

static inline bool checkCandidate(const unsigned char* code, size_t size,
    const DdbDefinition& p, size_t start)
{
    const unsigned char* anchor = code + start;
    if (p.equalWordA != NO_SOURCE &&
        readWord(anchor + p.equalWordA) != readWord(anchor + p.equalWordB)) {
        return false;
    }
    return checkRelativeWord(code, size, start, p.relativeWord);
}

static inline bool checkCandidate(const unsigned char* code, size_t size,
    const BrushDefinition& p, size_t start)
{
    if (!checkRelativeWord(code, size, start, p.relativeWord)) {
        return false;
    }
    return !p.leading || matchesLeading(code, start, *p.leading);
}

static inline bool checkCandidate(const unsigned char*, size_t,
    const MemdcDefinition&, size_t)
{
    return true;
}

// OS名で絞り込まず、照合条件をすべて満たす候補を探す。
// 同じ定義で複数の位置が一致する場合も適用しない。
template <class Definition>
static inline Match findDefinition(const unsigned char* code, size_t size,
    const Definition& p)
{
    Match result = { NOT_FOUND, 0 };
    const Signature& sig = p.signature;
    if (!code || !size || size > 65536u || !sig.hash || !sig.mask || !sig.length ||
        !sig.replacementLength || sig.offset > sig.length ||
        sig.replacementLength > sig.length - sig.offset) {
        result.status = INVALID;
        return result;
    }
    if (size < sig.length) {
        return result;
    }
    for (size_t i = 0; i <= size - sig.length; ++i) {
        if (!matchesRange(code + i, sig) || !checkCandidate(code, size, p, i)) {
            continue;
        }
        if (matched(result)) {
            result.status = AMBIGUOUS;
            return result;
        }
        result.status = ORIGINAL;
        result.offset = i + sig.offset;
    }
    return result;
}

struct NotifyPlan {
    Plan patches;
    Replacement ddb;
    Replacement brush;
    Replacement memdc;
    Replacement thunk;
    uint32_t farAddr[2];
    size_t farCount;
};

// far CALL の結果を使い、発見時・未発見時とも元の GDI の処理へ戻す。
static inline bool buildMemdc(Replacement& replacement, const MemdcDefinition& p,
    const unsigned char* code, size_t size, size_t patchOffset, uint32_t entry)
{
    const size_t anchor = patchOffset - p.signature.offset;
    const size_t found = patchOffset + p.signature.replacementLength;
    const size_t disp = anchor + p.failureDisp;
    if (code[disp - 1] != 0x74 || found >= size) {
        return false;
    }
    const unsigned int failure = (unsigned int)(disp + 1 + (int8_t)code[disp]) & 0xffffU;
    if (failure >= size || (failure >= patchOffset && failure < found) || failure == found) {
        return false;
    }
    replacement.length = p.signature.replacementLength;
    memset(replacement.bytes, 0x90, replacement.length);
    replacement.bytes[0] = 0x9a; // far CALL
    writeLE32(replacement.bytes + 1, entry);
    replacement.bytes[5] = 0x75; // JNZ found
    replacement.bytes[6] = (unsigned char)(replacement.length - 7);
    replacement.bytes[7] = 0xe9; // JMP failure
    writeLE16(replacement.bytes + 8, (unsigned int)(failure - (patchOffset + 10)));
    return true;
}

// 照合済みの未適用コードを用いて補助コードを生成する。
static inline size_t buildThunk(NotifyPlan& plan, const MemdcDefinition& p,
    const unsigned char* mainCode)
{
    plan.thunk.length = NOTIFY_SLOT_SIZE;
    memset(plan.thunk.bytes, 0xcc, NOTIFY_SLOT_SIZE);
    const size_t displacedLength = plan.brush.length;
    if (displacedLength) {
        memcpy(plan.thunk.bytes, mainCode + plan.patches.brush.offset, displacedLength);
    }
    unsigned char* body = plan.thunk.bytes + displacedLength;
    const unsigned char* anchor = mainCode + plan.patches.memdc.offset - p.signature.offset;
    if (p.notifyType == NOTIFY_16) {
        memcpy(body, notifyCode16, sizeof(notifyCode16));
        memcpy(body + listOffset16, anchor + p.listSource, 2);
        writeLE16(body + devicesOffset16, p.deviceListOffset);
        writeLE16(body + nextOffset16, p.nextDriverOffset);
        memcpy(body + lockOffset16, anchor + p.lockSource, 4);
        memcpy(body + unlockOffset16, anchor + p.unlockSource, 4);
        plan.farAddr[0] = readLE32(anchor + p.lockSource);
        plan.farAddr[1] = readLE32(anchor + p.unlockSource);
        plan.farCount = displacedLength ? 2 : 0;
        return displacedLength + memdcOffset16;
    } else {
        memcpy(body, notifyCode32, sizeof(notifyCode32));
        memcpy(body + listOffset32, anchor + p.listSource, 2);
        writeLE16(body + devicesOffset32, p.deviceListOffset);
        writeLE16(body + nextOffset32, p.nextDriverOffset);
        memcpy(body + handleOffset32, anchor + p.handleSource, HANDLE_COPY_SIZE);
        return displacedLength + memdcOffset32;
    }
}

static inline bool replacementOverlaps(const Match& a, const Replacement& aCode,
    const Match& b, const Replacement& bCode)
{
    return a.offset < b.offset + bCode.length && b.offset < a.offset + aCode.length;
}

// 同一項目の全定義から一意の候補を選択する。
template <class Definition, size_t Count>
static inline const Definition* selectDefinition(Match& selected,
    const Definition (&definitions)[Count], const unsigned char* code, size_t size)
{
    selected.status = NOT_FOUND;
    selected.offset = 0;
    const Definition* definition = NULL;
    for (size_t i = 0; i < Count; ++i) {
        const Definition& p = definitions[i];
        const Match candidate = findDefinition(code, size, p);
        if (candidate.status == AMBIGUOUS || (definition && matched(candidate))) {
            selected.status = AMBIGUOUS;
            selected.offset = 0;
            return NULL;
        }
        if (matched(candidate)) {
            selected = candidate;
            definition = &p;
        }
    }
    return definition;
}

template <size_t DdbCount, size_t BrushCount, size_t MemdcCount>
static inline void selectNotifyPlan(NotifyPlan& result,
    const DdbDefinition (&ddbDefinitions)[DdbCount],
    const BrushDefinition (&brushDefinitions)[BrushCount],
    const MemdcDefinition (&memdcDefinitions)[MemdcCount],
    const unsigned char* mainCode, size_t mainSize, const unsigned char* patternCode,
    size_t patternSize, uint32_t slotAddr)
{
    memset(&result, 0, sizeof(result));
    Plan& selected = result.patches;
    const DdbDefinition* ddb = selectDefinition(selected.pattern, ddbDefinitions,
        patternCode, patternSize);
    const BrushDefinition* brush = selectDefinition(selected.brush, brushDefinitions,
        mainCode, mainSize);
    const MemdcDefinition* memdc = selectDefinition(selected.memdc, memdcDefinitions,
        mainCode, mainSize);
    if (ddb) {
        result.ddb.length = 1;
        result.ddb.bytes[0] = 0xeb; // 無条件短分岐
        selected.ready |= PATTERN_DDB;
    }
    if (!memdc) {
        return;
    }
    // BRUSHとMEMDCで物理オブジェクトの取得方法が異なる場合は、
    // MEMDCだけを適用する。OS名ではなく補助コードの呼び出し規約で判定する。
    if (brush && brush->notifyType != memdc->notifyType) {
        selected.brush.status = INVALID;
        brush = NULL;
    }
    // MEMDC 単独の場合にも補助領域を使う。BRUSH は MEMDC に依存する。
    if (brush) {
        result.brush.length = brush->signature.replacementLength;
        memset(result.brush.bytes, 0x90, result.brush.length);
        result.brush.bytes[0] = 0x9a;
        writeLE32(result.brush.bytes + 1, slotAddr);
    }
    const size_t entryOffset = buildThunk(result, *memdc, mainCode);
    if ((slotAddr & 0xffffU) + NOTIFY_SLOT_SIZE > 65536u ||
        !buildMemdc(result.memdc, *memdc, mainCode, mainSize, selected.memdc.offset,
            slotAddr + (uint32_t)entryOffset)) {
        return;
    }
    if (brush && replacementOverlaps(selected.brush, result.brush, selected.memdc, result.memdc)) {
        return;
    }
    selected.ready |= MEMDC_DELETE;
    if (brush) {
        selected.ready |= BRUSH_REUSE;
    }
}
}
