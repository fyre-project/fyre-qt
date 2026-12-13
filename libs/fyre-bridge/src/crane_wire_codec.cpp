#include "crane_wire_codec.h"

#include <QSet>

#include <bit>
#include <cmath>
#include <cstring>

namespace fyre::bridge::detail {

namespace {

bool isAsciiIdentChar(QChar ch) {
    const ushort u = ch.unicode();
    return (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9')
        || u == '_' || u == '-';
}

bool isWhitespaceOnly(QStringView text) {
    for (QChar ch : text) {
        if (!ch.isSpace()) {
            return false;
        }
    }
    return true;
}

bool isBooleanAttrTrue(const SubtreeNode& node, QStringView attrName) {
    const auto val = node.attribute(attrName);
    if (!val.has_value()) {
        return false;
    }
    const QString lowered = val->trimmed().toLower();
    return lowered.isEmpty()
        || lowered == QLatin1StringView("true")
        || lowered == attrName.toString().toLower()
        || lowered == QLatin1StringView("1");
}

} // namespace

// ============================================================================
// WireEncoder
// ============================================================================

void WireEncoder::writeU8(uint8_t v) {
    m_buf.push_back(v);
}

void WireEncoder::writeBool(bool v) {
    writeU8(v ? 1u : 0u);
}

void WireEncoder::writeU16(uint16_t v) {
    m_buf.push_back(static_cast<uint8_t>(v & 0xFFu));
    m_buf.push_back(static_cast<uint8_t>((v >> 8u) & 0xFFu));
}

void WireEncoder::writeU32(uint32_t v) {
    m_buf.push_back(static_cast<uint8_t>(v & 0xFFu));
    m_buf.push_back(static_cast<uint8_t>((v >> 8u) & 0xFFu));
    m_buf.push_back(static_cast<uint8_t>((v >> 16u) & 0xFFu));
    m_buf.push_back(static_cast<uint8_t>((v >> 24u) & 0xFFu));
}

void WireEncoder::writeI32(int32_t v) {
    writeU32(static_cast<uint32_t>(v));
}

void WireEncoder::writeU64(uint64_t v) {
    for (unsigned shift = 0; shift < 64u; shift += 8u) {
        m_buf.push_back(static_cast<uint8_t>((v >> shift) & 0xFFu));
    }
}

void WireEncoder::writeI64(int64_t v) {
    writeU64(static_cast<uint64_t>(v));
}

void WireEncoder::writeF64(double v) {
    writeU64(std::bit_cast<uint64_t>(v));
}

void WireEncoder::writeStr(const QString& s) {
    const QByteArray utf8 = s.toUtf8();
    writeU32(static_cast<uint32_t>(utf8.size()));
    if (!utf8.isEmpty()) {
        const auto* begin = reinterpret_cast<const uint8_t*>(utf8.constData());
        m_buf.insert(m_buf.end(), begin, begin + utf8.size());
    }
}

void WireEncoder::writeOptStr(const std::optional<QString>& s) {
    if (s.has_value()) {
        writeU8(1u);
        writeStr(*s);
    } else {
        writeU8(0u);
    }
}

void WireEncoder::writeOptU64(const std::optional<uint64_t>& v) {
    if (v.has_value()) {
        writeU8(1u);
        writeU64(*v);
    } else {
        writeU8(0u);
    }
}

void WireEncoder::writeOptI32(const std::optional<int32_t>& v) {
    if (v.has_value()) {
        writeU8(1u);
        writeI32(*v);
    } else {
        writeU8(0u);
    }
}

void WireEncoder::writeOptF64(const std::optional<double>& v) {
    if (v.has_value()) {
        writeU8(1u);
        writeF64(*v);
    } else {
        writeU8(0u);
    }
}

void WireEncoder::writeStrList(const QStringList& list) {
    writeU32(static_cast<uint32_t>(list.size()));
    for (const QString& item : list) {
        writeStr(item);
    }
}

void WireEncoder::writeOptStrList(const std::optional<QStringList>& list) {
    if (list.has_value()) {
        writeU8(1u);
        writeStrList(*list);
    } else {
        writeU8(0u);
    }
}

void WireEncoder::writeKVList(const QVector<WireKeyValue>& list) {
    writeU32(static_cast<uint32_t>(list.size()));
    for (const WireKeyValue& kv : list) {
        writeStr(kv.key);
        writeStr(kv.value);
    }
}

void WireEncoder::writeControlState(const WireControlState& cs) {
    writeU8(static_cast<uint8_t>(cs.tag));
    switch (cs.tag) {
    case WireControlState::Tag::None:
        break;
    case WireControlState::Tag::Text:
        writeStr(cs.textValue);
        writeOptI32(cs.selectionStart);
        writeOptI32(cs.selectionEnd);
        break;
    case WireControlState::Tag::Checked:
        writeBool(cs.checkedValue);
        break;
    case WireControlState::Tag::Selection:
        writeStrList(cs.listValues);
        break;
    case WireControlState::Tag::Numeric:
        writeF64(cs.numericValue);
        writeOptF64(cs.numericMin);
        writeOptF64(cs.numericMax);
        writeOptF64(cs.numericStep);
        break;
    case WireControlState::Tag::Date:
    case WireControlState::Tag::Color:
        writeStr(cs.textValue);
        break;
    case WireControlState::Tag::MultiDate:
        writeStrList(cs.listValues);
        break;
    }
}

void WireEncoder::writeSubtreeNode(const WireSubtreeNode& root) {
    std::vector<const WireSubtreeNode*> stack;
    stack.push_back(&root);

    while (!stack.empty()) {
        const WireSubtreeNode* node = stack.back();
        stack.pop_back();

        writeU64(node->id);
        writeU8(static_cast<uint8_t>(node->kind));
        writeStr(node->tagName);
        writeStr(node->textValue);
        writeKVList(node->attributes);
        writeControlState(node->controlState);
        writeU32(node->interactionStates);
        writeOptStrList(node->resolvedStyleStatements);
        writeU32(static_cast<uint32_t>(node->children.size()));

        for (qsizetype i = node->children.size(); i > 0; --i) {
            stack.push_back(&node->children[i - 1]);
        }
    }
}

void WireEncoder::writeRenderOp(const WireRenderOp& op) {
    writeU8(static_cast<uint8_t>(op.tag));
    switch (op.tag) {
    case WireRenderOp::Tag::ResetDocument:
        writeSubtreeNode(op.subtree);
        break;
    case WireRenderOp::Tag::InsertSubtree:
        writeU64(op.parentId);
        writeOptU64(op.optionalNodeId);
        writeSubtreeNode(op.subtree);
        break;
    case WireRenderOp::Tag::RemoveNode:
        writeU64(op.nodeId);
        break;
    case WireRenderOp::Tag::SetAttribute:
        writeU64(op.nodeId);
        writeStr(op.name);
        writeStr(op.value);
        break;
    case WireRenderOp::Tag::RemoveAttribute:
        writeU64(op.nodeId);
        writeStr(op.name);
        break;
    case WireRenderOp::Tag::SetText:
        writeU64(op.nodeId);
        writeStr(op.value);
        break;
    case WireRenderOp::Tag::SetControlState:
        writeU64(op.nodeId);
        writeControlState(op.controlState);
        break;
    case WireRenderOp::Tag::SetFocus:
        writeOptU64(op.optionalNodeId);
        break;
    case WireRenderOp::Tag::SetInteractionStates:
        writeU64(op.nodeId);
        writeU32(op.interactionStates);
        break;
    case WireRenderOp::Tag::ScrollTo:
        writeU64(op.nodeId);
        writeF64(op.scrollX);
        writeF64(op.scrollY);
        writeBool(op.animated);
        break;
    case WireRenderOp::Tag::ScrollIntoView:
        writeU64(op.nodeId);
        writeU8(op.scrollAnchor);
        writeBool(op.animated);
        break;
    case WireRenderOp::Tag::SetResolvedStyles:
        writeU64(op.nodeId);
        writeOptStrList(op.styleStatements);
        break;
    case WireRenderOp::Tag::SetInternedStyles:
        writeU64(op.nodeId);
        writeU32(static_cast<uint32_t>(op.styleIndices.size()));
        for (uint32_t idx : op.styleIndices) {
            writeU32(idx);
        }
        break;
    }
}

void WireEncoder::writeRenderCommit(const WireRenderCommit& commit) {
    writeU32(kWireMagic);
    writeU64(commit.tabId);
    writeU64(commit.sequence);
    writeU64(commit.timestampNs);
    writeStrList(commit.styleTable);
    writeU32(static_cast<uint32_t>(commit.ops.size()));
    for (const WireRenderOp& op : commit.ops) {
        writeRenderOp(op);
    }
}

void WireEncoder::writeNavigationEvent(const WireNavigationEvent& ev) {
    writeU64(ev.tabId);
    writeU8(ev.kind);
    writeStr(ev.url);
    writeOptStr(ev.title);
    writeI32(ev.entryIndex);
    writeStr(ev.entryKey);
    writeU8(ev.presentationHint);
}

void WireEncoder::writeNavigationFailure(const WireNavigationFailure& fail) {
    writeU64(fail.tabId);
    writeStr(fail.url);
    writeStr(fail.message);
    writeOptI32(fail.statusCode);
    writeBool(fail.isOffline);
}

void WireEncoder::writeConnectionState(const WireConnectionState& state) {
    writeU8(state.tag);
    if (state.tag == 3u) {
        writeOptStr(state.reason);
    } else if (state.tag == 4u) {
        writeNavigationFailure(state.failure);
    }
}

void WireEncoder::writeDialogRequest(const WireDialogRequest& req) {
    writeU64(req.id);
    writeU64(req.tabId);
    writeU8(req.kind);
    writeStr(req.message);
    writeStr(req.defaultText);
}

void WireEncoder::writeDialogResponse(const WireDialogResponse& resp) {
    writeBool(resp.accepted);
    writeOptStr(resp.text);
}

void WireEncoder::writeFontFacePayload(const WireFontFacePayload& ff) {
    writeStr(ff.family);
    writeOptStr(ff.sourceUrl);
    writeU16(ff.weight);
    writeU8(ff.style);
    writeU8(ff.display);
    writeOptStr(ff.data);
    writeOptStr(ff.fileExtension);
}

void WireEncoder::writeInputEvent(const WireInputEvent& ev) {
    writeU8(static_cast<uint8_t>(ev.tag));
    switch (ev.tag) {
    case WireInputEvent::Tag::Activate:
        writeU64(ev.nodeId);
        break;
    case WireInputEvent::Tag::EditControl:
        writeU64(ev.nodeId);
        writeControlState(ev.controlState);
        break;
    case WireInputEvent::Tag::Key:
        writeOptU64(ev.optionalNodeId);
        writeStr(ev.key);
        writeStr(ev.code);
        writeBool(ev.flag);
        writeU32(ev.modifiers);
        break;
    case WireInputEvent::Tag::Ime:
        writeU64(ev.nodeId);
        writeU8(ev.imePhase);
        writeStr(ev.name);
        break;
    case WireInputEvent::Tag::Focus:
        writeOptU64(ev.optionalNodeId);
        break;
    case WireInputEvent::Tag::Hover:
        writeU64(ev.nodeId);
        writeBool(ev.flag);
        break;
    case WireInputEvent::Tag::CustomEvent:
        writeU64(ev.nodeId);
        writeStr(ev.name);
        writeOptStr(ev.detailJson);
        break;
    case WireInputEvent::Tag::AttributeMutation:
        writeU64(ev.nodeId);
        writeStr(ev.name);
        writeOptStr(ev.value);
        writeStr(ev.eventName);
        writeOptStr(ev.detailJson);
        break;
    }
}

void WireEncoder::writeClientProfile(const WireClientProfile& prof) {
    writeStr(prof.dialect);
    writeStr(prof.mediaType);
    writeKVList(prof.params);
}

void WireEncoder::writeDialectCapabilities(const WireDialectCapabilities& caps) {
    writeStr(caps.dialect);
    writeStrList(caps.supportedElements);
    writeStrList(caps.supportedModifiers);
    writeBool(caps.hasSignatureProbe);
}

void WireEncoder::writeUserPreferences(const WireUserPreferences& prefs) {
    writeU8(prefs.colorScheme);
    writeBool(prefs.reducedMotion);
    writeBool(prefs.highContrast);
}

void WireEncoder::writeVssResolveRequest(const WireVssResolveRequest& req) {
    writeU32(kWireMagic);
    writeSubtreeNode(req.root);

    writeU32(static_cast<uint32_t>(req.stylesheets.size()));
    for (const WireStylesheetSource& s : req.stylesheets) {
        writeStr(s.url);
        writeOptStr(s.contentType);
        writeStr(s.body);
    }

    writeU32(static_cast<uint32_t>(req.registry.size()));
    for (const auto& [key, sheet] : req.registry) {
        writeStr(key);
        writeStr(sheet.url);
        writeOptStr(sheet.contentType);
        writeStr(sheet.body);
    }

    writeU32(static_cast<uint32_t>(req.inlineBlocks.size()));
    for (const WireInlineStyleBlock& blk : req.inlineBlocks) {
        writeOptStr(blk.mediaType);
        writeStr(blk.body);
    }

    writeF64(req.viewportWidth);
    writeF64(req.viewportHeight);
    writeF64(req.scaleFactor);
    writeU8(req.colorScheme);
    writeBool(req.reducedMotion);
    writeBool(req.highContrast);
    if (req.profile.has_value()) {
        writeU8(1u);
        writeClientProfile(*req.profile);
    } else {
        writeU8(0u);
    }

    writeDialectCapabilities(req.capabilities);
}

// ============================================================================
// WireDecoder
// ============================================================================

bool WireDecoder::readU8(uint8_t& out) {
    if (m_pos >= m_len || m_ptr == nullptr) {
        return false;
    }
    out = m_ptr[m_pos++];
    return true;
}

bool WireDecoder::readBool(bool& out) {
    uint8_t v = 0;
    if (!readU8(v)) {
        return false;
    }
    out = (v != 0);
    return true;
}

bool WireDecoder::readU16(uint16_t& out) {
    if (m_pos + 2 > m_len || m_ptr == nullptr) {
        return false;
    }
    out = static_cast<uint16_t>(static_cast<uint16_t>(m_ptr[m_pos])
        | (static_cast<uint16_t>(m_ptr[m_pos + 1]) << 8u));
    m_pos += 2;
    return true;
}

bool WireDecoder::readU32(uint32_t& out) {
    if (m_pos + 4 > m_len || m_ptr == nullptr) {
        return false;
    }
    out = static_cast<uint32_t>(m_ptr[m_pos])
        | (static_cast<uint32_t>(m_ptr[m_pos + 1]) << 8u)
        | (static_cast<uint32_t>(m_ptr[m_pos + 2]) << 16u)
        | (static_cast<uint32_t>(m_ptr[m_pos + 3]) << 24u);
    m_pos += 4;
    return true;
}

bool WireDecoder::readI32(int32_t& out) {
    uint32_t raw = 0;
    if (!readU32(raw)) {
        return false;
    }
    out = static_cast<int32_t>(raw);
    return true;
}

bool WireDecoder::readU64(uint64_t& out) {
    if (m_pos + 8 > m_len || m_ptr == nullptr) {
        return false;
    }
    uint64_t v = 0;
    for (unsigned i = 0; i < 8u; ++i) {
        v |= static_cast<uint64_t>(m_ptr[m_pos + i]) << (i * 8u);
    }
    m_pos += 8;
    out = v;
    return true;
}

bool WireDecoder::readF64(double& out) {
    uint64_t bits = 0;
    if (!readU64(bits)) {
        return false;
    }
    out = std::bit_cast<double>(bits);
    return true;
}

bool WireDecoder::readStr(QString& out) {
    uint32_t len = 0;
    if (!readU32(len) || len > kMaxWireStringBytes || m_pos + len > m_len) {
        return false;
    }
    if (len == 0) {
        out.clear();
        return true;
    }
    if (m_ptr == nullptr) {
        return false;
    }
    out = QString::fromUtf8(reinterpret_cast<const char*>(m_ptr + m_pos), static_cast<qsizetype>(len));
    m_pos += len;
    return true;
}

bool WireDecoder::readOptStr(std::optional<QString>& out) {
    uint8_t present = 0;
    if (!readU8(present)) {
        return false;
    }
    if (present == 0) {
        out.reset();
        return true;
    }
    QString val;
    if (!readStr(val)) {
        return false;
    }
    out = std::move(val);
    return true;
}

bool WireDecoder::readOptU64(std::optional<uint64_t>& out) {
    uint8_t present = 0;
    if (!readU8(present)) {
        return false;
    }
    if (present == 0) {
        out.reset();
        return true;
    }
    uint64_t val = 0;
    if (!readU64(val)) {
        return false;
    }
    out = val;
    return true;
}

bool WireDecoder::readOptI32(std::optional<int32_t>& out) {
    uint8_t present = 0;
    if (!readU8(present)) {
        return false;
    }
    if (present == 0) {
        out.reset();
        return true;
    }
    int32_t val = 0;
    if (!readI32(val)) {
        return false;
    }
    out = val;
    return true;
}

bool WireDecoder::readOptF64(std::optional<double>& out) {
    uint8_t present = 0;
    if (!readU8(present)) {
        return false;
    }
    if (present == 0) {
        out.reset();
        return true;
    }
    double val = 0.0;
    if (!readF64(val)) {
        return false;
    }
    out = val;
    return true;
}

bool WireDecoder::readStrList(QStringList& out) {
    uint32_t count = 0;
    if (!readU32(count) || count > kMaxWireListItems) {
        return false;
    }
    out.clear();
    out.reserve(static_cast<qsizetype>(count));
    for (uint32_t i = 0; i < count; ++i) {
        QString s;
        if (!readStr(s)) {
            return false;
        }
        out.append(std::move(s));
    }
    return true;
}

bool WireDecoder::readOptStrList(std::optional<QStringList>& out) {
    uint8_t present = 0;
    if (!readU8(present)) {
        return false;
    }
    if (present == 0) {
        out.reset();
        return true;
    }
    QStringList list;
    if (!readStrList(list)) {
        return false;
    }
    out = std::move(list);
    return true;
}

bool WireDecoder::readKVList(QVector<WireKeyValue>& out) {
    uint32_t count = 0;
    if (!readU32(count) || count > kMaxWireListItems) {
        return false;
    }
    out.clear();
    out.reserve(static_cast<qsizetype>(count));
    for (uint32_t i = 0; i < count; ++i) {
        WireKeyValue kv;
        if (!readStr(kv.key) || !readStr(kv.value)) {
            return false;
        }
        out.append(std::move(kv));
    }
    return true;
}

bool WireDecoder::readControlState(WireControlState& out) {
    out = {};
    uint8_t tag = 0;
    if (!readU8(tag) || tag > 7u) {
        return false;
    }
    out.tag = static_cast<WireControlState::Tag>(tag);
    switch (out.tag) {
    case WireControlState::Tag::None:
        return true;
    case WireControlState::Tag::Text:
        return readStr(out.textValue)
            && readOptI32(out.selectionStart)
            && readOptI32(out.selectionEnd);
    case WireControlState::Tag::Checked:
        return readBool(out.checkedValue);
    case WireControlState::Tag::Selection:
        return readStrList(out.listValues);
    case WireControlState::Tag::Numeric:
        return readF64(out.numericValue)
            && readOptF64(out.numericMin)
            && readOptF64(out.numericMax)
            && readOptF64(out.numericStep);
    case WireControlState::Tag::Date:
    case WireControlState::Tag::Color:
        return readStr(out.textValue);
    case WireControlState::Tag::MultiDate:
        return readStrList(out.listValues);
    }
    return false;
}

bool WireDecoder::readSubtreeNode(WireSubtreeNode& out) {
    struct Frame {
        WireSubtreeNode node;
        uint32_t expectedChildren = 0;
    };

    std::vector<Frame> stack;
    uint32_t nodesRead = 0;

    while (true) {
        if (++nodesRead > kMaxWireListItems) {
            return false;
        }

        WireSubtreeNode node;
        uint8_t kindRaw = 0;
        uint32_t childCount = 0;

        if (!readU64(node.id)
            || !readU8(kindRaw)
            || kindRaw > 6u
            || !readStr(node.tagName)
            || !readStr(node.textValue)
            || !readKVList(node.attributes)
            || !readControlState(node.controlState)
            || !readU32(node.interactionStates)
            || !readOptStrList(node.resolvedStyleStatements)
            || !readU32(childCount)
            || childCount > kMaxWireListItems) {
            return false;
        }
        node.kind = static_cast<WireNodeKind>(kindRaw);

        if (childCount > 0) {
            node.children.reserve(static_cast<qsizetype>(childCount));
            stack.push_back(Frame{std::move(node), childCount});
            continue;
        }

        WireSubtreeNode completed = std::move(node);
        while (!stack.empty()) {
            Frame& top = stack.back();
            top.node.children.append(std::move(completed));
            if (static_cast<uint32_t>(top.node.children.size()) < top.expectedChildren) {
                break;
            }
            completed = std::move(top.node);
            stack.pop_back();
        }
        if (stack.empty()) {
            out = std::move(completed);
            return true;
        }
    }
}

bool WireDecoder::readRenderOp(WireRenderOp& out) {
    out = {};
    uint8_t tag = 0;
    if (!readU8(tag) || tag > 12u) {
        return false;
    }
    out.tag = static_cast<WireRenderOp::Tag>(tag);
    switch (out.tag) {
    case WireRenderOp::Tag::ResetDocument:
        return readSubtreeNode(out.subtree);
    case WireRenderOp::Tag::InsertSubtree:
        return readU64(out.parentId)
            && readOptU64(out.optionalNodeId)
            && readSubtreeNode(out.subtree);
    case WireRenderOp::Tag::RemoveNode:
        return readU64(out.nodeId);
    case WireRenderOp::Tag::SetAttribute:
        return readU64(out.nodeId) && readStr(out.name) && readStr(out.value);
    case WireRenderOp::Tag::RemoveAttribute:
        return readU64(out.nodeId) && readStr(out.name);
    case WireRenderOp::Tag::SetText:
        return readU64(out.nodeId) && readStr(out.value);
    case WireRenderOp::Tag::SetControlState:
        return readU64(out.nodeId) && readControlState(out.controlState);
    case WireRenderOp::Tag::SetFocus:
        return readOptU64(out.optionalNodeId);
    case WireRenderOp::Tag::SetInteractionStates:
        return readU64(out.nodeId) && readU32(out.interactionStates);
    case WireRenderOp::Tag::ScrollTo:
        return readU64(out.nodeId)
            && readF64(out.scrollX)
            && readF64(out.scrollY)
            && readBool(out.animated);
    case WireRenderOp::Tag::ScrollIntoView:
        return readU64(out.nodeId)
            && readU8(out.scrollAnchor)
            && readBool(out.animated);
    case WireRenderOp::Tag::SetResolvedStyles:
        return readU64(out.nodeId) && readOptStrList(out.styleStatements);
    case WireRenderOp::Tag::SetInternedStyles: {
        uint32_t count = 0;
        if (!readU64(out.nodeId) || !readU32(count) || count > kMaxWireListItems) {
            return false;
        }
        out.styleIndices.resize(static_cast<qsizetype>(count));
        for (uint32_t i = 0; i < count; ++i) {
            if (!readU32(out.styleIndices[static_cast<qsizetype>(i)])) {
                return false;
            }
        }
        return true;
    }
    }
    return false;
}

bool WireDecoder::readRenderCommit(WireRenderCommit& out) {
    out = {};
    uint32_t magic = 0;
    uint32_t opCount = 0;
    if (!readU32(magic) || magic != kWireMagic
        || !readU64(out.tabId)
        || !readU64(out.sequence)
        || !readU64(out.timestampNs)
        || !readStrList(out.styleTable)
        || !readU32(opCount)
        || opCount > kMaxWireListItems) {
        return false;
    }
    out.ops.reserve(static_cast<qsizetype>(opCount));
    for (uint32_t i = 0; i < opCount; ++i) {
        WireRenderOp op;
        if (!readRenderOp(op)) {
            return false;
        }
        out.ops.append(std::move(op));
    }
    return true;
}

bool WireDecoder::readNavigationEvent(WireNavigationEvent& out) {
    out = {};
    return readU64(out.tabId)
        && readU8(out.kind)
        && readStr(out.url)
        && readOptStr(out.title)
        && readI32(out.entryIndex)
        && readStr(out.entryKey)
        && readU8(out.presentationHint);
}

bool WireDecoder::readNavigationFailure(WireNavigationFailure& out) {
    out = {};
    return readU64(out.tabId)
        && readStr(out.url)
        && readStr(out.message)
        && readOptI32(out.statusCode)
        && readBool(out.isOffline);
}

bool WireDecoder::readConnectionState(WireConnectionState& out) {
    out = {};
    if (!readU8(out.tag) || out.tag > 4u) {
        return false;
    }
    if (out.tag == 3u) {
        return readOptStr(out.reason);
    }
    if (out.tag == 4u) {
        return readNavigationFailure(out.failure);
    }
    return true;
}

bool WireDecoder::readDialogRequest(WireDialogRequest& out) {
    out = {};
    return readU64(out.id)
        && readU64(out.tabId)
        && readU8(out.kind)
        && readStr(out.message)
        && readStr(out.defaultText);
}

bool WireDecoder::readDialogResponse(WireDialogResponse& out) {
    out = {};
    return readBool(out.accepted) && readOptStr(out.text);
}

bool WireDecoder::readFontFacePayload(WireFontFacePayload& out) {
    out = {};
    return readStr(out.family)
        && readOptStr(out.sourceUrl)
        && readU16(out.weight)
        && readU8(out.style)
        && readU8(out.display)
        && readOptStr(out.data)
        && readOptStr(out.fileExtension);
}

bool WireDecoder::readInputEvent(WireInputEvent& out) {
    out = {};
    uint8_t tag = 0;
    if (!readU8(tag) || tag > 7u) {
        return false;
    }
    out.tag = static_cast<WireInputEvent::Tag>(tag);
    switch (out.tag) {
    case WireInputEvent::Tag::Activate:
        return readU64(out.nodeId);
    case WireInputEvent::Tag::EditControl:
        return readU64(out.nodeId) && readControlState(out.controlState);
    case WireInputEvent::Tag::Key:
        return readOptU64(out.optionalNodeId)
            && readStr(out.key)
            && readStr(out.code)
            && readBool(out.flag)
            && readU32(out.modifiers);
    case WireInputEvent::Tag::Ime:
        return readU64(out.nodeId) && readU8(out.imePhase) && readStr(out.name);
    case WireInputEvent::Tag::Focus:
        return readOptU64(out.optionalNodeId);
    case WireInputEvent::Tag::Hover:
        return readU64(out.nodeId) && readBool(out.flag);
    case WireInputEvent::Tag::CustomEvent:
        return readU64(out.nodeId) && readStr(out.name) && readOptStr(out.detailJson);
    case WireInputEvent::Tag::AttributeMutation:
        return readU64(out.nodeId)
            && readStr(out.name)
            && readOptStr(out.value)
            && readStr(out.eventName)
            && readOptStr(out.detailJson);
    }
    return false;
}

bool WireDecoder::readClientProfile(WireClientProfile& out) {
    out = {};
    return readStr(out.dialect) && readStr(out.mediaType) && readKVList(out.params);
}

bool WireDecoder::readVssParsedStylesheet(WireVssParsedStylesheet& out) {
    out = {};
    uint32_t magic = 0;
    uint32_t ffCount = 0;
    uint32_t diagCount = 0;
    if (!readU32(magic) || magic != kWireMagic
        || !readU32(out.itemCount)
        || !readU32(out.totalRules)
        || !readU32(ffCount) || ffCount > kMaxWireListItems) {
        return false;
    }
    out.fontFaces.reserve(static_cast<qsizetype>(ffCount));
    for (uint32_t i = 0; i < ffCount; ++i) {
        WireFontFacePayload ff;
        if (!readFontFacePayload(ff)) {
            return false;
        }
        out.fontFaces.append(std::move(ff));
    }
    if (!readU32(diagCount) || diagCount > kMaxWireListItems) {
        return false;
    }
    out.diagnostics.reserve(static_cast<qsizetype>(diagCount));
    for (uint32_t i = 0; i < diagCount; ++i) {
        WireDiagnostic d;
        if (!readU8(d.severity) || !readStr(d.message)) {
            return false;
        }
        out.diagnostics.append(std::move(d));
    }
    return true;
}

bool WireDecoder::readVssInlineStyle(WireVssInlineStyle& out) {
    out = {};
    uint32_t magic = 0;
    uint32_t cpCount = 0;
    uint32_t stmtCount = 0;
    uint32_t diagCount = 0;
    if (!readU32(magic) || magic != kWireMagic
        || !readU32(cpCount) || cpCount > kMaxWireListItems) {
        return false;
    }
    out.customProperties.reserve(static_cast<qsizetype>(cpCount));
    for (uint32_t i = 0; i < cpCount; ++i) {
        WireKeyValue kv;
        if (!readStr(kv.key) || !readStr(kv.value)) {
            return false;
        }
        out.customProperties.append(std::move(kv));
    }
    if (!readU32(stmtCount) || stmtCount > kMaxWireListItems) {
        return false;
    }
    out.statements.reserve(static_cast<qsizetype>(stmtCount));
    for (uint32_t i = 0; i < stmtCount; ++i) {
        uint8_t tag = 0;
        if (!readU8(tag)) {
            return false;
        }
        if (tag == 0u) {
            out.statements.append({true, QStringLiteral("reset")});
        } else if (tag == 1u) {
            QString stmt;
            if (!readStr(stmt)) {
                return false;
            }
            out.statements.append({false, std::move(stmt)});
        } else {
            return false;
        }
    }
    if (!readU32(diagCount) || diagCount > kMaxWireListItems) {
        return false;
    }
    out.diagnostics.reserve(static_cast<qsizetype>(diagCount));
    for (uint32_t i = 0; i < diagCount; ++i) {
        WireDiagnostic d;
        if (!readU8(d.severity) || !readStr(d.message)) {
            return false;
        }
        out.diagnostics.append(std::move(d));
    }
    return true;
}

bool WireDecoder::readVssResolveResult(WireVssResolveResult& out) {
    out = {};
    uint32_t magic = 0;
    uint32_t mapCount = 0;
    uint32_t ffCount = 0;
    uint32_t diagCount = 0;
    if (!readU32(magic) || magic != kWireMagic
        || !readStrList(out.styleTable)
        || !readU32(mapCount) || mapCount > kMaxWireListItems) {
        return false;
    }
    out.nodeStyleIndices.reserve(static_cast<qsizetype>(mapCount));
    for (uint32_t i = 0; i < mapCount; ++i) {
        uint64_t nid = 0;
        uint32_t idxCount = 0;
        if (!readU64(nid) || !readU32(idxCount) || idxCount > kMaxWireListItems) {
            return false;
        }
        QVector<uint32_t> indices(static_cast<qsizetype>(idxCount));
        for (uint32_t j = 0; j < idxCount; ++j) {
            if (!readU32(indices[static_cast<qsizetype>(j)])) {
                return false;
            }
        }
        out.nodeStyleIndices.insert(nid, std::move(indices));
    }
    if (!readU32(ffCount) || ffCount > kMaxWireListItems) {
        return false;
    }
    out.fontFaces.reserve(static_cast<qsizetype>(ffCount));
    for (uint32_t i = 0; i < ffCount; ++i) {
        WireFontFacePayload ff;
        if (!readFontFacePayload(ff)) {
            return false;
        }
        out.fontFaces.append(std::move(ff));
    }
    if (!readU32(diagCount) || diagCount > kMaxWireListItems) {
        return false;
    }
    out.diagnostics.reserve(static_cast<qsizetype>(diagCount));
    for (uint32_t i = 0; i < diagCount; ++i) {
        WireDiagnostic d;
        if (!readU8(d.severity) || !readStr(d.message)) {
            return false;
        }
        out.diagnostics.append(std::move(d));
    }
    return true;
}

bool WireDecoder::readTabHistory(WireTabHistory& out) {
    out = {};
    return readI32(out.currentIndex) && readI32(out.baseIndex) && readStrList(out.urls);
}

bool WireDecoder::readConsoleMessage(WireConsoleMessage& out) {
    out = {};
    return readU8(out.level) && readStr(out.message);
}

// ============================================================================
// Conversion & Normalization Helpers
// ============================================================================

QString formatProfileScale(double scale) {
    if (!std::isfinite(scale) || scale <= 0.0) {
        return QStringLiteral("1");
    }
    QString formatted = QString::number(scale, 'f', 4);
    while (formatted.contains(u'.') && formatted.endsWith(u'0')) {
        formatted.chop(1);
    }
    if (formatted.endsWith(u'.')) {
        formatted.chop(1);
    }
    return formatted;
}

WireClientProfile toWireClientProfile(const ClientProfile& profile) {
    const QString activeDialect = profile.dialect.isEmpty() ? QString(kDialectName) : profile.dialect;
    WireClientProfile wire;
    wire.dialect = activeDialect;
    wire.mediaType = QStringLiteral("text/%1+vml").arg(activeDialect);
    wire.params = {
        {QStringLiteral("target"), toWireString(profile.target)},
        {QStringLiteral("compositor"), profile.compositor},
        {QStringLiteral("color-scheme"), toWireString(profile.colorScheme)},
        {QStringLiteral("theme"), toWireString(profile.theme)},
        {QStringLiteral("tiling"), profile.tiling ? QStringLiteral("true") : QStringLiteral("false")},
        {QStringLiteral("scale"), formatProfileScale(profile.scale)},
        {QStringLiteral("width"), QString::number(profile.width)},
        {QStringLiteral("height"), QString::number(profile.height)},
        {QStringLiteral("reduced-motion"), profile.reducedMotion ? QStringLiteral("true") : QStringLiteral("false")},
        {QStringLiteral("locale"), profile.locale},
        {QStringLiteral("os"), profile.osVersion},
    };
    return wire;
}

WireUserPreferences toWireUserPreferences(const ClientProfile& profile) {
    WireUserPreferences prefs;
    prefs.colorScheme = (profile.colorScheme == ColorScheme::Dark) ? 1u : 0u;
    prefs.reducedMotion = profile.reducedMotion;
    prefs.highContrast = false;
    return prefs;
}

WireDialectCapabilities toWireDialectCapabilities(const DialectCapabilities& caps) {
    WireDialectCapabilities out;
    out.dialect = caps.dialect().isEmpty() ? QString(kDialectName) : caps.dialect();
    out.hasSignatureProbe = true;
    // Populate supported modifiers so bare `modifier(name)` / `name()` checks match directly in Zig,
    // while parameterized `@supports` queries invoke the native C probe trampoline!
    static const QStringList kCommonModifiers = {
        QStringLiteral("padding"),
        QStringLiteral("margin"),
        QStringLiteral("margins"),
        QStringLiteral("spacing"),
        QStringLiteral("background"),
        QStringLiteral("foreground"),
        QStringLiteral("color"),
        QStringLiteral("corner-radius"),
        QStringLiteral("cornerRadius"),
        QStringLiteral("radius"),
        QStringLiteral("border"),
        QStringLiteral("border-width"),
        QStringLiteral("border-color"),
        QStringLiteral("shadow"),
        QStringLiteral("elevation"),
        QStringLiteral("opacity"),
        QStringLiteral("font"),
        QStringLiteral("font-family"),
        QStringLiteral("font-size"),
        QStringLiteral("font-weight"),
        QStringLiteral("fontSize"),
        QStringLiteral("fontWeight"),
        QStringLiteral("fontFamily"),
        QStringLiteral("fontItalic"),
        QStringLiteral("fontMono"),
        QStringLiteral("width"),
        QStringLiteral("height"),
        QStringLiteral("min-width"),
        QStringLiteral("max-width"),
        QStringLiteral("min-height"),
        QStringLiteral("max-height"),
        QStringLiteral("frame"),
        QStringLiteral("alignment"),
        QStringLiteral("fill-width"),
        QStringLiteral("fill-height"),
        QStringLiteral("blur"),
        QStringLiteral("backdrop-blur"),
        QStringLiteral("hyprland-blur"),
        QStringLiteral("cursor"),
        QStringLiteral("transition"),
        QStringLiteral("animation"),
        QStringLiteral("clip"),
        QStringLiteral("scale"),
        QStringLiteral("offset"),
        QStringLiteral("z-index"),
    };
    for (const QString& m : kCommonModifiers) {
        if (caps.hasModifier(m) || caps.hasProperty(m)) {
            out.supportedModifiers.append(m);
        }
    }
    return out;
}

WireSubtreeNode toWireSubtreeNode(const SubtreeNode& node, const VssEvalState* evalState) {
    WireSubtreeNode out;
    out.id = node.id;
    switch (node.kind) {
    case NodeKind::Element:
        out.kind = WireNodeKind::Element;
        break;
    case NodeKind::Text:
        out.kind = WireNodeKind::Text;
        break;
    case NodeKind::Fragment:
        out.kind = WireNodeKind::DocumentFragment;
        break;
    }
    out.tagName = node.tag;
    out.textValue = node.text;
    out.attributes.reserve(node.attributes.size());
    for (auto it = node.attributes.cbegin(); it != node.attributes.cend(); ++it) {
        out.attributes.append(WireKeyValue{it.key(), it.value()});
    }

    if (node.kind == NodeKind::Element) {
        uint32_t bits = 0;
        const bool isFocused = (evalState != nullptr && evalState->focusedNodeId.has_value()
                                && *evalState->focusedNodeId == node.id)
            || isBooleanAttrTrue(node, u"focused")
            || isBooleanAttrTrue(node, u"data-focus");
        const bool isHovered = (evalState != nullptr && evalState->hoveredNodeIds.contains(node.id))
            || isBooleanAttrTrue(node, u"hovered")
            || isBooleanAttrTrue(node, u"data-hover");
        const bool isActive = (evalState != nullptr && evalState->activeNodeIds.contains(node.id))
            || isBooleanAttrTrue(node, u"active")
            || isBooleanAttrTrue(node, u"data-active");
        const auto enabledAttr = node.attribute(u"enabled");
        const bool isDisabled = isBooleanAttrTrue(node, u"disabled")
            || (enabledAttr.has_value() && enabledAttr->trimmed().toLower() == QLatin1StringView("false"));
        const bool isChecked = isBooleanAttrTrue(node, u"checked");

        if (isHovered) {
            bits |= InteractionBits::kHover;
        }
        if (isActive) {
            bits |= InteractionBits::kActive;
        }
        if (isFocused) {
            bits |= InteractionBits::kFocus;
        }
        if (isDisabled) {
            bits |= InteractionBits::kDisabled;
        }
        if (isChecked) {
            bits |= InteractionBits::kChecked;
        }
        out.interactionStates = bits;
    }

    out.children.reserve(node.children.size());
    for (const SubtreeNode& child : node.children) {
        out.children.append(toWireSubtreeNode(child, evalState));
    }
    return out;
}

SubtreeNode fromWireSubtreeNode(const WireSubtreeNode& node, bool preserveSpaceInherited) {
    SubtreeNode out;
    out.id = node.id;
    switch (node.kind) {
    case WireNodeKind::Text:
        out.kind = NodeKind::Text;
        out.text = node.textValue;
        return out;
    case WireNodeKind::Document:
    case WireNodeKind::DocumentFragment:
        out.kind = NodeKind::Fragment;
        break;
    case WireNodeKind::Element:
    case WireNodeKind::Template:
    case WireNodeKind::Comment:
    case WireNodeKind::DocumentType:
        out.kind = NodeKind::Element;
        out.tag = node.tagName;
        break;
    }

    bool preserveSpace = preserveSpaceInherited;
    for (const WireKeyValue& kv : node.attributes) {
        out.attributes.insert(kv.key, kv.value);
        if (kv.key == QLatin1StringView("xml:space")) {
            preserveSpace = (kv.value == QLatin1StringView("preserve"));
        }
    }

    out.children.reserve(node.children.size());
    for (const WireSubtreeNode& child : node.children) {
        if (child.kind == WireNodeKind::Comment || child.kind == WireNodeKind::DocumentType) {
            continue;
        }
        if (child.kind == WireNodeKind::Text && !preserveSpace && isWhitespaceOnly(child.textValue)) {
            continue;
        }
        out.children.append(fromWireSubtreeNode(child, preserveSpace));
    }
    return out;
}

FontFaceDescriptor fromWireFontFace(const WireFontFacePayload& payload) {
    FontFaceDescriptor desc;
    desc.family = payload.family;
    desc.src = payload.sourceUrl.value_or(QString{});
    desc.weight = QString::number(payload.weight);
    switch (payload.style) {
    case 1u:
        desc.style = QStringLiteral("italic");
        break;
    case 2u:
        desc.style = QStringLiteral("oblique");
        break;
    default:
        desc.style = QStringLiteral("normal");
        break;
    }
    switch (payload.display) {
    case 0u:
        desc.display = QStringLiteral("auto");
        break;
    case 1u:
        desc.display = QStringLiteral("block");
        break;
    case 3u:
        desc.display = QStringLiteral("fallback");
        break;
    case 4u:
        desc.display = QStringLiteral("optional");
        break;
    default:
        desc.display = QStringLiteral("swap");
        break;
    }
    return desc;
}

Diagnostic mapCraneVssDiagnostic(const WireDiagnostic& diag) {
    Diagnostic out;
    out.severity = (diag.severity == 1u) ? DiagnosticSeverity::Error : DiagnosticSeverity::Warning;
    out.message = diag.message;

    const QString lowered = diag.message.toLower();
    if (lowered.contains(QLatin1StringView("@import cycle"))) {
        out.code = QStringLiteral("VSS_IMPORT_CYCLE");
    } else if (lowered.contains(QLatin1StringView("@import depth"))) {
        out.code = QStringLiteral("VSS_IMPORT_DEPTH_LIMIT");
    } else if (lowered.contains(QLatin1StringView("unsafe"))) {
        out.code = QStringLiteral("VSS_UNSAFE_URL");
    } else if (lowered.contains(QLatin1StringView("nesting depth"))) {
        out.code = QStringLiteral("VSS_NESTING_DEPTH_LIMIT");
    } else if (lowered.contains(QLatin1StringView("expanded modifier length"))
               || lowered.contains(QLatin1StringView("maximum length"))) {
        out.code = QStringLiteral("VSS_VAR_SIZE_LIMIT");
    } else if (lowered.contains(QLatin1StringView("substitution depth"))) {
        out.code = QStringLiteral("VSS_VAR_DEPTH_LIMIT");
    } else if (lowered.contains(QLatin1StringView("cyclic custom property"))) {
        out.code = QStringLiteral("VSS_VAR_CYCLE");
    } else if (lowered.contains(QLatin1StringView("foreign dialect"))) {
        out.severity = DiagnosticSeverity::Info;
        out.code = QStringLiteral("VSS_DIALECT_MISMATCH");
    } else if (lowered.contains(QLatin1StringView("invalid selector"))) {
        out.code = QStringLiteral("VSS_INVALID_SELECTOR");
    } else {
        out.code = QStringLiteral("VSS_DIAGNOSTIC");
    }
    return out;
}

QString normalizeUntypedVssAttrCalls(QStringView css) {
    QString out;
    out.reserve(css.size() + 32);

    QChar activeQuote;
    bool escaped = false;
    qsizetype i = 0;
    const qsizetype len = css.size();

    while (i < len) {
        const QChar ch = css[i];
        if (escaped) {
            out.append(ch);
            escaped = false;
            ++i;
            continue;
        }
        if (!activeQuote.isNull()) {
            out.append(ch);
            if (ch == u'\\') {
                escaped = true;
            } else if (ch == activeQuote) {
                activeQuote = QChar();
            }
            ++i;
            continue;
        }
        if (ch == u'"' || ch == u'\'') {
            activeQuote = ch;
            out.append(ch);
            ++i;
            continue;
        }

        const bool boundary = (i == 0 || !isAsciiIdentChar(css[i - 1]));
        if (boundary && i + 5 <= len
            && css.mid(i, 5).compare(QLatin1StringView("attr("), Qt::CaseInsensitive) == 0) {
            out.append(css.mid(i, 5));
            i += 5;

            while (i < len && css[i].isSpace()) {
                out.append(css[i]);
                ++i;
            }
            const qsizetype nameStart = i;
            while (i < len && (isAsciiIdentChar(css[i]) || css[i] == u':')) {
                out.append(css[i]);
                ++i;
            }
            if (i > nameStart) {
                qsizetype look = i;
                while (look < len && css[look].isSpace()) {
                    ++look;
                }
                if (look < len && (css[look] == u',' || css[look] == u')')) {
                    out.append(QStringLiteral(" type(*)"));
                }
            }
            continue;
        }

        out.append(ch);
        ++i;
    }

    return out;
}

QString normalizeVmlInlineStyleAttrCalls(QStringView vml) {
    if (!vml.contains(QLatin1StringView("attr("), Qt::CaseInsensitive)) {
        return vml.toString();
    }
    QString out;
    out.reserve(vml.size() + 32);
    qsizetype pos = 0;
    const qsizetype len = vml.size();

    while (pos < len) {
        const qsizetype openStyle = vml.indexOf(QLatin1StringView("<style"), pos, Qt::CaseInsensitive);
        if (openStyle < 0) {
            out.append(vml.mid(pos));
            break;
        }
        const qsizetype afterTag = openStyle + 6;
        if (afterTag < len && isAsciiIdentChar(vml[afterTag])) {
            out.append(vml.mid(pos, afterTag - pos));
            pos = afterTag;
            continue;
        }
        const qsizetype tagEnd = vml.indexOf(u'>', afterTag);
        if (tagEnd < 0) {
            out.append(vml.mid(pos));
            break;
        }
        if (tagEnd > afterTag && vml[tagEnd - 1] == u'/') {
            out.append(vml.mid(pos, tagEnd + 1 - pos));
            pos = tagEnd + 1;
            continue;
        }
        const qsizetype closeStyle = vml.indexOf(QLatin1StringView("</style"), tagEnd + 1, Qt::CaseInsensitive);
        if (closeStyle < 0) {
            out.append(vml.mid(pos));
            break;
        }
        out.append(vml.mid(pos, tagEnd + 1 - pos));
        out.append(normalizeUntypedVssAttrCalls(vml.mid(tagEnd + 1, closeStyle - (tagEnd + 1))));
        pos = closeStyle;
    }

    return out;
}

} // namespace fyre::bridge::detail
